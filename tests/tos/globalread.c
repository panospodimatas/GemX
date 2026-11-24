/*	globalread.c - the tos0 gate's native receiver of global memory (D17; X3, the NetBSD edition's test)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	A native program (no ST mode: its addresses where Linux puts them,
 *	randomised, several libraries loaded -- libm, libz besides libc and
 *	libtos), started by stmode with the address of a global block: it reads
 *	"ST says hello" there, at the same address, writes "native replies" 64
 *	bytes on, and takes and gives back a global block of its own.  0 when
 *	all of that worked, else what failed.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include <osbind.h>
#include <stdint.h>

#if UINTPTR_MAX > 0xffffffffu	/* lib/tos/tos.h's TOS_GLOBAL and its size */
#define	GLOBAL_LO	0x70000000UL
#define	GLOBAL_HI	0x80000000UL
#else				/* (32-bit ARM, X18) */
#define	GLOBAL_LO	0x40000000UL
#define	GLOBAL_HI	0x48000000UL
#endif

int
main(int argc, char **argv)
{
	char *g, *mine;
	volatile double x = 2.0;

	if (argc != 2)
		return 2;
	g = (char *)strtoul(argv[1], NULL, 16);
	printf("globalread: native, its code at %p, libm's sqrt at %p, zlib %s; the block at %p\n",
	    (void *)main, (void *)sqrt, zlibVersion(), (void *)g);
	if (sqrt(x) < 1.4)
		return 3;
	/* native even though an ST-mode program started it: its libraries far above 2 GB */
#if UINTPTR_MAX > 0xffffffffu	/* (32-bit ARM: every address below 2 GB, ST mode or not) */
	if ((unsigned long)(void *)sqrt < 0x100000000UL)
		return 7;
#endif
	if (strcmp(g, "ST says hello") != 0)
		return 4;
	strcpy(g + 64, "native replies");
	mine = Mxalloc(4096, 0x28);
	if (mine == NULL || (unsigned long)mine < GLOBAL_LO || (unsigned long)mine >= GLOBAL_HI)
		return 5;
	if (Mfree(mine) != 0)
		return 6;
	return 0;
}
