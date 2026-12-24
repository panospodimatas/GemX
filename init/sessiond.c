/* sessiond.c - GemX's sessions: the login form, a person's GEM, logging out (X5f; the NetBSD edition's N11c, D22)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/sessiond, one of INIT's servers (root), unless /var/db/gem/GEM.OFF is there (the
 * gates' disks: their programs run GEM.PRG over SSH; INIT then gives the display to the first
 * person itself).  Over and over: the login form, then the person's session.
 *
 * The login form is GEM.PRG /X LOGIN.PRG run as _gem, an account of the system's own with no
 * rights: the console's devices (DRM, evdev, ALSA) are _gem's while it shows.  LOGIN.PRG lists the
 * people (the accounts from uid 1000) and asks for a password; it asks this server on
 * /run/session.sock (root's, _gem's group's to connect to: the peer's uid checked, SO_PEERCRED) --
 * "LOGIN name", then the password, a line each, answered "OK" or "NO" (a wrong one after a second's
 * wait); "SHUTDOWN" and "RESTART" end the machine (INIT's control socket).  When LOGIN.PRG ends with
 * a person accepted, the person's session starts: the devices, /run/gem and what is in /Media theirs, a new global
 * memory (a memfd, GEMX_GLOBAL_FD: libtos maps it in every process of the session), GEM.PRG as them
 * in their home, its output in /var/log/gem.log.  When their GEM.PRG ends (the Desktop's Log out,
 * or Shut down), every process of theirs is ended, the devices go back to root, and the login form
 * shows again.
 *
 * /var/db/gem/LOGIN.INF, the machine's: "autologin = NAME" starts NAME's session without the form at
 * the machine's start (once: after a log out the form shows).
 *
 * X28c: with no one on the machine (a Pi's card, a disk written from GemX's image: no installer asked for the
 * first person), LOGIN.PRG shows the Welcome form and asks "WELCOME name", the password, then "LOCALE KEYBOARD
 * ZONE yes|no" -- answered only while there is no one: the person made an admin (the account tool), their
 * ~/.config/gemx/LANG.INF, the machine's time zone (/var/db/gem/localtime), Data grown to the disk's end with yes
 * (sysinstall grow), then their session; and "SPACE", how far Data can grow ("OK NOW THEN", sysinstall grow -n).  Three GEM.PRGs that end at once
 * (within ten seconds) end the server too: INIT says so (its restarts stop after five a minute).
 */
#define _GNU_SOURCE
#include <crypt.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <poll.h>
#include <pwd.h>
#include <shadow.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "console.h"

#define SOCK		"/run/session.sock"
#define INIT_CTL	"/run/init.ctl"
#define MEDIAD		"/run/mediad.sock"
#define LOGIN_INF	"/var/db/gem/LOGIN.INF"
#define GEM		"/System/GEM/libexec/GEM.PRG"
#define LOGIN		"/System/GEM/libexec/LOGIN.PRG"
#define RUNDIR		"/run/gem"
#define LOGIN_USER	"_gem"
#define ACCOUNT		"/System/libexec/account"
#define SYSINSTALL	"/System/libexec/sysinstall"
#define LOCALTIME	"/var/db/gem/localtime"
#define ZONEINFO	"/System/share/zoneinfo/"
#define GLOBAL_FD	9		/* the session's global memory in GEM.PRG and all it starts */
#if UINTPTR_MAX > 0xffffffffu
#define GLOBAL_SIZE	(256UL << 20)	/* lib/tos's TOS_GLOBAL_SIZE: the region, made sparse */
#else
#define GLOBAL_SIZE	(128UL << 20)	/* (32-bit ARM's, X18) */
#endif

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void say(const char *fmt, ...)
{
	va_list ap;
	char buf[512];
	int fd = console_open();		/* (the kernel's log where the console is the screen: console.h) */

	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printf("GemX SESSION: %s\n", buf);
	fflush(stdout);
	if (fd >= 0) {
		dprintf(fd, "GemX SESSION: %s\n", buf);
		close(fd);
	}
}

/* the console's devices uid's (0600; root's: 0660): the display (DRM), the NPUs (accel, X26 G2), the keyboards and mice (evdev),
 * the sound (ALSA), the USB printers (usblp, for PRINTD.PRG); /run/gem, GEM.PRG's socket's folder, the session's alone */
static void spool_to(uid_t uid, gid_t gid);

static void console_to(uid_t uid, gid_t gid)
{
	static const char *const dirs[] = { "/dev/dri", "/dev/input", "/dev/snd", "/dev/usb", "/dev/accel" };

	for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
		DIR *d = opendir(dirs[i]);
		struct dirent *e;
		char path[300];

		while (d && (e = readdir(d))) {
			if (e->d_name[0] == '.' || e->d_type == DT_DIR)
				continue;
			if (!strcmp(dirs[i], "/dev/input") && strncmp(e->d_name, "event", 5))
				continue;	/* (mice and js: the old interfaces, no one's) */
			if (!strcmp(dirs[i], "/dev/usb") && strncmp(e->d_name, "lp", 2))
				continue;	/* (hiddev and the rest: no one's) */
			snprintf(path, sizeof(path), "%s/%s", dirs[i], e->d_name);
			if (chown(path, uid, gid) == 0)
				chmod(path, uid ? 0600 : 0660);
		}
		if (d)
			closedir(d);
	}
	if (mkdir(RUNDIR, 0700) == 0 || errno == EEXIST) {
		unlink(RUNDIR "/socket");
		if (chown(RUNDIR, uid, gid) || chmod(RUNDIR, 0700))
			say("%s: %s", RUNDIR, strerror(errno));
	}
	if (uid)
		spool_to(uid, gid);
}

/* the print queue (/var/spool/gem, X9c) the session's person's: the jobs the last owner left kept aside for
 * their next session (/var/spool/gem.held/UID, root's), the person's own kept ones put back -- no one sees
 * another's jobs (the NetBSD edition's N11c) */
#define SPOOL		"/var/spool/gem"
#define HELD		"/var/spool/gem.held"

static void move_all(const char *from, const char *to, uid_t uid, gid_t gid)
{
	DIR *d = opendir(from);
	struct dirent *e;

	while (d && (e = readdir(d))) {
		char a[512], b[512];

		if (e->d_name[0] == '.' || !strcmp(e->d_name, "PRINTD.FIFO") || !strcmp(e->d_name, "PRINTD.LOCK"))
			continue;
		snprintf(a, sizeof(a), "%s/%s", from, e->d_name);
		snprintf(b, sizeof(b), "%s/%s", to, e->d_name);
		if (rename(a, b) == 0 && lchown(b, uid, gid))
			say("%s: %s", b, strerror(errno));
	}
	if (d)
		closedir(d);
}

static void spool_to(uid_t uid, gid_t gid)
{
	struct stat st;
	char held[128];

	if (lstat(SPOOL, &st) != 0 || !S_ISDIR(st.st_mode))
		mkdir(SPOOL, 0700), st.st_uid = 0;
	else if (st.st_uid == uid)
		return;
	if (st.st_uid != 0) {
		mkdir(HELD, 0700);
		snprintf(held, sizeof(held), HELD "/%u", (unsigned)st.st_uid);
		mkdir(held, 0700);
		move_all(SPOOL, held, 0, 0);
	}
	unlink(SPOOL "/PRINTD.FIFO");		/* the last owner's: PRINTD makes its own */
	unlink(SPOOL "/PRINTD.LOCK");
	snprintf(held, sizeof(held), HELD "/%u", (unsigned)uid);
	move_all(held, SPOOL, uid, gid);
	rmdir(held);
	if (chown(SPOOL, uid, gid) || chmod(SPOOL, 0700))
		say("%s: %s", SPOOL, strerror(errno));
}

/* every process of uid ended: SIGTERM, then SIGKILL to what is left after three seconds -- kill(-1)
 * from a child that is uid: Linux sends it to every process that uid may signal, its own */
static void end_processes(uid_t uid)
{
	for (int round = 0; round < 2; round++) {
		pid_t pid = fork();
		int st;

		if (pid == 0) {
			if (setgroups(0, NULL) || setgid(65534) || setuid(uid))
				_exit(2);
			_exit(kill(-1, round ? SIGKILL : SIGTERM) == 0 ? 0 : 1);	/* 1: none left */
		}
		if (pid < 0 || waitpid(pid, &st, 0) != pid || !WIFEXITED(st) || WEXITSTATUS(st))
			return;
		for (int t = 0; t < 30 && round == 0; t++)	/* up to three seconds for them to go */
			usleep(100000);
	}
}

/* a new global memory for the session: a memfd (unlinked memory, gone with its last user) */
static int global_memory(void)
{
	int fd = memfd_create("gemx-global", MFD_CLOEXEC);

	if (fd >= 0 && ftruncate(fd, (off_t)GLOBAL_SIZE)) {
		close(fd);
		fd = -1;
	}
	return fd;
}

/* GEM.PRG as pw, with extra's programs after it: its pid, -1 */
static pid_t start_gem(const struct passwd *pw, char *const extra[], int global)
{
	char *argv[8] = { "GEM.PRG" };
	int n = 1, out;
	pid_t pid;

	for (int k = 0; extra && extra[k] && n < 7; k++)
		argv[n++] = extra[k];
	argv[n] = NULL;
	out = open("/var/log/gem.log", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (out >= 0 && fchown(out, pw->pw_uid, (gid_t)-1))
		say("/var/log/gem.log: %s", strerror(errno));
	pid = fork();
	if (pid == 0) {
		int null = open("/dev/null", O_RDONLY);
		char fdv[16];
		sigset_t none;

		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		signal(SIGPIPE, SIG_DFL);
		setsid();
		if (null >= 0)
			dup2(null, 0);
		if (out >= 0) {
			dup2(out, 1);
			dup2(out, 2);
		}
		unsetenv("GEMX_GLOBAL_FD");
		if (global >= 0 && dup2(global, GLOBAL_FD) == GLOBAL_FD) {	/* (dup2 clears CLOEXEC) */
			snprintf(fdv, sizeof(fdv), "%d", GLOBAL_FD);
			setenv("GEMX_GLOBAL_FD", fdv, 1);
		}
		if (initgroups(pw->pw_name, pw->pw_gid) || setgid(pw->pw_gid) || setuid(pw->pw_uid))
			_exit(126);
		if (chdir(pw->pw_dir) != 0 && chdir("/") != 0)
			_exit(126);
		setenv("HOME", pw->pw_dir, 1);
		setenv("USER", pw->pw_name, 1);
		setenv("LOGNAME", pw->pw_name, 1);
		setenv("SHELL", pw->pw_shell, 1);
		setenv("PATH", "/System/bin:/System/GEM/bin", 1);
		setenv("XDG_DATA_DIRS", "/System/share", 1);
		setenv("LANG", "C.UTF-8", 0);
		execv(GEM, argv);
		_exit(127);
	}
	if (out >= 0)
		close(out);
	return pid;
}

/* LOGIN.INF's autologin, once */
static int autologin(char *name, size_t n)
{
	FILE *f = fopen(LOGIN_INF, "re");
	char line[256], k[64], v[128];

	name[0] = 0;
	if (!f)
		return 0;
	while (fgets(line, sizeof(line), f))
		if (line[0] != '#' && line[0] != ';' && sscanf(line, " %63[^= ] = %127s", k, v) == 2 && !strcmp(k, "autologin"))
			snprintf(name, n, "%s", v);
	fclose(f);
	return name[0] != 0;
}

/* the person's password right: shadow's hash compared */
static int password_ok(const char *name, const char *pw)
{
	struct passwd *p = getpwnam(name);
	struct spwd *s = getspnam(name);
	const char *hash = s ? s->sp_pwdp : NULL;

	if (!p || p->pw_uid < 1000 || !hash || hash[0] == '*' || hash[0] == '!' || !pw[0])
		return 0;
	char *h = crypt(pw, hash);
	return h && !strcmp(h, hash);
}

static int listen_sock(gid_t login_gid)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);

	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", SOCK);
	unlink(SOCK);
	if (s < 0 || bind(s, (struct sockaddr *)&sa, sizeof(sa)) != 0 || listen(s, 4) != 0) {
		say("%s: %s", SOCK, strerror(errno));
		if (s >= 0)
			close(s);
		return -1;
	}
	if (chown(SOCK, 0, login_gid) || chmod(SOCK, 0660))	/* _gem's group: the login form alone */
		say("%s: %s", SOCK, strerror(errno));
	return s;
}

/* a line from fd, its newline gone: its length, -1 */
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

/* poweroff or reboot: INIT's control socket */
static void init_says(const char *cmd)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	char r[64];

	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", INIT_CTL);
	if (s >= 0 && connect(s, (struct sockaddr *)&sa, sizeof(sa)) == 0 && dprintf(s, "%s\n", cmd) > 0 &&
	    read(s, r, sizeof(r)) >= 0)
		;
	if (s >= 0)
		close(s);
}

/* the person's session about to start: the sticks and discs in /Media made theirs (mediad's "session"), before their
 * Desktop looks; with no mediad yet, it mounts them as theirs when it comes */
static void media_to_person(void)
{
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	struct timeval tv = { .tv_sec = 15 };	/* (a slow stick's last writes) */
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	char r[64];

	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", MEDIAD);
	if (s >= 0 && setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) == 0 &&
	    connect(s, (struct sockaddr *)&sa, sizeof(sa)) == 0 &&
	    (dprintf(s, "session\n") < 0 || read(s, r, sizeof(r)) <= 0))
		say("%s: no answer", MEDIAD);
	if (s >= 0)
		close(s);
}

static void put(int c, const char *s)
{
	if (write(c, s, strlen(s)) < 0)
		;			/* the form went: nothing to tell */
}

/* ---- the Welcome form's requests (X28c) -------------------------------------------------------------- */

/* the people (uid 1000 to 29999) on the machine */
static int people(void)
{
	struct passwd *p;
	int n = 0;

	setpwent();
	while ((p = getpwent()) != NULL)
		if (p->pw_uid >= 1000 && p->pw_uid < 30000)
			n++;
	endpwent();
	return n;
}

/* argv run as root, input on its input: its exit code, its output's start in out; -1 */
static int run_io(char *const argv[], const char *input, char *out, size_t n)
{
	int in[2], o[2], st = 0;
	size_t k = 0;

	out[0] = 0;
	if (pipe2(in, O_CLOEXEC))
		return -1;
	if (pipe2(o, O_CLOEXEC)) {
		close(in[0]), close(in[1]);
		return -1;
	}
	pid_t pid = fork();
	if (pid == 0) {
		dup2(in[0], 0);
		dup2(o[1], 1);
		dup2(o[1], 2);
		execv(argv[0], argv);
		_exit(127);
	}
	close(in[0]);
	close(o[1]);
	if (pid > 0 && input && write(in[1], input, strlen(input)) < 0)
		;			/* (the program ended first: its code says) */
	close(in[1]);
	for (;;) {
		char buf[256];
		ssize_t r = read(o[0], buf, sizeof(buf));
		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0)
			break;
		for (ssize_t j = 0; j < r && k + 1 < n; j++)
			out[k++] = buf[j];
	}
	out[k] = 0;
	close(o[0]);
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	return pid > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* letters, digits and the characters a zone's name has: Europe/Athens, America/Argentina/Buenos_Aires, Etc/GMT+2 */
static int good_zone(const char *z)
{
	struct stat st;
	char path[160];

	if (!z[0] || z[0] == '/' || strstr(z, "..") || strlen(z) > 64)
		return 0;
	for (const char *c = z; *c; c++)
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("/_+-", *c)))
			return 0;
	snprintf(path, sizeof(path), "%s%s", ZONEINFO, z);
	return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

/* a locale's name (el_GR, csb_PL) or a keyboard's (GR) */
static int good_word(const char *s, int locale)
{
	size_t n = strlen(s);

	if (!locale)
		return n == 2 && s[0] >= 'A' && s[0] <= 'Z' && s[1] >= 'A' && s[1] <= 'Z';
	const char *u = strchr(s, '_');
	if (!u || u - s < 2 || u - s > 3 || strlen(u) != 3)
		return 0;
	for (const char *c = s; c < u; c++)
		if (*c < 'a' || *c > 'z')
			return 0;
	return u[1] >= 'A' && u[1] <= 'Z' && u[2] >= 'A' && u[2] <= 'Z';
}

/* a folder of the person's, theirs */
static int their_folder(const char *path, const struct passwd *p)
{
	if (mkdir(path, 0755) != 0 && errno != EEXIST)
		return -1;
	return lchown(path, p->pw_uid, p->pw_gid);
}

/* WELCOME: the first person made (an admin), their language and keyboard (LANG.INF, the Desktop's), the machine's
 * time zone, Data grown if asked; the name into who: their session starts */
static void welcome(int c, const char *name, const char *pw, const char *opts, char *who, size_t n)
{
	char loc[16], kbd[8], zone[72], grow[8], out[1024], input[300], path[512];

	if (people() > 0) {
		put(c, "NO Someone has an account here already.\n");
		return;
	}
	if (sscanf(opts, "%15s %7s %71s %7s", loc, kbd, zone, grow) != 4 || !good_word(loc, 1) || !good_word(kbd, 0)) {
		put(c, "NO The form's request is not right.\n");
		return;
	}
	if (!good_zone(zone)) {
		put(c, "NO There is no such time zone.\n");
		return;
	}
	if (!pw[0]) {
		put(c, "NO A password, please.\n");
		return;
	}
	char *add[] = { ACCOUNT, "add", (char *)name, "-a", NULL };
	snprintf(input, sizeof(input), "%s\n", pw);
	int r = run_io(add, input, out, sizeof(out));
	explicit_bzero(input, sizeof(input));
	struct passwd *p = r == 0 ? getpwnam(name) : NULL;
	if (!p) {
		say("welcome: %s not made (account %d: %s)", name, r, out);
		put(c, r == 2 ? "NO That name cannot be used: a-z first, then a-z, 0-9, - and _.\n" :
		    "NO The account could not be made.\n");
		return;
	}
	/* their language and keyboard: ~/.config/gemx/LANG.INF, as the Desktop's Settings write it */
	snprintf(path, sizeof(path), "%s/.config", p->pw_dir);
	int ok = their_folder(path, p) == 0;
	snprintf(path, sizeof(path), "%s/.config/gemx", p->pw_dir);
	ok = ok && their_folder(path, p) == 0;
	snprintf(path, sizeof(path), "%s/.config/gemx/LANG.INF", p->pw_dir);
	FILE *f = ok ? fopen(path, "wxe") : NULL;
	if (f) {
		fprintf(f, "# the language and locale, keyboard, region and code pages chosen in the Desktop (D75, D103)\n");
		fprintf(f, "language = %.*s\n", (int)strcspn(loc, "_"), loc);
		fprintf(f, "locale = %s\n", loc);
		fprintf(f, "keyboards = %s%s\n", kbd, strcmp(kbd, "US") ? ",US" : "");
		fprintf(f, "keyboard = %s\n", kbd);
		ok = fchown(fileno(f), p->pw_uid, p->pw_gid) == 0;
		ok = (fclose(f) == 0) && ok;
	} else
		ok = 0;
	/* the machine's time zone: admind's TIMEZONE */
	unlink(LOCALTIME);
	snprintf(path, sizeof(path), "%s%s", ZONEINFO, zone);
	int tz = symlink(path, LOCALTIME) == 0;
	say("welcome: %s made, an admin; %s, keyboard %s (LANG.INF %s), time zone %s (%s)", name, loc, kbd,
	    ok ? "written" : "NOT written", zone, tz ? "set" : strerror(errno));
	if (!strcmp(grow, "yes")) {
		char *g[] = { SYSINSTALL, "grow", NULL };
		r = run_io(g, NULL, out, sizeof(out));
		say("welcome: Data grown: sysinstall grow %d", r);	/* (its own lines on the console) */
	}
	snprintf(who, n, "%s", name);
	put(c, "OK\n");
}

/* SPACE: how far Data can grow (sysinstall grow -n): "OK NOW THEN" in bytes, or "NO" */
static void space(int c)
{
	char *g[] = { SYSINSTALL, "grow", "-n", NULL }, out[256], ans[96];
	unsigned long long now, then;

	if (run_io(g, NULL, out, sizeof(out)) == 0 && sscanf(out, "data\t%llu\t%llu", &now, &then) == 2) {
		snprintf(ans, sizeof(ans), "OK %llu %llu\n", now, then);
		put(c, ans);
	} else
		put(c, "NO\n");
}

/* one request of the login form's; the name accepted into who */
static void request(int c, uid_t login_uid, char *who, size_t n)
{
	struct ucred cr;
	socklen_t cl = sizeof(cr);
	char line[128], pw[256];

	if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl) != 0 || cr.uid != login_uid ||
	    get_line(c, line, sizeof(line)) < 0) {
		close(c);
		return;
	}
	if (!strncmp(line, "LOGIN ", 6)) {
		if (get_line(c, pw, sizeof(pw)) >= 0 && password_ok(line + 6, pw)) {
			snprintf(who, n, "%s", line + 6);
			say("%s logged in", who);
			put(c, "OK\n");
		} else {
			sleep(1);
			say("%s: the password refused", line + 6);
			put(c, "NO\n");
		}
		explicit_bzero(pw, sizeof(pw));
	} else if (!strncmp(line, "WELCOME ", 8)) {
		char opts[160];

		if (get_line(c, pw, sizeof(pw)) >= 0 && get_line(c, opts, sizeof(opts)) >= 0)
			welcome(c, line + 8, pw, opts, who, n);
		else
			put(c, "NO The form's request is not right.\n");
		explicit_bzero(pw, sizeof(pw));
	} else if (!strcmp(line, "SPACE")) {
		space(c);
	} else if (!strcmp(line, "SHUTDOWN") || !strcmp(line, "RESTART")) {
		put(c, "OK\n");
		say("%s from the login form", line);
		init_says(line[0] == 'S' ? "poweroff" : "reboot");
	}
	close(c);
}

/* three ends within ten seconds: GEM does not start */
static int too_fast(time_t *ends, int *nend)
{
	time_t now = time(NULL);

	ends[(*nend)++ % 3] = now;
	return *nend >= 3 && now - ends[*nend % 3] < 10;
}

int main(void)
{
	char who[64];
	time_t ends[3] = { 0, 0, 0 };
	int nend = 0, st;
	struct passwd *lp;

	signal(SIGPIPE, SIG_IGN);
	setenv("PATH", "/System/bin", 1);
	if (!(lp = getpwnam(LOGIN_USER))) {
		say("no %s account: no login form", LOGIN_USER);
		return 1;
	}
	struct passwd login_pw = *lp;
	login_pw.pw_name = strdup(lp->pw_name);
	login_pw.pw_dir = strdup(lp->pw_dir);
	login_pw.pw_shell = strdup(lp->pw_shell);
	int s = listen_sock(lp->pw_gid);
	int first = autologin(who, sizeof(who));

	for (;;) {
		if (!first) {
			/* the login form */
			who[0] = 0;
			console_to(login_pw.pw_uid, login_pw.pw_gid);
			char *args[] = { "/X", LOGIN, NULL };
			pid_t gp = start_gem(&login_pw, args, -1);

			if (gp < 0) {
				say("the login form not started: %s", strerror(errno));
				sleep(5);
				continue;
			}
			say("the login form shown");
			for (;;) {
				struct pollfd p = { s, POLLIN, 0 };

				if (waitpid(gp, &st, WNOHANG) == gp)
					break;
				if (s >= 0 && poll(&p, 1, 250) > 0) {
					int c = accept4(s, NULL, NULL, SOCK_CLOEXEC);

					if (c >= 0)
						request(c, login_pw.pw_uid, who, sizeof(who));
				} else if (s < 0)
					usleep(250000);
			}
			end_processes(login_pw.pw_uid);
			if (!who[0]) {
				if (too_fast(ends, &nend)) {
					say("the login form ended three times at once: GEM does not start");
					return 2;
				}
				continue;
			}
		}
		first = 0;
		/* the person's session */
		struct passwd *pw = getpwnam(who);
		if (!pw || pw->pw_uid < 1000) {
			say("%s: no such person", who);
			if (too_fast(ends, &nend))
				return 2;
			continue;
		}
		struct passwd me = *pw;
		me.pw_name = strdup(pw->pw_name);
		me.pw_dir = strdup(pw->pw_dir);
		me.pw_shell = strdup(pw->pw_shell);
		console_to(me.pw_uid, me.pw_gid);
		media_to_person();
		int global = global_memory();
		if (global < 0)
			say("no global memory for %s: %s", who, strerror(errno));
		time_t t0 = time(NULL);
		pid_t gp = start_gem(&me, NULL, global);
		if (global >= 0)
			close(global);		/* the session's processes hold it */
		if (gp < 0) {
			say("GEM for %s not started", who);
			continue;
		}
		say("GEM started as %s", who);
		while (waitpid(gp, &st, 0) < 0 && errno == EINTR)
			;
		say("%s's session ended (%s %d)", who, WIFEXITED(st) ? "exit" : "signal",
		    WIFEXITED(st) ? WEXITSTATUS(st) : WTERMSIG(st));
		end_processes(me.pw_uid);
		console_to(0, 0);
		free(me.pw_name), free(me.pw_dir), free(me.pw_shell);
		if (time(NULL) - t0 < 10 && too_fast(ends, &nend)) {
			say("GEM ended three times at once: it does not start");
			return 2;
		}
	}
}
