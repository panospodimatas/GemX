/* mem.c - GEMDOS's memory: Malloc, Mxalloc, Mfree, Mshrink (X3; the NetBSD edition's sys/tos/tos_mem.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A block is an anonymous mapping of its own (mmap), zero-filled, kept in the process's block
 * table.  Mfree unmaps it.  Mshrink keeps the mapping and frees the pages past the new size
 * (MADV_DONTNEED), so a block shrunk and grown again within what it first had reads zeros there,
 * as on the bare-metal edition; past that it cannot grow (EGSBF).  Malloc(-1) is the memory free now (with what
 * the kernel can reclaim).  ST-RAM and TT-RAM are one memory: Mxalloc's mode is not looked at,
 * but for its global flag.  Global memory (Mxalloc's FreeMiNT flag 0x28, or plain Malloc for an
 * ST-mode program whose note asks) is global.c's.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysinfo.h>
#include <unistd.h>

#include "tos.h"

long tos_global_alloc(long);
long tos_global_free(uintptr_t);
long tos_global_shrink(uintptr_t, long);

static size_t page_round(size_t n)
{
	size_t pg = (size_t)sysconf(_SC_PAGESIZE);

	return (n + pg - 1) & ~(pg - 1);
}

static bool tos_is_global(uintptr_t addr)
{
	return addr >= TOS_GLOBAL && addr < TOS_GLOBAL + TOS_GLOBAL_SIZE;
}

static long tos_malloc(long n)
{
	struct tos_block *b;
	void *addr;
	size_t len;

	if (n == -1) {
		struct sysinfo si;

		if (sysinfo(&si))
			return 0;
		/* in 64 bits, then no more than a long holds (and, on 32-bit ARM, a quarter of the 2 GB a
		 * program has: Malloc(Malloc(-1)) must succeed) */
		uint64_t f = ((uint64_t)si.freeram + si.bufferram) * si.mem_unit;
		uint64_t cap = sizeof(long) < 8 ? 512u << 20 : (uint64_t)LONG_MAX;
		return (long)(f < cap ? f : cap);
	}
	if (n <= 0 || (uint64_t)n > ((uint64_t)1 << (sizeof(long) < 8 ? 30 : 46)))
		return 0;			/* TOS's answer for no block: NULL */
	len = page_round((size_t)n);
	addr = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (addr == MAP_FAILED)
		return 0;
	pthread_mutex_lock(&TP->tp_lock);
	if (TP->tp_nblocks == TP->tp_nalloc) {
		unsigned nalloc = TP->tp_nalloc ? TP->tp_nalloc * 2 : 16;
		struct tos_block *nb = realloc(TP->tp_blocks, nalloc * sizeof(*nb));

		if (nb == NULL) {
			pthread_mutex_unlock(&TP->tp_lock);
			munmap(addr, len);
			return 0;
		}
		TP->tp_blocks = nb;
		TP->tp_nalloc = nalloc;
	}
	b = &TP->tp_blocks[TP->tp_nblocks++];
	b->b_addr = (uintptr_t)addr;
	b->b_len = len;
	b->b_size = (size_t)n;
	pthread_mutex_unlock(&TP->tp_lock);
	return (long)addr;
}

static long tos_mfree(uintptr_t addr)
{
	size_t len = 0;

	if (tos_is_global(addr))
		return tos_global_free(addr);
	pthread_mutex_lock(&TP->tp_lock);
	for (unsigned i = 0; i < TP->tp_nblocks; i++)
		if (TP->tp_blocks[i].b_addr == addr) {
			len = TP->tp_blocks[i].b_len;
			TP->tp_blocks[i] = TP->tp_blocks[--TP->tp_nblocks];
			break;
		}
	pthread_mutex_unlock(&TP->tp_lock);
	if (len == 0)
		return EIMBA;
	munmap((void *)addr, len);
	return 0;
}

static long tos_mshrink(uintptr_t addr, long size)
{
	struct tos_block *b = NULL;
	size_t len = 0, old = 0;

	if (size < 0)
		return ERANGE_TOS;
	if (tos_is_global(addr))		/* a global block shrinks in place; it cannot grow */
		return tos_global_shrink(addr, size);
	pthread_mutex_lock(&TP->tp_lock);
	for (unsigned i = 0; i < TP->tp_nblocks; i++)
		if (TP->tp_blocks[i].b_addr == addr) {
			b = &TP->tp_blocks[i];
			break;
		}
	if (b != NULL) {
		len = b->b_len;
		old = b->b_size;
		if ((size_t)size <= len)
			b->b_size = (size_t)size;
	}
	pthread_mutex_unlock(&TP->tp_lock);
	if (b == NULL) {
		/* not a block of Malloc's: a program's own memory (its basepage, as TOS's start-up
		 * code shrinks it) has nothing to give back */
		return tos_mapped((long)addr) ? 0 : EIMBA;
	}
	if ((size_t)size > len)
		return EGSBF;
	if ((size_t)size < old) {
		uintptr_t end = page_round(addr + (size_t)size);

		/* the rest of the last page zeroed, the pages after it freed: they read zero again */
		memset((void *)(addr + (size_t)size), 0, end - addr - (size_t)size);
		if (end < addr + len)
			madvise((void *)end, addr + len - end, MADV_DONTNEED);
	}
	return 0;
}

/* GEMDOS's memory calls */
long tos_mem(const long *a)
{
	switch (a[0]) {
	case 0x48:			/* Malloc(n): global for an ST-mode program whose note asks */
		if (TP->tp_stflags & TOS_ST_GLOBAL)
			return tos_global_alloc(a[1]);
		return tos_malloc(a[1]);
	case 0x44:			/* Mxalloc(n, mode): FreeMiNT's protection bits, 0x28 global */
		if ((a[2] & 0x08) && (a[2] & 0xf0) == 0x20)
			return tos_global_alloc(a[1]);
		return tos_malloc(a[1]);
	case 0x49:			/* Mfree(addr) */
		return tos_mfree((uintptr_t)a[1]);
	case 0x4a:			/* Mshrink(0, addr, size) */
		return tos_mshrink((uintptr_t)a[2], a[3]);
	}
	return EINVFN;
}
