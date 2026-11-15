/* sound.c - <sound.h> for Gem-X's programs (X5f: the device's name; the streams on ALSA in a later X5
 * step, GemBSD's N9c on audio(4) its model)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * snd_output names the first card ALSA has (/proc/asound/cards: " 0 [Intel  ]: HDA-Intel - HDA Intel
 * PCH" gives "HDA Intel PCH"), 48000 Hz and 2 channels -- the rate and channels a mixing server will
 * play at; -1 with no card.  Until the streams are written every snd_open is refused (-1), as on a
 * machine without a sound device, so a program falls back to silence.
 */
#include <stdio.h>
#include <string.h>

#include "sound.h"

int snd_open(unsigned rate, unsigned channels, unsigned bits)
{
	(void)rate, (void)channels, (void)bits;
	return -1;
}

long snd_write(int s, const void *data, unsigned long bytes)
{
	(void)s, (void)data, (void)bytes;
	return -1;
}

void snd_drain(int s)
{
	(void)s;
}

void snd_close(int s)
{
	(void)s;
}

int snd_volume(int s, unsigned v)
{
	(void)s, (void)v;
	return -1;
}

long snd_queued(int s)
{
	(void)s;
	return 0;
}

int snd_output(char *name, unsigned long n, unsigned *rate, unsigned *channels)
{
	FILE *f = fopen("/proc/asound/cards", "r");
	char line[256];
	int found = -1;

	if (!f)
		return -1;
	while (fgets(line, sizeof(line), f)) {
		const char *p = strstr(line, " - ");
		int k;

		if (sscanf(line, " %d [", &k) != 1 || !p)
			continue;
		p += 3;
		snprintf(name, n, "%.*s", (int)strcspn(p, "\r\n"), p);
		*rate = 48000;
		*channels = 2;
		found = 0;
		break;
	}
	fclose(f);
	return found;
}
