/* xbsound.h - the XBIOS's sound engine (libtos's xbsound.c), libtos's own and GEM68's
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_XBSOUND_H
#define GEMX_XBSOUND_H

#include <stdint.h>

/* the caller's memory: a byte at an address; the n-th long of an array written; 16-bit samples
 * big-endian (a 68000's) or the machine's own */
struct tos_xbmem {
	uint8_t	(*rb)(uintptr_t);
	void	(*wl)(uintptr_t, int, long);
	int	big16;
};

/* XBIOS 28-30, 32 (the YM2149) and 0x80-0x8D (the Falcon's DMA sound): a[0] the function, a[1..] its
 * arguments, addresses in the caller's memory */
long	tos_xbsound(const long *, const struct tos_xbmem *);

#endif
