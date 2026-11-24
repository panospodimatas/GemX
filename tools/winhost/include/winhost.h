/* winhost.h - included first in every host program on Windows (HOSTCFLAGS -include)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Unix spellings for the Windows C runtime, and declarations of what
 * winhost.c adds.
 */
#ifndef GEMX_WINHOST_H
#define GEMX_WINHOST_H

/* asprintf and friends are declared only for GNU code; spelled as most sources spell it */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <io.h>
#include <direct.h>
#include <sys/types.h>
#include <sys/stat.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned int uid_t;
typedef unsigned int gid_t;

ssize_t pread(int fd, void *buf, size_t n, long long off);
ssize_t pwrite(int fd, const void *buf, size_t n, long long off);

#ifndef S_ISUID
#define S_ISUID 04000
#define S_ISGID 02000
#define S_ISVTX 01000
#endif
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4
#define FD_CLOEXEC 1
#define _SC_PAGESIZE 30
#define _SC_PAGE_SIZE _SC_PAGESIZE
#define _SC_NPROCESSORS_ONLN 84

int fcntl(int fd, int cmd, ...);
int fchmod(int fd, unsigned int mode);
int posix_fallocate(int fd, long long off, long long len);
int posix_memalign(void **p, size_t align, size_t size);
long sysconf(int name);

/* signals Windows' C runtime doesn't number */
#include <signal.h>
#ifndef SIGHUP
#define SIGHUP 1
#endif
#ifndef SIGQUIT
#define SIGQUIT 3
#endif
#ifndef SIGKILL
#define SIGKILL 9
#endif
#ifndef SIGPIPE
#define SIGPIPE 13
#endif
#ifndef SIGCHLD
#define SIGCHLD 17
#endif
/* POSIX's name for MinGW's signal set (bash's sig.h, in its build helpers) */
typedef _sigset_t sigset_t;

/* processes: no fork on Windows; libsubcmd's pager and run-command paths fail cleanly */
#include <process.h>
pid_t fork(void);
int pipe(int fds[2]);
int setenv(const char *name, const char *value, int overwrite);
int unsetenv(const char *name);
size_t strlcpy(char *dst, const char *src, size_t size);
size_t strlcat(char *dst, const char *src, size_t size);

/* Linux's PATH_MAX (tools/lib/subcmd defines it again, identically) */
#include <limits.h>
#undef PATH_MAX
#define PATH_MAX 4096

char *strcasestr(const char *hay, const char *needle);

/* rename replaces an existing file on Unix; Windows' refuses */
int gemx_rename(const char *from, const char *to);
#define rename(a, b) gemx_rename(a, b)
int strerror_r(int errnum, char *buf, size_t len);
char *strsep(char **sp, const char *delim);
char *strchrnul(const char *s, int c);

/* mkdir takes a mode on Unix */
#define mkdir(path, mode) _mkdir(path)

ssize_t getline(char **lineptr, size_t *n, FILE *stream);
ssize_t getdelim(char **lineptr, size_t *n, int delim, FILE *stream);
char *realpath(const char *path, char *resolved);

/* commands go to sh (busybox-w32), not cmd.exe */
FILE *gemx_popen(const char *cmd, const char *mode);
int gemx_pclose(FILE *f);
int gemx_system(const char *cmd);
#undef popen
#undef pclose
#define popen(c, m) gemx_popen(c, m)
#define pclose(f) gemx_pclose(f)
#define system(c) gemx_system(c)

/* BSD's bzero (speakup's makemapdata, X16); MinGW's strings.h has only the strcasecmp family */
static inline void gemx_bzero(void *p, size_t n) { memset(p, 0, n); }
#define bzero(p, n) gemx_bzero(p, n)

#ifdef __cplusplus
}
#endif

#endif
