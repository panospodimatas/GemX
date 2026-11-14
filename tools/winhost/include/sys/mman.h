/* sys/mman.h - mmap for the kernel build's host programs on Windows (Gem-X)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Enough for Kconfig, sorttable, objtool and friends: map a whole file or
 * part of one, read-only, copy-on-write or shared; anonymous memory.  Built
 * on CreateFileMapping/MapViewOfFile in winhost.c.
 */
#ifndef GEMX_SYS_MMAN_H
#define GEMX_SYS_MMAN_H

#include <sys/types.h>
#include <stddef.h>

#define PROT_NONE	0
#define PROT_READ	1
#define PROT_WRITE	2
#define PROT_EXEC	4

#define MAP_SHARED	0x01
#define MAP_PRIVATE	0x02
#define MAP_FIXED	0x10
#define MAP_ANONYMOUS	0x20
#define MAP_ANON	MAP_ANONYMOUS
#define MAP_POPULATE	0

#define MAP_FAILED	((void *)-1)

#define MS_ASYNC	1
#define MS_SYNC		4

#ifdef __cplusplus
extern "C" {
#endif

void *mmap(void *addr, size_t len, int prot, int flags, int fd, long long off);
int munmap(void *addr, size_t len);
int msync(void *addr, size_t len, int flags);
int mprotect(void *addr, size_t len, int prot);

#ifdef __cplusplus
}
#endif

#endif
