/* global.c - global memory and the ST note (X3; the plan's D17 model, section 5; the NetBSD edition's
 * sys/tos/tos_mem.c global half and tos_st.c, in user space)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Global memory, MiNT's: one shared region at TOS_GLOBAL, the same address in every process of
 * the session, so a pointer into it means the same in every one of them.  Mxalloc with the global
 * flag (FreeMiNT's 0x28) gives a block of it, as plain Malloc does for an ST-mode program whose
 * note asks.  The region is the session's memfd, handed out by sessiond (GEMX_GLOBAL_FD, X5);
 * until sessiond runs, the person's own /dev/shm/.gemx-global-UID (theirs, 0600: no one reads
 * another's global memory).  libtos maps it when it loads (MAP_FIXED_NOREPLACE): an ST-mode
 * program's stack and mappings end under it (patches/linux/gemx-st-mode.patch), a native
 * program's are far above.
 *
 * The blocks: a table at the region's start (its first 64 KB), under a process-shared, robust
 * mutex (a process that dies holding it doesn't stop the others), first fit over the rest.  A
 * block is its taker's: Mfree gives it back, and so does the taker's exit (atexit), or, for one
 * that died, the next taker's look at the table (its pid gone).  A freed block's pages are
 * removed from the memfd (MADV_REMOVE): whoever has them mapped reads zero there again.  A block its
 * taker asked to linger (ot_global_linger: libaes's copies of a message's data) outlives its taker by
 * that many seconds, so a receiver still reads what a sender that ended at once sent.
 *
 * The session's cookies that the system acts on, _AKP (the keyboard) and _IDT (the date's form),
 * live in the table's header too: Ssystem's S_SETCOOKIE in one program is what GEM.PRG and every
 * other program read (the NetBSD edition's jar was the kernel's, one for everyone).
 *
 * The ST note ("GemX", type 1: 1 below 2 GB, 2 plain Malloc global as well) is read from the
 * program's own headers, as the kernel read it at exec.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "gemxsys.h"

#include "tos.h"

#define G_MAGIC		0x474c4f42u		/* "GLOB" */
#define G_HEADER	0x10000UL		/* the table's 64 KB */
#define G_NBLOCKS	1024

struct g_block {
	uint64_t addr, size;
	int32_t owner;			/* its taker's pid; 0 after it ended, lingering */
	int32_t linger;			/* seconds to linger (owner alive), or until when (CLOCK_MONOTONIC) */
};

#define G_VERSION	3

struct g_header {
	uint32_t magic, version;
	pthread_mutex_t lock;
	uint32_t n;				/* blocks in use, sorted by address */
	uint32_t cookies_set;			/* bit 0 _AKP, bit 1 _IDT: set by a program */
	int32_t akp, idt;			/* the session's _AKP and _IDT */
	struct g_block b[G_NBLOCKS];
};

_Static_assert(sizeof(struct g_header) <= G_HEADER, "the table fits its 64 KB");

#define G	((struct g_header *)TOS_GLOBAL)

static size_t page_round(size_t n)
{
	return (n + 4095) & ~(size_t)4095;
}

static void g_lock(void)
{
	if (pthread_mutex_lock(&G->lock) == EOWNERDEAD)	/* its holder died: the table is whole
							 * (each change is one move) */
		pthread_mutex_consistent(&G->lock);
}

static void g_unlock(void)
{
	pthread_mutex_unlock(&G->lock);
}

static void g_drop(unsigned i)
{
	madvise((void *)G->b[i].addr, G->b[i].size, MADV_REMOVE);
	memmove(&G->b[i], &G->b[i + 1], (G->n - i - 1) * sizeof(G->b[0]));
	G->n--;
}

static int32_t g_now(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int32_t)ts.tv_sec;
}

/* a block whose taker has ended: kept while it lingers, else dropped; 1 dropped */
static int g_ended(unsigned i)
{
	if (G->b[i].owner && G->b[i].linger > 0) {	/* it lingers from now */
		G->b[i].owner = 0;
		G->b[i].linger = g_now() + G->b[i].linger;
		return 0;
	}
	if (!G->b[i].owner && g_now() < G->b[i].linger)
		return 0;
	g_drop(i);
	return 1;
}

/* blocks whose taker has ended (kill(pid, 0): no such process), and lingering ones whose time is up */
static void g_reclaim(void)
{
	for (unsigned i = 0; i < G->n;)
		if ((!G->b[i].owner || (kill(G->b[i].owner, 0) && errno == ESRCH)) && g_ended(i))
			;
		else
			i++;
}

long tos_global_alloc(long n)
{
	uint64_t at = TOS_GLOBAL + G_HEADER, size;
	unsigned i;

	if (!TP->tp_global)
		return 0;
	if (n == -1)
		return (long)(TOS_GLOBAL_SIZE - G_HEADER);
	if (n <= 0 || (unsigned long)n > TOS_GLOBAL_SIZE - G_HEADER)
		return 0;
	size = page_round((size_t)n);
	g_lock();
	g_reclaim();
	for (i = 0; i < G->n; i++) {		/* the first gap that holds it */
		if (G->b[i].addr - at >= size)
			break;
		at = G->b[i].addr + G->b[i].size;
	}
	if (G->n == G_NBLOCKS || at + size > TOS_GLOBAL + TOS_GLOBAL_SIZE) {
		g_unlock();
		return 0;
	}
	memmove(&G->b[i + 1], &G->b[i], (G->n - i) * sizeof(G->b[0]));
	G->b[i].addr = at;
	G->b[i].size = size;
	G->b[i].owner = getpid();
	G->b[i].linger = 0;
	G->n++;
	g_unlock();
	return (long)at;
}

long tos_global_free(uintptr_t addr)
{
	long r = EIMBA;

	if (!TP->tp_global)
		return EIMBA;
	g_lock();
	for (unsigned i = 0; i < G->n; i++)
		if (G->b[i].addr == addr && G->b[i].owner == getpid()) {
			g_drop(i);
			r = 0;
			break;
		}
	g_unlock();
	return r;
}

/* a global block shrinks in place; it cannot grow past what it has */
long tos_global_shrink(uintptr_t addr, long size)
{
	long r = EIMBA;

	if (!TP->tp_global)
		return EIMBA;
	g_lock();
	for (unsigned i = 0; i < G->n; i++)
		if (G->b[i].addr == addr && G->b[i].owner == getpid()) {
			r = (uint64_t)size > G->b[i].size ? EGSBF : 0;
			break;
		}
	g_unlock();
	return r;
}

/* the block at addr, the caller's, kept seconds after the caller ends */
int ot_global_linger(void *addr, int seconds)
{
	int r = -1;

	if (!TP->tp_global || seconds < 0)
		return -1;
	g_lock();
	for (unsigned i = 0; i < G->n; i++)
		if (G->b[i].addr == (uintptr_t)addr && G->b[i].owner == getpid()) {
			G->b[i].linger = seconds;
			r = 0;
			break;
		}
	g_unlock();
	return r;
}

/* at exit: the process's blocks given back, or left to linger */
static void g_exit(void)
{
	if (!TP->tp_global)
		return;
	g_lock();
	for (unsigned i = 0; i < G->n;)
		if (G->b[i].owner == getpid() && g_ended(i))
			;
		else
			i++;
	g_unlock();
}

/* the session's region: sessiond's descriptor, else the person's own file; -1 if none */
static int g_open(void)
{
	const char *e = getenv("GEMX_GLOBAL_FD");
	char path[64];
	struct stat st;
	int fd;

	if (e && *e)
		return fcntl(atoi(e), F_DUPFD_CLOEXEC, 3);
	snprintf(path, sizeof(path), "/dev/shm/.gemx-global-%u", (unsigned)getuid());
	fd = open(path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
	if (fd < 0)
		return -1;
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077)) {
		close(fd);			/* not the person's own: not used */
		return -1;
	}
	return fd;
}

static void g_map(void)
{
	struct stat st;
	void *p;
	int fd = g_open();

	if (fd < 0)
		return;
	if (fstat(fd, &st) || (st.st_size < (off_t)TOS_GLOBAL_SIZE && ftruncate(fd, (off_t)TOS_GLOBAL_SIZE))) {
		close(fd);
		return;
	}
	p = mmap((void *)TOS_GLOBAL, TOS_GLOBAL_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED_NOREPLACE, fd, 0);
	if (p != (void *)TOS_GLOBAL) {		/* the range is taken in this process: no global memory */
		if (p != MAP_FAILED)
			munmap(p, TOS_GLOBAL_SIZE);
		close(fd);
		return;
	}
	flock(fd, LOCK_EX);			/* the first process makes the table */
	if (G->magic != G_MAGIC || G->version != G_VERSION) {
		pthread_mutexattr_t a;

		memset(G, 0, sizeof(*G));
		pthread_mutexattr_init(&a);
		pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED);
		pthread_mutexattr_setrobust(&a, PTHREAD_MUTEX_ROBUST);
		pthread_mutex_init(&G->lock, &a);
		pthread_mutexattr_destroy(&a);
		G->version = G_VERSION;
		G->magic = G_MAGIC;
	}
	flock(fd, LOCK_UN);
	close(fd);
	TP->tp_global = true;
	atexit(g_exit);
}

/* the session's _AKP (which 0) or _IDT (which 1): 1 and *v when a program set it, 0 when not (the
 * process's own default then) */
int tos_global_cookie(int which, long *v)
{
	int set = 0;

	if (!TP->tp_global)
		return 0;
	g_lock();
	if (G->cookies_set & (1u << which)) {
		*v = which ? G->idt : G->akp;
		set = 1;
	}
	g_unlock();
	return set;
}

/* the session's _AKP or _IDT set: 1, or 0 when there is no global region (the process's own then) */
int tos_global_setcookie(int which, long v)
{
	if (!TP->tp_global)
		return 0;
	g_lock();
	if (which)
		G->idt = (int32_t)v;
	else
		G->akp = (int32_t)v;
	G->cookies_set |= 1u << which;
	g_unlock();
	return 1;
}

/* ---- the ST note ----------------------------------------------------------------------------------- */

static int st_note(struct dl_phdr_info *info, size_t size, void *arg)
{
	uint32_t *flags = arg;

	(void)size;
	for (int i = 0; i < info->dlpi_phnum; i++) {
		const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
		const char *p = (const char *)(info->dlpi_addr + ph->p_vaddr), *end = p + ph->p_filesz;

		if (ph->p_type != PT_NOTE)
			continue;
		while (p + sizeof(ElfW(Nhdr)) <= end) {
			const ElfW(Nhdr) *n = (const ElfW(Nhdr) *)p;
			const char *name = p + sizeof(*n), *desc = name + ((n->n_namesz + 3) & ~3u);

			if (desc + ((n->n_descsz + 3) & ~3u) > end)
				break;
			if (n->n_type == 1 && n->n_namesz == 5 && !memcmp(name, "GemX", 5) && n->n_descsz >= 4) {
				memcpy(flags, desc, 4);
				return 1;
			}
			p = desc + ((n->n_descsz + 3) & ~3u);
		}
	}
	return 1;			/* the first object is the program: enough */
}

__attribute__((constructor(102)))
static void tos_global_init(void)
{
	uint32_t flags = 0;

	dl_iterate_phdr(st_note, &flags);
	TP->tp_stflags = flags & (TOS_ST_LOW | TOS_ST_GLOBAL);
	g_map();
}
