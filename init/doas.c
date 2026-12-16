/* doas.c - a command as root, asked of admind with an admin's name and password (X28g)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   doas [-a ADMIN] COMMAND [ARG ...]
 *
 * GemX has no setuid program (D22) and no one logs in as root: an admin's commands as root go through
 * admind, as the Desktop's settings and appinst's installs do.  doas asks for the password of ADMIN
 * (default: the person running it, who must then be an admin -- in wheel) on the terminal, and sends
 * admind its RUN: the command, its folder and TERM, and its own stdin, stdout and stderr, on which admind
 * runs the command as root (PATH /System/bin, HOME /var/root) and logs it.  Ctrl-C, Ctrl-\, a closed
 * terminal and a new window size are passed on; doas cannot be suspended.  Its exit code is the
 * command's (127: not found; 1: refused, the reason on stderr).  The password is asked every time.
 * On the live system (X24b) its person, who has none, presses Return.  Run by root, it runs COMMAND.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <termios.h>
#include <unistd.h>

#define SOCK "/run/admin.sock"

static int sock = -1;

static void usage(void)
{
	fprintf(stderr, "usage: doas [-a admin] command [argument ...]\n");
	exit(1);
}

static void put(const void *b, size_t n)
{
	const char *p = b;

	while (n) {
		ssize_t w = write(sock, p, n);

		if (w < 0 && errno == EINTR)
			continue;
		if (w <= 0)
			return;
		p += w, n -= (size_t)w;
	}
}

/* the password from the terminal, its echo off */
static int ask(const char *prompt, char *pw, size_t n)
{
	FILE *tty = fopen("/dev/tty", "r+e");
	struct termios t, quiet;
	int got;

	if (!tty)
		return -1;
	fputs(prompt, tty);
	fflush(tty);
	if (tcgetattr(fileno(tty), &t) == 0) {
		quiet = t;
		quiet.c_lflag &= ~(tcflag_t)(ECHO | ECHONL);
		tcsetattr(fileno(tty), TCSAFLUSH, &quiet);
	}
	got = fgets(pw, (int)n, tty) != NULL;
	tcsetattr(fileno(tty), TCSAFLUSH, &t);
	fputc('\n', tty);
	fclose(tty);
	if (!got)
		return -1;
	pw[strcspn(pw, "\r\n")] = 0;
	return 0;
}

/* a signal the terminal sent doas: passed on to the command (write is safe here) */
static void pass(int s)
{
	char b[16];
	int n = snprintf(b, sizeof(b), "SIG %d\n", s);

	if (sock >= 0 && write(sock, b, (size_t)n) < 0)
		;
}

int main(int argc, char **argv)
{
	const char *admin = NULL;
	int o;

	while ((o = getopt(argc, argv, "+a:")) != -1) {
		if (o == 'a')
			admin = optarg;
		else
			usage();
	}
	if (optind >= argc)
		usage();
	if (getuid() == 0) {
		execvp(argv[optind], argv + optind);
		fprintf(stderr, "doas: %s: %s\n", argv[optind], strerror(errno));
		return 127;
	}
	struct passwd *me = getpwuid(getuid());
	char who[64], pw[256], prompt[160], cwd[4096];

	if (!admin && !me) {
		fprintf(stderr, "doas: who are you?\n");
		return 1;
	}
	snprintf(who, sizeof(who), "%s", admin ? admin : me->pw_name);
	if (strpbrk(who, "\n ")) {
		fprintf(stderr, "doas: %s: not a name\n", who);
		return 1;
	}
	snprintf(prompt, sizeof(prompt), "doas (%s) password: ", who);
	if (ask(prompt, pw, sizeof(pw)) != 0) {
		fprintf(stderr, "doas: no terminal to ask the password on\n");
		return 1;
	}
	if (!getcwd(cwd, sizeof(cwd)))
		snprintf(cwd, sizeof(cwd), "/");

	/* the data: the folder, TERM, the arguments, each ending in a NUL */
	size_t len = strlen(cwd) + 1 + strlen(getenv("TERM") ? getenv("TERM") : "") + 1;
	for (int k = optind; k < argc; k++)
		len += strlen(argv[k]) + 1;
	char *data = malloc(len), *p = data;
	if (!data)
		return 1;
	p = stpcpy(p, cwd) + 1;
	p = stpcpy(p, getenv("TERM") ? getenv("TERM") : "") + 1;
	for (int k = optind; k < argc; k++)
		p = stpcpy(p, argv[k]) + 1;

	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", SOCK);
	sock = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (sock < 0 || connect(sock, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
		explicit_bzero(pw, sizeof(pw));
		fprintf(stderr, "doas: admind: %s\n", strerror(errno));
		return 1;
	}
	char head[512];
	int hl = snprintf(head, sizeof(head), "ADMIN %s\n%s\nRUN\nLEN %zu\n", who, pw, len);
	explicit_bzero(pw, sizeof(pw));
	put(head, (size_t)hl);
	explicit_bzero(head, sizeof(head));
	put(data, len);
	free(data);

	/* the terminal: stdin, stdout and stderr, with one byte */
	int fds[3] = { 0, 1, 2 };
	char b = 'F';
	struct iovec io = { &b, 1 };
	union { struct cmsghdr h; char buf[CMSG_SPACE(sizeof(fds))]; } u;
	struct msghdr m = { .msg_iov = &io, .msg_iovlen = 1, .msg_control = u.buf, .msg_controllen = sizeof(u.buf) };
	struct cmsghdr *h = CMSG_FIRSTHDR(&m);
	h->cmsg_level = SOL_SOCKET;
	h->cmsg_type = SCM_RIGHTS;
	h->cmsg_len = CMSG_LEN(sizeof(fds));
	memcpy(CMSG_DATA(h), fds, sizeof(fds));
	if (sendmsg(sock, &m, 0) != 1) {
		fprintf(stderr, "doas: admind: %s\n", strerror(errno));
		return 1;
	}

	struct sigaction sa2 = { .sa_handler = pass };
	sigemptyset(&sa2.sa_mask);
	sigaction(SIGINT, &sa2, NULL);
	sigaction(SIGQUIT, &sa2, NULL);
	sigaction(SIGTERM, &sa2, NULL);
	sigaction(SIGHUP, &sa2, NULL);
	sigaction(SIGWINCH, &sa2, NULL);
	signal(SIGTSTP, SIG_IGN);
	signal(SIGTTIN, SIG_IGN);
	signal(SIGTTOU, SIG_IGN);
	signal(SIGPIPE, SIG_IGN);

	/* the answer: "OK code" or "NO why" */
	char ans[512];
	size_t al = 0;
	for (;;) {
		ssize_t r = read(sock, ans + al, 1);

		if (r < 0 && errno == EINTR)
			continue;
		if (r <= 0 || ans[al] == '\n' || al + 2 >= sizeof(ans))
			break;
		al++;
	}
	ans[al] = 0;
	if (!strncmp(ans, "OK ", 3))
		return atoi(ans + 3);
	fprintf(stderr, "doas: %s\n", !strncmp(ans, "NO ", 3) ? ans + 3 : "admind gave no answer");
	return 1;
}
