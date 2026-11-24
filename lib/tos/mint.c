/* mint.c - FreeMiNT's GEMDOS calls beyond X3's, and TOS's last few, on Linux's own (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A program written for TOS or FreeMiNT and recompiled for GemX calls these by their names
 * (<osbind.h>, <mintbind.h>), with FreeMiNT's numbers and arguments; each is Linux's own call:
 * permissions, errors and limits are Linux's (tos_err turns errno into TOS's and FreeMiNT's codes).
 * Handles are Linux's descriptors (file.c), 6 or more for new ones, as TOS's.  A pointer is the
 * program's own; what a call fills (a struct, an array of words) goes through tos_copyout, so a bad
 * address is EIMBA.  The structures are FreeMiNT's where its headers define them (mintbind.h:
 * struct mint_stat, struct ot_sigaction) and Linux's where <mintbind.h> takes Linux's headers
 * (sockets, System V IPC, struct timeval, struct iovec, struct pollfd, struct msghdr).
 *
 * Signals keep FreeMiNT's numbers (BSD's): a handler is called with FreeMiNT's number, a mask is
 * FreeMiNT's bits (bit n signal n).  Pmsg's mailboxes and Psemaphore's semaphores are System V's,
 * so they reach between processes as FreeMiNT's do.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/ptrace.h>
#include <sys/resource.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "tos.h"

/* slb.c's, as <mintbind.h> has them */
typedef void *SHARED_LIB;
typedef long (*SLB_EXEC)(SHARED_LIB, long, long, ...);
long Slbopen(const char *, const char *, long, SHARED_LIB *, SLB_EXEC *);
long Slbclose(SHARED_LIB);

#define U(x)		((void *)(uintptr_t)(x))
#define MINTEOF		0xFF1AL

static long sys(long r)
{
	return r < 0 ? tos_err(errno) : r;
}

/* a new descriptor moved to 6 or more, as TOS's handles are (file.c's rule) */
static long handle6(int fd)
{
	if (fd < 0)
		return tos_err(errno);
	if (fd >= 6)
		return fd;
	int nfd = fcntl(fd, F_DUPFD_CLOEXEC, 6);
	int e = errno;
	close(fd);
	return nfd < 0 ? tos_err(e) : nfd;
}

static long put_shorts(long at, const int *v, int n)
{
	short s[2];
	for (int i = 0; i < n; i++)
		s[i] = (short)v[i];
	return tos_copyout(at, s, sizeof(short) * (size_t)n) ? EIMBA : 0;
}

/* ---- signals: FreeMiNT's numbers ----------------------------------------------------------------------- */

int tos_mintsig(int lsig)
{
	for (int m = 1; m < 32; m++)
		if (tos_signal(m) == lsig)
			return m;
	return -1;
}

static void (*mint_handler[32])(long);

static void trampoline(int lsig)
{
	int m = tos_mintsig(lsig);
	if (m > 0 && mint_handler[m])
		mint_handler[m](m);
}

static void mask_in(unsigned long mask, sigset_t *set)
{
	sigemptyset(set);
	for (int m = 1; m < 32; m++)
		if ((mask & (1UL << m)) && tos_signal(m) > 0)
			sigaddset(set, tos_signal(m));
}

static unsigned long mask_out(const sigset_t *set)
{
	unsigned long mask = 0;
	for (int m = 1; m < 32; m++)
		if (tos_signal(m) > 0 && sigismember(set, tos_signal(m)) == 1)
			mask |= 1UL << m;
	return mask;
}

struct mint_sigaction {			/* <mintbind.h>'s struct ot_sigaction */
	unsigned long	handler, mask, flags, restorer;
};
#define MINT_SA_NOCLDSTOP	1

/* the action of FreeMiNT's signal m: 0 the default, 1 ignore, else the program's function */
static long set_action(int m, const struct mint_sigaction *na, struct mint_sigaction *oa)
{
	int l = tos_signal(m);
	struct sigaction sa, old;

	if (l <= 0)
		return ERANGE_TOS;
	if (sigaction(l, NULL, &old))
		return tos_err(errno);
	if (oa) {
		memset(oa, 0, sizeof(*oa));
		oa->handler = old.sa_handler == SIG_DFL ? 0 : old.sa_handler == SIG_IGN ? 1
			: (unsigned long)(uintptr_t)mint_handler[m];
		oa->mask = mask_out(&old.sa_mask);
		oa->flags = (old.sa_flags & SA_NOCLDSTOP) ? MINT_SA_NOCLDSTOP : 0;
	}
	if (!na)
		return 0;
	memset(&sa, 0, sizeof(sa));
	mask_in(na->mask, &sa.sa_mask);
	sa.sa_flags = SA_RESTART | ((na->flags & MINT_SA_NOCLDSTOP) ? SA_NOCLDSTOP : 0);
	if (na->handler == 0)
		sa.sa_handler = SIG_DFL;
	else if (na->handler == 1)
		sa.sa_handler = SIG_IGN;
	else {
		mint_handler[m] = (void (*)(long))(uintptr_t)na->handler;
		sa.sa_handler = trampoline;
	}
	return sigaction(l, &sa, NULL) ? tos_err(errno) : 0;
}

static long mint_psignal(int m, unsigned long handler)
{
	struct mint_sigaction na = { handler, 0, 0, 0 }, oa;
	long r = set_action(m, &na, &oa);
	return r < 0 ? r : (long)oa.handler;
}

static long psigaction(int m, long una, long uoa)
{
	struct mint_sigaction na, oa;
	if (una && tos_copyin(&na, una, sizeof(na)))
		return EIMBA;
	long r = set_action(m, una ? &na : NULL, &oa);
	if (r == 0 && uoa && tos_copyout(uoa, &oa, sizeof(oa)))
		return EIMBA;
	return r;
}

static long sigmask_op(int how, unsigned long mask)
{
	sigset_t set, old;
	mask_in(mask, &set);
	if (sigprocmask(how, &set, &old))
		return tos_err(errno);
	return (long)mask_out(&old);
}

/* Tmalarm, Talarm, Tsetitimer: milliseconds (Talarm seconds); a negative value asks */
static long tmalarm(long ms)
{
	struct itimerval nv = { { 0, 0 }, { ms / 1000, (ms % 1000) * 1000 } }, ov;
	if (ms < 0) {
		getitimer(ITIMER_REAL, &ov);
		return ov.it_value.tv_sec * 1000 + ov.it_value.tv_usec / 1000;
	}
	if (setitimer(ITIMER_REAL, &nv, &ov))
		return tos_err(errno);
	return ov.it_value.tv_sec * 1000 + ov.it_value.tv_usec / 1000;
}

static long tsetitimer(int which, long uint, long uval, long uoint, long uoval)
{
	static const int w[3] = { ITIMER_REAL, ITIMER_VIRTUAL, ITIMER_PROF };
	struct itimerval nv, ov;
	long i = 0, v = 0, oi, ovl;

	if (which < 0 || which > 2)
		return ERANGE_TOS;
	if (getitimer(w[which], &ov))
		return tos_err(errno);
	nv = ov;
	if (uint) {
		if (tos_copyin(&i, uint, sizeof(i)))
			return EIMBA;
		nv.it_interval.tv_sec = i / 1000, nv.it_interval.tv_usec = (i % 1000) * 1000;
	}
	if (uval) {
		if (tos_copyin(&v, uval, sizeof(v)))
			return EIMBA;
		nv.it_value.tv_sec = v / 1000, nv.it_value.tv_usec = (v % 1000) * 1000;
	}
	if ((uint || uval) && setitimer(w[which], &nv, NULL))
		return tos_err(errno);
	oi = ov.it_interval.tv_sec * 1000 + ov.it_interval.tv_usec / 1000;
	ovl = ov.it_value.tv_sec * 1000 + ov.it_value.tv_usec / 1000;
	if ((uoint && tos_copyout(uoint, &oi, sizeof(oi))) || (uoval && tos_copyout(uoval, &ovl, sizeof(ovl))))
		return EIMBA;
	return 0;
}

/* ---- the process's ids and limits ------------------------------------------------------------------- */

static long pgroups(int set, int n, long ugrp)
{
	gid_t g[NGROUPS_MAX];
	short s[NGROUPS_MAX];

	if (n < 0 || (set && n > NGROUPS_MAX))
		return ERANGE_TOS;
	if (n > NGROUPS_MAX)			/* asked with more room than the system's groups need */
		n = NGROUPS_MAX;
	if (!set) {
		int k = getgroups(n, g);
		if (k < 0)
			return tos_err(errno);
		if (n) {
			for (int i = 0; i < k; i++)
				s[i] = (short)g[i];
			if (tos_copyout(ugrp, s, sizeof(short) * (size_t)k))
				return EIMBA;
		}
		return k;
	}
	if (n && tos_copyin(s, ugrp, sizeof(short) * (size_t)n))
		return EIMBA;
	for (int i = 0; i < n; i++)
		g[i] = (gid_t)(unsigned short)s[i];
	return setgroups((size_t)n, g) ? tos_err(errno) : n;
}

static long prusage(long ur)
{
	struct rusage self, kids;
	long r[8] = { 0 };

	getrusage(RUSAGE_SELF, &self);
	getrusage(RUSAGE_CHILDREN, &kids);
	r[0] = self.ru_utime.tv_sec * 1000 + self.ru_utime.tv_usec / 1000;
	r[1] = self.ru_stime.tv_sec * 1000 + self.ru_stime.tv_usec / 1000;
	r[2] = kids.ru_utime.tv_sec * 1000 + kids.ru_utime.tv_usec / 1000;
	r[3] = kids.ru_stime.tv_sec * 1000 + kids.ru_stime.tv_usec / 1000;
	r[4] = self.ru_maxrss * 1024;		/* the memory it has (bytes) */
	return tos_copyout(ur, r, sizeof(r)) ? EIMBA : 0;
}

/* Psetlimit(i, v): 1 CPU time (ms), 2 all memory, 3 Malloc's memory (bytes); v < 0 asks, 0 no limit */
static long psetlimit(int i, long v)
{
	static const int res[4] = { -1, RLIMIT_CPU, RLIMIT_AS, RLIMIT_DATA };
	struct rlimit rl;
	long old;

	if (i < 1 || i > 3)
		return ERANGE_TOS;
	if (getrlimit(res[i], &rl))
		return tos_err(errno);
	old = rl.rlim_cur == RLIM_INFINITY ? 0 : (long)rl.rlim_cur * (i == 1 ? 1000 : 1);
	if (v < 0)
		return old;
	rl.rlim_cur = v == 0 ? rl.rlim_max : (rlim_t)(i == 1 ? (v + 999) / 1000 : v);
	if (rl.rlim_max != RLIM_INFINITY && rl.rlim_cur > rl.rlim_max)
		rl.rlim_cur = rl.rlim_max;
	return setrlimit(res[i], &rl) ? tos_err(errno) : old;
}

/* ---- Pmsg's mailboxes and Psemaphore: System V's ------------------------------------------------------ */

struct mint_msg {			/* Pmsg's message: two longs and the sender */
	long	msg1, msg2;
	short	pid;
};

struct mbuf {
	long		mtype;
	struct mint_msg	m;
};

static int mailbox(unsigned long id)
{
	return msgget((key_t)(0x4D500000UL ^ (id & 0xffffffffUL)), IPC_CREAT | 0600);	/* 'MP' */
}

static long mbox_read(unsigned long id, long um, int nowait)
{
	struct mbuf b;
	int q = mailbox(id);
	if (q < 0)
		return tos_err(errno);
	if (msgrcv(q, &b, sizeof(b.m), 1, nowait ? IPC_NOWAIT : 0) < 0)
		return errno == ENOMSG ? -1 : tos_err(errno);
	return tos_copyout(um, &b.m, sizeof(b.m)) ? EIMBA : 0;
}

/* Pmsg(mode, mbox, msg): 0 read, 1 write, 2 write and wait for the answer in 0xFFFF0000 | pid;
 * 0x8000 not waiting (-1 when it would) */
static long pmsg(int mode, unsigned long id, long um)
{
	int nowait = (mode & 0x8000) != 0, q;
	struct mbuf b = { 1, { 0, 0, 0 } };

	switch (mode & 0x7fff) {
	case 0:
		return mbox_read(id, um, nowait);
	case 1:
	case 2:
		if (tos_copyin(&b.m, um, sizeof(b.m)))
			return EIMBA;
		b.m.pid = (short)getpid();
		if ((q = mailbox(id)) < 0)
			return tos_err(errno);
		if (msgsnd(q, &b, sizeof(b.m), nowait ? IPC_NOWAIT : 0))
			return errno == EAGAIN ? -1 : tos_err(errno);
		if ((mode & 0x7fff) == 2)
			return mbox_read(0xFFFF0000UL | (unsigned)getpid(), um, nowait);
		return 0;
	}
	return EINVFN;
}

/* Psemaphore(mode, id, timeout): 0 make (owned), 1 destroy, 2 take (ms: 0 not waiting, -1 for ever),
 * 3 let go */
static long psemaphore(int mode, long id, long ms)
{
	key_t key = (key_t)(0x4D530000UL ^ ((unsigned long)id & 0xffffffffUL));	/* 'MS' */
	struct sembuf op = { 0, 0, 0 };
	int s;

	switch (mode) {
	case 0:
		if ((s = semget(key, 1, IPC_CREAT | IPC_EXCL | 0600)) < 0)
			return errno == EEXIST ? EACCDN : tos_err(errno);
		return semctl(s, 0, SETVAL, 0) ? tos_err(errno) : 0;
	case 1:
		if ((s = semget(key, 1, 0)) < 0)
			return tos_err(errno);
		return semctl(s, 0, IPC_RMID) ? tos_err(errno) : 0;
	case 2:
		if ((s = semget(key, 1, 0)) < 0)
			return tos_err(errno);
		op.sem_op = -1;
		if (ms == 0)
			op.sem_flg = IPC_NOWAIT;
		if (ms > 0) {
			struct timespec t = { ms / 1000, (ms % 1000) * 1000000 };
			if (semtimedop(s, &op, 1, &t))
				return errno == EAGAIN ? -1 : tos_err(errno);
			return 0;
		}
		if (semop(s, &op, 1))
			return errno == EAGAIN ? -1 : tos_err(errno);
		return 0;
	case 3:
		if ((s = semget(key, 1, 0)) < 0)
			return tos_err(errno);
		op.sem_op = 1;
		return semop(s, &op, 1) ? tos_err(errno) : 0;
	}
	return EINVFN;
}

/* ---- files and folders ------------------------------------------------------------------------------- */

static long path2(long up, int how, char *out)
{
	long r = tos_path(up, how, out);
	return r < 0 ? r : 0;
}

static long fstat64_fill(const struct stat *sb, long ust)
{
	struct mint_stat {
		long long	st_dev;
		unsigned int	st_ino, st_mode, st_nlink, st_uid, st_gid;
		long long	st_rdev;
		struct { int high_time, time, nanoseconds; } st_atim, st_mtim, st_ctim;
		long long	st_size, st_blocks;
		unsigned int	st_blksize, st_flags, st_gen;
		int		res[7];
	} m;

	memset(&m, 0, sizeof(m));
	m.st_dev = (long long)sb->st_dev;
	m.st_ino = (unsigned)sb->st_ino;
	m.st_mode = sb->st_mode;
	m.st_nlink = (unsigned)sb->st_nlink;
	m.st_uid = sb->st_uid;
	m.st_gid = sb->st_gid;
	m.st_rdev = (long long)sb->st_rdev;
	m.st_atim.high_time = (int)(sb->st_atim.tv_sec >> 32), m.st_atim.time = (int)sb->st_atim.tv_sec;
	m.st_atim.nanoseconds = (int)sb->st_atim.tv_nsec;
	m.st_mtim.high_time = (int)(sb->st_mtim.tv_sec >> 32), m.st_mtim.time = (int)sb->st_mtim.tv_sec;
	m.st_mtim.nanoseconds = (int)sb->st_mtim.tv_nsec;
	m.st_ctim.high_time = (int)(sb->st_ctim.tv_sec >> 32), m.st_ctim.time = (int)sb->st_ctim.tv_sec;
	m.st_ctim.nanoseconds = (int)sb->st_ctim.tv_nsec;
	m.st_size = sb->st_size;
	m.st_blocks = sb->st_blocks;
	m.st_blksize = (unsigned)sb->st_blksize;
	return tos_copyout(ust, &m, sizeof(m)) ? EIMBA : 0;
}

/* Dreadlabel(path, label, n): the volume's label, the name its file system was given */
static long dreadlabel(long up, long ulabel, int n)
{
	char path[PATH_MAX], dev[PATH_MAX], link[PATH_MAX], label[256] = "";
	struct stat sb, lb;
	long r = path2(up, TOS_EXISTS, path);
	FILE *f;

	if (r < 0)
		return r;
	if (stat(path, &sb))
		return tos_err(errno);
	if ((f = popen("ls /dev/disk/by-label 2>/dev/null", "r"))) {
		while (fgets(dev, sizeof(dev), f)) {
			dev[strcspn(dev, "\n")] = 0;
			snprintf(link, sizeof(link), "/dev/disk/by-label/%s", dev);
			if (stat(link, &lb) == 0 && lb.st_rdev == sb.st_dev) {
				snprintf(label, sizeof(label), "%s", dev);
				break;
			}
		}
		pclose(f);
	}
	if (!label[0])
		snprintf(label, sizeof(label), "GEMX");
	if ((int)strlen(label) + 1 > n)
		return ERANGE_TOS;
	return tos_copyout(ulabel, label, strlen(label) + 1) ? EIMBA : 0;
}

/* Dcntl(cmd, path, arg): FreeMiNT's file system controls -- a file's own as Fcntl takes them */
static long dcntl(long cmd, long up, long arg)
{
	char path[PATH_MAX];
	long r = path2(up, TOS_EXISTS, path);
	int fd;

	if (r < 0)
		return r;
	if ((fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK)) < 0)
		return tos_err(errno);
	const long fa[4] = { 0x104, fd, arg, cmd };
	r = tos_file(fa);
	close(fd);
	return r;
}

/* Fsfirst's world's locks: Flock(h, mode, start, len) 0 off, 1 on; Frlock(h, start, len), Frunlock(h,
 * start), Funlock(h): Linux's record locks (fcntl's) */
static long lock(long h, int on, long start, long len)
{
	struct flock fl = { .l_type = (short)(on ? F_WRLCK : F_UNLCK), .l_whence = SEEK_SET,
			    .l_start = start, .l_len = len };
	if (fcntl((int)(short)h, F_SETLK, &fl))
		return errno == EAGAIN || errno == EACCES ? -58 /* ELOCKED */ : tos_err(errno);
	return 0;
}

/* Maccess(addr, n, mode) and Mvalidate(pid, addr, n, flags): the range is the program's, readable
 * (mode 0) or writable (1) -- /proc/self/maps says */
static long maccess(unsigned long addr, unsigned long n, int write)
{
	FILE *f = fopen("/proc/self/maps", "r");
	char line[512], perm[8];
	unsigned long lo, hi, at = addr, end = addr + n;

	if (n > ULONG_MAX - addr) {		/* (a range past the top wraps: never the program's) */
		if (f)
			fclose(f);
		return EIMBA;
	}
	if (!f)
		return tos_err(errno);
	while (at < end && fgets(line, sizeof(line), f))
		if (sscanf(line, "%lx-%lx %7s", &lo, &hi, perm) == 3 && lo <= at && at < hi) {
			if (perm[0] != 'r' || (write && perm[1] != 'w'))
				break;
			at = hi;
			rewind(f);
		}
	fclose(f);
	return at >= end ? 0 : EIMBA;
}

/* ---- Psysctl: BSD's names, read alone -------------------------------------------------------------- */

static long psysctl(long uname_, unsigned nl, long uold, long uoldlen, long unew, unsigned long nnew)
{
	int name[4];
	char s[256];
	unsigned long len, cap;
	long v = 0;
	int is_str = 1, is64 = 0;
	uint64_t v64 = 0;			/* hw.physmem, hw.usermem: 64-bit on every machine */
	struct utsname u;
	struct sysinfo si;

	if (unew || nnew)
		return EACCDN;
	if (nl < 2 || nl > 4 || tos_copyin(name, uname_, sizeof(int) * nl))
		return nl < 2 || nl > 4 ? ERANGE_TOS : EIMBA;
	uname(&u);
	sysinfo(&si);
	s[0] = 0;
	if (name[0] == 1) {				/* CTL_KERN */
		switch (name[1]) {
		case 1: snprintf(s, sizeof(s), "GemX"); break;
		case 2: snprintf(s, sizeof(s), "%s", u.release); break;
		case 3: is_str = 0; v = 0x10000; break;
		case 4: snprintf(s, sizeof(s), "GemX %s %s", u.release, u.version); break;
		case 10: snprintf(s, sizeof(s), "%s", u.nodename); break;
		default: return EFILNF;
		}
	} else if (name[0] == 6) {			/* CTL_HW */
		switch (name[1]) {
		case 1: snprintf(s, sizeof(s), "%s", u.machine); break;
		case 2: snprintf(s, sizeof(s), "%s", u.machine); break;
		case 3: is_str = 0; v = sysconf(_SC_NPROCESSORS_ONLN); break;
		case 4: is_str = 0; v = 1234; break;
		case 5: is_str = 0; is64 = 1; v64 = (uint64_t)si.totalram * si.mem_unit; break;
		case 6: is_str = 0; is64 = 1; v64 = ((uint64_t)si.totalram - si.sharedram) * si.mem_unit; break;
		case 7: is_str = 0; v = sysconf(_SC_PAGESIZE); break;
		default: return EFILNF;
		}
	} else
		return EFILNF;
	if (tos_copyin(&cap, uoldlen, sizeof(cap)))
		return EIMBA;
	len = is_str ? strlen(s) + 1 : is64 ? 8 : 4;
	if (uold) {
		if (cap < len)
			return ERANGE_TOS;
		int i32 = (int)v;
		if (tos_copyout(uold, is_str ? (const void *)s : is64 ? (const void *)&v64 : (const void *)&i32, len))
			return EIMBA;
	}
	return tos_copyout(uoldlen, &len, sizeof(len)) ? EIMBA : 0;
}

/* ---- sockets: the length arguments are unsigned longs (mintbind.h), Linux's socklen_t inside ------- */

static long sock_len_in(long ul, socklen_t *len)
{
	unsigned long l;
	if (tos_copyin(&l, ul, sizeof(l)))
		return EIMBA;
	*len = (socklen_t)l;
	return 0;
}

static long sock_len_out(long ul, socklen_t len)
{
	unsigned long l = len;
	return tos_copyout(ul, &l, sizeof(l)) ? EIMBA : 0;
}

static long sockname(int which, long f, long ua, long ul)
{
	socklen_t len;
	long r = sock_len_in(ul, &len);
	if (r)
		return r;
	r = which == 0 ? accept4((int)(short)f, U(ua), ua ? &len : NULL, SOCK_CLOEXEC)
	    : which == 1 ? getpeername((int)(short)f, U(ua), &len) : getsockname((int)(short)f, U(ua), &len);
	if (r < 0)
		return tos_err(errno);
	if (which == 0)
		r = handle6((int)r);
	if (r >= 0 && ul && sock_len_out(ul, len))
		return EIMBA;
	return r;
}

/* ---- the dispatcher -------------------------------------------------------------------------------- */

long tos_mint(const long *a)
{
	char p1[PATH_MAX], p2[PATH_MAX];
	struct stat sb;
	long r;
	int fds[2];

	switch (a[0]) {
	/* TOS's, MagiC's and the Atari network's GEMDOS */
	case 0x14:			/* Maddalt(start, size): no other memory to add; taken */
		return 0;
	case 0x15: {			/* Srealloc(size): the screen's memory -- GEM's, as large as it is */
		const long q[1] = { 2 };
		return tos_xbios_screen(q);
	}
	case 0x16:			/* Slbopen(name, path, min_ver, sl, fn): slb.c's */
		return Slbopen(U(a[1]), U(a[2]), a[3], U(a[4]), U(a[5]));
	case 0x17:			/* Slbclose(sl) */
		return Slbclose(U(a[1]));
	case 0x33:			/* Sconfig(mode, flags): MagiC's; 0 its flags (none), 1 set them; 2 no DOSVARS */
		return (short)a[1] == 0 || (short)a[1] == 1 ? 0 : EINVFN;
	case 0x5c:			/* Flock(h, mode, start, len) */
		return lock(a[1], (short)a[2] != 0, a[3], a[4]);
	case 0x60:			/* Nversion: the network's file sharing, 1.0 */
		return 0x0100;
	case 0x62:			/* Frlock(h, start, len) */
		return lock(a[1], 1, a[2], a[3]);
	case 0x63:			/* Frunlock(h, start) */
		return lock(a[1], 0, a[2], 0);
	case 0x65:			/* Funlock(h): every lock of it */
		return lock(a[1], 0, 0, 0);
	case 0x66:			/* Fflush(h) */
		return sys(fsync((int)(short)a[1]));

	/* FreeMiNT's files */
	case 0x100:			/* Fpipe(short fds[2]) */
		if (pipe2(fds, O_CLOEXEC))
			return tos_err(errno);
		fds[0] = (int)handle6(fds[0]), fds[1] = (int)handle6(fds[1]);
		return put_shorts(a[1], fds, 2);
	case 0x101:			/* Ffchown(h, uid, gid) */
		return sys(fchown((int)(short)a[1], (uid_t)(short)a[2], (gid_t)(short)a[3]));
	case 0x102:			/* Ffchmod(h, mode) */
		return sys(fchmod((int)(short)a[1], (mode_t)(unsigned short)a[2] & 07777));
	case 0x103:			/* Fsync(h) */
		return sys(fsync((int)(short)a[1]));
	case 0x107: {			/* Fgetchar(h, mode): a byte, MINTEOF at the end */
		unsigned char c;
		r = read((int)(short)a[1], &c, 1);
		return r < 0 ? tos_err(errno) : r == 0 ? MINTEOF : c;
	}
	case 0x108: {			/* Fputchar(h, c, mode) */
		unsigned char c = (unsigned char)a[2];
		return sys(write((int)(short)a[1], &c, 1));
	}
	case 0x126:			/* Fmidipipe(pid, in, out): MIDI is not the BIOS's here; taken */
		return 0;
	case 0x12d:			/* Flink(old, new) */
		if ((r = path2(a[1], TOS_EXISTS, p1)) || (r = path2(a[2], TOS_NEW, p2)))
			return r;
		return sys(link(p1, p2));
	case 0x12e:			/* Fsymlink(text, new) */
		if ((r = path2(a[2], TOS_NEW, p2)))
			return r;
		if (tos_copyinstr(a[1], p1, sizeof(p1), NULL))
			return EIMBA;
		return sys(symlink(p1, p2));
	case 0x12f: {			/* Freadlink(size, buf, name) */
		char t[PATH_MAX];
		if ((r = path2(a[3], TOS_EXISTS, p1)))
			return r;
		ssize_t n = readlink(p1, t, sizeof(t));
		if (n < 0)
			return tos_err(errno);
		if (n > (short)a[1])
			return ERANGE_TOS;
		return tos_copyout(a[2], t, (size_t)n) ? EIMBA : n;
	}
	case 0x130:			/* Dcntl(cmd, path, arg) */
		return dcntl(a[1], a[2], a[3]);
	case 0x131:			/* Fchown(path, uid, gid) */
		if ((r = path2(a[1], TOS_EXISTS, p1)))
			return r;
		return sys(chown(p1, (uid_t)(short)a[2], (gid_t)(short)a[3]));
	case 0x132:			/* Fchmod(path, mode) */
		if ((r = path2(a[1], TOS_EXISTS, p1)))
			return r;
		return sys(chmod(p1, (mode_t)(unsigned short)a[2] & 07777));
	case 0x180:			/* Fchown16(path, uid, gid, follow) */
		if ((r = path2(a[1], TOS_EXISTS, p1)))
			return r;
		return sys(a[4] ? chown(p1, (uid_t)(unsigned short)a[2], (gid_t)(unsigned short)a[3])
			   : lchown(p1, (uid_t)(unsigned short)a[2], (gid_t)(unsigned short)a[3]));
	case 0x14a:			/* Dchroot(path) */
		if ((r = path2(a[1], TOS_EXISTS, p1)))
			return r;
		return sys(chroot(p1));
	case 0x14b:			/* Fstat64(flag, name, st): flag 1 the link itself */
		if ((r = path2(a[2], TOS_EXISTS, p1)))
			return r;
		if ((a[1] & 1 ? lstat(p1, &sb) : stat(p1, &sb)))
			return tos_err(errno);
		return fstat64_fill(&sb, a[3]);
	case 0x15d:			/* Ffstat64(h, st) */
		if (fstat((int)(short)a[1], &sb))
			return tos_err(errno);
		return fstat64_fill(&sb, a[2]);
	case 0x14c: {			/* Fseek64(high, low, h, whence, newpos) */
		off_t off = (off_t)((uint64_t)(uint32_t)a[1] << 32 | (uint32_t)a[2]);
		off_t at = lseek((int)(short)a[3], off, (short)a[4]);
		if (at < 0)
			return tos_err(errno);
		long long ll = at;
		return a[5] && tos_copyout(a[5], &ll, sizeof(ll)) ? EIMBA : 0;
	}
	case 0x14d:			/* Dsetkey(hi, lo, key, cipher): no encrypted file systems */
		return EINVFN;
	case 0x150:			/* Sync */
		sync();
		return 0;
	case 0x152:			/* Dreadlabel(path, label, n) */
		return dreadlabel(a[1], a[2], (short)a[3]);
	case 0x153:			/* Dwritelabel(path, label): the system's volumes keep their names */
		return EACCDN;
	case 0x15a:			/* Fpoll(fds, n, ms) */
		return sys(poll(U(a[1]), (nfds_t)a[2], (int)a[3]));
	case 0x15b:			/* Fwritev(h, iov, n) */
		return sys(writev((int)(short)a[1], U(a[2]), (int)a[3]));
	case 0x15c:			/* Freadv(h, iov, n) */
		return sys(readv((int)(short)a[1], U(a[2]), (int)a[3]));
	case 0x17e:			/* Mmap(addr, len, prot, flags, h, off) */
		r = (long)mmap(U(a[1]), (size_t)a[2], (int)a[3], (int)a[4], (int)(short)a[5], (off_t)a[6]);
		return r == (long)MAP_FAILED ? tos_err(errno) : r;
	case 0x17f:			/* Munmap(addr, len) */
		return sys(munmap(U(a[1]), (size_t)a[2]));
	case 0x181:			/* Fchdir(h) */
		return sys(fchdir((int)(short)a[1]));
	case 0x182:			/* Ffdopendir(h): a folder's handle of its own */
		return handle6(fcntl((int)(short)a[1], F_DUPFD_CLOEXEC, 6));
	case 0x183:			/* Fdirfd(dirh): its descriptor (Dopendir's flag bit off) */
		return a[1] & 0xffff;

	/* processes */
	case 0x10a:			/* Pnice(delta): the new priority, -nice */
		errno = 0;
		r = nice((int)(short)a[1]);
		return r == -1 && errno ? tos_err(errno) : -r;
	case 0x127:			/* Prenice(pid, delta) */
		errno = 0;
		r = getpriority(PRIO_PROCESS, (id_t)(short)a[1]);
		if (r == -1 && errno)
			return tos_err(errno);
		if (setpriority(PRIO_PROCESS, (id_t)(short)a[1], (int)(r + (short)a[2])))
			return tos_err(errno);
		return -(r + (short)a[2]);
	case 0x158:			/* Pgetpriority(which, who): nice + 20 */
		errno = 0;
		r = getpriority((int)(short)a[1], (id_t)(short)a[2]);
		return r == -1 && errno ? tos_err(errno) : r + 20;
	case 0x159:			/* Psetpriority(which, who, prio) */
		return sys(setpriority((int)(short)a[1], (id_t)(short)a[2], (int)(short)a[3]));
	case 0x113:			/* Pvfork: as Pfork (memory copied on write) */
	case 0x11b:			/* Pfork */
		return sys(fork());
	case 0x110:			/* Psetuid(id) */
		return sys(setuid((uid_t)(short)a[1]));
	case 0x115:			/* Psetgid(id) */
		return sys(setgid((gid_t)(short)a[1]));
	case 0x143:			/* Pseteuid(id) */
		return sys(seteuid((uid_t)(short)a[1]));
	case 0x144:			/* Psetegid(id) */
		return sys(setegid((gid_t)(short)a[1]));
	case 0x145:			/* Pgetauid: the user who logged in */
		return getuid();
	case 0x146:			/* Psetauid(id): only the one it is */
		return (uid_t)(short)a[1] == getuid() ? (short)a[1] : EACCDN;
	case 0x147:			/* Pgetgroups(n, gids) */
		return pgroups(0, (short)a[1], a[2]);
	case 0x148:			/* Psetgroups(n, gids) */
		return pgroups(1, (short)a[1], a[2]);
	case 0x14e:			/* Psetreuid(r, e) */
		return sys(setreuid((uid_t)(short)a[1], (uid_t)(short)a[2]));
	case 0x14f:			/* Psetregid(r, e) */
		return sys(setregid((gid_t)(short)a[1], (gid_t)(short)a[2]));
	case 0x118: {			/* Pusrval(v): the process's own long; -1 asks */
		static long val;
		long old = val;
		if (a[1] != -1)
			val = a[1];
		return old;
	}
	case 0x11e:			/* Prusage(r[8]) */
		return prusage(a[1]);
	case 0x11f:			/* Psetlimit(i, v) */
		return psetlimit((short)a[1], a[2]);
	case 0x125:			/* Pmsg(mode, mbox, msg) */
		return pmsg((short)a[1], (unsigned long)a[2], a[3]);
	case 0x134:			/* Psemaphore(mode, id, timeout) */
		return psemaphore((short)a[1], a[2], a[3]);
	case 0x135:			/* Dlock(mode, drive): nothing holds a drive here */
		return 0;
	case 0x13c:			/* Salert(msg): on the error output, and the system's log */
		if (tos_copyinstr(a[1], p1, sizeof(p1), NULL))
			return EIMBA;
		fprintf(stderr, "ALERT: %s\n", p1);
		return 0;
	case 0x13f: {			/* Suptime(uptime, loads[3]): seconds; loads * 2048 */
		struct sysinfo si;
		sysinfo(&si);
		long up = si.uptime, ld[3] = { (long)(si.loads[0] >> 5), (long)(si.loads[1] >> 5), (long)(si.loads[2] >> 5) };
		if ((a[1] && tos_copyout(a[1], &up, sizeof(up))) || (a[2] && tos_copyout(a[2], ld, sizeof(ld))))
			return EIMBA;
		return 0;
	}
	case 0x140: {			/* Ptrace(req, pid, addr, data): BSD's requests */
		static const int req[12] = { PTRACE_TRACEME, PTRACE_PEEKTEXT, PTRACE_PEEKDATA, -1, PTRACE_POKETEXT,
					     PTRACE_POKEDATA, -1, PTRACE_CONT, PTRACE_KILL, PTRACE_SINGLESTEP,
					     PTRACE_ATTACH, PTRACE_DETACH };
		short q = (short)a[1];
		if (q < 0 || q > 11 || req[q] < 0)
			return EINVFN;
		errno = 0;
		r = ptrace(req[q], (pid_t)(short)a[2], U(a[3]),
			   q == 7 || q == 9 || q == 11 ? U(tos_signal((int)a[4]) > 0 ? tos_signal((int)a[4]) : 0) : U(a[4]));
		return r == -1 && errno ? tos_err(errno) : r;
	}
	case 0x141:			/* Mvalidate(pid, addr, n, flags): this process's own */
		if ((short)a[1] != 0 && (short)a[1] != getpid())
			return EACCDN;
		return maccess((unsigned long)a[2], (unsigned long)a[3], (a[4] & 2) != 0);
	case 0x17d:			/* Maccess(addr, n, mode) */
		return maccess((unsigned long)a[1], (unsigned long)a[2], (short)a[3] != 0);
	case 0x15e:			/* Psysctl(name, namelen, old, oldlen, new, newlen) */
		return psysctl(a[1], (unsigned)a[2], a[3], a[4], a[5], (unsigned long)a[6]);
	case 0x15f:			/* Pemulation(which, op, ...): no other system's calls emulated */
		return EINVFN;

	/* signals and alarms */
	case 0x112:			/* Psignal(sig, handler) */
		return mint_psignal((short)a[1], (unsigned long)a[2]);
	case 0x116:			/* Psigblock(mask) */
		return sigmask_op(SIG_BLOCK, (unsigned long)a[1]);
	case 0x117:			/* Psigsetmask(mask) */
		return sigmask_op(SIG_SETMASK, (unsigned long)a[1]);
	case 0x11a:			/* Psigreturn: a handler's return is the C library's here */
		return 0;
	case 0x120:			/* Talarm(s) */
		if (a[1] < 0)
			return tmalarm(-1) / 1000;
		return alarm((unsigned)a[1]);
	case 0x121:			/* Pause */
		pause();
		return 0;
	case 0x123: {			/* Psigpending */
		sigset_t set;
		sigpending(&set);
		return (long)mask_out(&set);
	}
	case 0x136: {			/* Psigpause(mask) */
		sigset_t set;
		mask_in((unsigned long)a[1], &set);
		sigsuspend(&set);
		return 0;
	}
	case 0x137:			/* Psigaction(sig, act, oact) */
		return psigaction((short)a[1], a[2], a[3]);
	case 0x13d:			/* Tmalarm(ms) */
		return tmalarm(a[1]);
	case 0x13e:			/* Psigintr(vector, sig): no exception vectors for programs */
		return EINVFN;
	case 0x149:			/* Tsetitimer(which, interval, value, ointerval, ovalue) */
		return tsetitimer((short)a[1], a[2], a[3], a[4], a[5]);

	/* the clock */
	case 0x155: {			/* Tgettimeofday(tv, tz) */
		struct timeval tv;
		struct timezone tz = { 0, 0 };
		gettimeofday(&tv, NULL);
		if ((a[1] && tos_copyout(a[1], &tv, sizeof(tv))) || (a[2] && tos_copyout(a[2], &tz, sizeof(tz))))
			return EIMBA;
		return 0;
	}
	case 0x156: {			/* Tsettimeofday(tv, tz) */
		struct timeval tv;
		if (!a[1])
			return 0;
		if (tos_copyin(&tv, a[1], sizeof(tv)))
			return EIMBA;
		return sys(settimeofday(&tv, NULL));
	}
	case 0x157: {			/* Tadjtime(delta, olddelta) */
		struct timeval d, o;
		if (a[1] && tos_copyin(&d, a[1], sizeof(d)))
			return EIMBA;
		if (adjtime(a[1] ? &d : NULL, &o))
			return tos_err(errno);
		return a[2] && tos_copyout(a[2], &o, sizeof(o)) ? EIMBA : 0;
	}

	/* sockets: Linux's, a handle each */
	case 0x160:			/* Fsocket(domain, type, protocol) */
		return handle6(socket((int)a[1], (int)a[2] | SOCK_CLOEXEC, (int)a[3]));
	case 0x161:			/* Fsocketpair(domain, type, protocol, short fds[2]) */
		if (socketpair((int)a[1], (int)a[2] | SOCK_CLOEXEC, (int)a[3], fds))
			return tos_err(errno);
		fds[0] = (int)handle6(fds[0]), fds[1] = (int)handle6(fds[1]);
		return put_shorts(a[4], fds, 2);
	case 0x162:			/* Faccept(h, addr, len) */
		return sockname(0, a[1], a[2], a[3]);
	case 0x163:			/* Fconnect(h, addr, len) */
		return sys(connect((int)(short)a[1], U(a[2]), (socklen_t)a[3]));
	case 0x164:			/* Fbind(h, addr, len) */
		return sys(bind((int)(short)a[1], U(a[2]), (socklen_t)a[3]));
	case 0x165:			/* Flisten(h, backlog) */
		return sys(listen((int)(short)a[1], (int)a[2]));
	case 0x166:			/* Frecvmsg(h, msg, flags) */
		return sys(recvmsg((int)(short)a[1], U(a[2]), (int)a[3]));
	case 0x167:			/* Fsendmsg(h, msg, flags) */
		return sys(sendmsg((int)(short)a[1], U(a[2]), (int)a[3] | MSG_NOSIGNAL));
	case 0x168: {			/* Frecvfrom(h, buf, n, flags, addr, len) */
		socklen_t len = 0;
		if (a[6] && (r = sock_len_in(a[6], &len)))
			return r;
		r = recvfrom((int)(short)a[1], U(a[2]), (size_t)a[3], (int)a[4], U(a[5]), a[5] ? &len : NULL);
		if (r < 0)
			return tos_err(errno);
		return a[6] && sock_len_out(a[6], len) ? EIMBA : r;
	}
	case 0x169:			/* Fsendto(h, buf, n, flags, addr, len) */
		return sys(sendto((int)(short)a[1], U(a[2]), (size_t)a[3], (int)a[4] | MSG_NOSIGNAL, U(a[5]),
				  (socklen_t)a[6]));
	case 0x16a:			/* Fsetsockopt(h, level, name, value, len) */
		return sys(setsockopt((int)(short)a[1], (int)a[2], (int)a[3], U(a[4]), (socklen_t)a[5]));
	case 0x16b: {			/* Fgetsockopt(h, level, name, value, len) */
		socklen_t len;
		if ((r = sock_len_in(a[5], &len)))
			return r;
		if (getsockopt((int)(short)a[1], (int)a[2], (int)a[3], U(a[4]), &len))
			return tos_err(errno);
		return sock_len_out(a[5], len);
	}
	case 0x16c:			/* Fgetpeername(h, addr, len) */
		return sockname(1, a[1], a[2], a[3]);
	case 0x16d:			/* Fgetsockname(h, addr, len) */
		return sockname(2, a[1], a[2], a[3]);
	case 0x16e:			/* Fshutdown(h, how) */
		return sys(shutdown((int)(short)a[1], (int)a[2]));

	/* System V IPC: Linux's */
	case 0x170:			/* Pshmget(key, size, flags) */
		return sys(shmget((key_t)a[1], (size_t)a[2], (int)(short)a[3]));
	case 0x171:			/* Pshmctl(id, cmd, buf) */
		return sys(shmctl((int)a[1], (int)(short)a[2], U(a[3])));
	case 0x172:			/* Pshmat(id, addr, flags) */
		r = (long)shmat((int)a[1], U(a[2]), (int)(short)a[3]);
		return r == -1 ? tos_err(errno) : r;
	case 0x173:			/* Pshmdt(addr) */
		return sys(shmdt(U(a[1])));
	case 0x174:			/* Psemget(key, n, flags) */
		return sys(semget((key_t)a[1], (int)(short)a[2], (int)(short)a[3]));
	case 0x175:			/* Psemctl(id, num, cmd, arg) */
		return sys(semctl((int)a[1], (int)(short)a[2], (int)(short)a[3], a[4]));
	case 0x176:			/* Psemop(id, ops, n) */
		return sys(semop((int)a[1], U(a[2]), (size_t)a[3]));
	case 0x177:			/* Psemconfig(flag): Linux's limits; nothing to set */
		return 0;
	case 0x178:			/* Pmsgget(key, flags) */
		return sys(msgget((key_t)a[1], (int)(short)a[2]));
	case 0x179:			/* Pmsgctl(id, cmd, buf) */
		return sys(msgctl((int)a[1], (int)(short)a[2], U(a[3])));
	case 0x17a:			/* Pmsgsnd(id, msg, size, flags) */
		return sys(msgsnd((int)a[1], U(a[2]), (size_t)a[3], (int)(short)a[4]));
	case 0x17b:			/* Pmsgrcv(id, msg, size, type, flags) */
		return sys(msgrcv((int)a[1], U(a[2]), (size_t)a[3], a[4], (int)(short)a[5]));
	}
	return EINVFN;
}
