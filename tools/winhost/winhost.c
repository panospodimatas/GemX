/* winhost.c - POSIX pieces the kernel build's host programs need on Windows (GemX)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked into every host program through HOSTLDFLAGS (tools/kernel.py), with
 * the headers in tools/winhost/include found through HOSTCFLAGS.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <errno.h>
#include <io.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdio.h>
#include "winhost.h"
#include <stdarg.h>
#include <err.h>
#include <sys/wait.h>
#include <sys/sendfile.h>

/* One view per mapping; munmap needs no length.  MapViewOfFile wants the
 * offset on the allocation granularity (64 KB), so the view starts lower
 * and the caller gets a pointer inside it. */
struct view {
	void *base;
	void *user;
	struct view *next;
};
static struct view *views;

void *mmap(void *addr, size_t len, int prot, int flags, int fd, long long off)
{
	SYSTEM_INFO si;
	HANDLE fh = INVALID_HANDLE_VALUE, mh;
	DWORD protect, access;
	unsigned long long start, end, gran;
	void *base;
	struct view *v;

	(void)addr;
	if (len == 0) {
		errno = EINVAL;
		return MAP_FAILED;
	}
	if (flags & MAP_ANONYMOUS) {
		base = VirtualAlloc(NULL, len, MEM_RESERVE | MEM_COMMIT,
				    (prot & PROT_WRITE) ? PAGE_READWRITE : PAGE_READONLY);
		if (!base) {
			errno = ENOMEM;
			return MAP_FAILED;
		}
		v = malloc(sizeof(*v));
		v->base = v->user = base;
		v->next = views;
		views = v;
		return base;
	}
	fh = (HANDLE)_get_osfhandle(fd);
	if (fh == INVALID_HANDLE_VALUE) {
		errno = EBADF;
		return MAP_FAILED;
	}
	if (prot & PROT_WRITE) {
		if (flags & MAP_PRIVATE) {
			protect = PAGE_WRITECOPY;
			access = FILE_MAP_COPY;
		} else {
			protect = PAGE_READWRITE;
			access = FILE_MAP_WRITE;
		}
	} else {
		protect = PAGE_READONLY;
		access = FILE_MAP_READ;
	}
	GetSystemInfo(&si);
	gran = si.dwAllocationGranularity;
	start = (unsigned long long)off & ~(gran - 1);
	end = (unsigned long long)off + len;
	mh = CreateFileMappingA(fh, NULL, protect, (DWORD)(end >> 32), (DWORD)end, NULL);
	if (!mh) {
		errno = EACCES;
		return MAP_FAILED;
	}
	base = MapViewOfFile(mh, access, (DWORD)(start >> 32), (DWORD)start, (SIZE_T)(end - start));
	CloseHandle(mh);
	if (!base) {
		errno = EACCES;
		return MAP_FAILED;
	}
	v = malloc(sizeof(*v));
	v->base = base;
	v->user = (char *)base + ((unsigned long long)off - start);
	v->next = views;
	views = v;
	return v->user;
}

int munmap(void *addr, size_t len)
{
	struct view **pp, *v;

	(void)len;
	for (pp = &views; (v = *pp); pp = &v->next) {
		if (v->user == addr) {
			MEMORY_BASIC_INFORMATION mi;

			*pp = v->next;
			VirtualQuery(v->base, &mi, sizeof(mi));
			if (mi.Type == MEM_MAPPED)
				UnmapViewOfFile(v->base);
			else
				VirtualFree(v->base, 0, MEM_RELEASE);
			free(v);
			return 0;
		}
	}
	errno = EINVAL;
	return -1;
}

int msync(void *addr, size_t len, int flags)
{
	(void)flags;
	return FlushViewOfFile(addr, len) ? 0 : -1;
}

ssize_t getdelim(char **lineptr, size_t *n, int delim, FILE *stream)
{
	size_t len = 0;
	int c;

	if (!*lineptr || *n == 0) {
		*n = 128;
		*lineptr = malloc(*n);
		if (!*lineptr)
			return -1;
	}
	while ((c = getc(stream)) != EOF) {
		if (len + 2 > *n) {
			char *p = realloc(*lineptr, *n * 2);

			if (!p)
				return -1;
			*lineptr = p;
			*n *= 2;
		}
		(*lineptr)[len++] = (char)c;
		if (c == delim)
			break;
	}
	if (len == 0)
		return -1;
	(*lineptr)[len] = '\0';
	return (ssize_t)len;
}

ssize_t getline(char **lineptr, size_t *n, FILE *stream)
{
	return getdelim(lineptr, n, '\n', stream);
}

char *realpath(const char *path, char *resolved)
{
	char *r = _fullpath(resolved, path, resolved ? 260 : 0);
	char *p;

	if (!r)
		return NULL;
	if (_access(r, 0) != 0) {
		if (!resolved)
			free(r);
		errno = ENOENT;
		return NULL;
	}
	for (p = r; *p; p++)
		if (*p == '\\')
			*p = '/';
	return r;
}

/* sh -c CMD, with CMD quoted for the Windows command line (CommandLineToArgvW rules) */
static char *sh_command_line(const char *cmd)
{
	size_t n = strlen(cmd);
	char *out = malloc(n * 2 + 32), *w = out;
	const char *p;

	w += sprintf(w, "sh -c \"");
	for (p = cmd; *p; p++) {
		size_t bs = 0;

		while (*p == '\\') {
			bs++;
			p++;
		}
		if (!*p) {
			while (bs--) { *w++ = '\\'; *w++ = '\\'; }
			break;
		}
		if (*p == '"') {
			while (bs--) { *w++ = '\\'; *w++ = '\\'; }
			*w++ = '\\';
			*w++ = '"';
		} else {
			while (bs--)
				*w++ = '\\';
			*w++ = *p;
		}
	}
	*w++ = '"';
	*w = '\0';
	return out;
}

static HANDLE spawn_sh(const char *cmd, HANDLE in, HANDLE out)
{
	STARTUPINFOA si;
	PROCESS_INFORMATION pi;
	char *line = sh_command_line(cmd);
	BOOL ok;

	memset(&si, 0, sizeof(si));
	si.cb = sizeof(si);
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = in;
	si.hStdOutput = out;
	si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	fflush(NULL);
	ok = CreateProcessA(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi);
	free(line);
	if (!ok)
		return NULL;
	CloseHandle(pi.hThread);
	return pi.hProcess;
}

struct child {
	FILE *f;
	HANDLE proc;
	struct child *next;
};
static struct child *children;

FILE *gemx_popen(const char *cmd, const char *mode)
{
	SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
	HANDLE rd, wr, proc;
	int reading = mode[0] == 'r', fd;
	struct child *c;
	FILE *f;

	if (!CreatePipe(&rd, &wr, &sa, 0))
		return NULL;
	/* our end must not be inherited */
	SetHandleInformation(reading ? rd : wr, HANDLE_FLAG_INHERIT, 0);
	if (reading)
		proc = spawn_sh(cmd, GetStdHandle(STD_INPUT_HANDLE), wr);
	else
		proc = spawn_sh(cmd, rd, GetStdHandle(STD_OUTPUT_HANDLE));
	CloseHandle(reading ? wr : rd);
	if (!proc) {
		CloseHandle(reading ? rd : wr);
		errno = ENOENT;
		return NULL;
	}
	fd = _open_osfhandle((intptr_t)(reading ? rd : wr), reading ? _O_RDONLY : 0);
	f = _fdopen(fd, reading ? "rb" : "wb");
	c = malloc(sizeof(*c));
	c->f = f;
	c->proc = proc;
	c->next = children;
	children = c;
	return f;
}

int gemx_pclose(FILE *f)
{
	struct child **pp, *c;
	DWORD code = 255;

	for (pp = &children; (c = *pp); pp = &c->next) {
		if (c->f == f) {
			*pp = c->next;
			fclose(f);
			WaitForSingleObject(c->proc, INFINITE);
			GetExitCodeProcess(c->proc, &code);
			CloseHandle(c->proc);
			free(c);
			return (int)(code << 8);	/* as a wait status */
		}
	}
	return -1;
}

int gemx_system(const char *cmd)
{
	HANDLE proc;
	DWORD code = 255;

	if (!cmd)
		return 1;
	proc = spawn_sh(cmd, GetStdHandle(STD_INPUT_HANDLE), GetStdHandle(STD_OUTPUT_HANDLE));
	if (!proc)
		return -1;
	WaitForSingleObject(proc, INFINITE);
	GetExitCodeProcess(proc, &code);
	CloseHandle(proc);
	return (int)(code << 8);
}

/* pread/pwrite through the file handle with an explicit offset; the file position
 * moves on Windows, which none of the callers rely on */
ssize_t pread(int fd, void *buf, size_t n, long long off)
{
	HANDLE h = (HANDLE)_get_osfhandle(fd);
	OVERLAPPED ov;
	DWORD got = 0;

	memset(&ov, 0, sizeof(ov));
	ov.Offset = (DWORD)off;
	ov.OffsetHigh = (DWORD)((unsigned long long)off >> 32);
	if (!ReadFile(h, buf, (DWORD)n, &got, &ov)) {
		if (GetLastError() == ERROR_HANDLE_EOF)
			return 0;
		errno = EIO;
		return -1;
	}
	return (ssize_t)got;
}

ssize_t pwrite(int fd, const void *buf, size_t n, long long off)
{
	HANDLE h = (HANDLE)_get_osfhandle(fd);
	OVERLAPPED ov;
	DWORD put = 0;

	memset(&ov, 0, sizeof(ov));
	ov.Offset = (DWORD)off;
	ov.OffsetHigh = (DWORD)((unsigned long long)off >> 32);
	if (!WriteFile(h, buf, (DWORD)n, &put, &ov)) {
		errno = EIO;
		return -1;
	}
	return (ssize_t)put;
}

static const char *progname(void)
{
	static char name[MAX_PATH];
	char *s;

	if (!name[0]) {
		GetModuleFileNameA(NULL, name, MAX_PATH);
		if ((s = strrchr(name, '\\')))
			memmove(name, s + 1, strlen(s));
		if ((s = strrchr(name, '.')))
			*s = '\0';
	}
	return name;
}

void vwarnx(const char *fmt, va_list ap)
{
	fprintf(stderr, "%s: ", progname());
	if (fmt)
		vfprintf(stderr, fmt, ap);
	fputc('\n', stderr);
}

void vwarn(const char *fmt, va_list ap)
{
	int e = errno;

	fprintf(stderr, "%s: ", progname());
	if (fmt) {
		vfprintf(stderr, fmt, ap);
		fputs(": ", stderr);
	}
	fprintf(stderr, "%s\n", strerror(e));
}

void verr(int eval, const char *fmt, va_list ap) { vwarn(fmt, ap); exit(eval); }
void verrx(int eval, const char *fmt, va_list ap) { vwarnx(fmt, ap); exit(eval); }
void warn(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vwarn(fmt, ap); va_end(ap); }
void warnx(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vwarnx(fmt, ap); va_end(ap); }
void err(int eval, const char *fmt, ...) { va_list ap; va_start(ap, fmt); verr(eval, fmt, ap); }
void errx(int eval, const char *fmt, ...) { va_list ap; va_start(ap, fmt); verrx(eval, fmt, ap); }

int fcntl(int fd, int cmd, ...)
{
	if (_get_osfhandle(fd) == -1) {
		errno = EBADF;
		return -1;
	}
	switch (cmd) {
	case F_GETFD:
	case F_GETFL:
		return 0;
	case F_SETFD:
	case F_SETFL:
		return 0;
	}
	errno = EINVAL;
	return -1;
}

int fchmod(int fd, unsigned int mode)
{
	(void)fd;
	(void)mode;
	return 0;
}

int posix_fallocate(int fd, long long off, long long len)
{
	long long size = _filelengthi64(fd);

	if (size < 0)
		return EBADF;
	if (off + len > size && _chsize_s(fd, off + len) != 0)
		return ENOSPC;
	return 0;
}

/* malloc is 16-byte aligned on 64-bit Windows; libelf asks for ELF type alignments */
int posix_memalign(void **p, size_t align, size_t size)
{
	if (align > 16 || (align & (align - 1)))
		return EINVAL;
	*p = malloc(size ? size : 1);
	return *p ? 0 : ENOMEM;
}

long sysconf(int name)
{
	SYSTEM_INFO si;

	GetSystemInfo(&si);
	switch (name) {
	case _SC_PAGESIZE:
		return (long)si.dwPageSize;
	case _SC_NPROCESSORS_ONLN:
		return (long)si.dwNumberOfProcessors;
	}
	errno = EINVAL;
	return -1;
}

pid_t fork(void)
{
	errno = ENOSYS;
	return -1;
}

pid_t waitpid(pid_t pid, int *status, int options)
{
	(void)pid;
	(void)options;
	if (status)
		*status = 0;
	errno = ECHILD;
	return -1;
}

int pipe(int fds[2])
{
	return _pipe(fds, 65536, _O_BINARY);
}

int setenv(const char *name, const char *value, int overwrite)
{
	if (!overwrite && getenv(name))
		return 0;
	return _putenv_s(name, value) ? -1 : 0;
}

int unsetenv(const char *name)
{
	return _putenv_s(name, "") ? -1 : 0;
}

size_t strlcpy(char *dst, const char *src, size_t size)
{
	size_t n = strlen(src);

	if (size) {
		size_t k = n < size - 1 ? n : size - 1;

		memcpy(dst, src, k);
		dst[k] = '\0';
	}
	return n;
}

size_t strlcat(char *dst, const char *src, size_t size)
{
	size_t d = strnlen(dst, size);

	if (d == size)
		return size + strlen(src);
	return d + strlcpy(dst + d, src, size - d);
}

ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count)
{
	char buf[65536];
	size_t done = 0;
	long long off = offset ? *offset : _telli64(in_fd);

	while (done < count) {
		size_t want = count - done < sizeof(buf) ? count - done : sizeof(buf);
		ssize_t got = pread(in_fd, buf, want, off);

		if (got <= 0)
			break;
		if (_write(out_fd, buf, (unsigned)got) != got)
			return -1;
		off += got;
		done += (size_t)got;
	}
	if (offset)
		*offset = (off_t)off;
	return (ssize_t)done;
}

char *strcasestr(const char *hay, const char *needle)
{
	size_t n = strlen(needle);

	for (; *hay; hay++)
		if (_strnicmp(hay, needle, n) == 0)
			return (char *)hay;
	return n ? NULL : (char *)hay;
}

/* the XSI form: an int result */
int strerror_r(int errnum, char *buf, size_t len)
{
	return strerror_s(buf, len, errnum) ? ERANGE : 0;
}

char *strsep(char **sp, const char *delim)
{
	char *s = *sp, *e;

	if (!s)
		return NULL;
	e = s + strcspn(s, delim);
	if (*e)
		*e++ = '\0';
	else
		e = NULL;
	*sp = e;
	return s;
}

char *strchrnul(const char *s, int c)
{
	while (*s && *s != (char)c)
		s++;
	return (char *)s;
}

#undef rename
int gemx_rename(const char *from, const char *to)
{
	/* a file just written may be held a moment by another reader (the virus scanner, the indexer): the
	 * rename is tried again for up to 5 s before it fails (X16: Kconfig's autoconf.h.tmp was left, every
	 * object then missing generated/autoconf.h) */
	for (int i = 0; ; i++) {
		if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED))
			return 0;
		DWORD e = GetLastError();
		if ((e != ERROR_ACCESS_DENIED && e != ERROR_SHARING_VIOLATION && e != ERROR_LOCK_VIOLATION) || i == 50) {
			errno = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? ENOENT : EACCES;
			return -1;
		}
		Sleep(100);
	}
}

int mprotect(void *addr, size_t len, int prot)
{
	DWORD old;

	return VirtualProtect(addr, len, (prot & PROT_WRITE) ? PAGE_READWRITE :
			      (prot & PROT_READ) ? PAGE_READONLY : PAGE_NOACCESS, &old) ? 0 : -1;
}
