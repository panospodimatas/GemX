/* Gem-X -- sound, for C programs: OpenTOS's <sound.h> (C9f1; its D34), GemBSD's (N9c); on ALSA in a
 * later X5 step (lib/tos/sound.c: until then the device's name alone, the streams refused).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A stream has its own rate (8000-50066 Hz), 1 or 2 channels, and 8 (unsigned, as the STe's DMA sound)
 * or 16 bits (signed, the machine's order).  Each is a descriptor of /dev/audio of its own: NetBSD's
 * kernel mixes every program's streams and resamples each to the device's format (audio(4), since
 * NetBSD 9) -- what OpenTOS's sound server, SOUND.PRG, did, so GemBSD has none.
 *
 *   int  snd_open(unsigned rate, unsigned channels, unsigned bits);
 *        a stream, >= 0; -1 if there is no sound device, no free stream,
 *        or the format is not one of those
 *   long snd_write(int s, const void *data, unsigned long bytes);
 *        the bytes queued, waiting for room as a device's write waits
 *   void snd_drain(int s);      until what was written has played
 *   void snd_close(int s);      after what was queued has played
 *   int  snd_volume(int s, unsigned v);  0 (silent) to 256 (as recorded): the stream's own
 *   long snd_queued(int s);     the bytes written and not yet played
 *
 *   int  snd_output(char *name, unsigned long n, unsigned *rate, unsigned *channels);
 *        GemBSD: the device the kernel plays on -- its name ("HD Audio") and its rate and channels;
 *        0, or -1 when the machine has none
 */
#ifndef _SOUND_H
#define _SOUND_H

#ifdef __cplusplus
extern "C" {
#endif

int  snd_open(unsigned rate, unsigned channels, unsigned bits);
long snd_write(int s, const void *data, unsigned long bytes);
void snd_drain(int s);
void snd_close(int s);
int  snd_volume(int s, unsigned v);
long snd_queued(int s);
int  snd_output(char *name, unsigned long n, unsigned *rate, unsigned *channels);

#define SND_RATE_MAX    50066           /* a stream's highest: the Falcon's 50 kHz */

#ifdef __cplusplus
}
#endif

#endif
