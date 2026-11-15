/* sndt.c - the snd0 gate's program: two streams at once through <sound.h>, and a stream's volume (N9c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * First a 440 Hz tone at 44100 Hz, 16 bits, stereo, and a 1000 Hz one at 8000 Hz, 8 bits, mono, open
 * together for two seconds, a tenth of a second of each written in turn: the kernel mixes them.  Then,
 * after half a second of silence, a 600 Hz tone at 22050 Hz, 16 bits, mono: a second at full volume, a
 * second at a quarter (snd_volume 64).  QEMU writes what the device plays to a WAV file, which the gate
 * listens to.  Says "SNDT: ..." for each step, and the device as snd_output finds it.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <sound.h>

static void tone16(int s, unsigned rate, unsigned ch, double f, double amp, double secs)
{
    static int16_t buf[4410 * 2];
    unsigned per = rate / 10;
    for (int part = 0; part < (int)(secs * 10); part++) {
        for (unsigned k = 0; k < per; k++) {
            double t = (double)(part * per + k) / rate;
            int16_t v = (int16_t)(amp * sin(2 * M_PI * f * t));
            for (unsigned c = 0; c < ch; c++)
                buf[k * ch + c] = v;
        }
        snd_write(s, buf, per * ch * 2);
    }
}

int main(void)
{
    char dev[64] = "";
    unsigned rate = 0, ch = 0;
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (snd_output(dev, sizeof(dev), &rate, &ch) != 0) {
        printf("SNDT: no sound device\n");
        return 1;
    }
    printf("SNDT: output %s, %u Hz, %u channels\n", dev, rate, ch);
    int a = snd_open(44100, 2, 16), b = snd_open(8000, 1, 8);
    printf("SNDT: streams %d and %d\n", a, b);
    if (a < 0 || b < 0)
        return 1;
    static int16_t pa[4410 * 2];
    static uint8_t pb[800];
    long na = 0, nb = 0;
    for (int part = 0; part < 20; part++) {
        for (int k = 0; k < 4410; k++) {
            double t = (double)(part * 4410 + k) / 44100.0;
            pa[2 * k] = pa[2 * k + 1] = (int16_t)(12000.0 * sin(2 * M_PI * 440.0 * t));
        }
        for (int k = 0; k < 800; k++) {
            double t = (double)(part * 800 + k) / 8000.0;
            pb[k] = (uint8_t)(128 + 60.0 * sin(2 * M_PI * 1000.0 * t));
        }
        na += snd_write(a, pa, sizeof(pa));
        nb += snd_write(b, pb, sizeof(pb));
    }
    printf("SNDT: written %ld and %ld bytes, %ld and %ld queued\n", na, nb, snd_queued(a), snd_queued(b));
    snd_close(a);
    snd_close(b);
    printf("SNDT: mixed, played\n");
    usleep(500000);
    int c = snd_open(22050, 1, 16);
    printf("SNDT: stream %d for the volume\n", c);
    if (c < 0)
        return 1;
    tone16(c, 22050, 1, 600.0, 16000.0, 1.0);
    snd_volume(c, 64);
    tone16(c, 22050, 1, 600.0, 16000.0, 1.0);
    snd_close(c);
    printf("SNDT: played, full volume then a quarter\n");
    return 0;
}
