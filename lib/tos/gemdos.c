/* gemdos.c - GEMDOS: each function to the part that answers it (X3; the NetBSD edition's
 * sys/tos/tos_gemdos.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The parts: console.c (characters), file.c (files and folders), mem.c (memory), proc.c
 * (processes), time.c (the clock).  Each answers EINVFN for a function that is not its own.
 * What a program may not do on GemX (supervisor mode, resident programs) is refused with
 * EINVFN, as on the bare-metal and NetBSD editions.
 */
#include <limits.h>
#include <sys/resource.h>
#include <unistd.h>

#include "tos.h"

#define TOS_SVERSION	0x2000		/* GEMDOS 0.20, EmuTOS's (the low byte the major) */

static long tos_sysconf(int n)
{
	struct rlimit rl;

	switch (n) {
	case -1:			/* the highest n answered */
		return 4;
	case 0:				/* memory regions: no limit */
		return 0x7fffffffL;
	case 1:				/* an argument's length (Pexec's ARGV) */
		return 256 * 1024;
	case 2:				/* open files */
		return getrlimit(RLIMIT_NOFILE, &rl) ? 1024 : (long)rl.rlim_cur;
	case 3:				/* groups */
		return NGROUPS_MAX;
	case 4:				/* processes */
		return getrlimit(RLIMIT_NPROC, &rl) ? 1024 : (long)rl.rlim_cur;
	}
	return EINVFN;
}

long tos_gemdos(const long *a)
{
	static long (*const parts[])(const long *) = { tos_con, tos_file, tos_mem, tos_procs, tos_clock, tos_mint };
	long r;

	switch (a[0]) {
	case 0x20:			/* Super: no supervisor mode for programs */
		return EINVFN;
	case 0x30:			/* Sversion */
		return TOS_SVERSION;
	case 0x119:			/* Pdomain(d): FreeMiNT's domain, long names, always */
		return 1;
	case 0x122:			/* Sysconf(n) */
		return tos_sysconf((short)a[1]);
	case 0x154:			/* Ssystem(mode, arg1, arg2) */
		return tos_ssystem(a);
	}
	for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
		if ((r = parts[i](a)) != EINVFN)
			return r;
	return EINVFN;
}
