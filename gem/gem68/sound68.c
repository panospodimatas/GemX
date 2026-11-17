/* OpenTOS -- GEM68's sound: the Falcon's DMA sound and the ST's YM2149,
 * played through the sound server (C9f1; OpenTOS's lib/libc/sys/xbsound.c
 * and ym2149.c, its D34, made GEM68's own).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The Falcon's sound calls (XBIOS 0x80-0x8D) keep its registers -- the
 * attenuations and gains, the buffers, the mode, the tracks, the
 * connection matrix's clock and prescaler -- and play the program's buffer
 * (in the 68000's memory, its 16-bit samples big-endian, its 8-bit signed)
 * through a stream of the sound server (<sound.h>): a thread writes it at
 * the rate Devconnect or Soundcmd set, keeps Buffptr's position, loops it
 * if asked.  No end-of-frame interrupt (Setinterrupt is kept), as OpenTOS's
 * GEM68 had none; no recording; the DSP is not there (Dsp_Available).
 *
 * The YM2149 (Giaccess 28, Offgibit 29, Ongibit 30, Dosound 32): its
 * sixteen registers kept here, a thread playing them -- three square-wave
 * tones (2 MHz / 16 / period), the noise (a 17-bit shift register), the
 * mixer, the 4-bit volumes and the envelope (its sixteen shapes, 32
 * steps), the chip's logarithmic levels and the ST's coupling capacitor --
 * to a 48000 Hz mono stream.  Dosound's list (in the 68000's memory) is
 * stepped at 50 Hz, as the ST's timer C steps it, in time with what is
 * played; the stream is kept about 40 ms ahead.
 */
#include <pthread.h>
#include <sound.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include "gem68.h"

#define EINVFN      (-32L)
#define EERROR      (-1L)
#define SNDNOTLOCK  (-128L)
#define SNDLOCKED   (-129L)

/* ==== the Falcon's DMA sound ======================================================= */

static struct {
    int         locked;
    long        regs[7];        /* Soundcmd's: attenuations, gains, adder, ADC, prescale */
    uint32_t    play_beg, play_end, rec_beg, rec_end;   /* the 68000's addresses */
    volatile uint32_t play_pos;
    int         mode;           /* 0 stereo 8, 1 stereo 16, 2 mono 8 */
    int         play_tracks, rec_tracks, montrack;
    int         int_src, int_cause;
    volatile int status;        /* Buffoper's bits: 1 playing, 2 repeating */
    long        rate;
    long        gpio_dir, gpio_data;
    int         tristate_play, tristate_rec;
    pthread_t   thread;
    int         running;
    volatile int stop;
    pthread_mutex_t lock;
    int         init;
} snd;

static void sound_init(void)
{
    if (snd.init)
        return;
    snd.init = 1;
    pthread_mutex_init(&snd.lock, NULL);
    snd.regs[6] = 3;                    /* SETPRESCALE: 50 kHz (STE compatible) */
    snd.rate = 50066;
    snd.mode = 1;
}

/* The rate of the STE-compatible prescale (Soundcmd 6): 6, 12, 25, 50 kHz. */
static long ste_rate(long p)
{
    static const long r[4] = { 6258, 12517, 25033, 50066 };
    return r[p & 3];
}

static void *player(void *arg)
{
    (void)arg;
    int ch = snd.mode == 2 ? 1 : 2, bits = snd.mode == 1 ? 16 : 8;
    long rate = snd.rate < 8000 ? 8000 : snd.rate > SND_RATE_MAX ? SND_RATE_MAX : snd.rate;
    int s = snd_open((unsigned)rate, (unsigned)ch, (unsigned)bits);
    if (s < 0) {
        snd.status &= ~1;
        return NULL;
    }
    size_t frame = (size_t)ch * (size_t)bits / 8;
    size_t chunk = ((size_t)rate / 50) * frame;     /* 20 ms a write */
    static uint8_t conv[8192];
    while (!snd.stop && (snd.status & 1)) {
        pthread_mutex_lock(&snd.lock);
        uint32_t beg = snd.play_beg, end = snd.play_end;
        pthread_mutex_unlock(&snd.lock);
        if (!beg || end <= beg) {
            snd.status &= ~1;
            break;
        }
        for (uint32_t p = beg; p < end && !snd.stop && (snd.status & 1); ) {
            size_t n = (size_t)(end - p) < chunk ? (size_t)(end - p) : chunk;
            if (n > sizeof(conv))
                n = sizeof(conv);
            n -= n % frame;
            if (!n)
                break;
            for (size_t i = 0; i < n; i++) {
                if (bits == 8)
                    conv[i] = (uint8_t)(rb(p + (uint32_t)i) ^ 0x80);   /* the Falcon's 8-bit is signed */
                else
                    conv[i] = rb(p + (uint32_t)(i ^ 1));                /* the 68000's words, swapped */
            }
            snd_write(s, conv, n);
            p += (uint32_t)n;
            snd.play_pos = p;
        }
        if (snd.stop || !(snd.status & 1))
            break;
        if (!(snd.status & 2)) {            /* not repeating: played out, done (repeating: no gap) */
            snd_drain(s);
            snd.status &= ~1;
        }
    }
    snd_close(s);
    return NULL;
}

static void play_stop(void)
{
    if (!snd.running)
        return;
    snd.stop = 1;
    pthread_join(snd.thread, NULL);
    snd.running = 0;
}

/* Buffoper(mode): -1 reads (bit 0 playing, 1 repeating, 2-3 recording); else playing started or
 * stopped.  Recording is refused (no input). */
static long buffoper(long mode)
{
    if (mode == -1)
        return snd.status;
    if (mode & 4)
        return EERROR;
    play_stop();
    snd.status = (int)mode & 3;
    if (snd.status & 1) {
        snd.play_pos = snd.play_beg;
        snd.stop = 0;
        if (pthread_create(&snd.thread, NULL, player, NULL)) {
            snd.status = 0;
            return EERROR;
        }
        snd.running = 1;
    }
    return 0;
}

/* XBIOS 0x80-0x8D, their words and longs from the 68000's stack at sp */
uint32_t falcon_sound68(uint32_t sp)
{
    unsigned fn = rw(sp);
    sound_init();
    switch (fn) {
    case 0x80:                              /* Locksnd */
        if (snd.locked)
            return (uint32_t)SNDLOCKED;
        snd.locked = 1;
        return 1;
    case 0x81:                              /* Unlocksnd */
        if (!snd.locked)
            return (uint32_t)SNDNOTLOCK;
        snd.locked = 0;
        return 0;
    case 0x82: {                            /* Soundcmd(mode, data): data 8000h reads */
        long mode = (int16_t)rw(sp + 2), data = (int16_t)rw(sp + 4);
        if (mode < 0 || mode > 6)
            return (uint32_t)EINVFN;
        if ((data & 0xFFFF) != 0x8000) {
            snd.regs[mode] = data & 0xFF;
            if (mode == 6)
                snd.rate = ste_rate(data);
        }
        return (uint32_t)snd.regs[mode];
    }
    case 0x83: {                            /* Setbuffer(reg, begaddr, endaddr) */
        unsigned reg = rw(sp + 2);
        if (reg > 1)
            return (uint32_t)EINVFN;
        pthread_mutex_lock(&snd.lock);
        if (reg == 0) {
            snd.play_beg = rl(sp + 4);
            snd.play_end = rl(sp + 8);
            if (!snd.running || !(snd.status & 1))
                snd.play_pos = snd.play_beg;
        } else {
            snd.rec_beg = rl(sp + 4);
            snd.rec_end = rl(sp + 8);
        }
        pthread_mutex_unlock(&snd.lock);
        return 0;
    }
    case 0x84: {                            /* Setmode(mode) */
        long mode = (int16_t)rw(sp + 2);
        if (mode < 0 || mode > 2)
            return (uint32_t)EINVFN;
        snd.mode = (int)mode;
        return 0;
    }
    case 0x85:                              /* Settracks(play, rec) */
        snd.play_tracks = (int16_t)rw(sp + 2), snd.rec_tracks = (int16_t)rw(sp + 4);
        return 0;
    case 0x86:                              /* Setmontracks(track) */
        snd.montrack = (int16_t)rw(sp + 2);
        return 0;
    case 0x87: {                            /* Setinterrupt(src, cause): kept, not called */
        long src = (int16_t)rw(sp + 2);
        if (src < 0 || src > 1)
            return (uint32_t)EINVFN;
        snd.int_src = (int)src, snd.int_cause = (int16_t)rw(sp + 4) & 3;
        return 0;
    }
    case 0x88:                              /* Buffoper(mode) */
        return (uint32_t)buffoper((int16_t)rw(sp + 2));
    case 0x89:                              /* Dsptristate(dspxmit, dsprec) */
        snd.tristate_play = (int16_t)rw(sp + 2), snd.tristate_rec = (int16_t)rw(sp + 4);
        return 0;
    case 0x8A: {                            /* Gpio(mode, data) */
        long mode = (int16_t)rw(sp + 2), data = (int16_t)rw(sp + 4);
        switch (mode) {
        case 0: snd.gpio_dir = data & 7; return 0;
        case 1: return (uint32_t)(snd.gpio_data & 7);
        case 2: snd.gpio_data = data & 7; return 0;
        }
        return (uint32_t)EINVFN;
    }
    case 0x8B: {                            /* Devconnect(src, dst, clk, prescale, protocol) */
        long clk = (int16_t)rw(sp + 6), prescale = (int16_t)rw(sp + 8);
        if (clk != 0)
            return (uint32_t)EERROR;        /* no external clock */
        snd.rate = prescale ? 25175000L / 256 / (prescale + 1) : ste_rate(snd.regs[6]);
        return 0;
    }
    case 0x8C:                              /* Sndstatus(reset) */
        if (rw(sp + 2) == 1) {
            play_stop();
            snd.status = 0;
            memset(snd.regs, 0, sizeof(snd.regs));
            snd.regs[6] = 3;
            snd.rate = 50066;
            snd.mode = 1;
        }
        return 0;
    case 0x8D: {                            /* Buffptr(ptr): the play and record positions */
        uint32_t at = rl(sp + 2);
        if (!at)
            return (uint32_t)EERROR;
        wl(at, snd.play_pos), wl(at + 4, snd.rec_beg), wl(at + 8, 0), wl(at + 12, 0);
        return 0;
    }
    }
    return (uint32_t)EINVFN;
}

/* ==== the YM2149 ================================================================== */

#define RATE        48000
#define CLOCK       2000000u
#define CHUNK       240                     /* 5 ms a turn */
#define AHEAD_BYTES (RATE * 2 * 40 / 1000)  /* 40 ms of 16-bit mono */
#define SILENT      (-12000)                /* the three channels off, before the capacitor */

static volatile uint8_t regs[16];
static volatile int started;
static int stream = -1;

/* Dosound's list (a 68000's address), and where it is. */
static volatile uint32_t ds_ptr;
static uint8_t ds_temp, ds_delay;

static uint32_t tone_cnt[3], tone_out[3], noise_cnt, noise_lfsr = 1, noise_out;
static uint32_t env_cnt, env_step, env_hold, env_alt_now;
static volatile int env_restart;

/* The YM2149's 32 levels: 1.5 dB apart, as 16-bit amplitudes. */
static const uint16_t level[32] = {
    0, 100, 120, 142, 169, 201, 239, 284, 338, 402, 478, 568, 676, 804, 956, 1137,
    1352, 1608, 1912, 2274, 2704, 3216, 3824, 4548, 5408, 6432, 7648, 9096, 10816,
    12864, 15296, 18192,
};

static unsigned tone_period(unsigned ch)
{
    unsigned p = regs[2 * ch] | (regs[2 * ch + 1] & 0x0F) << 8;
    return p ? p : 1;
}

/* The envelope's level now, 0-31, by its shape (register 13). */
static unsigned env_level(void)
{
    unsigned shape = regs[13] & 0x0F;
    unsigned s = env_step & 31;
    bool attack = shape & 4;
    if (env_hold) {
        if (!(shape & 8))                   /* CONT clear holds 0; HOLD holds the end */
            return 0;
        bool alt = shape & 2;
        return (attack != alt) ? 31 : 0;
    }
    bool up = attack != (bool)(env_alt_now & 1);
    return up ? s : 31 - s;
}

static void env_tick(void)
{
    unsigned shape = regs[13] & 0x0F;
    if (env_hold)
        return;
    if (++env_step < 32)
        return;
    env_step = 0;
    if (!(shape & 8) || (shape & 1))
        env_hold = 1;                       /* one cycle, then hold */
    else if (shape & 2)
        env_alt_now ^= 1;                   /* alternate */
}

/* One output sample: the chip stepped CLOCK/8/RATE ticks, averaged. */
static int16_t sample(void)
{
    static uint32_t frac;
    /* the capacitor charged to the silent chip's level, as the ST's is long before a program plays */
    static int32_t hp_x = SILENT, hp_y;
    frac += CLOCK / 8;
    unsigned ticks = frac / RATE;
    frac %= RATE;
    int32_t sum = 0;
    unsigned mix = regs[7];
    unsigned np = regs[6] & 0x1F;
    unsigned ep = regs[11] | regs[12] << 8;
    if (env_restart) {
        env_restart = 0;
        env_step = env_hold = env_alt_now = 0;
        env_cnt = 0;
    }
    for (unsigned t = 0; t < ticks; t++) {
        for (unsigned c = 0; c < 3; c++)
            if (++tone_cnt[c] >= tone_period(c)) {   /* half a period: 8 P clocks */
                tone_cnt[c] = 0;
                tone_out[c] ^= 1;
            }
        if (++noise_cnt >= (np ? np : 1) * 2) {
            noise_cnt = 0;
            uint32_t bit = (noise_lfsr ^ (noise_lfsr >> 3)) & 1;
            noise_lfsr = (noise_lfsr >> 1) | bit << 16;
            noise_out = noise_lfsr & 1;
        }
        if (++env_cnt >= (ep ? ep : 1)) {
            env_cnt = 0;
            env_tick();
        }
        int32_t v = 0;
        for (unsigned c = 0; c < 3; c++) {
            unsigned on_tone = (mix >> c) & 1, on_noise = (mix >> (c + 3)) & 1;
            unsigned bit = (tone_out[c] | on_tone) & (noise_out | on_noise);
            unsigned a = regs[8 + c];
            unsigned lv = a & 0x10 ? env_level() : (a & 0x0F) * 2 + ((a & 0x0F) ? 1 : 0);
            v += bit ? level[lv] : 0;
        }
        sum += v;
    }
    int32_t x = ticks ? sum / (int32_t)ticks : 0;
    x = x * 2 / 3 + SILENT;                 /* three channels in 16 bits */
    int32_t y = x - hp_x + (hp_y * 1019) / 1024;    /* the coupling capacitor */
    hp_x = x;
    hp_y = y;
    return (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
}

/* One of Dosound's 50 Hz steps, its list in the 68000's memory. */
static void ds_step(void)
{
    uint32_t p = ds_ptr;
    if (!p)
        return;
    if (ds_delay) {
        ds_delay--;
        return;
    }
    for (;;) {
        uint8_t c = rb(p++);
        if (c < 0x10) {
            regs[c] = rb(p++);
            if (c == 13)
                env_restart = 1;
        } else if (c == 0x80) {
            ds_temp = rb(p++);
        } else if (c == 0x81) {
            uint8_t r = rb(p), inc = rb(p + 1), end = rb(p + 2);
            regs[r & 15] = ds_temp;
            ds_temp = (uint8_t)(ds_temp + inc);
            if (ds_temp == end) {
                p += 3;
            } else {
                p--;                        /* again next step */
                break;
            }
        } else {                            /* 0x82-0xFF: a pause */
            uint8_t n = rb(p++);
            if (!n)
                p = 0;                      /* the end */
            else
                ds_delay = (uint8_t)(n - 1);
            break;
        }
    }
    ds_ptr = p;
}

static void *ym_player(void *arg)
{
    static int16_t buf[CHUNK];
    unsigned since_step = 0;
    (void)arg;
    for (;;) {
        if (snd_queued(stream) > AHEAD_BYTES) {
            usleep(5000);
            continue;
        }
        for (unsigned i = 0; i < CHUNK; i++) {
            if (++since_step >= RATE / 50) {        /* timer C, 50 Hz */
                since_step = 0;
                ds_step();
            }
            buf[i] = sample();
        }
        snd_write(stream, buf, sizeof(buf));
    }
    return NULL;
}

static void ym_start(void)
{
    pthread_t t;
    if (__atomic_exchange_n(&started, 1, __ATOMIC_ACQ_REL))
        return;
    regs[7] = 0xFF;                         /* all off, as the ST starts */
    stream = snd_open(RATE, 1, 16);
    if (stream < 0)
        return;                             /* no sound server: silent */
    if (!pthread_create(&t, NULL, ym_player, NULL))
        pthread_detach(t);
}

/* XBIOS 28-30 and 32, their arguments from the 68000's stack at sp */
uint32_t ym68(uint32_t sp)
{
    ym_start();
    switch (rw(sp)) {
    case 28: {                              /* Giaccess(data, reg): bit 7 of reg writes data */
        unsigned data = rw(sp + 2), reg = rw(sp + 4), r = reg & 15;
        if (reg & 0x80) {
            regs[r] = (uint8_t)data;
            if (r == 13)
                env_restart = 1;
        }
        return regs[r];
    }
    case 29:                                /* Offgibit(mask): port A ANDed */
        regs[14] &= (uint8_t)rw(sp + 2);
        return 0;
    case 30:                                /* Ongibit(mask): port A ORed */
        regs[14] |= (uint8_t)rw(sp + 2);
        return 0;
    case 32: {                              /* Dosound(list): -1 asks where the running one is */
        uint32_t list = rl(sp + 2);
        if (list == 0xFFFFFFFFu)
            return ds_ptr;
        ds_delay = 0;
        ds_ptr = list;
        return 0;
    }
    }
    return (uint32_t)EINVFN;
}
