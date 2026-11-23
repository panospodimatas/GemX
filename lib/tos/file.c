/* file.c - GEMDOS's file and folder calls (X3; the NetBSD edition's sys/tos/tos_file.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A GEMDOS handle is the process's Linux file descriptor: Fopen's are 6 or more (TOS's 0..5 are
 * its standard handles), 0, 1 and 2 are the console in, out and AUX (stdin, stdout and stderr,
 * as FreeMiNT has them), and -1 is the console (0 to read, 1 to write).  So a TOS program and
 * the Linux programs it starts share their files.  Each call takes its path through tos_path
 * (the path rules) and then makes Linux's own call: permissions and errors are Linux's.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

#include "tos.h"

/* ---- helpers --------------------------------------------------------------------------------------- */

/* a GEMDOS handle (a short) as a descriptor; -1 is the console */
static int tos_fd(long h, bool write)
{
	h = (short)h;
	if (h == -1)
		return write ? 1 : 0;
	return h < 0 ? -1 : (int)h;
}

/* a new descriptor moved to 6 or more, as TOS's handles are */
static long tos_handle6(int fd, bool cloexec)
{
	int nfd;

	if (fd >= 6)
		return fd;
	nfd = fcntl(fd, cloexec ? F_DUPFD_CLOEXEC : F_DUPFD, 6);
	int error = nfd < 0 ? errno : 0;
	close(fd);
	return error ? tos_err(error) : nfd;
}

/* TOS's attribute of a file */
static int tos_attrib(const struct stat *sb, const char *name)
{
	int a = 0;

	if (S_ISDIR(sb->st_mode))
		a |= FA_DIR;
	if ((sb->st_mode & S_IWUSR) == 0)
		a |= FA_RDONLY;
	if (name != NULL && name[0] == '.' && strcmp(name, ".") != 0 && strcmp(name, "..") != 0)
		a |= FA_HIDDEN;
	return a;
}

static const char *tos_basename(const char *path)
{
	const char *s = strrchr(path, '/');

	return s != NULL ? s + 1 : path;
}

/* open a resolved path with Linux's flags; the descriptor, 6 or more */
static long tos_open(const char *path, int flags, mode_t mode)
{
	int fd = open(path, flags, mode);

	if (fd < 0)
		return errno == EISDIR ? EACCDN : tos_err(errno);
	return tos_handle6(fd, (flags & O_CLOEXEC) != 0);
}

/* Linux's answer to a call that returns -1 and sets errno */
static long tos_sys(int r)
{
	return r < 0 ? tos_err(errno) : 0;
}

/* ---- Fopen, Fcreate, Fread, Fwrite, Fseek ------------------------------------------------------------ */

/* Fopen's mode: TOS's access in the low bits, FreeMiNT's flags above */
#define TO_APPEND	0x08
#define TO_NOINHERIT	0x80
#define TO_NDELAY	0x100
#define TO_CREAT	0x200
#define TO_TRUNC	0x400
#define TO_EXCL		0x800

static long tos_fopen(long upath, int mode)
{
	static const int acc[4] = { O_RDONLY, O_WRONLY, O_RDWR, O_RDWR };
	char path[PATH_MAX];
	int flags = acc[mode & 3];
	long r;

	if (mode & TO_APPEND)
		flags |= O_APPEND;
	if (mode & TO_NOINHERIT)
		flags |= O_CLOEXEC;
	if (mode & TO_NDELAY)
		flags |= O_NONBLOCK;
	if (mode & TO_CREAT)
		flags |= O_CREAT;
	if (mode & TO_TRUNC)
		flags |= O_TRUNC;
	if (mode & TO_EXCL)
		flags |= O_EXCL;
	r = tos_path(upath, (flags & O_EXCL) ? TOS_NEW : (flags & O_CREAT) ? TOS_CREATE : TOS_EXISTS, path);
	return r == 0 ? tos_open(path, flags, 0666) : r;
}

static long tos_fcreate(long upath, int attr)
{
	char path[PATH_MAX];
	long r;

	if (attr & (FA_LABEL | FA_DIR))
		return EACCDN;			/* no volume labels; folders are Dcreate's */
	r = tos_path(upath, TOS_CREATE, path);
	if (r == 0 && strncmp(path, "/run/pipe/", 10) == 0 && tos_lookup(path, NULL, true) == ENOENT) {
		if (mkfifo(path, 0600))		/* PIPE:name, a FIFO */
			return tos_err(errno);
		return tos_open(path, O_RDWR, 0);
	}
	return r == 0 ? tos_open(path, O_RDWR | O_CREAT | O_TRUNC, (attr & FA_RDONLY) ? 0444 : 0666) : r;
}

static long tos_rw(long h, long n, long buf, bool write)
{
	int fd = tos_fd(h, write);
	ssize_t got;

	if (fd < 0)
		return EIHNDL;
	if (n < 0)
		return ERANGE_TOS;
	got = write ? (ssize_t)syscall(SYS_write, fd, (const void *)buf, (size_t)n)
		    : (ssize_t)syscall(SYS_read, fd, (void *)buf, (size_t)n);
	if (got < 0)
		return errno == EBADF ? EIHNDL : errno == EFAULT ? EIMBA : tos_err(errno);
	return got;
}

static long tos_fseek(long off, long h, int mode)
{
	int fd = tos_fd(h, false);
	off_t r;

	if (fd < 0)
		return EIHNDL;
	if (mode < 0 || mode > 2)
		return ERANGE_TOS;
	r = lseek(fd, off, mode);		/* SEEK_SET, SEEK_CUR, SEEK_END: TOS's 0, 1, 2 */
	if (r < 0)
		return errno == EINVAL ? ERANGE_TOS : errno == EBADF ? EIHNDL : tos_err(errno);
	return (long)r;
}

/* ---- Fdelete, Frename, Fattrib, Fdatime, Fxattr ------------------------------------------------------- */

static long tos_fdelete(long upath)
{
	char path[PATH_MAX];
	struct stat sb;
	long r = tos_path(upath, TOS_EXISTS, path);

	if (r == 0 && tos_lookup(path, &sb, false) == 0 && S_ISDIR(sb.st_mode))
		return EACCDN;			/* a folder: Ddelete's */
	return r == 0 ? tos_sys(unlink(path)) : r;
}

static long tos_frename(long uold, long unew)
{
	char old[PATH_MAX], new[PATH_MAX];
	struct stat so, sn;
	long r;

	r = tos_path(uold, TOS_EXISTS, old);
	if (r == 0)
		r = tos_path(unew, TOS_CREATE, new);
	/* the new name must be free, in any case; the same file in another case is a rename */
	if (r == 0 && tos_lookup(new, &sn, false) == 0) {
		if (tos_lookup(old, &so, false) != 0 || so.st_dev != sn.st_dev || so.st_ino != sn.st_ino)
			return EACCDN;
		if ((r = tos_pathname(unew, new)) != 0)
			return r;
		/* the same file: a change of case, to the name as written, in old's folder */
		const char *b = tos_basename(new);
		char *slash = strrchr(old, '/');
		size_t dlen = slash != NULL ? (size_t)(slash - old) + 1 : 0;
		char tmp[PATH_MAX];

		memmove(new + dlen, b, strlen(b) + 1);
		memcpy(new, old, dlen);
		if (strcmp(old, new) == 0)
			return 0;
		/* a folding folder sees one file and Linux's rename does nothing: by a name of its own */
		snprintf(tmp, sizeof(tmp), "%.*s.gemx-rename-%d", (int)dlen, old, (int)getpid());
		if (rename(old, tmp))
			return tos_err(errno);
		if (rename(tmp, new)) {
			int e = errno;
			rename(tmp, old);
			return tos_err(e);
		}
		return 0;
	}
	if (r == 0 && strcmp(old, new) == 0)
		return 0;
	return r == 0 ? tos_sys(rename(old, new)) : r;
}

static long tos_fattrib(long upath, int wflag, int attr)
{
	char path[PATH_MAX];
	struct stat sb;
	long r;
	int error;

	r = tos_path(upath, TOS_EXISTS, path);
	if (r == 0 && (error = tos_lookup(path, &sb, true)) != 0)
		r = tos_err(error);
	if (r == 0) {
		r = tos_attrib(&sb, tos_basename(path));
		if (wflag) {
			mode_t m = sb.st_mode & 07777;

			m = (attr & FA_RDONLY) ? m & ~0222 : m | S_IWUSR;
			if (m != (sb.st_mode & 07777)) {
				long e = tos_sys(chmod(path, m));
				r = e < 0 ? e : (r & ~FA_RDONLY) | (attr & FA_RDONLY);
			}
		}
	}
	return r;
}

static long tos_fdatime(long utime, long h, int wflag)
{
	uint16_t td[2];
	struct stat sb;
	int fd = tos_fd(h, false);

	if (fd < 0)
		return EIHNDL;
	if (!wflag) {
		if (fstat(fd, &sb))
			return errno == EBADF ? EIHNDL : tos_err(errno);
		tos_dostime(sb.st_mtime, &td[0], &td[1]);
		return tos_copyout(utime, td, sizeof(td)) ? EIMBA : 0;
	}
	struct timespec ts[2];

	if (tos_copyin(td, utime, sizeof(td)))
		return EIMBA;
	ts[0].tv_sec = ts[1].tv_sec = tos_unixtime(td[0], td[1]);
	ts[0].tv_nsec = ts[1].tv_nsec = 0;
	if (futimens(fd, ts))
		return errno == EBADF ? EIHNDL : tos_err(errno);
	return 0;
}

/* FreeMiNT's XATTR (the bare-metal edition's mintbind.h) */
struct tos_xattr {
	uint16_t mode;
	int32_t index;
	uint16_t dev, rdev, nlink, uid, gid;
	int32_t size, blksize, nblocks;
	uint16_t mtime, mdate, atime, adate, ctime, cdate;
	uint16_t attr, reserved2;
	int32_t reserved3[2];
} __attribute__((packed));

static void tos_xattr(const struct stat *sb, const char *name, struct tos_xattr *x)
{
	uint16_t type, t[6];

	memset(x, 0, sizeof(*x));
	switch (sb->st_mode & S_IFMT) {		/* FreeMiNT's file types */
	case S_IFDIR:	type = 0x4000; break;
	case S_IFREG:	type = 0x8000; break;
	case S_IFCHR:	type = 0x2000; break;
	case S_IFBLK:	type = 0x6000; break;
	case S_IFIFO:	type = 0xa000; break;
	case S_IFLNK:	type = 0xe000; break;
	default:	type = 0x2000; break;
	}
	x->mode = type | (sb->st_mode & 07777);
	x->index = (int32_t)sb->st_ino;
	x->dev = (uint16_t)sb->st_dev;
	x->rdev = (uint16_t)sb->st_rdev;
	x->nlink = (uint16_t)sb->st_nlink;
	x->uid = (uint16_t)sb->st_uid;
	x->gid = (uint16_t)sb->st_gid;
	x->size = sb->st_size > 0x7fffffff ? 0x7fffffff : (int32_t)sb->st_size;
	x->blksize = (int32_t)sb->st_blksize;
	x->nblocks = sb->st_blksize ? (int32_t)((sb->st_blocks * 512 + sb->st_blksize - 1) / sb->st_blksize) : 0;
	tos_dostime(sb->st_mtime, &t[0], &t[1]);	/* through locals: the XATTR's words are not aligned */
	tos_dostime(sb->st_atime, &t[2], &t[3]);
	tos_dostime(sb->st_ctime, &t[4], &t[5]);
	x->mtime = t[0], x->mdate = t[1], x->atime = t[2];
	x->adate = t[3], x->ctime = t[4], x->cdate = t[5];
	x->attr = (uint16_t)tos_attrib(sb, name);
}

static long tos_fxattr(int flag, long upath, long ux)
{
	char path[PATH_MAX];
	struct tos_xattr x;
	struct stat sb;
	long r;
	int error;

	r = tos_path(upath, TOS_EXISTS, path);
	if (r == 0 && (error = tos_lookup(path, &sb, flag == 0)) != 0)
		r = tos_err(error);
	if (r == 0) {
		tos_xattr(&sb, tos_basename(path), &x);
		r = tos_copyout(ux, &x, sizeof(x)) ? EIMBA : 0;
	}
	return r;
}

/* ---- Fdup, Fforce -------------------------------------------------------------------------------------- */

static long tos_fdup(long h)
{
	int fd = tos_fd(h, true), r;

	if (fd < 0 || fd > 5)
		return EIHNDL;			/* TOS duplicates a standard handle */
	r = fcntl(fd, F_DUPFD, 6);
	return r < 0 ? (errno == EBADF ? EIHNDL : tos_err(errno)) : r;
}

static long tos_fforce(long std, long h)
{
	int to = tos_fd(std, true), from = tos_fd(h, true);

	if (to < 0 || from < 0)
		return EIHNDL;
	if (dup2(from, to) < 0)
		return errno == EBADF ? EIHNDL : tos_err(errno);
	return 0;
}

/* ---- Fsfirst, Fsnext ------------------------------------------------------------------------------------ */

struct tos_find {
	struct tos_search *s;
	struct tos_dta dta;
	bool found;
};

/* the DTA for one name of the folder, if it matches the search */
static bool tos_find_fill(struct tos_find *f, const char *name, size_t len)
{
	struct tos_search *s = f->s;
	char path[PATH_MAX];
	struct stat sb;
	int attr, error;

	if (len >= DTA_NAME || len > NAME_MAX)
		return false;			/* longer than a DTA holds: Dxreaddir gives it */
	if ((len == 1 && name[0] == '.') || (len == 2 && name[0] == '.' && name[1] == '.'))
		if (!(s->s_attr & FA_DIR) || strcmp(s->s_dir, "/") == 0)
			return false;
	if (!tos_glob(s->s_pat, name, len))
		return false;
	if (snprintf(path, sizeof(path), "%s%s%.*s", s->s_dir, s->s_dir[0] && s->s_dir[strlen(s->s_dir) - 1] != '/' ? "/" : "",
		     (int)len, name) >= (int)sizeof(path))
		return false;
	error = tos_lookup(path, &sb, true);
	if (error)				/* a link to nothing: the link itself */
		error = tos_lookup(path, &sb, false);
	if (error)
		return false;
	memset(&f->dta, 0, sizeof(f->dta));
	memcpy(f->dta.d_name, name, len);
	f->dta.d_name[len] = 0;
	attr = tos_attrib(&sb, f->dta.d_name);
	/* TOS's rule: plain files always; folders, hidden and system files only when asked for */
	if (attr & (FA_HIDDEN | FA_SYSTEM | FA_DIR) & ~s->s_attr)
		return false;
	f->dta.d_attrib = (uint8_t)attr;
	tos_dostime(sb.st_mtime, &f->dta.d_time, &f->dta.d_date);
	f->dta.d_length = sb.st_size > 0xffffffffLL ? 0xffffffffU : (uint32_t)sb.st_size;
	return true;
}

static int tos_find_each(void *arg, const char *name, size_t len)
{
	struct tos_find *f = arg;

	f->found = tos_find_fill(f, name, len);
	return f->found;
}

static long tos_find_next(struct tos_search *s, long notfound)
{
	struct tos_find f;

	memset(&f, 0, sizeof(f));
	f.s = s;
	int error;

	if (s->s_done || s->s_off < 0)
		return notfound;
	error = tos_dir_each(s->s_dir, &s->s_off, tos_find_each, &f);
	if (error)
		return error == ENOENT || error == ENOTDIR ? EPTHNF : tos_err(error);
	if (!f.found) {
		s->s_done = true;
		return notfound;
	}
	return tos_copyout((long)s->s_dta, &f.dta, offsetof(struct tos_dta, d_name) + strlen(f.dta.d_name) + 1) ? EIMBA : 0;
}

/* the search kept for a DTA: the one it already has, a free one, or the oldest */
static struct tos_search *tos_search_for(uintptr_t dta, bool make)
{
	struct tos_search *s, *best = NULL;

	for (int i = 0; i < TOS_NSEARCH; i++) {
		s = &TP->tp_search[i];
		if (s->s_dta == dta && s->s_dir[0])
			return s;
		if (make && (best == NULL || !s->s_dir[0] || (best->s_dir[0] && s->s_used < best->s_used)))
			best = s;
	}
	return best;
}

static long tos_fsfirst(long upath, int attr)
{
	struct tos_search *s;
	char path[PATH_MAX], pat[NAME_MAX + 1], *slash;
	bool exact;
	long r;

	if (TP->tp_dta == 0)
		return EIMBA;
	if ((attr & ~(FA_RDONLY | FA_CHANGED)) == FA_LABEL)
		return EFILNF;			/* volume labels: none */
	r = tos_pathname(upath, path);
	if (r == 1)
		r = EFILNF;			/* a device has no entries */
	/* the folder is resolved, the pattern kept as written: it is matched folded */
	slash = strrchr(path, '/');
	if (r == 0 && strlen(slash != NULL ? slash + 1 : path) > NAME_MAX)
		r = EFILNF;
	if (r == 0) {
		snprintf(pat, sizeof(pat), "%s", slash != NULL ? slash + 1 : path);
		if (slash != NULL)
			slash[slash == path ? 1 : 0] = 0;
		else
			path[0] = 0;
		if (path[0] && (r = tos_resolve(path, TOS_EXISTS)) == EFILNF)
			r = EPTHNF;
	}
	if (r == 0 && pat[0] == 0)
		strcpy(pat, "*");
	/* a name without wildcards follows the path rules: the exact name first */
	exact = r == 0 && strchr(pat, '*') == NULL && strchr(pat, '?') == NULL;
	if (exact) {
		char full[PATH_MAX];

		snprintf(full, sizeof(full), "%s%s%s", path, path[0] && path[strlen(path) - 1] != '/' ? "/" : "", pat);
		r = tos_resolve(full, TOS_EXISTS);
		if (r == 0) {
			/* the name as stored: on a folding volume the kernel found it, so its folder says how */
			struct stat want;
			DIR *d = tos_lookup(full, &want, false) == 0 ? opendir(path[0] ? path : ".") : NULL;
			struct dirent *e;

			snprintf(pat, sizeof(pat), "%s", tos_basename(full));
			while (d && (e = readdir(d)))
				if (e->d_ino == want.st_ino && tos_name_eq(e->d_name, strlen(e->d_name), pat, strlen(pat))) {
					snprintf(pat, sizeof(pat), "%s", e->d_name);
					break;
				}
			if (d)
				closedir(d);
		} else if (r == EPTHNF) {
			r = EFILNF;
		}
	}
	if (r != 0)
		return r;
	pthread_mutex_lock(&TP->tp_lock);
	s = tos_search_for(TP->tp_dta, true);
	s->s_dta = TP->tp_dta;
	s->s_used = ++TP->tp_tick;
	s->s_attr = attr;
	s->s_off = 0;
	s->s_done = false;
	snprintf(s->s_dir, sizeof(s->s_dir), "%s", path[0] ? path : ".");
	snprintf(s->s_pat, sizeof(s->s_pat), "%s", pat);
	pthread_mutex_unlock(&TP->tp_lock);
	r = tos_find_next(s, EFILNF);
	if (exact)
		s->s_done = true;		/* one name: Fsnext has no more */
	return r;
}

static long tos_fsnext(void)
{
	struct tos_search *s;

	pthread_mutex_lock(&TP->tp_lock);
	s = tos_search_for(TP->tp_dta, false);
	if (s != NULL)
		s->s_used = ++TP->tp_tick;
	pthread_mutex_unlock(&TP->tp_lock);
	if (s == NULL)
		return ENMFIL;
	return tos_find_next(s, ENMFIL);
}

/* ---- folders ---------------------------------------------------------------------------------------------- */

static long tos_dpath(long upath, int which)
{
	char path[PATH_MAX];
	long r;

	switch (which) {
	case 'm':			/* Dcreate */
		r = tos_path(upath, TOS_NEW, path);
		return r == 0 ? tos_sys(mkdir(path, 0777)) : r;
	case 'r':			/* Ddelete */
		r = tos_path(upath, TOS_EXISTS, path);
		if (r == EFILNF)
			r = EPTHNF;
		return r == 0 ? tos_sys(rmdir(path)) : r;
	default:			/* Dsetpath */
		r = tos_path(upath, TOS_EXISTS, path);
		if (r == EFILNF)
			r = EPTHNF;
		if (r == 0)
			r = tos_sys(chdir(path));
		return r == EFILNF ? EPTHNF : r;
	}
}

/* Dgetpath(buf, drive) and Dgetcwd(buf, drive, size): the folder the process is in */
static long tos_dgetcwd(long ubuf, int drive, long size)
{
	char path[PATH_MAX];
	size_t len;

	if (drive != 0 && drive != 1)
		return EDRIVE;
	if (!getcwd(path, sizeof(path)))
		return tos_err(errno);
	len = strlen(path) + 1;
	if (size >= 0 && (long)len > size)
		return ERANGE_TOS;
	return tos_copyout(ubuf, path, len) ? EIMBA : 0;
}

/* Dfree(buf, drive): the volume of the current folder, in four longs */
static long tos_dfree(long ubuf, int drive)
{
	struct statvfs sv;
	long info[4];

	if (drive < 0 || drive > 1)
		return EDRIVE;
	if (statvfs(".", &sv))
		return tos_err(errno);
	info[0] = (long)sv.f_bavail;		/* free clusters */
	info[1] = (long)sv.f_blocks;		/* clusters */
	info[2] = (long)sv.f_frsize;		/* bytes in a sector */
	info[3] = 1;				/* sectors in a cluster */
	return tos_copyout(ubuf, info, sizeof(info)) ? EIMBA : 0;
}

/* ---- Dopendir, Dreaddir, Dxreaddir, Drewinddir, Dclosedir (FreeMiNT's) ---------------------------------- */

#define TOS_DIRH_COMPAT	0x10000			/* Dopendir's flag 1, in the handle */

struct linux_dirent64 {
	uint64_t d_ino;
	int64_t d_off;
	unsigned short d_reclen;
	unsigned char d_type;
	char d_name[];
};

/* the next entry of an open folder (getdents64, one entry at a time: the descriptor's offset
 * moves past it alone): its name and index; 1 found, 0 the end, < 0 an error */
static long tos_readdir_fd(int fd, char *name, uint32_t *ino)
{
	char buf[1024];
	struct stat sb;

	if (fstat(fd, &sb))
		return EIHNDL;
	if (!S_ISDIR(sb.st_mode))
		return EIHNDL;
	off_t at = lseek(fd, 0, SEEK_CUR);
	long n = syscall(SYS_getdents64, fd, buf, sizeof(buf));

	if (n < 0)
		return errno == EBADF ? EIHNDL : tos_err(errno);
	if (n == 0)
		return 0;
	struct linux_dirent64 *d = (struct linux_dirent64 *)buf;

	if (d->d_reclen < n)			/* more than one read: the next call starts after this one */
		lseek(fd, d->d_off, SEEK_SET);
	(void)at;
	snprintf(name, NAME_MAX + 1, "%s", d->d_name);
	*ino = (uint32_t)d->d_ino;
	return 1;
}

static long tos_dreaddir(int len, long dirh, long ubuf, long ux, long uxret)
{
	int fd = (int)(dirh & 0xffff);
	bool compat = (dirh & TOS_DIRH_COMPAT) != 0;
	char name[NAME_MAX + 1];
	uint32_t ino;
	size_t n;
	long r = tos_readdir_fd(fd, name, &ino);

	if (r == 0)
		r = ENMFIL;
	if (r == 1) {
		n = strlen(name) + 1;
		r = 0;
		if (compat) {
			if ((long)n > len)
				r = ERANGE_TOS;
			else if (tos_copyout(ubuf, name, n))
				r = EIMBA;
		} else {
			if ((long)n + 4 > len)
				r = ERANGE_TOS;
			else if (tos_copyout(ubuf, &ino, 4) || tos_copyout(ubuf + 4, name, n))
				r = EIMBA;
		}
	}
	if (r == 0 && ux != 0) {		/* Dxreaddir: the entry's XATTR too; a link to nothing as itself */
		struct tos_xattr x;
		struct stat sb;
		long xr = 0;

		if (fstatat(fd, name, &sb, 0) && fstatat(fd, name, &sb, AT_SYMLINK_NOFOLLOW))
			xr = tos_err(errno);
		else {
			tos_xattr(&sb, name, &x);
			if (tos_copyout(ux, &x, sizeof(x)))
				r = EIMBA;
		}
		if (r == 0 && uxret != 0 && tos_copyout(uxret, &xr, sizeof(xr)))
			r = EIMBA;
	}
	return r;
}

static long tos_dopendir(long upath, int flag)
{
	char path[PATH_MAX];
	long r = tos_path(upath, TOS_EXISTS, path);

	if (r == EFILNF)
		r = EPTHNF;
	if (r == 0)
		r = tos_open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC, 0);
	if (r == EFILNF || r == -25)
		r = EPTHNF;
	if (r >= 0 && (flag & 1))
		r |= TOS_DIRH_COMPAT;
	return r;
}

/* ---- Fselect, Fcntl, Finstat, Foutstat (FreeMiNT's) ---------------------------------------------------- */

/*
 * Fselect(timeout, rfds, wfds, xfds): which of the handles in the masks (longs, a bit a handle,
 * 0..63; 0..31 where a long is 32 bits) may be read, written, or have an exception, Linux's select(2) on them; timeout in
 * milliseconds, 0 for none (it waits until one may).  The masks are rewritten, the answer is how
 * many bits are left.  No masks at all: a sleep of timeout ms (GEM's tick).
 */
static long tos_fselect(unsigned timeout, long urd, long uwr, long uex)
{
	const long um[3] = { urd, uwr, uex };
	unsigned long mask[3] = { 0, 0, 0 };
	enum { NH = 8 * sizeof(long) };
	fd_set sets[3];
	struct timeval tv;
	int n;

	for (int i = 0; i < 3; i++)
		if (um[i] != 0 && tos_copyin(&mask[i], um[i], sizeof(mask[i])))
			return EIMBA;
	if (timeout == 0 && !um[0] && !um[1] && !um[2])
		return 0;				/* nothing to wait for, for ever */
	for (int i = 0; i < 3; i++) {
		FD_ZERO(&sets[i]);
		for (int fd = 0; fd < NH; fd++)
			if (mask[i] & (1UL << fd))
				FD_SET(fd, &sets[i]);
	}
	tv.tv_sec = timeout / 1000;
	tv.tv_usec = (timeout % 1000) * 1000;
	n = select(NH, um[0] ? &sets[0] : NULL, um[1] ? &sets[1] : NULL, um[2] ? &sets[2] : NULL, timeout ? &tv : NULL);
	if (n < 0)
		return errno == EBADF ? EIHNDL : tos_err(errno);
	for (int i = 0; i < 3; i++) {
		mask[i] = 0;
		for (int fd = 0; fd < NH; fd++)
			if (um[i] && FD_ISSET(fd, &sets[i]))
				mask[i] |= 1UL << fd;
		if (um[i] != 0 && tos_copyout(um[i], &mask[i], sizeof(mask[i])))
			return EIMBA;
	}
	return n;
}

/* FreeMiNT's Fopen flags and Linux's, for F_GETFL and F_SETFL */
static int tos_flags_in(long m)
{
	return (int)(m & 3) | ((m & TO_APPEND) ? O_APPEND : 0) | ((m & (TO_NDELAY | O_NONBLOCK)) ? O_NONBLOCK : 0);
}

static long tos_flags_out(int f)
{
	return (f & O_ACCMODE) | ((f & O_APPEND) ? TO_APPEND : 0) | ((f & O_NONBLOCK) ? TO_NDELAY : 0);
}

#define TF_FIONREAD	(('F' << 8) | 1)
#define TF_FIONWRITE	(('F' << 8) | 2)
#define TF_TIOCGWINSZ	(('T' << 8) | 11)

/* the bytes left to read on fd: a file's from its offset, else FIONREAD's */
static int tos_avail(int fd, int *n)
{
	struct stat sb;

	if (fstat(fd, &sb))
		return errno;
	if (S_ISREG(sb.st_mode)) {
		off_t at = lseek(fd, 0, SEEK_CUR);
		*n = at < 0 || at > sb.st_size ? 0 : (int)(sb.st_size - at);
		return 0;
	}
	return ioctl(fd, FIONREAD, n) ? errno : 0;
}

static long tos_fcntl(long h, long arg, int cmd)
{
	int fd = tos_fd(h, false), r, n = 0;
	long v;

	if (fd < 0)
		return EIHNDL;
	/* Linux's codes too, for a program that has <sys/ioctl.h> as well as <mintbind.h> */
	if ((unsigned)cmd == FIONREAD)
		cmd = TF_FIONREAD;
	else if ((unsigned)cmd == TIOCGWINSZ)
		cmd = TF_TIOCGWINSZ;
	switch (cmd) {
	case 0:				/* F_DUPFD(arg: the lowest) */
	case 1:				/* F_GETFD */
	case 2:				/* F_SETFD(arg: FD_CLOEXEC) */
		r = fcntl(fd, cmd, (int)arg);	/* FreeMiNT's numbers are Linux's */
		return r < 0 ? (errno == EBADF ? EIHNDL : tos_err(errno)) : r;
	case 3:				/* F_GETFL */
	case 4:				/* F_SETFL(arg) */
		r = cmd == 3 ? fcntl(fd, F_GETFL) : fcntl(fd, F_SETFL, tos_flags_in(arg));
		if (r < 0)
			return errno == EBADF ? EIHNDL : tos_err(errno);
		return cmd == 3 ? tos_flags_out(r) : 0;
	case TF_FIONREAD:		/* the bytes that may be read, into *arg (a long) */
	case TF_FIONWRITE: {		/* the bytes that may be written */
		int error = cmd == TF_FIONREAD ? tos_avail(fd, &n) : (fcntl(fd, F_GETFL) < 0 ? errno : 0);

		if (error)
			return error == EBADF ? EIHNDL : tos_err(error);
		v = cmd == TF_FIONREAD ? n : 0x7fffffffL;	/* writing: no queue to tell of */
		return tos_copyout(arg, &v, sizeof(v)) ? EIMBA : 0;
	}
	case TF_TIOCGWINSZ: {		/* a terminal's size, a struct winsize */
		struct winsize ws;

		if (ioctl(fd, TIOCGWINSZ, &ws))
			return errno == EBADF ? EIHNDL : tos_err(errno);
		return tos_copyout(arg, &ws, sizeof(ws)) ? EIMBA : 0;
	}
	}
	return EINVFN;
}

static long tos_finstat(long h)
{
	int fd = tos_fd(h, false), n = 0;

	if (fd < 0 || fcntl(fd, F_GETFD) < 0)
		return EIHNDL;
	return tos_avail(fd, &n) ? 0 : n;
}

/* ---- the calls ------------------------------------------------------------------------------------------- */

long tos_file(const long *a)
{
	switch (a[0]) {
	case 0x0e:			/* Dsetdrv(drive): one drive, A: */
		return 1;
	case 0x19:			/* Dgetdrv */
		return 0;
	case 0x1a:			/* Fsetdta(dta) */
		TP->tp_dta = (uintptr_t)a[1];
		return 0;
	case 0x2f:			/* Fgetdta */
		return (long)TP->tp_dta;
	case 0x36:			/* Dfree(buf, drive) */
		return tos_dfree(a[1], (short)a[2]);
	case 0x39:			/* Dcreate(path) */
		return tos_dpath(a[1], 'm');
	case 0x3a:			/* Ddelete(path) */
		return tos_dpath(a[1], 'r');
	case 0x3b:			/* Dsetpath(path) */
		return tos_dpath(a[1], 'c');
	case 0x3c:			/* Fcreate(path, attr) */
		return tos_fcreate(a[1], (short)a[2]);
	case 0x3d:			/* Fopen(path, mode) */
		return tos_fopen(a[1], (unsigned short)a[2]);
	case 0x3e:			/* Fclose(h) */
		if ((short)a[1] < 0)
			return 0;		/* a device handle: nothing to close */
		return close(tos_fd(a[1], true)) ? (errno == EBADF ? EIHNDL : tos_err(errno)) : 0;
	case 0x3f:			/* Fread(h, n, buf) */
		return tos_rw(a[1], a[2], a[3], false);
	case 0x40:			/* Fwrite(h, n, buf) */
		return tos_rw(a[1], a[2], a[3], true);
	case 0x41:			/* Fdelete(path) */
		return tos_fdelete(a[1]);
	case 0x42:			/* Fseek(offset, h, mode) */
		return tos_fseek(a[1], a[2], (short)a[3]);
	case 0x43:			/* Fattrib(path, wflag, attr) */
		return tos_fattrib(a[1], (short)a[2], (short)a[3]);
	case 0x45:			/* Fdup(h) */
		return tos_fdup(a[1]);
	case 0x46:			/* Fforce(std, h) */
		return tos_fforce(a[1], a[2]);
	case 0x47:			/* Dgetpath(buf, drive) */
		return tos_dgetcwd(a[1], (short)a[2], -1);
	case 0x4e:			/* Fsfirst(path, attr) */
		return tos_fsfirst(a[1], (short)a[2]);
	case 0x4f:			/* Fsnext */
		return tos_fsnext();
	case 0x56:			/* Frename(0, old, new) */
		return tos_frename(a[2], a[3]);
	case 0x57:			/* Fdatime(timeptr, h, wflag) */
		return tos_fdatime(a[1], a[2], (short)a[3]);
	case 0x104:			/* Fcntl(h, arg, cmd) */
		return tos_fcntl(a[1], a[2], (int)a[3]);
	case 0x105:			/* Finstat(h) */
		return tos_finstat(a[1]);
	case 0x106:			/* Foutstat(h): ready */
		return tos_fd(a[1], true) < 0 ? EIHNDL : 1;
	case 0x11d:			/* Fselect(timeout, rfds, wfds, xfds) */
		return tos_fselect((unsigned short)a[1], a[2], a[3], a[4]);
	case 0x128:			/* Dopendir(path, flag) */
		return tos_dopendir(a[1], (short)a[2]);
	case 0x129:			/* Dreaddir(len, dirh, buf) */
		return tos_dreaddir((short)a[1], a[2], a[3], 0, 0);
	case 0x12a:			/* Drewinddir(dirh) */
		return lseek((int)(a[1] & 0xffff), 0, SEEK_SET) < 0 ? EIHNDL : 0;
	case 0x12b:			/* Dclosedir(dirh) */
		return close((int)(a[1] & 0xffff)) ? EIHNDL : 0;
	case 0x12c:			/* Fxattr(flag, path, xattr) */
		return tos_fxattr((short)a[1], a[2], a[3]);
	case 0x13b:			/* Dgetcwd(buf, drive, size) */
		return tos_dgetcwd(a[1], (short)a[2], (short)a[3]);
	case 0x142:			/* Dxreaddir(len, dirh, buf, xattr, xret) */
		return tos_dreaddir((short)a[1], a[2], a[3], a[4], a[5]);
	case 0x124:			/* Dpathconf(path, n) (D27): names keep their case, compared without */
		switch ((short)a[2]) {
		case -1:		/* the highest n */
			return 7;
		case 2:			/* DP_PATHMAX */
			return PATH_MAX;
		case 3:			/* DP_NAMEMAX */
			return NAME_MAX;
		case 5:			/* DP_TRUNC: names too long are refused */
			return 0;
		case 6:			/* DP_CASE: insensitive, case kept */
			return 2;
		case 7:			/* DP_MODEATTR: full Unix modes */
			return 0x1ff | 0x3c00;
		}
		return EINVFN;
	}
	return EINVFN;
}
