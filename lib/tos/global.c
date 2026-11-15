/* global.c - global memory: Mxalloc's global blocks, at the same address in every process of the
 * session (X3; the plan's D17 model, section 5)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One memfd per session, handed out by sessiond, mapped by libtos at TOS_GLOBAL in every GEM
 * process (MAP_FIXED_NOREPLACE), its blocks from an allocator whose table lives in the region
 * itself.  Until the session's memfd is there (X3c, then sessiond in X5) a process has no global
 * memory: Mxalloc's global mode gives no block, as GemBSD did for a process outside the session.
 */
#include "tos.h"

long tos_global_alloc(long n)
{
	if (n == -1)
		return TP->tp_global ? (long)TOS_GLOBAL_SIZE : 0;
	return 0;
}

long tos_global_free(uintptr_t addr)
{
	(void)addr;
	return EIMBA;
}

long tos_global_shrink(uintptr_t addr, long size)
{
	(void)addr;
	(void)size;
	return EIMBA;
}
