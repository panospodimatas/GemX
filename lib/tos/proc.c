/* proc.c - GEMDOS's processes: Pexec, Pterm, the waits, the ids, Shutdown (X3; the NetBSD edition's
 * sys/tos/tos_proc.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Pexec 0 (load, go, wait) and 100 (FreeMiNT's: go beside it, its pid) are posix_spawn; 200
 * (FreeMiNT's: replace the program) is execve.  Modes that load without running (3, 5, 6, 7 ...)
 * have no meaning for a Linux process and are refused.  A program's command line is TOS's (a
 * length, then the text): it becomes argv split as a shell would at spaces, quotes kept
 * together, or Atari's ARGV= in the environment gives argv whole.  The environment is TOS's block
 * of strings; none (0) is the program's own.  A child's code is its exit code, or 128 plus the
 * signal that ended it.  Shutdown asks INIT, which lets root and the admins.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "tos.h"

extern char **environ;

#define TOS_ARGMAX	(256 * 1024)

/* ---- argv and the environment, gathered ------------------------------------------------------------ */

struct tos_strs {
	char **v;
	unsigned n, cap;
	size_t bytes;
};

static int tos_strs_add(struct tos_strs *s, const char *str, size_t len)
{
	char *c;

	if (s->bytes + len + 1 > TOS_ARGMAX)
		return E2BIG;
	if (s->n + 2 > s->cap) {
		unsigned cap = s->cap ? s->cap * 2 : 16;
		char **nv = realloc(s->v, cap * sizeof(char *));

		if (!nv)
			return ENOMEM;
		s->v = nv;
		s->cap = cap;
	}
	if (!(c = strndup(str, len)))
		return ENOMEM;
	s->v[s->n++] = c;
	s->v[s->n] = NULL;
	s->bytes += len + 1;
	return 0;
}

static void tos_strs_free(struct tos_strs *s)
{
	for (unsigned i = 0; i < s->n; i++)
		free(s->v[i]);
	free(s->v);
}

/* TOS's environment block (strings, an empty one last) from the program's memory; at "ARGV=",
 * the strings after it are argv instead (Atari's convention) */
static int tos_env_in(long uenv, struct tos_strs *env, struct tos_strs *argv, bool *got_argv)
{
	char tmp[16384];
	size_t n;
	int error = 0;
	bool in_argv = false;

	for (;;) {
		if ((error = tos_copyinstr(uenv, tmp, sizeof(tmp), &n)) != 0)
			break;
		if (n == 1)			/* the empty string: the end */
			break;
		if (!in_argv && strncmp(tmp, "ARGV=", 5) == 0)
			in_argv = *got_argv = true;
		else if ((error = tos_strs_add(in_argv ? argv : env, tmp, n - 1)) != 0)
			break;
		uenv += (long)n;
	}
	return error;
}

/* TOS's command line split as a shell splits it: spaces, double quotes holding a word together */
static int tos_cmdline(const uint8_t *cmd, struct tos_strs *argv)
{
	char word[128];
	size_t len = cmd[0] > 126 ? 126 : cmd[0], w = 0;
	bool quote = false, any = false;
	int error;

	for (size_t i = 1; i <= len; i++) {
		uint8_t c = cmd[i];

		if (c == 0 || c == '\r' || c == '\n')
			break;
		if (c == '"') {
			quote = !quote;
			any = true;
			continue;
		}
		if ((c == ' ' || c == '\t') && !quote) {
			if ((w > 0 || any) && (error = tos_strs_add(argv, word, w)) != 0)
				return error;
			w = 0;
			any = false;
			continue;
		}
		word[w++] = (char)c;
	}
	if (w > 0 || any)
		return tos_strs_add(argv, word, w);
	return 0;
}

/* ---- the sandbox (X8d): a bundle whose NAME.INF has a rights line starts through /System/libexec/sandbox -- */

#define TOS_SANDBOX	"/System/libexec/sandbox"

/* path is a bundle's program (NAME.axf/...) and NAME.INF asks for rights */
static bool tos_sandboxed(const char *path)
{
	char dir[PATH_MAX], inf[PATH_MAX + 16], line[256];
	const char *slash = strrchr(path, '/');
	bool yes = false;

	if (!slash || (size_t)(slash - path) >= sizeof(dir))
		return false;
	memcpy(dir, path, (size_t)(slash - path));
	dir[slash - path] = 0;
	size_t l = strlen(dir);
	const char *base = strrchr(dir, '/');
	base = base ? base + 1 : dir;
	if (l < 4 || strcasecmp(dir + l - 4, ".axf"))
		return false;
	snprintf(inf, sizeof(inf), "%s/%.*s.INF", dir, (int)(strlen(base) - 4), base);	/* folded: .inf too */
	FILE *f = fopen(inf, "re");
	while (f && !yes && fgets(line, sizeof(line), f))
		yes = !strncasecmp(line, "rights", 6) && line[6] && strchr(" \t=", line[6]);
	if (f)
		fclose(f);
	return yes;
}

/* a child's end as TOS's code: its exit code, or 128 + the signal */
static long tos_code(int status)
{
	if (WIFEXITED(status))
		return WEXITSTATUS(status);
	if (WIFSIGNALED(status))
		return 128 + WTERMSIG(status);
	return 0;
}

static long tos_pexec(int mode, long uname, long ucmd, long uenv)
{
	struct tos_strs argv = { 0 }, env = { 0 };
	char path[PATH_MAX];
	uint8_t cmd[128];
	bool got_argv = false;
	pid_t pid;
	long r;
	int error = 0, status;

	if (mode != 0 && mode != 100 && mode != 200)
		return EINVFN;
	if ((r = tos_path(uname, TOS_EXISTS, path)) != 0)
		return r;
	error = tos_strs_add(&argv, path, strlen(path));
	if (!error && uenv != 0)
		error = tos_env_in(uenv, &env, &argv, &got_argv);
	else if (!error)
		for (char **e = environ; e && *e && !error; e++)
			error = tos_strs_add(&env, *e, strlen(*e));
	if (!error && got_argv && argv.n > 1) {	/* ARGV= gave argv whole, its own argv[0] first */
		free(argv.v[0]);
		memmove(argv.v, argv.v + 1, argv.n * sizeof(char *));
		argv.n--;
	} else if (!error && ucmd != 0) {
		memset(cmd, 0, sizeof(cmd));
		if (tos_copyin(cmd, ucmd, 1) == 0) {
			size_t n = cmd[0] < 126 ? cmd[0] : 126;

			if (n > 0 && tos_copyin(cmd + 1, ucmd + 1, n) != 0)
				error = EFAULT;
			if (!error && cmd[0] != 127)
				error = tos_cmdline(cmd, &argv);
		} else {
			error = EFAULT;
		}
	}
	if (!error && !env.v && !(env.v = calloc(1, sizeof(char *))))	/* an empty environment */
		error = ENOMEM;
	if (error) {
		r = error == EFAULT ? EIMBA : tos_err(error);
		goto out;
	}
	/* X8d: the sandbox's program first, the bundle's program its argument */
	if (tos_sandboxed(path)) {
		if ((error = tos_strs_add(&argv, "", 0)) != 0) {
			r = tos_err(error);
			goto out;
		}
		free(argv.v[argv.n - 1]);
		memmove(argv.v + 1, argv.v, (argv.n - 1) * sizeof(char *));
		if (!(argv.v[0] = strdup(TOS_SANDBOX))) {
			r = ENSMEM;
			goto out;
		}
		snprintf(path, sizeof(path), "%s", TOS_SANDBOX);
	}
	if (mode == 200) {			/* replace this program */
		execve(path, argv.v, env.v);
		r = errno == ENOEXEC ? EPLFMT : tos_err(errno);
		goto out;
	}
	/* a file that exists but no program: EPLFMT as on TOS (posix_spawn would say ENOEXEC) */
	if ((error = posix_spawn(&pid, path, NULL, NULL, argv.v, env.v)) != 0) {
		r = error == ENOEXEC ? EPLFMT : error == ENOENT ? EFILNF : error == EAGAIN ? ENSMEM : tos_err(error);
		goto out;
	}
	if (mode == 100) {
		r = pid;
		goto out;
	}
	/* mode 0: wait for it; a signal for this program ends the wait (EINTR), the child is still
	 * there for Pwaitpid */
	r = waitpid(pid, &status, 0) < 0 ? tos_err(errno) : tos_code(status);
out:
	tos_strs_free(&argv);
	tos_strs_free(&env);
	return r;
}

/* Pwaitpid(pid, flag, rusage), FreeMiNT's: the pid in the upper 16 bits, the code in the lower
 * (Unix's wait status with PW_STATUS, 0x100); rusage, if given, two longs of times */
static long tos_pwaitpid(int pid, int flag, long urusage)
{
	int status = 0, options = 0;
	long times[2] = { 0, 0 };
	pid_t r;

	if (flag & 1)
		options |= WNOHANG;
	if (flag & 2)
		options |= WUNTRACED;
	r = waitpid(pid, &status, options);
	if (r < 0)
		return errno == ECHILD ? EFILNF : tos_err(errno);
	if (r == 0)
		return 0;			/* WNOHANG: none has ended */
	if (urusage != 0 && tos_copyout(urusage, times, sizeof(times)))
		return EIMBA;
	return (long)r << 16 | ((flag & 0x100) ? (status & 0xffff) : (tos_code(status) & 0xffff));
}

/* FreeMiNT's signal numbers as Linux's: FreeMiNT keeps BSD's numbers (mint.c's too) */
int tos_signal(int sig)
{
	static const int bsd[32] = {
		0, SIGHUP, SIGINT, SIGQUIT, SIGILL, SIGTRAP, SIGABRT, -1 /* SIGPRIV */, SIGFPE, SIGKILL,
		SIGBUS, SIGSEGV, SIGSYS, SIGPIPE, SIGALRM, SIGTERM, SIGURG, SIGSTOP, SIGTSTP, SIGCONT,
		SIGCHLD, SIGTTIN, SIGTTOU, SIGIO, SIGXCPU, SIGXFSZ, SIGVTALRM, SIGPROF, SIGWINCH,
		SIGUSR1, SIGUSR2, SIGPWR,
	};

	return sig < 0 || sig > 31 ? -1 : bsd[sig];
}

/* GEMDOS's process calls */
long tos_procs(const long *a)
{
	switch (a[0]) {
	case 0x00:			/* Pterm0 */
		exit(0);
	case 0x4c:			/* Pterm(code): as exit, the program's output written out */
		exit((short)a[1] & 0xff);
	case 0x31:			/* Ptermres: no resident programs */
		return EINVFN;
	case 0x4b:			/* Pexec(mode, name, cmdline, env) */
		return tos_pexec((short)a[1], a[2], a[3], a[4]);
	case 0xff:			/* Syield */
		sched_yield();
		return 0;
	case 0x109:			/* Pwait */
		return tos_pwaitpid(-1, 0, 0);
	case 0x11c:			/* Pwait3(flag, rusage) */
		return tos_pwaitpid(-1, (short)a[1], a[2]);
	case 0x13a:			/* Pwaitpid(pid, flag, rusage) */
		return tos_pwaitpid((int)a[1], (short)a[2], a[3]);	/* (pids whole: GEM68 sign-extends its words) */
	case 0x10b:			/* Pgetpid */
		return getpid();
	case 0x10c:			/* Pgetppid */
		return getppid();
	case 0x10d:			/* Pgetpgrp */
		return getpgrp();
	case 0x10e:			/* Psetpgrp(pid, grp) */
		return setpgid((int)a[1], (int)a[2]) ? tos_err(errno) : (int)a[2];
	case 0x10f:			/* Pgetuid */
		return getuid();
	case 0x114:			/* Pgetgid */
		return getgid();
	case 0x138:			/* Pgeteuid */
		return geteuid();
	case 0x139:			/* Pgetegid */
		return getegid();
	case 0x111: {			/* Pkill(pid, sig) */
		int sig = tos_signal((short)a[2]);

		if (sig < 0)
			return ERANGE_TOS;
		return kill((int)a[1], sig) ? tos_err(errno) : 0;
	}
	case 0x151: {			/* Shutdown(mode): 0 halt, 1 and 2 restart, 3 power off (INIT's) */
		short mode = (short)a[1];

		if (mode < 0 || mode > 3)
			return EINVFN;
		return tos_init_ctl(mode == 1 || mode == 2 ? "reboot" : "poweroff", NULL, 0);
	}
	case 0x133:			/* Pumask(mode) */
		return umask((mode_t)((unsigned short)a[1] & 0777));
	}
	return EINVFN;
}
