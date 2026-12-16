/* admind.c - GemX's admin helper: the machine's settings, installs and accounts, for admins (X5;
 * the NetBSD edition's N11c, D22)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/admind, one of INIT's servers, root's.  The machine's settings (/etc, the Settings
 * overlay; /var/db/gem), its applications (/Applications' upper half) and the accounts are root's;
 * the Desktop's settings pages, its installs and appinst ask for an admin's name and password and
 * send the change here, on /run/admin.sock.  No program is setuid, and no one logs in as root.  A
 * request, lines:
 *
 *   ADMIN name            an admin (in wheel), whose password is the next line
 *   password
 *   ACTION args ...       one of the fixed actions below
 *   LEN n                 (WRITE, ACCOUNT) n bytes of data follow
 *
 *   WRITE NAME            the setting NAME written whole with the data: NETWORK.INF (/etc/network.inf,
 *                         INIT's), MODULES.INF (/etc/modules.inf: drivers INIT loads with no device
 *                         asking), DEVELOPER.INF, LOGIN.INF, GEM.OFF (/var/db/gem), PRINTERS.INF
 *                         (/var/db/gem/printers), TIMEZONE (the data a zone's name, Europe/Athens:
 *                         /var/db/gem/localtime made a link to /System/share/zoneinfo/NAME, which
 *                         /etc/localtime is; deleted, the machine's time is UTC)
 *   DELETE NAME           one of those removed
 *   INSTALL PATH [-y]     appinst's install into /Applications of what PATH is (a bundle NAME.axf, a
 *                         folder, a program): copied first by a child running as the asker, so that
 *                         root reads nothing the asker could not; -y: unsigned too.  PATH is the rest
 *                         of the line (a long name has spaces), -y its end
 *   UNINSTALL NAME        appinst -r NAME (the rest of the line)
 *   ACCOUNT ARGS ...      the account tool (add, remove, password, admin, key); the data its input
 *   PRINTER NAME URI      PRINTD's /ADD: a printer asked for its attributes, into PRINTERS.INF
 *   UPDATE status         the updater's (/System/libexec/update, X8c): the slots, a trial
 *   UPDATE rollback       the other slot first again
 *   UPDATE verify PATH    an update file checked
 *   UPDATE install PATH   an update file written into the other slot, tried at the next start; PATH (the rest
 *                         of the line) opened with the asker's rights, the updater reading it from its input
 *   SYSTEM disks          the live system only (X24c): the disks GemX can go on (sysinstall disks: the medium is
 *                         root's to read)
 *   SYSTEM install DISK   the live system only (X24c): GemX put on DISK, erasing it (/System/libexec/sysinstall);
 *                         the data the first person ("name = ...", "password = ...")
 *   SYSTEM space          an installed system (X28d): how far GemX-Data can grow (sysinstall grow -n)
 *   SYSTEM grow           an installed system (X28d): GemX-Data, the disk's last partition, grown to the disk's
 *                         end, its ext4 on line (sysinstall grow: a Pi's card, a disk written from an image)
 *   RUN                   doas's (X28g): a command run as root on the asker's terminal -- the data its folder,
 *                         its TERM, then its arguments, each ending in a NUL; the asker's stdin, stdout and stderr
 *                         sent after the data (SCM_RIGHTS, one byte).  It runs in a handler of its own, admind
 *                         answering others meanwhile; the asker's "SIG n" lines (INT, QUIT, TERM, HUP, WINCH) are
 *                         passed on to it, the asker gone is a HUP; its exit code the answer.  Each one logged
 *
 * The answer: "OK code" and the action's output, or "NO why".  The asker must be a person (uid
 * from 1000) or root (SO_PEERCRED); a wrong password is answered after a second.  On the live system (X24b:
 * started from the ISO) its person, an admin with no password, asks as themselves with an empty one.
 */
#define _GNU_SOURCE
#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <pwd.h>
#include <shadow.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/fsuid.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define SOCK		"/run/admin.sock"
#define LOCALTIME	"/var/db/gem/localtime"	/* /etc/localtime's target (X11d0) */
#define ZONEINFO	"/System/share/zoneinfo/"
#define WORK		"/var/tmp/admind"
#define APPINST		"/System/bin/appinst"
#define ACCOUNT		"/System/libexec/account"
#define PRINTD		"/System/GEM/libexec/PRINTD.PRG"
#define UPDATE		"/System/libexec/update"
#define SYSINSTALL	"/System/libexec/sysinstall"
#define MAXDATA		(256 * 1024)

/* the settings an admin may write, and where each lives */
static const struct setting {
	const char *name, *path;
} settings[] = {
	{ "NETWORK.INF", "/etc/network.inf" },
	{ "MODULES.INF", "/etc/modules.inf" },
	{ "DEVELOPER.INF", "/var/db/gem/DEVELOPER.INF" },
	{ "LOGIN.INF", "/var/db/gem/LOGIN.INF" },
	{ "GEM.OFF", "/var/db/gem/GEM.OFF" },
	{ "PRINTERS.INF", "/var/db/gem/printers/PRINTERS.INF" },
	{ "TIMEZONE", LOCALTIME },
};

static void logit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void logit(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vprintf(fmt, ap);		/* INIT's: /var/log/admind.log */
	va_end(ap);
	putchar('\n');
	fflush(stdout);
}

static int get_line(int fd, char *buf, size_t n)
{
	size_t k = 0;
	char c;

	while (k + 1 < n) {
		struct pollfd p = { fd, POLLIN, 0 };

		if (poll(&p, 1, 30000) <= 0 || read(fd, &c, 1) != 1)
			return -1;
		if (c == '\n')
			break;
		buf[k++] = c;
	}
	buf[k] = 0;
	return (int)k;
}

static void put(int c, const void *b, size_t n)
{
	if (write(c, b, n) < 0)
		;			/* the asker went: nothing to tell */
}

static void answer(int c, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void answer(int c, const char *fmt, ...)
{
	va_list ap;
	char buf[512];

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	put(c, buf, strlen(buf));
}

/* name is in wheel and the password is theirs (shadow's) */
static int admin_ok(const char *name, const char *pw)
{
	struct passwd *p = getpwnam(name);
	struct group *g = getgrnam("wheel");
	struct spwd *s = getspnam(name);
	const char *hash = s ? s->sp_pwdp : NULL;
	int member = 0;

	if (!p || !g || !hash || hash[0] == '*' || hash[0] == '!' || !pw[0])
		return 0;
	for (char **m = g->gr_mem; m && *m; m++)
		member |= !strcmp(*m, name);
	if (!member && p->pw_gid != g->gr_gid && p->pw_uid != 0)
		return 0;
	char *h = crypt(pw, hash);
	return h && !strcmp(h, hash);
}

/* the live system (X24b): its person has no password ("*") -- an admin asking as themselves, with none */
static int live_self(const char *name, const char *pw, uid_t asker)
{
	char cmd[4096];
	int fd = open("/proc/cmdline", O_RDONLY | O_CLOEXEC);
	ssize_t n = fd >= 0 ? read(fd, cmd, sizeof(cmd) - 1) : -1;
	struct passwd *p = getpwnam(name);
	struct group *g = getgrnam("wheel");
	struct spwd *s = getspnam(name);
	int member = 0;

	if (fd >= 0)
		close(fd);
	if (n <= 0 || pw[0] || !p || !g || !s || !s->sp_pwdp || strcmp(s->sp_pwdp, "*") || p->pw_uid != asker ||
	    asker < 1000)
		return 0;
	cmd[n] = 0;
	if (!strstr(cmd, "gemx-live,"))
		return 0;
	for (char **m = g->gr_mem; m && *m; m++)
		member |= !strcmp(*m, name);
	return member || p->pw_gid == g->gr_gid;
}

/* in a child: become as (0: stay root) */
static int become(uid_t as)
{
	struct passwd *p;

	if (!as)
		return 0;
	if (!(p = getpwuid(as)))
		return -1;
	return initgroups(p->pw_name, p->pw_gid) || setgid(p->pw_gid) || setuid(as) ? -1 : 0;
}

/* a program run, its input data (or, in >= 0, that file), its output and errors to the asker after "OK code" */
static void run_fd(int c, char *const argv[], const char *in, size_t inlen, int infd, uid_t as, const char *home)
{
	int out[2], inp[2];

	if (pipe2(out, O_CLOEXEC) != 0 || pipe2(inp, O_CLOEXEC) != 0) {
		answer(c, "NO pipe\n");
		return;
	}
	pid_t pid = fork();
	if (pid == 0) {
		dup2(infd >= 0 ? infd : inp[0], 0);
		dup2(out[1], 1);
		dup2(out[1], 2);
		if (become(as))
			_exit(126);
		setenv("PATH", "/System/bin", 1);
		setenv("HOME", home ? home : "/var/root", 1);
		execv(argv[0], argv);
		_exit(127);
	}
	close(inp[0]);
	close(out[1]);
	if (in && inlen && write(inp[1], in, inlen) < 0)
		;			/* the program read none: its answer says */
	close(inp[1]);
	char buf[4096], text[16384];
	size_t tl = 0;
	ssize_t n;
	while ((n = read(out[0], buf, sizeof(buf))) > 0)
		if (tl + (size_t)n < sizeof(text)) {
			memcpy(text + tl, buf, (size_t)n);
			tl += (size_t)n;
		}
	close(out[0]);
	int st = 0;
	while (waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	answer(c, "OK %d\n", WIFEXITED(st) ? WEXITSTATUS(st) : 128);
	put(c, text, tl);
}

static void run_to(int c, char *const argv[], const char *in, size_t inlen, uid_t as, const char *home)
{
	run_fd(c, argv, in, inlen, -1, as, home);
}

/* RUN's three descriptors, sent after its data with one byte (SCM_RIGHTS): 0 when they came */
static int get_fds(int c, int fds[3])
{
	char b;
	struct iovec io = { &b, 1 };
	union { struct cmsghdr h; char buf[CMSG_SPACE(3 * sizeof(int))]; } u;
	struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = u.buf, .msg_controllen = sizeof(u.buf) };
	struct pollfd p = { c, POLLIN, 0 };
	struct cmsghdr *h;

	if (poll(&p, 1, 30000) <= 0 || recvmsg(c, &m, MSG_CMSG_CLOEXEC) != 1)
		return -1;
	h = CMSG_FIRSTHDR(&m);
	if (!h || h->cmsg_level != SOL_SOCKET || h->cmsg_type != SCM_RIGHTS || h->cmsg_len != CMSG_LEN(3 * sizeof(int))) {
		if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS && h->cmsg_len >= CMSG_LEN(0))
			for (size_t k = 0; k < (h->cmsg_len - CMSG_LEN(0)) / sizeof(int) && k < 3; k++)
				close(((int *)CMSG_DATA(h))[k]);   /* (the buffer holds three: no more came) */
		return -1;
	}
	memcpy(fds, CMSG_DATA(h), 3 * sizeof(int));
	return 0;
}

/* RUN (doas): the command as root on the asker's terminal, in a handler of its own (two forks: admind waits for the
 * first, INIT takes the second), its process group sent the signals the asker passes on */
static void run_command(int c, char *data, size_t len, const int fds[3], uid_t asker, const char *admin)
{
	char *f[72], line[64];
	int n = 0;
	size_t i = 0;

	while (i < len && n < 71) {
		f[n++] = data + i;
		i += strlen(data + i) + 1;
	}
	f[n] = NULL;
	if (n < 3 || !f[2][0]) {
		answer(c, "NO no command\n");
		return;
	}
	char what[512];
	size_t wl = 0;
	for (int k = 2; k < n && wl + 2 < sizeof(what); k++)
		wl += (size_t)snprintf(what + wl, sizeof(what) - wl, "%s%s", k > 2 ? " " : "", f[k]);
	logit("uid %d: %s: RUN %s (in %s)", (int)asker, admin, what, f[0]);
	pid_t h = fork();
	if (h < 0) {
		answer(c, "NO fork\n");
		return;
	}
	if (h > 0) {
		while (waitpid(h, NULL, 0) < 0 && errno == EINTR)
			;
		return;
	}
	if (fork() != 0)
		_exit(0);
	pid_t pid = fork();
	if (pid == 0) {
		struct passwd *ap = getpwuid(asker);

		setsid();
		for (int k = 0; k < 3; k++)
			if (dup2(fds[k], k) < 0)
				_exit(126);
		if (chdir(f[0]) != 0 && chdir("/") != 0)
			_exit(126);
		clearenv();
		setenv("PATH", "/System/bin", 1);
		setenv("HOME", "/var/root", 1);
		setenv("USER", "root", 1);
		setenv("LOGNAME", "root", 1);
		setenv("SHELL", "/System/bin/sh", 1);
		if (f[1][0])
			setenv("TERM", f[1], 1);
		if (ap)
			setenv("DOAS_USER", ap->pw_name, 1);
		umask(022);
		signal(SIGPIPE, SIG_DFL);
		execvp(f[2], f + 2);
		dprintf(2, "doas: %s: %s\n", f[2], strerror(errno));
		_exit(127);
	}
	for (int k = 0; k < 3; k++)
		close(fds[k]);
	if (pid < 0) {
		answer(c, "NO fork\n");
		_exit(0);
	}
	int st = 0, gone = 0;
	size_t ll = 0;
	for (;;) {
		struct pollfd p = { c, POLLIN, 0 };
		pid_t w = waitpid(pid, &st, WNOHANG);

		if (w == pid)
			break;
		if (poll(&p, 1, 200) <= 0 || gone)
			continue;
		char b;
		ssize_t r = read(c, &b, 1);
		if (r <= 0) {			/* the asker went: as its terminal closing would */
			kill(-pid, SIGHUP);
			gone = 1;
			continue;
		}
		if (b != '\n') {
			if (ll + 1 < sizeof(line))
				line[ll++] = b;
			continue;
		}
		line[ll] = 0;
		ll = 0;
		int s = !strncmp(line, "SIG ", 4) ? atoi(line + 4) : 0;
		if (s == SIGINT || s == SIGQUIT || s == SIGTERM || s == SIGHUP || s == SIGWINCH)
			kill(-pid, s);
	}
	if (!gone)
		answer(c, "OK %d\n", WIFEXITED(st) ? WEXITSTATUS(st) : 128 + (WIFSIGNALED(st) ? WTERMSIG(st) : 0));
	_exit(0);
}

/* UPDATE install PATH: the file opened with the asker's rights (root reads nothing the asker could not), the
 * updater given it as its input */
static void update_install(int c, const char *path, uid_t asker)
{
	struct passwd *p = getpwuid(asker);
	int fd;

	if (asker && p) {
		setfsgid(p->pw_gid);
		setfsuid(asker);
	}
	fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
	int err = errno;
	setfsuid(0);
	setfsgid(0);
	if (fd < 0) {
		answer(c, "NO %s: %s\n", path, strerror(err));
		return;
	}
	char *a[] = { UPDATE, "install", "-", NULL };
	run_fd(c, a, NULL, 0, fd, 0, NULL);
	close(fd);
}

static const char *setting_path(const char *name)
{
	for (size_t k = 0; k < sizeof(settings) / sizeof(settings[0]); k++)
		if (!strcasecmp(name, settings[k].name))
			return settings[k].path;
	return NULL;
}

/* TIMEZONE: the machine's zone -- its name checked (letters, digits, _ + - and /, no "..") and its file a
 * compiled zone (TZif), then LOCALTIME a link to it, replaced at once */
static void set_timezone(int c, const char *data, size_t len)
{
	char name[80], zone[160], magic[4];
	size_t n = len;
	int fd, ok = 1;

	while (n && (data[n - 1] == '\n' || data[n - 1] == '\r' || data[n - 1] == ' '))
		n--;
	if (!n || n >= sizeof(name) || data[0] == '/') {
		answer(c, "NO no zone's name\n");
		return;
	}
	memcpy(name, data, n);
	name[n] = 0;
	for (size_t k = 0; k < n; k++)
		if (!((name[k] >= 'A' && name[k] <= 'Z') || (name[k] >= 'a' && name[k] <= 'z') ||
		      (name[k] >= '0' && name[k] <= '9') || strchr("_+-/", name[k])))
			ok = 0;
	if (!ok || strstr(name, "..") || strstr(name, "//")) {
		answer(c, "NO %s is no zone's name\n", name);
		return;
	}
	snprintf(zone, sizeof(zone), ZONEINFO "%s", name);
	fd = open(zone, O_RDONLY | O_CLOEXEC);
	ok = fd >= 0 && read(fd, magic, 4) == 4 && !memcmp(magic, "TZif", 4);
	if (fd >= 0)
		close(fd);
	if (!ok) {
		answer(c, "NO %s is no time zone\n", name);
		return;
	}
	unlink(LOCALTIME ".tmp");
	if (symlink(zone, LOCALTIME ".tmp") != 0 || rename(LOCALTIME ".tmp", LOCALTIME) != 0) {
		answer(c, "NO " LOCALTIME " not made (%s)\n", strerror(errno));
		unlink(LOCALTIME ".tmp");
		return;
	}
	answer(c, "OK 0\nthe time zone %s\n", name);
}

static void write_setting(int c, const char *name, const char *data, size_t len)
{
	const char *path = setting_path(name);
	char tmp[300];

	if (path && !strcmp(path, LOCALTIME)) {
		set_timezone(c, data, len);
		return;
	}
	if (!path) {
		answer(c, "NO %s is no setting of the machine's\n", name);
		return;
	}
	if (!strncmp(path, "/var/db/gem/printers/", 21))
		mkdir("/var/db/gem/printers", 0755);
	snprintf(tmp, sizeof(tmp), "%s.tmp", path);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0 || (len && write(fd, data, len) != (ssize_t)len) || fsync(fd) != 0 || close(fd) != 0 ||
	    rename(tmp, path) != 0) {
		if (fd >= 0)
			unlink(tmp);
		answer(c, "NO %s not written (%s)\n", path, strerror(errno));
		return;
	}
	answer(c, "OK 0\n%s written\n", path);
}

/* a program run as root (chown, rm), waited for */
static int run_root(char *const argv[])
{
	int st = 0;
	pid_t pid = fork();

	if (pid == 0) {
		execv(argv[0], argv);
		_exit(127);
	}
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	return pid > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* what path names, copied by a child running as the asker into a folder of the asker's, then root's */
static void install(int c, const char *path, int yes, uid_t asker, const char *admin_home)
{
	char dir[128], dest[512];
	const char *base = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;

	if (!base[0] || strstr(base, "..") || base[0] == '.') {
		answer(c, "NO %s: no name to install\n", path);
		return;
	}
	mkdir(WORK, 0711);
	snprintf(dir, sizeof(dir), "%s/%d.%d", WORK, (int)getpid(), (int)asker);
	char *rm[] = { "/System/bin/rm", "-rf", dir, NULL };
	if (mkdir(dir, 0700) != 0 || chown(dir, asker, (gid_t)-1) != 0) {
		answer(c, "NO %s: %s\n", dir, strerror(errno));
		return;
	}
	snprintf(dest, sizeof(dest), "%s/%s", dir, base);
	int st = 0;
	pid_t pid = fork();
	if (pid == 0) {
		if (become(asker))
			_exit(126);
		execl("/System/bin/cp", "cp", "-R", path, dest, (char *)NULL);
		_exit(127);
	}
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	if (pid < 0 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
		answer(c, "NO %s: not readable by its asker\n", path);
		run_root(rm);
		return;
	}
	char *own[] = { "/System/bin/chown", "-R", "root:wheel", dir, NULL };
	run_root(own);
	char *argv[] = { APPINST, "-q", yes ? "-y" : dest, yes ? dest : NULL, NULL };
	run_to(c, argv, NULL, 0, 0, admin_home);	/* the admin's own keys trusted too (appinst's) */
	run_root(rm);
}

static void request(int c)
{
	struct ucred cr;
	socklen_t cl = sizeof(cr);
	char who[64], pw[256], act[1024], lenl[64];
	char *data = NULL;
	size_t len = 0;

	if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl) != 0 || (cr.uid != 0 && cr.uid < 1000)) {
		answer(c, "NO a person's or root's alone\n");
		return;
	}
	if (get_line(c, who, sizeof(who)) < 0 || strncmp(who, "ADMIN ", 6) || get_line(c, pw, sizeof(pw)) < 0 ||
	    get_line(c, act, sizeof(act)) < 0) {
		answer(c, "NO a request of admind's form\n");
		return;
	}
	int run = !strcmp(act, "RUN"), fds[3] = { -1, -1, -1 };

	if (!strncmp(act, "WRITE ", 6) || !strncmp(act, "ACCOUNT ", 8) || !strncmp(act, "SYSTEM install ", 15) || run) {
		if (get_line(c, lenl, sizeof(lenl)) < 0 || strncmp(lenl, "LEN ", 4) ||
		    (len = strtoul(lenl + 4, NULL, 10)) > MAXDATA) {
			answer(c, "NO its data\n");
			return;
		}
		data = malloc(len + 1);
		size_t got = 0;
		while (data && got < len) {
			struct pollfd p = { c, POLLIN, 0 };
			ssize_t n;

			if (poll(&p, 1, 30000) <= 0 || (n = read(c, data + got, len - got)) <= 0)
				break;
			got += (size_t)n;
		}
		if (!data || got < len) {
			free(data);
			answer(c, "NO its data\n");
			return;
		}
		data[len] = 0;
	}
	if (run && get_fds(c, fds) != 0) {
		answer(c, "NO its terminal\n");
		free(data);
		return;
	}
	if (!admin_ok(who + 6, pw) && !live_self(who + 6, pw, cr.uid)) {
		explicit_bzero(pw, sizeof(pw));
		sleep(1);
		logit("uid %d: %s refused (%s)", (int)cr.uid, who + 6, act);
		answer(c, "NO not an admin's name and password\n");
		for (int k = 0; k < 3; k++)
			if (fds[k] >= 0)
				close(fds[k]);
		free(data);
		return;
	}
	if (run) {
		run_command(c, data, len, fds, cr.uid, who + 6);
		for (int k = 0; k < 3; k++)
			close(fds[k]);
		free(data);
		return;
	}
	explicit_bzero(pw, sizeof(pw));
	logit("uid %d: %s: %s", (int)cr.uid, who + 6, act);
	struct passwd *ap = getpwnam(who + 6);
	char admin_home[256];
	snprintf(admin_home, sizeof(admin_home), "%s", ap ? ap->pw_dir : "/var/root");
	if (!strncmp(act, "UPDATE install ", 15) && act[15]) {
		update_install(c, act + 15, cr.uid);
		free(data);
		return;
	}
	if (!strncmp(act, "INSTALL ", 8) || !strncmp(act, "UNINSTALL ", 10)) {
		/* the path or the NAME is the rest of the line: a long name has spaces ("My big program.prg") */
		int un = act[0] == 'U';
		char *rest = act + (un ? 10 : 8);
		size_t rl = strlen(rest);
		int yes = !un && rl > 3 && !strcmp(rest + rl - 3, " -y");

		if (yes)
			rest[rl - 3] = 0;
		if (!rest[0])
			answer(c, "NO no such action\n");
		else if (un) {
			char *a[] = { APPINST, "-r", "-q", rest, NULL };
			run_to(c, a, NULL, 0, 0, NULL);
		} else
			install(c, rest, yes, cr.uid, admin_home);
		free(data);
		return;
	}
	char *argv[16], *save = NULL;
	int n = 0;
	for (char *t = strtok_r(act, " ", &save); t && n < 15; t = strtok_r(NULL, " ", &save))
		argv[n++] = t;
	argv[n] = NULL;
	if (n == 2 && !strcmp(argv[0], "WRITE"))
		write_setting(c, argv[1], data, len);
	else if (n == 2 && !strcmp(argv[0], "DELETE") && setting_path(argv[1])) {
		const char *path = setting_path(argv[1]);
		if (unlink(path) == 0 || errno == ENOENT)
			answer(c, "OK 0\n%s removed\n", path);
		else
			answer(c, "NO %s: %s\n", path, strerror(errno));
	} else if (n >= 2 && !strcmp(argv[0], "ACCOUNT") && strcmp(argv[1], "check")) {
		char *a[16] = { ACCOUNT };
		for (int k = 1; k < n && k < 14; k++)
			a[k] = argv[k];
		a[n < 15 ? n : 14] = NULL;
		run_to(c, a, data, len, 0, NULL);
	} else if (n == 2 && !strcmp(argv[0], "UPDATE") && (!strcmp(argv[1], "status") || !strcmp(argv[1], "rollback"))) {
		char *a[] = { UPDATE, argv[1], NULL };
		run_to(c, a, NULL, 0, 0, NULL);
	} else if (n == 3 && !strcmp(argv[0], "UPDATE") && !strcmp(argv[1], "verify")) {
		char *a[] = { UPDATE, "verify", argv[2], NULL };
		run_to(c, a, NULL, 0, cr.uid, NULL);	/* verify needs no root: as its asker */
	} else if (n == 2 && !strcmp(argv[0], "SYSTEM") && !strcmp(argv[1], "disks")) {
		char *a[] = { SYSINSTALL, "disks", NULL };
		run_to(c, a, NULL, 0, 0, NULL);
	} else if (n == 2 && !strcmp(argv[0], "SYSTEM") && (!strcmp(argv[1], "space") || !strcmp(argv[1], "grow"))) {
		char *a[] = { SYSINSTALL, "grow", argv[1][0] == 's' ? "-n" : NULL, NULL };
		run_to(c, a, NULL, 0, 0, NULL);
	} else if (n == 3 && !strcmp(argv[0], "SYSTEM") && !strcmp(argv[1], "install")) {
		char *a[] = { SYSINSTALL, "install", argv[2], NULL };
		run_to(c, a, data, len, 0, NULL);	/* (it refuses anywhere but the live system) */
		if (data)
			explicit_bzero(data, len);
	} else if (n == 3 && !strcmp(argv[0], "PRINTER")) {
		char *a[] = { PRINTD, "/ADD", argv[1], argv[2], NULL };
		run_to(c, a, NULL, 0, 0, NULL);
	} else
		answer(c, "NO no such action\n");
	free(data);
}

int main(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);

	signal(SIGPIPE, SIG_IGN);
	signal(SIGCHLD, SIG_DFL);
	umask(022);
	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", SOCK);
	unlink(SOCK);
	if (s < 0 || bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(s, 8) != 0) {
		logit("%s: %s", SOCK, strerror(errno));
		return 1;
	}
	chmod(SOCK, 0666);			/* anyone may ask; the admin's password decides */
	logit("admind: on %s", SOCK);
	for (;;) {
		int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);

		if (c < 0) {
			if (errno != EINTR)
				sleep(1);
			continue;
		}
		request(c);
		close(c);
	}
}
