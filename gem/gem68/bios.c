/* GemX -- GEM68's TRAP #13 and #14: an Atari program's BIOS and XBIOS,
 * and its console (G11, design.md D13, D77).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The console is the program's, as the DOS's is any program's: what it
 * writes is TOS's VT52, said again as ANSI (a console window, the UART and
 * SSH show it), its characters the Atari's set's as UTF-8; its keys are
 * the DOS's, a character past ASCII taken as UTF-8 into the set, each with
 * the ST's scan code (the IBM PC's for these keys, the US layout's).  The
 * hardware the BIOS and XBIOS front -- the screen's memory, the floppies,
 * the sound chip, the MFP -- is not here: the calls answer as an ST with
 * nothing attached would, the screen a 32000-byte block of the ST's memory
 * no one shows (a GEM program draws through the VDI).  The bare-metal edition (C9c):
 * the console and the BIOS on its own GEMDOS and BIOS; the
 * Falcon's DMA sound answered but not heard until its sound (C9f).  GemX (tos.hyp coverage):
 * the Falcon's DSP56001 emulated (libtos's dsp.c, Hatari's core), the rest of the XBIOS libtos's.
 */
#include <fcntl.h>
#include <limits.h>
#include <osbind.h>
#include <pty.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "gem68.h"
#include "m68k.h"

/* ---- the console ------------------------------------------------------------------- */

static char obuf[1024];
static size_t olen;

static void flush_out(void)
{
    if (olen)
        Fwrite(1, olen, obuf);
    olen = 0;
}

static void put(const char *s, size_t n)
{
    if (olen + n > sizeof(obuf))
        flush_out();
    memcpy(obuf + olen, s, n);
    olen += n;
}

static void putf(const char *fmt, int a, int b)
{
    char t[32];
    int n = snprintf(t, sizeof(t), fmt, a, b);
    put(t, (size_t)n);
}

static void put_char(uint8_t c)
{
    unsigned u = c < 0x80 ? c : G.cs[c - 0x80];
    char b[3];
    if (!u)
        u = '?';
    if (u < 0x80) {
        b[0] = (char)u;
        put(b, 1);
    } else if (u < 0x800) {
        b[0] = (char)(0xC0 | u >> 6), b[1] = (char)(0x80 | (u & 0x3F));
        put(b, 2);
    } else {
        b[0] = (char)(0xE0 | u >> 12), b[1] = (char)(0x80 | ((u >> 6) & 0x3F)), b[2] = (char)(0x80 | (u & 0x3F));
        put(b, 3);
    }
}

/* the ST's colours as ANSI's: its 0 white, 1 black, then red, green ... as the VDI's */
static const int vt_ansi[16] = { 7, 0, 1, 2, 4, 6, 3, 5, 7, 0, 1, 2, 4, 6, 3, 5 };

/* A program GEM.PRG started (the Desktop's double click) that writes to the console before it has opened a window
 * of its own: a TOS program with a .PRG name (SYSINFO.PRG, which calls appl_init and then writes its text), whose
 * text TOS would put on the screen.
 * It gets a Console window, as a .TOS does (CONSOLE.PRG /W, D116): a pseudo-terminal, its master the Console's
 * (/M), its slave the program's console from now on, raw, so its keys come as they are typed.  Its text had gone
 * to GEM.PRG's log before, the screen showing nothing (the user's, 2026-12-01). */
#define CONSOLE_APP "/System/GEM/Applications/Console.axf/Console.prg"

static int by_gem;                          /* GEM.PRG started it (not a shell, not a gate) */
static char host_path[PATH_MAX];            /* the program's Linux path: the Console's "NAME (68K)" */

/* who started GEM68, read before Landlock confines it (gem68.c): a confined process cannot read another's /proc */
void con_parent(const char *path)
{
    snprintf(host_path, sizeof(host_path), "%s", path);
    char exe[64], parent[PATH_MAX];
    snprintf(exe, sizeof(exe), "/proc/%d/exe", (int)getppid());
    ssize_t len = readlink(exe, parent, sizeof(parent) - 1);
    /* GEM.PRG's (the Desktop's double click), or another GEM68's -- a program an Atari program ran with Pexec 0
     * (Pure C's Run: its HELLO.PRG's printf had gone to GEM.PRG's log) */
    by_gem = (len > 8 && !memcmp(parent + len - 8, "/GEM.PRG", 8)) ||
             (len > 10 && !memcmp(parent + len - 10, "/GEM68.PRG", 10));
}

static int asked, saved_in = -1, saved_out = -1;     /* a child's window: the parent's console kept to go back to */

/* a child's end (Pexec 4 and 6, gem68.c): its Console window let go -- the pty's end, which the Console shows as
 * ended, a key closing it -- and the parent's console back; the next child that writes gets a window of its own */
void con_child_end(void)
{
    if (saved_out >= 0) {
        dup2(saved_in, 0), dup2(saved_out, 1);
        close(saved_in), close(saved_out);
        saved_in = saved_out = -1;
    }
    asked = 0;
}

/* whether the bytes have a character to see: not VT52's escapes alone (a runtime's ESC f, cursor off, at its start --
 * HiSoft BASIC's, before its GEM window), not a bell or a line's end.  Bconout gives a byte at a time: the escape's
 * state kept between calls */
static int visible(const uint8_t *t, size_t n)
{
    static int esc, need;
    int seen = 0;
    for (size_t i = 0; i < n; i++) {
        uint8_t c = t[i];
        if (need)
            need--;
        else if (esc) {
            esc = 0;
            need = c == 'Y' ? 2 : c == 'b' || c == 'c' ? 1 : 0;
        } else if (c == 0x1B)
            esc = 1;
        else if (c >= 0x20)
            seen = 1;
    }
    return seen;
}

/* whether a window may yet be made for this output: GEM.PRG's (or a GEM68's) program, no window of its own, no
 * terminal, not asked yet */
static int window_may_come(void)
{
    const char *app = getenv("GEM68CONSOLE");          /* "-": none, the text on stdout (a gate's log) */
    return !asked && by_gem && !G.windowed && !isatty(1) && !(app && !strcmp(app, "-"));
}

static void console_window(void)
{
    if (!window_may_come())
        return;
    asked = 1;
    if (getenv("GEM68TRACE"))
        fprintf(stderr, "GEM68: console text, no window of its own: a Console window\n");
    int m, s;
    if (openpty(&m, &s, NULL, NULL, NULL) < 0)
        return;
    struct termios t;
    if (!tcgetattr(s, &t)) {
        cfmakeraw(&t);
        tcsetattr(s, TCSANOW, &t);
    }
    pid_t c = fork();
    if (c == 0) {
        close(s);
        char fd[16];
        snprintf(fd, sizeof(fd), "%d", m);
        const char *app = getenv("GEM68CONSOLE");      /* (a Console to try, as GEM68TRACE: a test's) */
        execl(app && *app ? app : CONSOLE_APP, "Console.prg", "/W", "/M", fd, host_path, (char *)NULL);
        _exit(127);
    }
    close(m);
    if (c < 0) {
        close(s);
        return;
    }
    if (G.child) {                          /* a child's: the parent's console back at its end */
        saved_in = dup(0), saved_out = dup(1);
        fcntl(saved_in, F_SETFD, FD_CLOEXEC), fcntl(saved_out, F_SETFD, FD_CLOEXEC);
    }
    dup2(s, 0), dup2(s, 1);                 /* (stderr GEM68's own: its traces where they were) */
    if (s > 1)
        close(s);
}

static void con_emit(const uint8_t *s, size_t n);

/* the console's output.  While a window may yet come (window_may_come), what has nothing to see -- VT52's escapes,
 * a bell, a line's end -- is held, and given to the window first when the first character to see makes it: SYSINFO's
 * ESC Y before its MEMBOTTOM line had gone to GEM.PRG's log, the line then at the window's top left (2026-12-01) */
void con_out(const uint8_t *s, size_t n)
{
    static uint8_t held[2048];
    static size_t nheld;
    if (window_may_come()) {
        if (!visible(s, n)) {
            if (nheld + n <= sizeof(held)) {
                memcpy(held + nheld, s, n);
                nheld += n;
                return;
            }
            con_emit(held, nheld);          /* (too much to hold: out as before) */
            nheld = 0;
            con_emit(s, n);
            return;
        }
        console_window();
        con_emit(held, nheld);
        nheld = 0;
    }
    con_emit(s, n);
}

static void con_emit(const uint8_t *s, size_t n)
{
    static int esc, need;
    static uint8_t args[2];
    for (size_t i = 0; i < n; i++) {
        uint8_t c = s[i];
        if (G.plain) {
            put_char(c);
            continue;
        }
        if (need) {
            args[2 - need] = c;
            if (--need)
                continue;
            if (esc == 'Y')
                putf("\x1B[%d;%dH", args[0] - 31, args[1] - 31);
            else if (esc == 'b')
                putf("\x1B[3%dm", vt_ansi[args[1] & 15], 0);
            else if (esc == 'c')
                putf("\x1B[4%dm", vt_ansi[args[1] & 15], 0);
            esc = 0;
            continue;
        }
        if (esc == 1) {
            esc = 0;
            switch (c) {
            case 'A': put("\x1B[A", 3); break;
            case 'B': put("\x1B[B", 3); break;
            case 'C': put("\x1B[C", 3); break;
            case 'D': put("\x1B[D", 3); break;
            case 'E': put("\x1B[2J\x1B[H", 7); break;
            case 'H': put("\x1B[H", 3); break;
            case 'I': put("\x1BM", 2); break;
            case 'J': put("\x1B[J", 3); break;
            case 'K': put("\x1B[K", 3); break;
            case 'L': put("\x1B[L", 3); break;
            case 'M': put("\x1B[M", 3); break;
            case 'Y': esc = 'Y', need = 2; break;
            case 'b': esc = 'b', need = 1; break;
            case 'c': esc = 'c', need = 1; break;
            case 'd': put("\x1B[1J", 4); break;
            case 'e': put("\x1B[?25h", 6); break;
            case 'f': put("\x1B[?25l", 6); break;
            case 'j': put("\x1B" "7", 2); break;
            case 'k': put("\x1B" "8", 2); break;
            case 'l': put("\x1B[2K", 4); break;
            case 'o': put("\x1B[1K", 4); break;
            case 'p': put("\x1B[7m", 4); break;
            case 'q': put("\x1B[27m", 5); break;
            case 'v': put("\x1B[?7h", 5); break;
            case 'w': put("\x1B[?7l", 5); break;
            default: break;
            }
            continue;
        }
        if (c == 0x1B) {
            esc = 1;
            continue;
        }
        put_char(c);
    }
    flush_out();
}

/* the US layout's scan codes, as the ST's keyboard gives them, for a key's ASCII */
static const uint8_t scan_of[128] = {
    0x03, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x0E, 0x0F, 0x24, 0x25, 0x26, 0x1C, 0x31, 0x18,
    0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 0x01, 0x2B, 0x1B, 0x07, 0x0C,
    0x39, 0x02, 0x28, 0x04, 0x05, 0x06, 0x08, 0x28, 0x0A, 0x0B, 0x09, 0x0D, 0x33, 0x0C, 0x34, 0x35,
    0x0B, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x27, 0x27, 0x33, 0x0D, 0x34, 0x35,
    0x03, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18,
    0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 0x1A, 0x2B, 0x1B, 0x07, 0x0C,
    0x29, 0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18,
    0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C, 0x1A, 0x2B, 0x1B, 0x29, 0x0E,
};

static int raw(void)
{
    flush_out();
    return (int)(Crawcin() & 0xFF);
}

/* a key as TOS's long: scan code in bits 16-23, the character in 0-7;
 * wait < 0: 1 if one waits, 0 not; 0: the next or -1; 1: the next, waited for */
int con_in(int wait)
{
    flush_out();
    if (G.connected && !isatty(0)) {        /* no terminal, GEM68 a GEM client: the keys GEM's (aes68.c g68_aes_key) */
        static long held = -1;              /* a key Bconstat saw, for the read after it */
        if (held < 0)
            held = g68_aes_key(wait > 0);
        if (wait < 0)
            return held >= 0;
        long k = held;
        held = -1;
        return (int)k;
    }
    int ready = Cconis() != 0;
    if (wait < 0)
        return ready;
    if (!wait && !ready)
        return -1;
    int b = raw();
    if (b == 0)                             /* an extended key: its scan code */
        return raw() << 16;
    if (b >= 0xC0) {                        /* UTF-8: the set's byte, if it has one */
        char u[5] = { (char)b };
        int more = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1;
        for (int i = 1; i <= more; i++)
            u[i] = (char)raw();
        unsigned cp = more == 1 ? (unsigned)(b & 0x1F) << 6 | (u[1] & 0x3F)
                    : (unsigned)(b & 0x0F) << 12 | (unsigned)(u[1] & 0x3F) << 6 | (u[2] & 0x3F);
        for (int i = 0; i < 128; i++)
            if (G.cs[i] == cp)
                return 0x80 + i;
        return '?';
    }
    return (b < 128 ? scan_of[b] : 0) << 16 | b;
}

/* ---- TRAP #13: the BIOS --------------------------------------------------------------- */

/* the drives: C:, GEM68's (D31), and A: while a disk is in it (D32) -- as _drvbits and GEMDOS's Dsetdrv say */
static uint32_t drives(void)
{
    return gem68_drives();
}

/* the shift keys, GemX's: the ST's own bits */
static uint32_t kbshift(void)
{
    return (uint32_t)(Kbshift(-1) & 0x1F);
}

uint32_t bios68(uint32_t sp)
{
    switch (rw(sp)) {
    case 0: {                               /* Getmpb(mpb): one free block, the TPA's */
        uint32_t p = rl(sp + 2), md = OSAREA + 0x40;
        wl(md, 0), wl(md + 4, G.heap_next), wl(md + 8, g68_largest()), wl(md + 12, 0);
        wl(p, md), wl(p + 4, 0), wl(p + 8, 0);
        return 0;
    }
    case 1:                                 /* Bconstat(dev) */
        return rw(sp + 2) == 2 && con_in(-1) ? 0xFFFFFFFFu : 0;
    case 2: {                               /* Bconin(dev) */
        if (rw(sp + 2) != 2)
            return 0;
        int k = con_in(1);
        return (uint32_t)k;
    }
    case 3: {                               /* Bconout(dev, c): 5 the console's glyphs, raw */
        uint16_t dev = rw(sp + 2);
        uint8_t c = (uint8_t)rw(sp + 4);
        if (dev == 2 || dev == 5)
            con_out(&c, 1);
        else if (dev == 0)
            Cprnout(c);
        else if (dev == 1)
            Cauxout(c);
        return 0;
    }
    case 4:                                 /* Rwabs: no disk is the BIOS's */
        return (uint32_t)-2;
    case 5: {                               /* Setexc(vec, addr): the old; -1 asks */
        uint16_t v = rw(sp + 2);
        uint32_t addr = rl(sp + 4), old = rl(4u * v);
        if (addr != 0xFFFFFFFFu)
            wl(4u * v, addr);
        return old;
    }
    case 6:                                 /* Tickcal: 20 ms */
        return 20;
    case 7:                                 /* Getbpb */
        return 0;
    case 8:                                 /* Bcostat */
        return 0xFFFFFFFFu;
    case 9:                                 /* Mediach */
        return 0;
    case 10:                                /* Drvmap */
        return drives();
    case 11:                                /* Kbshift(mode) */
        return kbshift();
    default:
        return (uint32_t)-32;
    }
}

/* ---- TRAP #14: the XBIOS ----------------------------------------------------------- */

static uint16_t falcon_mode = 0x001A;      /* VsetMode's word: 640x480 VGA in 16 colours */
static uint32_t falcon_pal[256];        /* VsetRGB's colours */

uint32_t xbios68(uint32_t sp)
{
    switch (rw(sp)) {
    case 2: case 3:                         /* Physbase, Logbase */
        return SCREEN;
    case 4:                                 /* Getrez: high */
        return 2;
    case 5:                                 /* Setscreen */
        return 0;
    case 6:                                 /* Setpalette */
        return 0;
    case 7:                                 /* Setcolor(n, c): the old; -1 asks */
        return rw(sp + 2) == 0 ? 0x777 : 0;
    case 8: case 9: case 10: case 19:       /* Floprd, Flopwr, Flopfmt, Flopver */
        return (uint32_t)-2;
    case 14: {                              /* Iorec(dev): an empty buffer's record */
        uint32_t r = OSAREA + 0x80;
        wl(r, OSAREA + 0x90), ww(r + 4, 16), ww(r + 6, 0), ww(r + 8, 0), ww(r + 10, 4), ww(r + 12, 12);
        return r;
    }
    case 15:                                /* Rsconf */
        return 0;
    case 16: {                              /* Keytbl(n, s, c): the tables' pointers, the US's */
        uint32_t k = OSAREA + 0x1E00, t = k + 16;
        for (int i = 0; i < 128; i++) {
            uint8_t a = 0;
            for (int c = 0; c < 128; c++)
                if (scan_of[c] == i && c >= 0x20) {
                    a = (uint8_t)c;
                    break;
                }
            wb(t + i, a >= 'A' && a <= 'Z' ? (uint8_t)(a + 32) : a);
            wb(t + 128 + i, a >= 'a' && a <= 'z' ? (uint8_t)(a - 32) : a);
            wb(t + 256 + i, a >= 'a' && a <= 'z' ? (uint8_t)(a - 32) : a);
        }
        wl(k, t), wl(k + 4, t + 128), wl(k + 8, t + 256);
        return k;
    }
    case 17:                                /* Random: 24 bits */
        return (uint32_t)rand() & 0xFFFFFF;
    case 21:                                /* Cursconf */
        return 0;
    case 22:                                /* Settime: the system's clock is the system's */
        return 0;
    case 23: {                              /* Gettime: DOS's date high, time low */
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        uint32_t d = (uint32_t)((tm->tm_year - 80) << 9 | (tm->tm_mon + 1) << 5 | tm->tm_mday);
        return d << 16 | (uint32_t)(tm->tm_hour << 11 | tm->tm_min << 5 | tm->tm_sec / 2);
    }
    case 28: case 29: case 30: case 32:     /* Giaccess, Offgibit, Ongibit, Dosound: the YM2149 (sound68.c) */
        return ym68(sp);
    case 24: case 25: case 26: case 27: case 31: case 33: case 35:
        return 0;                           /* Bioskeys .. Kbrate: nothing attached */
    case 34: {                              /* Kbdvbase: the keyboard's vectors, an RTS each until the program sets
                                             * one -- set once: a second Kbdvbase took back what the program set */
        static int made;
        uint32_t v = OSAREA + 0xC0;
        if (!made) {
            for (int i = 0; i < 9; i++)
                wl(v + 4u * i, ROM_BASE + 0x50);
            ww(ROM_BASE + 0x50, 0x4E75);    /* RTS */
            made = 1;
        }
        return v;
    }
    case 37:                                /* Vsync: a fiftieth of a second */
        usleep(20000);
        g68_tick();
        return 0;
    case 38: {                              /* Supexec(func): called now, in supervisor mode */
        uint32_t f = rl(sp + 2);
        uint32_t sr = m68k_get_reg(NULL, M68K_REG_SR);
        m68k_set_reg(M68K_REG_SR, sr | 0x2000);
        uint32_t d0 = g68_call(f, 0);
        g68_keep_scratch();                 /* its D1-D2/A0-A2 the caller's, as TOS leaves them */
        m68k_set_reg(M68K_REG_SR, sr);
        return d0;
    }
    case 39:                                /* Puntaes */
        return 0;
    case 64:                                /* Blitmode: no blitter */
        return 0;
    /* the Falcon's video: the program's own screen is a block of its memory that nobody shows (a GEM program
     * draws through the VDI), so the mode and the palette are kept here and change nothing on the machine's
     * display -- the native layer's calls (lib/libc/sys/xbscreen.c) would take it over (D87) */
    case 0x58: {                            /* VsetMode(mode): the old; -1 asks */
        int16_t m = (int16_t)rw(sp + 2);
        uint16_t old = falcon_mode;
        if (m >= 0)
            falcon_mode = (uint16_t)m;
        return old;
    }
    case 0x59:                              /* mon_type: 2, a VGA monitor */
        return 2;
    case 0x5A:                              /* VsetSync(ext) */
        return 0;
    case 0x5B: {                            /* VgetSize(mode): the bytes of a screen in that mode */
        uint16_t m = rw(sp + 2);
        static const uint8_t bits[8] = { 1, 2, 4, 8, 16, 16, 16, 16 };
        uint32_t w = (m & 8) ? 640 : 320;
        uint32_t h = (m & 0x10) ? ((m & 0x100) ? 240 : 480) : ((m & 0x100) ? 200 : 400);
        if (m & 0x20)
            h = (h * 6) / 5;                /* PAL: 20% more lines */
        return w * h * bits[m & 7] / 8;
    }
    case 0x5D: {                            /* VsetRGB(index, count, array): longs 00RRGGBB */
        unsigned idx = rw(sp + 2), n = rw(sp + 4);
        uint32_t arr = rl(sp + 6);
        for (unsigned i = 0; i < n && idx + i < 256; i++)
            falcon_pal[idx + i] = rl(arr + 4 * i) & 0xFFFFFF;
        return 0;
    }
    case 0x5E: {                            /* VgetRGB(index, count, array) */
        unsigned idx = rw(sp + 2), n = rw(sp + 4);
        uint32_t arr = rl(sp + 6);
        for (unsigned i = 0; i < n && idx + i < 256; i++)
            wl(arr + 4 * i, falcon_pal[idx + i]);
        return 0;
    }
    /* the Falcon's DMA sound (Locksnd .. Buffptr), played through the sound server (sound68.c, C9f1) */
    case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x85: case 0x86: case 0x87: case 0x88:
    case 0x89: case 0x8A: case 0x8B: case 0x8C: case 0x8D:
        return falcon_sound68(sp);
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67:
    case 0x68: case 0x69: case 0x6A: case 0x6B: case 0x6C: case 0x6D: case 0x6E: case 0x6F:
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F:
        return dsp68(sp);                   /* the Falcon's DSP56001 (mint68.c: libtos's, emulated) */
    default: {                              /* the rest: libtos's (mint68.c) */
        int done;
        uint32_t x = xbiosx68(sp, &done);
        return done ? x : (uint32_t)-32;
    }
    }
}
