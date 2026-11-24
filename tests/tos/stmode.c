/*	stmode.c - the tos0 gate's ST-mode program (D17; X3, the NetBSD edition's test): built in ST mode, its
 *	note (lib/st/stnote.S) asking for plain Malloc from global memory too (flags 3)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	1. every address it has -- its code, data, stack, libc's functions,
 *	   malloc's, mmap's, its environment, the basepage -- is below 2 GB,
 *	   and a pointer kept in a LONG (32 bits, signed) comes back whole, as
 *	   old sources keep them (with an old source's casts: ST mode lets
 *	   clang take them)
 *	2. global memory: Mxalloc(n, 0x28) at TOS_GLOBAL..; a native program
 *	   (globalread, started by Pexec) reads what it wrote there at the
 *	   same address and writes back; plain Malloc is global too
 *	3. Mfree of a global block, twice
 *	One line a check; it ends with 42 when all passed.
 */
#include <sys/mman.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <basepage.h>
#include <osbind.h>

typedef int LONG;			/* an ST source's LONG: 32 bits */

#if UINTPTR_MAX > 0xffffffffu	/* lib/tos/tos.h's TOS_GLOBAL and its size */
#define	GLOBAL_LO	0x70000000UL
#define	GLOBAL_HI	0x80000000UL
#else				/* (32-bit ARM, X18) */
#define	GLOBAL_LO	0x40000000UL
#define	GLOBAL_HI	0x48000000UL
#endif

extern char **environ;
static int failed, passed;
static char data_var[16] = "data";

static void
check(const char *what, long got, long want)
{
	if (got == want) {
		passed++;
		printf("stmode: ok   %s\n", what);
	} else {
		failed++;
		printf("stmode: FAIL %s: got %ld (0x%lx), wanted %ld\n", what, got, got, want);
	}
	fflush(stdout);
}

static void
low(const char *what, const void *p)
{
	char line[96];
	LONG l = p;			/* as an old source does: a pointer in a LONG */
	void *back = l;			/* and back */

	snprintf(line, sizeof(line), "%s below 2 GB (%p)", what, p);
	check(line, (unsigned long)p < 0x80000000UL, 1);
	snprintf(line, sizeof(line), "%s through a LONG", what);
	check(line, back == p, 1);
}

int
main(int argc, char **argv)
{
	int local = 0;
	void *m = malloc(100000);
	void *mm = mmap(NULL, 65536, PROT_READ | PROT_WRITE, MAP_ANON | MAP_PRIVATE, -1, 0);
	char *g, *g2, cmd[32], reader[PATH_MAX], *slash;
	long rc;

	printf("stmode: an ST-mode program\n");
	/* globalread, beside this program */
	if (!realpath(argv[0], reader))
		snprintf(reader, sizeof(reader), "%s", argv[0]);
	slash = strrchr(reader, '/');
	snprintf(slash ? slash + 1 : reader, sizeof(reader) - (size_t)(slash ? slash + 1 - reader : 0), "globalread");
	low("its code", (void *)main);
	low("its data", data_var);
	low("its stack", &local);
	low("libc's printf", (void *)printf);
	low("malloc's", m);
	low("mmap's", mm);
	low("its environment", environ);
	low("its basepage", _base);

	g = Mxalloc(4096, 0x28);
	check("Mxalloc global: in the global region",
	    (unsigned long)g >= GLOBAL_LO && (unsigned long)g < GLOBAL_HI, 1);
	if (g != NULL) {
		strcpy(g, "ST says hello");
		snprintf(cmd + 1, sizeof(cmd) - 1, "%lx", (unsigned long)g);
		cmd[0] = (char)strlen(cmd + 1);
		rc = Pexec(0, reader, cmd, NULL);
		check("a native program read it at the same address", rc, 0);
		check("and wrote back", strcmp(g + 64, "native replies"), 0);
	}
	g2 = Malloc(100);
	printf("stmode: plain Malloc gave %p\n", (void *)g2);
	check("plain Malloc is global (the note's flag)",
	    (unsigned long)g2 >= GLOBAL_LO && (unsigned long)g2 < GLOBAL_HI, 1);
	check("Mfree of a global block", Mfree(g), 0);
	check("Mfree of it again", Mfree(g), -40);
	check("Mfree of the other", Mfree(g2), 0);

	printf("stmode: %d passed, %d failed\n", passed, failed);
	return failed ? 1 : 42;
}
