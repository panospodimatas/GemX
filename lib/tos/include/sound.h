/* GemX -- sound, for C programs: the bare-metal edition's <sound.h> (C9f1; its D34), the NetBSD edition's (N9c); on ALSA (X5j:
 * lib/tos/sound.c, alsa-lib's default device, dmix mixing every program's streams).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A stream has its own rate (8000-50066 Hz), 1 or 2 channels, and 8 (unsigned, as the STe's DMA sound)
 * or 16 bits (signed, the machine's order).  Each is a PCM of alsa-lib's default device of its own:
 * dmix mixes every program's streams and resamples each to the device's format -- what the bare-metal edition's
 * sound server, SOUND.PRG, did and NetBSD's kernel did for the NetBSD edition, so GemX has no server either.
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
 *        the card played on -- its name (ALSA's long name) and dmix's rate and channels;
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
