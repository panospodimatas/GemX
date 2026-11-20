/* console.c - the console: GEMDOS's character calls (Cconin ...) and the BIOS's console device
 * (Bconin(2) ...), on the process's terminal (X3; the NetBSD edition's sys/tos/tos_con.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The console is the process's standard input and output (handles 0 and 1), whatever they are:
 * the text console, a pty (the Console window, SSH) or a pipe.  AUX is handle 2, as on FreeMiNT.
 *
 * Keys: a TOS key is (scan code << 16) | character.  A terminal sends characters and, for the
 * arrows, Home, Insert, Delete, the page keys and F1..F10, VT100/xterm escape sequences; those
 * become their ST scan codes (up 0x48, left 0x4b ...).  Reading a key puts the terminal in
 * non-canonical mode for that read only (echo for Cconin, ^C for Cconin and Cnecin), as TOS's
 * console has no line discipline.
 *
 * Output: TOS programs move the cursor with VT52's escapes (ESC Y row col, ESC E ...); the
 * console calls turn them into the terminal's ANSI ones.  Colours (ESC b, ESC c) are left to the
 * terminal for now.  Bconout(5), the raw console, and Fwrite pass bytes unchanged.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include "tos.h"

#define K_ECHO		0x01		/* the terminal echoes the key */
#define K_SIG		0x02		/* ^C and the like still signal */
#define K_NOWAIT	0x04		/* none ready: answer 0 */

/* one byte from fd; the terminal set for it as mode says, then put back.  1, 0 (none: K_NOWAIT,
 * or the end), or an errno as a negative number */
static int tos_getbyte(int fd, int mode, int vtime, uint8_t *c)
{
	struct termios saved, t;
	bool tty = tcgetattr(fd, &saved) == 0;
	ssize_t n;

	if (tty) {
		t = saved;
		t.c_lflag &= ~(ICANON | ECHO | ECHONL | ISIG);
		if (mode & K_ECHO)
			t.c_lflag |= ECHO;
		if (mode & K_SIG)
			t.c_lflag |= ISIG;
		t.c_cc[VMIN] = (mode & K_NOWAIT) || vtime ? 0 : 1;
		t.c_cc[VTIME] = (cc_t)vtime;
		tcsetattr(fd, TCSADRAIN, &t);
	} else if (mode & K_NOWAIT) {
		int avail = 0;

		if (ioctl(fd, FIONREAD, &avail) != 0 || avail <= 0)
			return 0;
	}
	n = read(fd, c, 1);
	int error = n < 0 ? errno : 0;
	if (tty)
		tcsetattr(fd, TCSADRAIN, &saved);
	if (n < 0)
		return -error;
	return (int)n;
}

/* ---- keys ------------------------------------------------------------------------------------------- */

/* the scan code of a plain character a terminal sends */
static long tos_key(uint8_t c)
{
	switch (c) {
	case '\r':
	case '\n':
		return 0x1c000dL;		/* Return */
	case 0x7f:
	case 0x08:
		return 0x0e0008L;		/* Backspace */
	case '\t':
		return 0x0f0009L;
	case 0x1b:
		return 0x01001bL;		/* Esc */
	case ' ':
		return 0x390020L;
	}
	return c;
}

/* an escape sequence's key: ESC [ x, ESC O x, ESC [ n ~ (with ;modifiers, ignored) */
static long tos_esckey(const uint8_t *s, size_t n)
{
	static const struct { char c; long key; } final[] = {
		{ 'A', 0x480000L }, { 'B', 0x500000L }, { 'C', 0x4d0000L }, { 'D', 0x4b0000L },
		{ 'H', 0x470000L }, { 'F', 0x4f0000L }, { 'P', 0x3b0000L }, { 'Q', 0x3c0000L },
		{ 'R', 0x3d0000L }, { 'S', 0x3e0000L },
	};
	static const struct { int n; long key; } tilde[] = {
		{ 1, 0x470000L }, { 2, 0x520000L }, { 3, 0x53007fL }, { 4, 0x4f0000L },
		{ 5, 0x490000L }, { 6, 0x510000L }, { 7, 0x470000L }, { 8, 0x4f0000L },
		{ 11, 0x3b0000L }, { 12, 0x3c0000L }, { 13, 0x3d0000L }, { 14, 0x3e0000L },
		{ 15, 0x3f0000L }, { 17, 0x400000L }, { 18, 0x410000L }, { 19, 0x420000L },
		{ 20, 0x430000L }, { 21, 0x440000L },
	};
	uint8_t last = s[n - 1];
	int num = 0;

	if (last == '~') {
		for (size_t i = 0; i < n && s[i] >= '0' && s[i] <= '9'; i++)
			num = num * 10 + s[i] - '0';
		for (size_t i = 0; i < sizeof(tilde) / sizeof(tilde[0]); i++)
			if (tilde[i].n == num)
				return tilde[i].key;
		return 0;
	}
	for (size_t i = 0; i < sizeof(final) / sizeof(final[0]); i++)
		if (final[i].c == last)
			return final[i].key;
	return 0;
}

/* a key from the console (fd), TOS's way; 0 with K_NOWAIT and none, -1 at the end */
static long tos_getkey(int fd, int mode)
{
	uint8_t c, seq[8];
	size_t n;
	int r;

	pthread_mutex_lock(&TP->tp_lock);
	if (TP->tp_nconin > 0) {		/* bytes left from a sequence that was no key */
		c = TP->tp_conin[0];
		memmove(TP->tp_conin, TP->tp_conin + 1, --TP->tp_nconin);
		pthread_mutex_unlock(&TP->tp_lock);
		return tos_key(c);
	}
	pthread_mutex_unlock(&TP->tp_lock);

	for (;;) {
		r = tos_getbyte(fd, mode, 0, &c);
		if (r < 0)
			return tos_err(-r);
		if (r == 0)
			return (mode & K_NOWAIT) ? 0 : -1;
		if (c != 0x1b)
			return tos_key(c);
		/* ESC: a key's sequence follows at once, or it was Esc itself */
		r = tos_getbyte(fd, mode & ~K_ECHO, 1, &seq[0]);
		if (r <= 0)
			return tos_key(0x1b);
		if (seq[0] != '[' && seq[0] != 'O') {
			pthread_mutex_lock(&TP->tp_lock);
			TP->tp_conin[0] = seq[0];
			TP->tp_nconin = 1;
			pthread_mutex_unlock(&TP->tp_lock);
			return tos_key(0x1b);
		}
		n = 0;
		while (n < sizeof(seq) - 1) {
			if (tos_getbyte(fd, mode & ~K_ECHO, 1, &seq[1 + n]) <= 0)
				break;
			n++;
			if (seq[n] >= 0x40 && seq[n] <= 0x7e)
				break;		/* the final byte */
		}
		if (n > 0) {
			long key = tos_esckey(seq + 1, n);

			if (key != 0)
				return key;
		}
		/* a sequence no key has: dropped, the next key read */
	}
}

/* ---- VT52 to the terminal's ANSI -------------------------------------------------------------------- */

static size_t tos_vt52_esc(const uint8_t *e, char *out)
{
	static const struct { char c; const char *ansi; } map[] = {
		{ 'A', "\033[A" }, { 'B', "\033[B" }, { 'C', "\033[C" }, { 'D', "\033[D" },
		{ 'E', "\033[H\033[2J" }, { 'H', "\033[H" }, { 'I', "\033M" }, { 'J', "\033[J" },
		{ 'K', "\033[K" }, { 'L', "\033[L" }, { 'M', "\033[M" }, { 'd', "\033[1J" },
		{ 'e', "\033[?25h" }, { 'f', "\033[?25l" }, { 'j', "\0337" }, { 'k', "\0338" },
		{ 'l', "\033[2K" }, { 'o', "\033[1K" }, { 'p', "\033[7m" }, { 'q', "\033[27m" },
		{ 'v', "\033[?7h" }, { 'w', "\033[?7l" },
	};

	if (e[1] == 'Y')
		return (size_t)snprintf(out, 16, "\033[%d;%dH", e[2] - 31, e[3] - 31);
	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (map[i].c == e[1]) {
			strcpy(out, map[i].ansi);
			return strlen(out);
		}
	return 0;				/* colours and the rest: the terminal's own */
}

/* in (n bytes) as the terminal's bytes in out (at least 16 * n); a sequence cut between two
 * writes is kept in the process's state */
static size_t tos_vt52(const uint8_t *in, size_t n, char *out)
{
	size_t o = 0;

	for (size_t i = 0; i < n; i++) {
		uint8_t c = in[i];
		unsigned need;

		if (TP->tp_nvt52 == 0) {
			if (c == 0x1b)
				TP->tp_vt52[TP->tp_nvt52++] = c;
			else
				out[o++] = (char)c;
			continue;
		}
		TP->tp_vt52[TP->tp_nvt52++] = c;
		need = TP->tp_vt52[1] == 'Y' ? 4 : (TP->tp_vt52[1] == 'b' || TP->tp_vt52[1] == 'c') ? 3 : 2;
		if (TP->tp_nvt52 < need)
			continue;
		o += tos_vt52_esc(TP->tp_vt52, out + o);
		TP->tp_nvt52 = 0;
	}
	return o;
}

/* bytes to the console (fd), VT52's escapes turned into the terminal's (vt52) */
static long tos_conwrite(int fd, const uint8_t *buf, size_t n, bool vt52)
{
	char out[512];
	size_t o;

	while (n > 0) {
		size_t chunk = n < sizeof(out) / 16 ? n : sizeof(out) / 16;

		if (vt52) {
			pthread_mutex_lock(&TP->tp_lock);
			o = tos_vt52(buf, chunk, out);
			pthread_mutex_unlock(&TP->tp_lock);
		} else {
			memcpy(out, buf, chunk);
			o = chunk;
		}
		if (o > 0 && write(fd, out, o) < 0)
			return errno == EBADF ? EIHNDL : tos_err(errno);
		buf += chunk;
		n -= chunk;
	}
	return 0;
}

/* Cconws: a string from the program's memory */
static long tos_cconws(long ustr)
{
	char buf[256];
	long total = 0;
	size_t n;
	int error;

	for (;;) {
		error = tos_copyinstr(ustr + total, buf, sizeof(buf), &n);
		if (error && error != ENAMETOOLONG)
			return EIMBA;
		if (error == ENAMETOOLONG)
			n = sizeof(buf);
		else
			n--;			/* the NUL */
		if (n > 0) {
			long r = tos_conwrite(1, (const uint8_t *)buf, n, true);
			if (r < 0)
				return r;
		}
		total += (long)n;
		if (!error)
			return total;
	}
}

/* Cconrs: a line edited by the terminal (canonical mode, echo), into buf[2..], its length in buf[1] */
static long tos_cconrs(long ubuf)
{
	struct termios saved, t;
	uint8_t max, line[256], cnt;
	bool tty;
	ssize_t got;
	size_t n = 0;

	if (tos_copyin(&max, ubuf, 1))
		return EIMBA;
	tty = tcgetattr(0, &saved) == 0;
	if (tty) {
		t = saved;
		t.c_lflag |= ICANON | ECHO | ISIG;
		tcsetattr(0, TCSADRAIN, &t);
		got = read(0, line, (size_t)max + 1 < sizeof(line) ? (size_t)max + 1 : sizeof(line));
		int error = got < 0 ? errno : 0;
		tcsetattr(0, TCSADRAIN, &saved);
		if (got < 0)
			return tos_err(error);
		n = (size_t)got;
	} else {
		while (n < max && n < sizeof(line)) {
			if ((got = read(0, line + n, 1)) <= 0)
				break;
			if (line[n] == '\n')
				break;
			n++;
		}
	}
	while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
		n--;
	if (n > max)
		n = max;
	cnt = (uint8_t)n;
	if (tos_copyout(ubuf + 1, &cnt, 1) || (n && tos_copyout(ubuf + 2, line, n)))
		return EIMBA;
	return (long)n;
}

/* characters waiting on the console: -1 yes, 0 no */
static long tos_constat(int fd)
{
	int avail = 0;

	if (TP->tp_nconin > 0)
		return -1;
	if (ioctl(fd, FIONREAD, &avail) == 0 && avail > 0)
		return -1;
	return 0;
}

/* GEMDOS's character calls */
long tos_con(const long *a)
{
	uint8_t c = (uint8_t)a[1];

	switch (a[0]) {
	case 0x01:			/* Cconin: a key, echoed */
		return tos_getkey(0, K_ECHO | K_SIG);
	case 0x02:			/* Cconout(c) */
		return tos_conwrite(1, &c, 1, true);
	case 0x03:			/* Cauxin */
		return tos_getkey(2, 0);
	case 0x04:			/* Cauxout(c) */
		return tos_conwrite(2, &c, 1, false);
	case 0x05:			/* Cprnout(c): the printer comes with printing (X9) */
		return 0;
	case 0x06:			/* Crawio(w): 0xff reads without waiting, else writes */
		if ((a[1] & 0xff) == 0xff)
			return tos_getkey(0, K_NOWAIT);
		return tos_conwrite(1, &c, 1, true);
	case 0x07:			/* Crawcin */
		return tos_getkey(0, 0);
	case 0x08:			/* Cnecin */
		return tos_getkey(0, K_SIG);
	case 0x09:			/* Cconws(s) */
		return tos_cconws(a[1]);
	case 0x0a:			/* Cconrs(buf) */
		return tos_cconrs(a[1]);
	case 0x0b:			/* Cconis */
		return tos_constat(0);
	case 0x10:			/* Cconos */
	case 0x13:			/* Cauxos */
		return -1;
	case 0x11:			/* Cprnos */
		return 0;
	case 0x12:			/* Cauxis */
		return tos_constat(2);
	}
	return EINVFN;
}

/* The BIOS's character devices: 2 the console (5 its raw output), 1 AUX.  fn is 1 Bconstat,
 * 2 Bconin, 3 Bconout, 8 Bcostat. */
long tos_conbios(int fn, int dev, int ch)
{
	uint8_t c = (uint8_t)ch;
	int in = dev == 1 ? 2 : 0, out = dev == 1 ? 2 : 1;

	if (dev != 1 && dev != 2 && dev != 5)
		return fn == 2 ? 0 : fn == 3 ? EUNDEV : 0;
	switch (fn) {
	case 1:
		return tos_constat(in);
	case 2:
		return tos_getkey(in, 0);
	case 3:
		return tos_conwrite(out, &c, 1, dev == 2);
	case 8:
		return -1;
	}
	return EINVFN;
}
