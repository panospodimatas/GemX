/*	linger.c - the tos0 gate's lingering global memory (X5; D17)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	linger write: two global blocks (Mxalloc's global flag), "kept after its end" in the first, which
 *	is asked to linger 30 seconds (ot_global_linger), "given back" in the second; their addresses
 *	printed, and the program ends.  linger read A B: what A and B hold now, from another process:
 *	the first's text still there, the second's gone (its pages removed, zeros).  0 when so.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <gemxsys.h>
#include <osbind.h>

int
main(int argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "write")) {
		char *a = (char *)Mxalloc(4096, 0x28), *b = (char *)Mxalloc(4096, 0x28);

		if ((long)a <= 0 || (long)b <= 0)
			return 1;
		strcpy(a, "kept after its end");
		strcpy(b, "given back");
		if (ot_global_linger(a, 30) || ot_global_linger((char *)0x1000, 30) != -1)
			return 2;
		printf("%lx %lx\n", (unsigned long)a, (unsigned long)b);
		return 0;		/* the blocks: libtos's atexit */
	}
	if (argc == 4 && !strcmp(argv[1], "read")) {
		const char *a = (const char *)strtoul(argv[2], NULL, 16), *b = (const char *)strtoul(argv[3], NULL, 16);
		char *c;

		printf("linger: \"%.30s\" and \"%.30s\"\n", a, b);
		c = (char *)Mxalloc(4096, 0x28);	/* (a new block: the reclaim runs, the lingering one kept) */
		printf("linger: after a reclaim \"%.30s\"\n", a);
		if ((long)c > 0)
			Mfree(c);
		return !strcmp(a, "kept after its end") && !b[0] ? 0 : 1;
	}
	return 3;
}
