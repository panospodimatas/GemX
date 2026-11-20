/* main.c - libtos's entry: __gemdos, __bios and __xbios, the process's TOS state, the program's
 * memory, TOS's error codes, INIT's control socket (X3; the NetBSD edition's sys/tos/tos_main.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The NetBSD edition's three system calls are three functions here.  What its kernel kept per process
 * (proc_specificdata, its fork and exec hooks) is libtos's static state: fork copies it with the
 * memory, exec starts with a new one, threads share it under its lock.  No scratch area: Linux's
 * calls take libtos's own buffers.
 *
 * The program's memory: a pointer a program passes is read and written with process_vm_readv
 * and process_vm_writev on the process itself, which fail with EFAULT where the kernel's
 * copyin did, so a bad pointer is TOS's EIMBA and not a crash.  (Linux allows them on the
 * caller's own process whatever Yama says.)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

#include "tos.h"

struct tos_proc tos_state = { .tp_lock = PTHREAD_MUTEX_INITIALIZER };

/* ---- the program's memory ----------------------------------------------------------------------- */

int tos_copyin(void *dst, long src, size_t n)
{
	struct iovec l = { dst, n }, r = { (void *)src, n };

	if (n == 0)
		return 0;
	if (src == 0)
		return EFAULT;
	return process_vm_readv(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n ? 0 : EFAULT;
}

int tos_copyout(long dst, const void *src, size_t n)
{
	struct iovec l = { (void *)src, n }, r = { (void *)dst, n };

	if (n == 0)
		return 0;
	if (dst == 0)
		return EFAULT;
	return process_vm_writev(getpid(), &l, 1, &r, 1, 0) == (ssize_t)n ? 0 : EFAULT;
}

/* a string of at most max bytes with its NUL; *len its length with the NUL.  ENAMETOOLONG when
 * no NUL came in max bytes.  Read a page at a time: a string may end just before an unmapped one */
int tos_copyinstr(long src, char *dst, size_t max, size_t *len)
{
	size_t done = 0;

	while (done < max) {
		size_t room = 4096 - ((uintptr_t)(src + done) & 4095), n = room < max - done ? room : max - done;
		char *nul;

		if (tos_copyin(dst + done, src + done, n))
			return EFAULT;
		if ((nul = memchr(dst + done, 0, n))) {
			if (len)
				*len = (size_t)(nul - dst) + 1;
			return 0;
		}
		done += n;
	}
	return ENAMETOOLONG;
}

/* the program's memory has a readable byte at addr */
bool tos_mapped(long addr)
{
	char c;

	return tos_copyin(&c, addr, 1) == 0;
}

/* ---- INIT's control socket: what Linux keeps for root (the clock, shutting down) ------------------ */

/* CMD to INIT (/run/init.ctl, init/init.c), its first answer line into reply: 0, or EACCDN when
 * INIT refused (not an admin), EINTRN when it could not be asked */
long tos_init_ctl(const char *cmd, char *reply, size_t n)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char buf[256];
	ssize_t got;
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);

	snprintf(a.sun_path, sizeof(a.sun_path), "/run/init.ctl");
	if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof(a))) {
		if (s >= 0)
			close(s);
		return EINTRN;
	}
	dprintf(s, "%s\n", cmd);
	got = read(s, buf, sizeof(buf) - 1);
	close(s);
	if (got <= 0)
		return EINTRN;
	buf[got] = 0;
	buf[strcspn(buf, "\n")] = 0;
	if (reply)
		snprintf(reply, n, "%s", buf);
	return strncmp(buf, "refused", 7) == 0 ? EACCDN : strncmp(buf, "ok", 2) == 0 ? 0 : EINTRN;
}

/* ---- TOS's error codes ------------------------------------------------------------------------- */

static const struct {
	short e;
	short t;
} tos_errors[] = {
	/* TOS's own meaning where TOS has one */
	{ ENOENT, -33 }, { ENOTDIR, -34 }, { EMFILE, -35 }, { EACCES, -36 },
	{ EEXIST, -36 }, { ENOTEMPTY, -36 }, { EISDIR, -36 }, { EBADF, -37 },
	{ ENOMEM, -39 }, { EFAULT, -40 }, { ENXIO, -46 }, { EXDEV, -48 },
	{ ENOEXEC, -66 }, { ENOSYS, -32 }, { EROFS, -13 }, { ENODEV, -15 },
	/* FreeMiNT's numbers for the rest */
	{ EPERM, -38 }, { ESRCH, -20 }, { EINTR, -128 }, { EIO, -90 },
	{ E2BIG, -125 }, { ECHILD, -21 }, { EDEADLK, -22 }, { ENOTBLK, -23 },
	{ EBUSY, -2 }, { EINVAL, -25 }, { ENFILE, -50 }, { ENOTTY, -87 },
	{ ETXTBSY, -70 }, { EFBIG, -71 }, { ENOSPC, -91 }, { ESPIPE, -6 },
	{ EMLINK, -82 }, { EPIPE, -81 }, { EDOM, -89 }, { ERANGE, -88 },
	{ EAGAIN, -326 }, { EINPROGRESS, -325 }, { EALREADY, -324 },
	{ ENOTSOCK, -300 }, { EDESTADDRREQ, -301 }, { EMSGSIZE, -302 },
	{ EPROTOTYPE, -303 }, { ENOPROTOOPT, -304 }, { EPROTONOSUPPORT, -305 },
	{ ESOCKTNOSUPPORT, -306 }, { EOPNOTSUPP, -307 }, { EPFNOSUPPORT, -308 },
	{ EAFNOSUPPORT, -309 }, { EADDRINUSE, -310 }, { EADDRNOTAVAIL, -311 },
	{ ENETDOWN, -312 }, { ENETUNREACH, -313 }, { ENETRESET, -314 },
	{ ECONNABORTED, -315 }, { ECONNRESET, -316 }, { ENOBUFS, -327 },
	{ EISCONN, -317 }, { ENOTCONN, -318 }, { ESHUTDOWN, -319 },
	{ ETOOMANYREFS, -328 }, { ETIMEDOUT, -320 }, { ECONNREFUSED, -321 },
	{ ELOOP, -80 }, { ENAMETOOLONG, -86 }, { EHOSTDOWN, -322 },
	{ EHOSTUNREACH, -323 }, { EUSERS, -101 }, { EDQUOT, -102 }, { ESTALE, -103 },
	{ EREMOTE, -104 }, { ENOLCK, -110 }, { EIDRM, -115 }, { ENOMSG, -119 },
	{ EOVERFLOW, -122 }, { EILSEQ, -27 }, { EBADMSG, -114 }, { EMULTIHOP, -116 },
	{ ENODATA, -117 }, { ENOLINK, -118 }, { ENOSR, -120 }, { ENOSTR, -121 },
	{ EPROTO, -123 }, { ETIME, -124 },
};

/* Linux's errno as TOS's answer */
long tos_err(int error)
{
	if (error == 0)
		return E_OK;
	for (size_t i = 0; i < sizeof(tos_errors) / sizeof(tos_errors[0]); i++)
		if (tos_errors[i].e == error)
			return tos_errors[i].t;
	return EERROR;
}

/* ---- the three entry points (osbind.h) ------------------------------------------------------------- */

/* errno is the program's: a TOS call leaves it as it found it */
long __gemdos(long fn, long a1, long a2, long a3, long a4, long a5, long a6)
{
	const long a[7] = { fn & 0xffff, a1, a2, a3, a4, a5, a6 };
	int saved = errno;
	long r = tos_gemdos(a);

	errno = saved;
	return r;
}

long __bios(long fn, long a1, long a2, long a3, long a4, long a5)
{
	const long a[6] = { fn & 0xffff, a1, a2, a3, a4, a5 };
	int saved = errno;
	long r = tos_bios(a);

	errno = saved;
	return r;
}

long __xbios(long fn, long a1, long a2, long a3, long a4, long a5)
{
	const long a[6] = { fn & 0xffff, a1, a2, a3, a4, a5 };
	int saved = errno;
	long r = tos_xbios(a);

	errno = saved;
	return r;
}
