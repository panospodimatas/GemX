/* mint68.c - GEM68's TRAP #1 beyond TOS's: FreeMiNT's calls and TOS's last ones for an Atari program, on
 * libtos's (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The program's arguments are on its stack, big-endian, words and longs; its pointers are the 68000's.
 * A call whose arguments are numbers and names goes to libtos as it is (SIG below: w a word, l a long, n a
 * file's name -- C:'s, as GEM68's GEMDOS makes it -- s a string in the Atari's set); a call with
 * structures has them turned between the 68000's (32-bit longs and pointers, big-endian) and the
 * machine's: stat and XATTR, timeval, pollfd, iovec, msghdr and sockaddr, sembuf, Pmsg's message.  Memory
 * a call gives (Mmap, Pshmat) is the 68000's: Pshmat's segment mapped into it, so it is shared still.
 *
 * Signals keep FreeMiNT's numbers; a handler of the program's is called by GEM68 between the 68000's
 * instructions (g68_signals, from gem68.c's loop), as FreeMiNT called it on the way back to user mode.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <poll.h>
#include <unistd.h>

#include <mintbind.h>
#include <osbind.h>
#include "gem68.h"

#define EINVFN		(-32L)
#define EIMBA		(-40L)
#define EFILNF		(-33L)
#define ERANGE_		(-64L)

void gem68_name(uint32_t addr, char *out, size_t cap);	/* gemdos.c's name_of */
int tos_signal(int);					/* libtos's: FreeMiNT's signal as Linux's */

/* ---- the plain calls: numbers and names ---------------------------------------------------------------------- */

static const struct { uint16_t fn; const char *sig; } plain[] = {
	{ 0x14, "ll" }, { 0x33, "wl" }, { 0x5C, "wwll" }, { 0x60, "" }, { 0x62, "wll" }, { 0x63, "wl" },
	{ 0x65, "w" }, { 0x66, "w" }, { 0xFF, "" },
	{ 0x101, "www" }, { 0x102, "ww" }, { 0x103, "w" }, { 0x105, "w" }, { 0x106, "w" }, { 0x107, "ww" },
	{ 0x108, "wlw" }, { 0x109, "" }, { 0x10A, "w" }, { 0x10B, "" }, { 0x10C, "" }, { 0x10D, "" },
	{ 0x10E, "ww" }, { 0x10F, "" }, { 0x110, "w" }, { 0x111, "ww" }, { 0x113, "" }, { 0x114, "" },
	{ 0x115, "w" }, { 0x116, "l" }, { 0x117, "l" }, { 0x118, "l" }, { 0x119, "w" }, { 0x11A, "" },
	{ 0x11B, "" }, { 0x11F, "wl" }, { 0x120, "l" }, { 0x121, "" }, { 0x122, "w" }, { 0x123, "" },
	{ 0x124, "nw" }, { 0x126, "www" }, { 0x127, "ww" }, { 0x128, "nw" }, { 0x12A, "l" }, { 0x12B, "l" },
	{ 0x12D, "nn" }, { 0x12E, "sn" }, { 0x130, "wnl" }, { 0x131, "nww" }, { 0x132, "nw" }, { 0x133, "w" },
	{ 0x134, "wll" }, { 0x135, "ww" }, { 0x136, "l" }, { 0x138, "" }, { 0x139, "" }, { 0x13C, "s" },
	{ 0x13D, "l" }, { 0x13E, "ww" }, { 0x143, "w" }, { 0x144, "w" }, { 0x145, "" }, { 0x146, "w" },
	{ 0x14A, "n" }, { 0x14D, "llsw" }, { 0x14E, "ww" }, { 0x14F, "ww" }, { 0x150, "" }, { 0x151, "l" },
	{ 0x153, "ns" }, { 0x158, "ww" }, { 0x159, "www" }, { 0x15F, "wwl" }, { 0x160, "lll" },
	{ 0x165, "wl" }, { 0x16E, "wl" }, { 0x170, "llw" }, { 0x174, "lww" }, { 0x177, "l" }, { 0x178, "lw" },
	{ 0x180, "nwww" }, { 0x181, "w" }, { 0x182, "w" }, { 0x183, "l" },
};

static long call_plain(uint16_t fn, const char *sig, uint32_t sp)
{
	static char names[3][1024];
	long a[6] = { 0 };
	uint32_t at = sp + 2;
	int ns = 0;
	for (int i = 0; sig[i] && i < 6; i++)
		switch (sig[i]) {
		case 'w': a[i] = (int16_t)rw(at); at += 2; break;
		case 'l': a[i] = (int32_t)rl(at); at += 4; break;
		case 'n': gem68_name(rl(at), names[ns], sizeof(names[ns])); a[i] = (long)names[ns++]; at += 4; break;
		case 's': to_utf8(rl(at), names[ns], sizeof(names[ns])); a[i] = rl(at) ? (long)names[ns++] : 0; at += 4; break;
		}
	return __gemdos(fn, a[0], a[1], a[2], a[3], a[4], a[5]);
}

/* ---- signals: the program's handlers, called between instructions --------------------------------------------- */

static uint32_t handler68[32];
static volatile uint32_t pending68;

static void native_handler(int lsig)
{
	for (int m = 1; m < 32; m++) {
		if (handler68[m] && tos_signal(m) == lsig) {
			__atomic_or_fetch(&pending68, 1u << m, __ATOMIC_ACQ_REL);
			return;
		}
	}
}

void g68_signals(void)
{
	uint32_t p = __atomic_exchange_n(&pending68, 0, __ATOMIC_ACQ_REL);
	for (int m = 1; p && m < 32; m++)
		if ((p & (1u << m)) && handler68[m])
			g68_call(handler68[m], (uint32_t)m);	/* its argument: the signal, a long on its stack */
}

/* the program's handler for FreeMiNT's signal m: 0 default, 1 ignore, else its address */
static long set_handler(int m, uint32_t h, uint32_t *old)
{
	int l = tos_signal(m);
	struct sigaction sa;
	if (m <= 0 || m >= 32 || l <= 0)
		return ERANGE_;
	*old = handler68[m];
	if (h > 1) {
		handler68[m] = h;
		memset(&sa, 0, sizeof(sa));
		sa.sa_handler = native_handler;
		sa.sa_flags = SA_RESTART;
		sigaction(l, &sa, NULL);
		return 0;
	}
	handler68[m] = 0;
	return Psignal(m, h);
}

/* ---- structures ------------------------------------------------------------------------------------------- */

static void put64(uint32_t at, uint64_t v)
{
	wl(at, (uint32_t)(v >> 32)), wl(at + 4, (uint32_t)v);
}

static long xattr_out(const XATTR *x, uint32_t at)
{
	if (!at)
		return EIMBA;
	ww(at, x->mode), wl(at + 2, (uint32_t)x->index), ww(at + 6, x->dev), ww(at + 8, x->rdev);
	ww(at + 10, x->nlink), ww(at + 12, x->uid), ww(at + 14, x->gid), wl(at + 16, (uint32_t)x->size);
	wl(at + 20, (uint32_t)x->blksize), wl(at + 24, (uint32_t)x->nblocks);
	ww(at + 28, x->mtime), ww(at + 30, x->mdate), ww(at + 32, x->atime), ww(at + 34, x->adate);
	ww(at + 36, x->ctime), ww(at + 38, x->cdate), ww(at + 40, x->attr), ww(at + 42, 0);
	wl(at + 44, 0), wl(at + 48, 0);
	return 0;
}

static void stat_out(const struct mint_stat *s, uint32_t at)
{
	put64(at, (uint64_t)s->st_dev);
	wl(at + 8, s->st_ino), wl(at + 12, s->st_mode), wl(at + 16, s->st_nlink), wl(at + 20, s->st_uid);
	wl(at + 24, s->st_gid);
	put64(at + 28, (uint64_t)s->st_rdev);
	const struct mint_time *t[3] = { &s->st_atim, &s->st_mtim, &s->st_ctim };
	for (int k = 0; k < 3; k++)
		wl(at + 36 + 12 * k, (uint32_t)t[k]->high_time), wl(at + 40 + 12 * k, (uint32_t)t[k]->time),
		wl(at + 44 + 12 * k, (uint32_t)t[k]->nanoseconds);
	put64(at + 72, (uint64_t)s->st_size), put64(at + 80, (uint64_t)s->st_blocks);
	wl(at + 88, s->st_blksize), wl(at + 92, s->st_flags), wl(at + 96, s->st_gen);
	for (int k = 0; k < 7; k++)
		wl(at + 100 + 4 * k, 0);
}

/* a 68000's sockaddr (its family big-endian) as the machine's, and back */
static socklen_t addr_in(uint32_t at, uint32_t len, struct sockaddr_storage *a)
{
	memset(a, 0, sizeof(*a));
	if (!at || len < 2 || len > sizeof(*a))
		return 0;
	memcpy(a, P(at), len);
	a->ss_family = rw(at);
	return len;
}

static void addr_out(const struct sockaddr_storage *a, socklen_t len, uint32_t at, uint32_t lenat)
{
	if (!at)
		return;
	uint32_t room = lenat ? rl(lenat) : len;
	uint32_t n = len < room ? len : room;
	memcpy(P(at), a, n);
	if (n >= 2)
		ww(at, a->ss_family);
	if (lenat)
		wl(lenat, len);
}

/* BSD's socket levels and options (FreeMiNT's) as Linux's */
static void sockopt_in(long *level, long *name)
{
	static const struct { int bsd, lnx; } opt[] = {
		{ 0x1, SO_DEBUG }, { 0x2, SO_ACCEPTCONN }, { 0x4, SO_REUSEADDR }, { 0x8, SO_KEEPALIVE },
		{ 0x10, SO_DONTROUTE }, { 0x20, SO_BROADCAST }, { 0x80, SO_LINGER }, { 0x100, SO_OOBINLINE },
		{ 0x1001, SO_SNDBUF }, { 0x1002, SO_RCVBUF }, { 0x1003, SO_SNDLOWAT }, { 0x1004, SO_RCVLOWAT },
		{ 0x1005, SO_SNDTIMEO }, { 0x1006, SO_RCVTIMEO }, { 0x1007, SO_ERROR }, { 0x1008, SO_TYPE },
	};
	if (*level != 0xffff)
		return;
	*level = SOL_SOCKET;
	for (size_t i = 0; i < sizeof(opt) / sizeof(opt[0]); i++)
		if (opt[i].bsd == *name) {
			*name = opt[i].lnx;
			return;
		}
}

static long msghdr_call(int send, uint32_t sp)
{
	short fd = (int16_t)rw(sp + 2);
	uint32_t m = rl(sp + 4);
	long flags = (int32_t)rl(sp + 8);
	if (!m)
		return EIMBA;
	struct sockaddr_storage a;
	uint32_t iov68 = rl(m + 8), n = rl(m + 12);
	struct iovec iov[16];
	if (n > 16)
		n = 16;
	for (uint32_t k = 0; k < n; k++)
		iov[k].iov_base = P(rl(iov68 + 8 * k)), iov[k].iov_len = rl(iov68 + 8 * k + 4);
	struct msghdr h = { 0 };
	h.msg_iov = iov, h.msg_iovlen = n;
	if (rl(m)) {
		h.msg_name = &a;
		h.msg_namelen = send ? addr_in(rl(m), rl(m + 4), &a) : sizeof(a);
	}
	long r = send ? Fsendmsg(fd, &h, flags) : Frecvmsg(fd, &h, flags);
	if (!send && r >= 0 && rl(m)) {
		addr_out(&a, h.msg_namelen, rl(m), 0);
		wl(m + 4, h.msg_namelen);
	}
	return r;
}

/* the memory a call gives: the 68000's (Mmap's, Pshmat's), page-aligned in the machine's, kept by address */
static struct { uint32_t block, at, len; int shm; } maps[16];

static uint32_t map68(uint32_t len, uint32_t *block)
{
	uint32_t b = g68_alloc_mode(len + 8192, 3);
	if (!b)
		return 0;
	uintptr_t host = (uintptr_t)(G.mem + b), aligned = (host + 4095) & ~(uintptr_t)4095;
	*block = b;
	return b + (uint32_t)(aligned - host);
}

static long map_keep(uint32_t block, uint32_t at, uint32_t len, int shm)
{
	for (int i = 0; i < 16; i++)
		if (!maps[i].block) {
			maps[i].block = block, maps[i].at = at, maps[i].len = len, maps[i].shm = shm;
			return at;
		}
	g68_free(block);
	return -39;
}

static long unmap68(uint32_t at)
{
	for (int i = 0; i < 16; i++)
		if (maps[i].block && maps[i].at == at) {
			if (maps[i].shm) {		/* the segment off; the 68000's memory there again */
				shmdt(G.mem + at);
				mmap(G.mem + at, (maps[i].len + 4095) & ~4095u, PROT_READ | PROT_WRITE,
				     MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
			}
			g68_free(maps[i].block);
			maps[i].block = 0;
			return 0;
		}
	return EIMBA;
}

/* ---- the calls ---------------------------------------------------------------------------------------------- */

uint32_t mint68(uint32_t sp, int *done)
{
	uint16_t fn = rw(sp);
	char n1[1024], n2[1024];
	long r, v[8];
	*done = 1;

	for (size_t i = 0; i < sizeof(plain) / sizeof(plain[0]); i++)
		if (plain[i].fn == fn)
			return (uint32_t)call_plain(fn, plain[i].sig, sp);

	switch (fn) {
	case 0x140: {			/* Ptrace(req, pid, addr, data): another GEM68's 68000, its memory at MEM_BASE */
		short req = (int16_t)rw(sp + 2), pid = (int16_t)rw(sp + 4);
		uint32_t addr = rl(sp + 6), data = rl(sp + 10);
		/* Ptrace moves the machine's words (8 bytes, 4 on 32-bit ARM): the 68000's long may lie across two */
		enum { W = sizeof(long) };
		uintptr_t at = (uintptr_t)(MEM_BASE + (addr & MEM_MASK & ~(uint32_t)(W - 1)));
		unsigned o = addr & (W - 1);
		int two = o + 4 > W;
		long w[2] = { 0, 0 };
		uint8_t b[2 * W];
		if (req == 1 || req == 2 || req == 4 || req == 5) {
			for (int i = 0; i <= two; i++)
				w[i] = Ptrace(2, pid, (void *)(at + i * W), 0);
			memcpy(b, w, sizeof(b));
		}
		if (req == 1 || req == 2)	/* PT_READ_I, PT_READ_D: a long, big-endian */
			return (uint32_t)b[o] << 24 | (uint32_t)b[o + 1] << 16 | (uint32_t)b[o + 2] << 8 | b[o + 3];
		if (req == 4 || req == 5) {	/* PT_WRITE_I, PT_WRITE_D: a long, big-endian, into its memory */
			b[o] = (uint8_t)(data >> 24), b[o + 1] = (uint8_t)(data >> 16), b[o + 2] = (uint8_t)(data >> 8);
			b[o + 3] = (uint8_t)data;
			memcpy(w, b, sizeof(b));
			long r = 0;
			for (int i = 0; i <= two && r >= 0; i++)
				r = Ptrace(5, pid, (void *)(at + i * W), w[i]);
			return (uint32_t)r;
		}
		return (uint32_t)Ptrace(req, pid, NULL, (long)data);	/* TRACE_ME, CONTINUE, KILL, STEP, ATTACH, DETACH */
	}
	case 0x15:			/* Srealloc(size): the screen's room */
		return SCREEN;
	case 0x16:			/* Slbopen: no 68000 shared libraries here */
		return (uint32_t)EFILNF;
	case 0x17:			/* Slbclose */
		return (uint32_t)-37;
	case 0x100: {			/* Fpipe(short fds[2]) */
		short fds[2];
		r = Fpipe(fds);
		if (!r)
			ww(rl(sp + 2), (uint16_t)fds[0]), ww(rl(sp + 2) + 2, (uint16_t)fds[1]);
		return (uint32_t)r;
	}
	case 0x104: {			/* Fcntl(fd, arg, cmd) */
		short fd = (int16_t)rw(sp + 2), cmd = (int16_t)rw(sp + 8);
		uint32_t arg = rl(sp + 4);
		if (cmd == (('F' << 8) | 1) || cmd == (('F' << 8) | 2)) {	/* FIONREAD, FIONWRITE: a long */
			long n = 0;
			r = Fcntl(fd, (long)&n, cmd);
			if (r >= 0 && arg)
				wl(arg, (uint32_t)n);
			return (uint32_t)r;
		}
		if (cmd == (('T' << 8) | 11)) {	/* TIOCGWINSZ: four words */
			struct winsize ws;
			r = Fcntl(fd, (long)&ws, TIOCGWINSZ);
			if (r >= 0 && arg)
				ww(arg, ws.ws_row), ww(arg + 2, ws.ws_col), ww(arg + 4, ws.ws_xpixel), ww(arg + 6, ws.ws_ypixel);
			return (uint32_t)r;
		}
		if (cmd >= 0 && cmd <= 4)	/* F_DUPFD .. F_SETFL: a value */
			return (uint32_t)Fcntl(fd, (long)(int32_t)arg, cmd);
		return (uint32_t)EINVFN;
	}
	case 0x112: {			/* Psignal(sig, handler) */
		uint32_t old = 0;
		r = set_handler((int16_t)rw(sp + 2), rl(sp + 4), &old);
		return r < 0 ? (uint32_t)r : old;
	}
	case 0x137: {			/* Psigaction(sig, act, oact): handler, mask (longs), flags (a word) */
		uint32_t act = rl(sp + 4), oact = rl(sp + 8), old = 0;
		int m = (int16_t)rw(sp + 2);
		r = 0;
		if (act)
			r = set_handler(m, rl(act), &old);
		else
			old = m > 0 && m < 32 ? handler68[m] : 0;
		if (r >= 0 && oact)
			wl(oact, old), wl(oact + 4, 0), ww(oact + 8, 0);
		return (uint32_t)r;
	}
	case 0x11C: case 0x13A: {	/* Pwait3(flag, rusage), Pwaitpid(pid, flag, rusage) */
		long ru[2] = { 0, 0 };
		uint32_t at = fn == 0x11C ? rl(sp + 4) : rl(sp + 6);
		r = fn == 0x11C ? Pwait3((int16_t)rw(sp + 2), ru) : Pwaitpid((int16_t)rw(sp + 2), (int16_t)rw(sp + 4), ru);
		if (at)
			wl(at, (uint32_t)ru[0]), wl(at + 4, (uint32_t)ru[1]);
		return (uint32_t)r;
	}
	case 0x11D: {			/* Fselect(timeout, rfds, wfds, xfds): longs */
		uint32_t at[3] = { rl(sp + 4), rl(sp + 8), rl(sp + 12) };
		long m[3];
		for (int k = 0; k < 3; k++)
			m[k] = at[k] ? (long)rl(at[k]) : 0;
		r = Fselect(rw(sp + 2), at[0] ? &m[0] : NULL, at[1] ? &m[1] : NULL, at[2] ? &m[2] : NULL);
		for (int k = 0; k < 3; k++)
			if (at[k])
				wl(at[k], (uint32_t)m[k]);
		return (uint32_t)r;
	}
	case 0x11E: {			/* Prusage(r[8]) */
		r = Prusage(v);
		for (int k = 0; k < 8 && !r; k++)
			wl(rl(sp + 2) + 4u * k, (uint32_t)v[k]);
		return (uint32_t)r;
	}
	case 0x125: {			/* Pmsg(mode, mbox, msg): two longs and a word */
		uint32_t at = rl(sp + 8);
		PMSG pm = { (int32_t)rl(at), (int32_t)rl(at + 4), (int16_t)rw(at + 8) };
		r = Pmsg((int16_t)rw(sp + 2), (int32_t)rl(sp + 4), &pm);
		if (r == 0)
			wl(at, (uint32_t)pm.msg1), wl(at + 4, (uint32_t)pm.msg2), ww(at + 8, (uint16_t)pm.pid);
		return (uint32_t)r;
	}
	case 0x129: case 0x142: {	/* Dreaddir(len, dirh, buf), Dxreaddir(len, dirh, buf, xattr, xret) */
		short len = (int16_t)rw(sp + 2);
		long dirh = (int32_t)rl(sp + 4);
		uint32_t buf = rl(sp + 8);
		char tmp[1100];
		XATTR x;
		long xr = 0;
		r = fn == 0x129 ? Dreaddir((short)sizeof(tmp), dirh, tmp) : Dxreaddir((short)sizeof(tmp), dirh, tmp, &x, &xr);
		if (r)
			return (uint32_t)r;
		int compat = (dirh & 0x10000) != 0, off = compat ? 0 : 4;
		size_t nl = strlen(tmp + off) + 1;
		if ((size_t)len < (size_t)off + nl)
			return (uint32_t)ERANGE_;
		if (!compat) {
			uint32_t ino;
			memcpy(&ino, tmp, 4);
			wl(buf, ino);
		}
		from_utf8(tmp + off, buf + (uint32_t)off, (size_t)len - (size_t)off);
		if (fn == 0x142) {
			xattr_out(&x, rl(sp + 12));
			if (rl(sp + 16))
				wl(rl(sp + 16), (uint32_t)xr);
		}
		return 0;
	}
	case 0x12C: {			/* Fxattr(flag, name, xattr) */
		XATTR x;
		gem68_name(rl(sp + 4), n1, sizeof(n1));
		r = Fxattr((int16_t)rw(sp + 2), n1, &x);
		return r ? (uint32_t)r : (uint32_t)xattr_out(&x, rl(sp + 8));
	}
	case 0x12F: {			/* Freadlink(size, buf, name) */
		short size = (int16_t)rw(sp + 2);
		gem68_name(rl(sp + 8), n1, sizeof(n1));
		r = Freadlink((short)sizeof(n2) - 1, n2, n1);
		if (r < 0)
			return (uint32_t)r;
		n2[r] = 0;
		return (uint32_t)(r > size ? ERANGE_ : (long)from_utf8(n2, rl(sp + 4), (size_t)size));
	}
	case 0x13B: {			/* Dgetcwd(buf, drive, size) */
		short size = (int16_t)rw(sp + 6);
		r = Dgetcwd(n1, (int16_t)rw(sp + 4), (short)sizeof(n1));
		if (!r)
			from_utf8(n1, rl(sp + 2), (size_t)size);
		return (uint32_t)r;
	}
	case 0x13F: {			/* Suptime(uptime, loads[3]) */
		long up = 0, ld[3] = { 0, 0, 0 };
		r = Suptime(&up, ld);
		if (rl(sp + 2))
			wl(rl(sp + 2), (uint32_t)up);
		for (int k = 0; k < 3 && rl(sp + 6); k++)
			wl(rl(sp + 6) + 4u * k, (uint32_t)ld[k]);
		return (uint32_t)r;
	}
	case 0x141:			/* Mvalidate(pid, addr, size, flags): the 68000's memory */
		return rl(sp + 4) + rl(sp + 8) <= MEM_SIZE ? 0 : (uint32_t)EIMBA;
	case 0x17D:			/* Maccess(addr, size, mode) */
		return rl(sp + 2) + rl(sp + 6) <= MEM_SIZE ? 0 : (uint32_t)EIMBA;
	case 0x147: case 0x148: {	/* Pgetgroups(n, gids), Psetgroups(n, gids): words */
		short n = (int16_t)rw(sp + 2), g[64];
		uint32_t at = rl(sp + 4);
		if (n < 0 || n > 64)
			return (uint32_t)ERANGE_;
		if (fn == 0x148)
			for (int k = 0; k < n; k++)
				g[k] = (int16_t)rw(at + 2u * k);
		r = fn == 0x147 ? Pgetgroups(n, g) : Psetgroups(n, g);
		if (fn == 0x147 && r > 0 && n)
			for (int k = 0; k < r; k++)
				ww(at + 2u * k, (uint16_t)g[k]);
		return (uint32_t)r;
	}
	case 0x149: {			/* Tsetitimer(which, interval, value, ointerval, ovalue): longs */
		uint32_t at[4] = { rl(sp + 4), rl(sp + 8), rl(sp + 12), rl(sp + 16) };
		long x[4];
		for (int k = 0; k < 2; k++)
			x[k] = at[k] ? (int32_t)rl(at[k]) : 0;
		r = Tsetitimer((int16_t)rw(sp + 2), at[0] ? &x[0] : NULL, at[1] ? &x[1] : NULL, at[2] ? &x[2] : NULL,
			       at[3] ? &x[3] : NULL);
		for (int k = 2; k < 4; k++)
			if (at[k])
				wl(at[k], (uint32_t)x[k]);
		return (uint32_t)r;
	}
	case 0x14B: case 0x15D: {	/* Fstat64(flag, name, st), Ffstat64(fd, st) */
		struct mint_stat s;
		if (fn == 0x14B) {
			gem68_name(rl(sp + 4), n1, sizeof(n1));
			r = Fstat64((int16_t)rw(sp + 2), n1, &s);
		} else
			r = Ffstat64((int16_t)rw(sp + 2), &s);
		if (!r)
			stat_out(&s, fn == 0x14B ? rl(sp + 8) : rl(sp + 4));
		return (uint32_t)r;
	}
	case 0x14C: {			/* Fseek64(high, low, fh, whence, newpos) */
		long long pos = 0;
		r = Fseek64((int32_t)rl(sp + 2), rl(sp + 6), (int16_t)rw(sp + 10), (int16_t)rw(sp + 12), &pos);
		if (!r && rl(sp + 14))
			put64(rl(sp + 14), (uint64_t)pos);
		return (uint32_t)r;
	}
	case 0x152:			/* Dreadlabel(path, label, n) */
		gem68_name(rl(sp + 2), n1, sizeof(n1));
		r = Dreadlabel(n1, n2, (short)sizeof(n2));
		if (!r)
			from_utf8(n2, rl(sp + 6), (size_t)(int16_t)rw(sp + 10));
		return (uint32_t)r;
	case 0x154: {			/* Ssystem(mode, arg1, arg2): S_GETCOOKIE's value into the program's long */
		short mode = (int16_t)rw(sp + 2);
		uint32_t a1 = rl(sp + 4), a2 = rl(sp + 8);
		if (mode == 8 && a2) {
			long cv = 0;
			r = Ssystem(8, (long)a1, (long)&cv);
			if (!r)
				wl(a2, (uint32_t)cv);
			return (uint32_t)r;
		}
		return (uint32_t)Ssystem(mode, (long)(int32_t)a1, (long)(int32_t)a2);
	}
	case 0x155: case 0x156: case 0x157: {	/* Tgettimeofday, Tsettimeofday, Tadjtime: two longs each */
		struct timeval t = { 0, 0 }, o = { 0, 0 };
		uint32_t a = rl(sp + 2), b = rl(sp + 6);
		if (fn == 0x155) {
			r = Tgettimeofday(&t, NULL);
			if (a)
				wl(a, (uint32_t)t.tv_sec), wl(a + 4, (uint32_t)t.tv_usec);
			if (b)
				wl(b, 0), wl(b + 4, 0);
			return (uint32_t)r;
		}
		if (a)
			t.tv_sec = (int32_t)rl(a), t.tv_usec = (int32_t)rl(a + 4);
		if (fn == 0x156)
			return (uint32_t)Tsettimeofday(a ? &t : NULL, NULL);
		r = Tadjtime(a ? &t : NULL, &o);
		if (b)
			wl(b, (uint32_t)o.tv_sec), wl(b + 4, (uint32_t)o.tv_usec);
		return (uint32_t)r;
	}
	case 0x15A: {			/* Fpoll(fds, n, timeout): a long and two words each */
		uint32_t at = rl(sp + 2), n = rl(sp + 6);
		struct pollfd pf[64];
		if (n > 64)
			n = 64;
		for (uint32_t k = 0; k < n; k++)
			pf[k].fd = (int32_t)rl(at + 8 * k), pf[k].events = (short)rw(at + 8 * k + 4), pf[k].revents = 0;
		r = Fpoll(pf, n, (int32_t)rl(sp + 10));
		for (uint32_t k = 0; k < n; k++)
			ww(at + 8 * k + 6, (uint16_t)pf[k].revents);
		return (uint32_t)r;
	}
	case 0x15B: case 0x15C: {	/* Fwritev, Freadv(fd, iov, n): a pointer and a long each */
		uint32_t at = rl(sp + 4), n = rl(sp + 8);
		struct iovec iv[64];
		if (n > 64)
			n = 64;
		for (uint32_t k = 0; k < n; k++)
			iv[k].iov_base = P(rl(at + 8 * k)), iv[k].iov_len = rl(at + 8 * k + 4);
		return (uint32_t)(fn == 0x15B ? Fwritev((int16_t)rw(sp + 2), iv, n) : Freadv((int16_t)rw(sp + 2), iv, n));
	}
	case 0x15E: {			/* Psysctl(name, namelen, old, oldlen, new, newlen): ints and their values */
		uint32_t nm = rl(sp + 2), nl = rl(sp + 6), old = rl(sp + 10), oldlen = rl(sp + 14);
		int name[4];
		unsigned long len = oldlen ? rl(oldlen) : 0;
		char buf[256];
		if (nl < 2 || nl > 4)
			return (uint32_t)ERANGE_;
		for (uint32_t k = 0; k < nl; k++)
			name[k] = (int32_t)rl(nm + 4 * k);
		unsigned long room = sizeof(buf);
		r = Psysctl(name, nl, buf, &room, NULL, 0);
		if (r)
			return (uint32_t)r;
		int str = name[0] == 1 ? name[1] != 3 : name[1] == 1 || name[1] == 2;
		if (old) {
			if (len < room)
				return (uint32_t)ERANGE_;
			if (str)
				memcpy(P(old), buf, room);
			else if (room == 8) {
				uint64_t x;
				memcpy(&x, buf, 8);
				put64(old, x);
			} else {
				uint32_t x;
				memcpy(&x, buf, 4);
				wl(old, x);
			}
		}
		if (oldlen)
			wl(oldlen, (uint32_t)room);
		return 0;
	}
	case 0x161: {			/* Fsocketpair(domain, type, protocol, fds[2]) */
		short fds[2];
		r = Fsocketpair((int32_t)rl(sp + 2), (int32_t)rl(sp + 6), (int32_t)rl(sp + 10), fds);
		if (!r)
			ww(rl(sp + 14), (uint16_t)fds[0]), ww(rl(sp + 14) + 2, (uint16_t)fds[1]);
		return (uint32_t)r;
	}
	case 0x162: case 0x16C: case 0x16D: {	/* Faccept, Fgetpeername, Fgetsockname(fd, addr, len) */
		struct sockaddr_storage a;
		unsigned long len = sizeof(a);
		short fd = (int16_t)rw(sp + 2);
		r = fn == 0x162 ? Faccept(fd, &a, &len) : fn == 0x16C ? Fgetpeername(fd, &a, &len) : Fgetsockname(fd, &a, &len);
		if (r >= 0)
			addr_out(&a, (socklen_t)len, rl(sp + 4), rl(sp + 8));
		return (uint32_t)r;
	}
	case 0x163: case 0x164: {	/* Fconnect, Fbind(fd, addr, len) */
		struct sockaddr_storage a;
		socklen_t len = addr_in(rl(sp + 4), rl(sp + 8), &a);
		return (uint32_t)(fn == 0x163 ? Fconnect((int16_t)rw(sp + 2), &a, len) : Fbind((int16_t)rw(sp + 2), &a, len));
	}
	case 0x166:			/* Frecvmsg(fd, msg, flags) */
		return (uint32_t)msghdr_call(0, sp);
	case 0x167:			/* Fsendmsg */
		return (uint32_t)msghdr_call(1, sp);
	case 0x168: {			/* Frecvfrom(fd, buf, n, flags, addr, len) */
		struct sockaddr_storage a;
		unsigned long len = sizeof(a);
		uint32_t at = rl(sp + 16);
		r = Frecvfrom((int16_t)rw(sp + 2), P(rl(sp + 4)), rl(sp + 8), (int32_t)rl(sp + 12), at ? &a : NULL,
			      at ? &len : NULL);
		if (r >= 0 && at)
			addr_out(&a, (socklen_t)len, at, rl(sp + 20));
		return (uint32_t)r;
	}
	case 0x169: {			/* Fsendto(fd, buf, n, flags, addr, len) */
		struct sockaddr_storage a;
		socklen_t len = addr_in(rl(sp + 16), rl(sp + 20), &a);
		return (uint32_t)Fsendto((int16_t)rw(sp + 2), P(rl(sp + 4)), rl(sp + 8), (int32_t)rl(sp + 12),
					 len ? (void *)&a : NULL, len);
	}
	case 0x16A: case 0x16B: {	/* Fsetsockopt, Fgetsockopt(fd, level, name, value, len) */
		long level = (int32_t)rl(sp + 4), name = (int32_t)rl(sp + 8);
		uint32_t val = rl(sp + 12), lenv = rl(sp + 16);
		int iv[2] = { 0, 0 };
		sockopt_in(&level, &name);
		if (fn == 0x16A) {
			uint32_t len = lenv;		/* a value's length */
			if (len >= 4)
				iv[0] = (int32_t)rl(val);
			if (len >= 8)
				iv[1] = (int32_t)rl(val + 4);
			return (uint32_t)Fsetsockopt((int16_t)rw(sp + 2), level, name, iv, len > 8 ? 8 : len);
		}
		unsigned long len = sizeof(iv);
		r = Fgetsockopt((int16_t)rw(sp + 2), level, name, iv, &len);
		if (!r) {
			if (val && len >= 4)
				wl(val, (uint32_t)iv[0]);
			if (val && len >= 8)
				wl(val + 4, (uint32_t)iv[1]);
			if (lenv)
				wl(lenv, (uint32_t)len);
		}
		return (uint32_t)r;
	}
	case 0x171: case 0x179:		/* Pshmctl, Pmsgctl(id, cmd, buf): IPC_RMID and the like, no buffer */
		if (rl(sp + 8))
			return (uint32_t)EINVFN;
		return (uint32_t)(fn == 0x171 ? Pshmctl((int32_t)rl(sp + 2), (int16_t)rw(sp + 6), NULL)
					     : Pmsgctl((int32_t)rl(sp + 2), (int16_t)rw(sp + 6), NULL));
	case 0x172: {			/* Pshmat(id, addr, flags): the segment mapped into the 68000's memory */
		long id = (int32_t)rl(sp + 2);
		struct shmid_ds ds;
		uint32_t block, at;
		if (shmctl((int)id, IPC_STAT, &ds))
			return (uint32_t)-36;
		if (!(at = map68((uint32_t)ds.shm_segsz, &block)))
			return (uint32_t)-39;
		if (shmat((int)id, G.mem + at, SHM_REMAP | ((int16_t)rw(sp + 10) & SHM_RDONLY)) == (void *)-1) {
			g68_free(block);
			return (uint32_t)-36;
		}
		return (uint32_t)map_keep(block, at, (uint32_t)ds.shm_segsz, 1);
	}
	case 0x173:			/* Pshmdt(addr) */
	case 0x17F:			/* Munmap(addr, len) */
		return (uint32_t)unmap68(rl(sp + 2));
	case 0x17E: {			/* Mmap(addr, len, prot, flags, fd, offset): a copy in the 68000's memory */
		uint32_t len = rl(sp + 6), block, at;
		short fd = (int16_t)rw(sp + 18);
		if (!(at = map68(len, &block)))
			return (uint32_t)-39;
		memset(G.mem + at, 0, len);
		if (fd >= 0) {
			long off = (int32_t)rl(sp + 20);
			if (pread(fd, G.mem + at, len, off) < 0) {
				g68_free(block);
				return (uint32_t)-36;
			}
		}
		return (uint32_t)map_keep(block, at, len, 0);
	}
	case 0x175: {			/* Psemctl(id, num, cmd, arg): values; GETALL/SETALL's words */
		long id = (int32_t)rl(sp + 2), arg = (int32_t)rl(sp + 10);
		short num = (int16_t)rw(sp + 6), cmd = (int16_t)rw(sp + 8);
		if (cmd == GETALL || cmd == SETALL) {
			unsigned short vals[256];
			int n = 0;
			struct semid_ds ds;
			union { struct semid_ds *buf; } u = { &ds };
			if (Psemctl(id, 0, IPC_STAT, (long)u.buf) >= 0)
				n = (int)ds.sem_nsems;
			if (n > 256)
				n = 256;
			if (cmd == SETALL)
				for (int k = 0; k < n; k++)
					vals[k] = rw((uint32_t)arg + 2u * (uint32_t)k);
			r = Psemctl(id, 0, cmd, (long)vals);
			if (cmd == GETALL && r >= 0)
				for (int k = 0; k < n; k++)
					ww((uint32_t)arg + 2u * (uint32_t)k, vals[k]);
			return (uint32_t)r;
		}
		if (cmd == IPC_STAT || cmd == IPC_SET)
			return (uint32_t)EINVFN;
		return (uint32_t)Psemctl(id, num, cmd, arg);
	}
	case 0x176: {			/* Psemop(id, ops, n): three words each */
		uint32_t at = rl(sp + 6), n = rl(sp + 10);
		struct sembuf ops[32];
		if (n > 32)
			n = 32;
		for (uint32_t k = 0; k < n; k++)
			ops[k].sem_num = rw(at + 6 * k), ops[k].sem_op = (short)rw(at + 6 * k + 2),
			ops[k].sem_flg = (short)rw(at + 6 * k + 4);
		return (uint32_t)Psemop((int32_t)rl(sp + 2), ops, n);
	}
	case 0x17A: case 0x17B: {	/* Pmsgsnd(id, msg, size, flags), Pmsgrcv(id, msg, size, type, flags) */
		uint32_t at = rl(sp + 6), size = rl(sp + 10);
		struct { long type; char text[8192]; } m;
		if (size > sizeof(m.text))
			size = sizeof(m.text);
		if (fn == 0x17A) {
			m.type = (int32_t)rl(at);
			memcpy(m.text, P(at + 4), size);
			return (uint32_t)Pmsgsnd((int32_t)rl(sp + 2), &m, size, (int16_t)rw(sp + 14));
		}
		r = Pmsgrcv((int32_t)rl(sp + 2), &m, size, (int32_t)rl(sp + 14), (int16_t)rw(sp + 18));
		if (r >= 0) {
			wl(at, (uint32_t)m.type);
			memcpy(P(at + 4), m.text, (size_t)r);
		}
		return (uint32_t)r;
	}
	}
	*done = 0;
	return (uint32_t)EINVFN;
}

/* ---- the XBIOS beyond bios.c's: libtos's, the 68000's memory turned ------------------------------------------ */

uint32_t xbiosx68(uint32_t sp, int *done)
{
	uint16_t fn = rw(sp);
	long r;
	*done = 1;
	switch (fn) {
	case 0:				/* Initmouse(type, param, vector): the mouse is GEM's */
	case 13:			/* Mfpint(n, vector): no MFP interrupts for a program */
	case 20:			/* Scrdmp */
	case 36:			/* Prtblk */
	case 47:			/* Waketime */
		return 0;
	case 1: {			/* Ssbrk(n): memory from the top, the 68000's */
		uint32_t a = g68_alloc((uint32_t)(int16_t)rw(sp + 2) > 0 ? (uint32_t)(int16_t)rw(sp + 2) : 1);
		return a;
	}
	case 11:			/* Dbmsg(rsrvd, num, arg) */
		return (uint32_t)Dbmsg((int16_t)rw(sp + 2), (int16_t)rw(sp + 4), (int32_t)rl(sp + 6));
	case 12:			/* Midiws(n, buf): bytes */
		return (uint32_t)Midiws((int16_t)rw(sp + 2), P(rl(sp + 4)));
	case 18:			/* Protobt(buf, serial, type, exec): the boot sector's bytes */
		return (uint32_t)Protobt(P(rl(sp + 2)), (int32_t)rl(sp + 6), (int16_t)rw(sp + 10), (int16_t)rw(sp + 12));
	case 41:			/* Floprate(dev, rate) */
		return (uint32_t)Floprate((int16_t)rw(sp + 2), (int16_t)rw(sp + 4));
	case 42: case 43:		/* DMAread, DMAwrite: no ACSI devices */
		return (uint32_t)-15;
	case 44:			/* Bconmap(dev): -2 the table, nobody's here */
		r = Bconmap((int16_t)rw(sp + 2));
		return (int16_t)rw(sp + 2) == -2 ? 0 : (uint32_t)r;
	case 46:			/* NVMaccess(op, start, count, buf): bytes */
		return (uint32_t)NVMaccess((int16_t)rw(sp + 2), (int16_t)rw(sp + 4), (int16_t)rw(sp + 6), P(rl(sp + 8)));
	case 80: case 81: case 82: case 83: case 86: case 87:	/* EsetShift .. EsetSmear: words */
		return (uint32_t)__xbios(fn, (int16_t)rw(sp + 2), (int16_t)rw(sp + 4), 0, 0, 0);
	case 84: case 85: {		/* EsetPalette, EgetPalette(first, n, pal): words */
		short first = (int16_t)rw(sp + 2), n = (int16_t)rw(sp + 4), pal[256];
		uint32_t at = rl(sp + 6);
		if (n < 0 || n > 256)
			return (uint32_t)-64;
		if (fn == 84)
			for (int k = 0; k < n; k++)
				pal[k] = (int16_t)rw(at + 2u * k);
		r = fn == 84 ? EsetPalette(first, n, pal) : EgetPalette(first, n, pal);
		if (fn == 85 && !r)
			for (int k = 0; k < n; k++)
				ww(at + 2u * k, (uint16_t)pal[k]);
		return (uint32_t)r;
	}
	case 92:			/* VsetVars */
		return 0;
	case 95:			/* ValidMode, VcheckMode(mode) */
		return (uint32_t)ValidMode((int16_t)rw(sp + 2));
	case 150:			/* VsetMask(and, or, overlay) */
		return (uint32_t)VsetMask((int16_t)rw(sp + 2), (int16_t)rw(sp + 4), (int16_t)rw(sp + 6));
	}
	*done = 0;
	return (uint32_t)-32;
}

/* ---- the Falcon's DSP for an Atari program: libtos's dsp.c, its blocks in the 68000's memory -------------- */

/* a block of n of kind (0 three bytes a word, 1 longs, 2 words, 3 bytes) from the 68000's memory: its
 * native copy (the bytes' own memory when they need no turning) */
static void *dsp_in(uint32_t at, long n, int kind, void **own)
{
	*own = NULL;
	if (!at || kind == 0 || kind == 3)
		return P(at);
	void *b = calloc((size_t)(n > 0 ? n : 1), kind == 1 ? sizeof(long) : sizeof(short));
	for (long k = 0; b && k < n; k++)
		if (kind == 1)
			((long *)b)[k] = (int32_t)rl(at + 4u * (uint32_t)k);
		else
			((short *)b)[k] = (int16_t)rw(at + 2u * (uint32_t)k);
	*own = b;
	return b;
}

static void dsp_out(uint32_t at, long n, int kind, void *own)
{
	for (long k = 0; own && k < n; k++)
		if (kind == 1)
			wl(at + 4u * (uint32_t)k, (uint32_t)((long *)own)[k]);
		else
			ww(at + 2u * (uint32_t)k, (uint16_t)((short *)own)[k]);
	free(own);
}

static long dsp_block(uint16_t fn, uint32_t in, long nin, uint32_t out, long nout, int kind)
{
	void *oi, *oo;
	void *pi = dsp_in(in, nin, kind, &oi), *po = dsp_in(out, nout, kind, &oo);
	long r = __xbios(fn, (long)pi, nin, (long)po, nout, 0);
	free(oi);
	dsp_out(out, nout, kind, oo);
	return r;
}

uint32_t dsp68(uint32_t sp)
{
	uint16_t fn = rw(sp);
	long r;
	char path[1024];
	switch (fn) {
	case 96: case 97:		/* Dsp_DoBlock, Dsp_BlkHandShake: three bytes a word */
		return (uint32_t)dsp_block(fn, rl(sp + 2), (int32_t)rl(sp + 6), rl(sp + 10), (int32_t)rl(sp + 14), 0);
	case 98:			/* Dsp_BlkUnpacked: longs */
		return (uint32_t)dsp_block(fn, rl(sp + 2), (int32_t)rl(sp + 6), rl(sp + 10), (int32_t)rl(sp + 14), 1);
	case 123:			/* Dsp_BlkWords: words */
		return (uint32_t)dsp_block(fn, rl(sp + 2), (int32_t)rl(sp + 6), rl(sp + 10), (int32_t)rl(sp + 14), 2);
	case 124:			/* Dsp_BlkBytes */
		return (uint32_t)dsp_block(fn, rl(sp + 2), (int32_t)rl(sp + 6), rl(sp + 10), (int32_t)rl(sp + 14), 3);
	case 99: case 100: {		/* Dsp_InStream, Dsp_OutStream(data, blocksize, blocks, done) */
		long done = 0;
		r = __xbios(fn, (long)P(rl(sp + 2)), (int32_t)rl(sp + 6), (int32_t)rl(sp + 10), (long)&done, 0);
		if (rl(sp + 14))
			wl(rl(sp + 14), (uint32_t)done);
		return (uint32_t)r;
	}
	case 101: {			/* Dsp_IOStream(in, out, insize, outsize, blocks, done) */
		long done = 0, x[2] = { (int32_t)rl(sp + 18), (long)&done };
		r = __xbios(fn, (long)P(rl(sp + 2)), (long)P(rl(sp + 6)), (int32_t)rl(sp + 10), (int32_t)rl(sp + 14), (long)x);
		if (rl(sp + 22))
			wl(rl(sp + 22), (uint32_t)done);
		return (uint32_t)r;
	}
	case 106: {			/* Dsp_Available(xavail, yavail) */
		long x = 0, y = 0;
		r = __xbios(fn, (long)&x, (long)&y, 0, 0, 0);
		if (rl(sp + 2))
			wl(rl(sp + 2), (uint32_t)x);
		if (rl(sp + 6))
			wl(rl(sp + 6), (uint32_t)y);
		return (uint32_t)r;
	}
	case 107:			/* Dsp_Reserve(x, y) */
		return (uint32_t)__xbios(fn, (int32_t)rl(sp + 2), (int32_t)rl(sp + 6), 0, 0, 0);
	case 108:			/* Dsp_LoadProg(file, ability, buffer) */
		gem68_name(rl(sp + 2), path, sizeof(path));
		return (uint32_t)__xbios(fn, (long)path, (int16_t)rw(sp + 6), (long)P(rl(sp + 8)), 0, 0);
	case 109: case 110: case 116:	/* Dsp_ExecProg, Dsp_ExecBoot, Dsp_LoadSubroutine(code, size, ability) */
		return (uint32_t)__xbios(fn, (long)P(rl(sp + 2)), (int32_t)rl(sp + 6), (int16_t)rw(sp + 10), 0, 0);
	case 111:			/* Dsp_LodToBinary(file, code) */
		gem68_name(rl(sp + 2), path, sizeof(path));
		return (uint32_t)__xbios(fn, (long)path, (long)P(rl(sp + 6)), 0, 0, 0);
	case 126:			/* Dsp_SetVectors: the program's routines, kept by no one */
		return 0;
	case 127: {			/* Dsp_MultBlocks(nsend, nreceive, send, receive): DSPBLOCKs, ten bytes each */
		long ns = (int32_t)rl(sp + 2), nr = (int32_t)rl(sp + 6);
		uint32_t sb = rl(sp + 10), rbk = rl(sp + 14);
		static const int kinds[3] = { 1, 2, 3 };
		for (long k = 0; k < ns; k++) {
			uint32_t b = sb + 10u * (uint32_t)k;
			int kind = kinds[rw(b) > 2 ? 0 : rw(b)];
			if (dsp_block(124 - (kind == 3 ? 0 : kind == 2 ? 1 : 26), rl(b + 6), (int32_t)rl(b + 2), 0, 0, kind))
				return (uint32_t)-1;
		}
		for (long k = 0; k < nr; k++) {
			uint32_t b = rbk + 10u * (uint32_t)k;
			int kind = kinds[rw(b) > 2 ? 0 : rw(b)];
			if (dsp_block(124 - (kind == 3 ? 0 : kind == 2 ? 1 : 26), 0, 0, rl(b + 6), (int32_t)rl(b + 2), kind))
				return (uint32_t)-1;
		}
		return 0;
	}
	default:			/* the rest: words, or nothing */
		return (uint32_t)__xbios(fn, (int16_t)rw(sp + 2), (int16_t)rw(sp + 4), 0, 0, 0);
	}
}
