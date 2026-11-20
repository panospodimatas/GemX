/* sound.c - <sound.h> for GemX's programs on ALSA (X5j; the NetBSD edition's on NetBSD's audio(4), N9c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each stream is a PCM of alsa-lib's own, the "default" device: on a card of its own kind (HD Audio,
 * virtio-snd ...) that is dmix, which mixes every program's streams in shared memory and resamples
 * each to the device's rate -- what NetBSD's kernel did for the NetBSD edition and the bare-metal edition's SOUND.PRG before it,
 * so GemX has no sound server either.  libasound.so.2 is loaded when a program first asks for
 * sound (dlopen): a program that never plays doesn't load it, and a machine without it plays
 * nothing (-1, as with no sound device).
 *
 * A stream's volume is applied here, to its samples on their way (the device's mixer is every
 * program's at once).  The streams are the program's: 16 at most, as the bare-metal edition's server had.
 * snd_output names the first card (ALSA's long name) and dmix's format, 48000 Hz and 2 channels.
 */
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sound.h"

#define STREAMS		16
#define LATENCY		100000		/* microseconds the device may hold (alsa-lib's set_params) */

/* alsa-lib's, as <alsa/pcm.h> has them (declared here: libtos is built before alsa-lib) */
enum { PCM_PLAYBACK = 0, FMT_U8 = 1, FMT_S16_LE = 2, ACCESS_RW_INTERLEAVED = 3, STATE_PREPARED = 2 };
typedef long sframes_t;

static struct alsa {
	int (*pcm_open)(void **, const char *, int, int);
	int (*pcm_set_params)(void *, int, int, unsigned, unsigned, int, unsigned);
	sframes_t (*pcm_writei)(void *, const void *, unsigned long);
	int (*pcm_recover)(void *, int, int);
	int (*pcm_drain)(void *);
	int (*pcm_close)(void *);
	int (*pcm_delay)(void *, sframes_t *);
	int (*pcm_state)(void *);
	int (*pcm_start)(void *);
	int (*card_next)(int *);
	int (*card_get_longname)(int, char **);
} A;
static int loaded;			/* 1 there, -1 not */

static struct stream {
	void *pcm;			/* NULL: free */
	unsigned frame, bits, volume;	/* a frame's bytes */
} streams[STREAMS];

static int load(void)
{
	void *h;

	if (loaded)
		return loaded > 0;
	loaded = -1;
	if (!(h = dlopen("libasound.so.2", RTLD_NOW | RTLD_LOCAL)))
		return 0;
#define SYM(f, n) if (!(*(void **)&A.f = dlsym(h, n))) return 0
	SYM(pcm_open, "snd_pcm_open");
	SYM(pcm_set_params, "snd_pcm_set_params");
	SYM(pcm_writei, "snd_pcm_writei");
	SYM(pcm_recover, "snd_pcm_recover");
	SYM(pcm_drain, "snd_pcm_drain");
	SYM(pcm_close, "snd_pcm_close");
	SYM(pcm_delay, "snd_pcm_delay");
	SYM(pcm_state, "snd_pcm_state");
	SYM(pcm_start, "snd_pcm_start");
	SYM(card_next, "snd_card_next");
	SYM(card_get_longname, "snd_card_get_longname");
#undef SYM
	loaded = 1;
	return 1;
}

static struct stream *get(int s)
{
	return s >= 0 && s < STREAMS && streams[s].pcm ? &streams[s] : NULL;
}

int snd_open(unsigned rate, unsigned channels, unsigned bits)
{
	int s = 0;
	void *pcm;

	if (rate < 8000 || rate > SND_RATE_MAX || (channels != 1 && channels != 2) || (bits != 8 && bits != 16) ||
	    !load())
		return -1;
	while (s < STREAMS && streams[s].pcm)
		s++;
	if (s == STREAMS || A.pcm_open(&pcm, "default", PCM_PLAYBACK, 0) < 0)
		return -1;
	if (A.pcm_set_params(pcm, bits == 8 ? FMT_U8 : FMT_S16_LE, ACCESS_RW_INTERLEAVED, channels, rate, 1,
			     LATENCY) < 0) {
		A.pcm_close(pcm);
		return -1;
	}
	streams[s] = (struct stream){ pcm, channels * bits / 8, bits, 256 };
	return s;
}

long snd_write(int s, const void *data, unsigned long bytes)
{
	struct stream *st = get(s);
	const uint8_t *p = data;
	unsigned long done = 0;
	uint8_t buf[8192];

	if (!st)
		return -1;
	bytes -= bytes % st->frame;		/* whole frames */
	while (done < bytes) {
		unsigned long n = bytes - done;
		const void *out = p + done;

		if (st->volume != 256) {	/* its volume: its samples scaled, 8 bits about 128 */
			n = n > sizeof(buf) ? sizeof(buf) - sizeof(buf) % st->frame : n;
			if (st->bits == 16)
				for (unsigned long k = 0; k < n; k += 2) {
					int16_t v;

					memcpy(&v, p + done + k, 2);
					v = (int16_t)((int32_t)v * (int32_t)st->volume / 256);
					memcpy(buf + k, &v, 2);
				}
			else
				for (unsigned long k = 0; k < n; k++)
					buf[k] = (uint8_t)(128 + ((int)p[done + k] - 128) * (int)st->volume / 256);
			out = buf;
		}
		sframes_t w = A.pcm_writei(st->pcm, out, n / st->frame);
		if (w < 0) {
			if (A.pcm_recover(st->pcm, (int)w, 1) == 0)	/* an underrun, a signal: again */
				continue;
			return done ? (long)done : -1;
		}
		done += (unsigned long)w * st->frame;
	}
	/* playing from its first samples, as the bare-metal edition's server did: alsa-lib waits for a full buffer
	 * (LATENCY), which a program keeping less queued (GEM68's YM, 40 ms) never reaches */
	if (done && A.pcm_state(st->pcm) == STATE_PREPARED)
		A.pcm_start(st->pcm);
	return (long)done;
}

void snd_drain(int s)
{
	struct stream *st = get(s);

	if (st)
		A.pcm_drain(st->pcm);
}

void snd_close(int s)
{
	struct stream *st = get(s);

	if (!st)
		return;
	A.pcm_drain(st->pcm);
	A.pcm_close(st->pcm);
	st->pcm = NULL;
}

int snd_volume(int s, unsigned v)
{
	struct stream *st = get(s);

	if (!st)
		return -1;
	st->volume = v > 256 ? 256 : v;
	return 0;
}

long snd_queued(int s)
{
	struct stream *st = get(s);
	sframes_t d = 0;

	if (!st || A.pcm_delay(st->pcm, &d) < 0)
		return -1;
	return d > 0 ? (long)d * st->frame : 0;
}

int snd_output(char *name, unsigned long n, unsigned *rate, unsigned *channels)
{
	int card = -1;
	char *ln = NULL;

	if (!load() || A.card_next(&card) < 0 || card < 0)
		return -1;
	if (name && n) {
		if (A.card_get_longname(card, &ln) == 0 && ln) {
			snprintf(name, n, "%s", ln);
			free(ln);
		} else
			snprintf(name, n, "card %d", card);
	}
	if (rate)
		*rate = 48000;			/* dmix's */
	if (channels)
		*channels = 2;
	return 0;
}
