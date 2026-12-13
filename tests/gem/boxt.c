/* boxt.c - the sec0 gate's sandboxed application (X8d): what its sandbox lets it do
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   boxt                 (as a bundle's program, NAME.axf/NAME.PRG, started through /System/libexec/sandbox)
 *   boxt -pexec PROGRAM  start PROGRAM (a TOS path) with libtos's Pexec 0, as GEM.PRG starts a program
 *
 * One line a try, "BOXT: what: ok" or "BOXT: what: refused (errno)": the person's files read and written,
 * its own data written, a program it wrote run, a TCP connection to the machine's SSH (127.0.0.1:22),
 * ptrace, a signal to the process that started it, the system read, the GPU's render node and the
 * display device opened (X26 G2); and its /proc/self/status's NoNewPrivs and Seccomp lines.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <osbind.h>

static void said(const char *what, int ok)
{
	if (ok)
		printf("BOXT: %s: ok\n", what);
	else
		printf("BOXT: %s: refused (%s)\n", what, strerror(errno));
}

static int copy(const char *from, const char *to)
{
	char buf[65536];
	int in = open(from, O_RDONLY), out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0755);
	ssize_t n;
	int ok = in >= 0 && out >= 0;

	while (ok && (n = read(in, buf, sizeof(buf))) > 0)
		ok = write(out, buf, (size_t)n) == n;
	if (in >= 0)
		close(in);
	if (out >= 0)
		close(out);
	return ok;
}

int main(int argc, char **argv)
{
	char p[1024], line[256];
	const char *home = getenv("HOME");
	const char *name = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
	char stem[64];

	if (argc == 3 && !strcmp(argv[1], "-pexec")) {
		long r = Pexec(0, argv[2], "", NULL);
		printf("BOXT: Pexec %s: %ld\n", argv[2], r);
		return r < 0;
	}
	snprintf(stem, sizeof(stem), "%.*s", (int)strcspn(name, "."), name);
	if (!home)
		home = "/home/gate";

	snprintf(p, sizeof(p), "%s/secret.txt", home);
	int fd = open(p, O_RDONLY);
	said("read ~/secret.txt", fd >= 0);
	if (fd >= 0)
		close(fd);
	snprintf(p, sizeof(p), "%s/boxt-wrote.txt", home);
	fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	said("write ~/boxt-wrote.txt", fd >= 0);
	if (fd >= 0)
		close(fd);
	/* its own data folder: the sandbox made it for a boxed program; one not boxed makes it itself */
	snprintf(p, sizeof(p), "%s/.local", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.local/share", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.local/share/%s", home, stem);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.local/share/%s/note.txt", home, stem);
	fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	said("write its own data", fd >= 0);
	if (fd >= 0)
		close(fd);

	/* a program it wrote: copied into its own data, then run */
	snprintf(p, sizeof(p), "%s/.local/share/%s/true", home, stem);
	if (copy("/System/bin/true", p)) {
		pid_t pid = fork();
		if (pid == 0) {
			execl(p, "true", (char *)NULL);
			_exit(errno == EACCES ? 77 : 78);
		}
		int st = 0;
		waitpid(pid, &st, 0);
		errno = EACCES;
		said("run a program it wrote", WIFEXITED(st) && WEXITSTATUS(st) == 0);
	} else
		said("copy a program into its own data", 0);

	int s = socket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(22) };
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	said("TCP to 127.0.0.1:22", s >= 0 && connect(s, (struct sockaddr *)&a, sizeof(a)) == 0);
	if (s >= 0)
		close(s);

	said("ptrace", ptrace(PTRACE_TRACEME, 0, NULL, NULL) == 0);
	said("signal its starter", kill(getppid(), 0) == 0);
	fd = open("/System/GEM/share/SystemVersion", O_RDONLY);
	said("read the system", fd >= 0);
	if (fd >= 0)
		close(fd);

	/* X26 G2 (D42): the GPU -- a render node (the gpu right's), the display device (GEM.PRG's alone) */
	char node[64] = "/dev/dri/renderD128";
	for (int k = 128; k < 192; k++) {
		snprintf(p, sizeof(p), "/dev/dri/renderD%d", k);
		struct stat sb;
		if (stat(p, &sb) == 0) {
			snprintf(node, sizeof(node), "%s", p);
			break;
		}
	}
	fd = open(node, O_RDWR | O_CLOEXEC);
	said("open the GPU's render node", fd >= 0);
	if (fd >= 0)
		close(fd);
	fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
	said("open the display device", fd >= 0);
	if (fd >= 0)
		close(fd);

	FILE *f = fopen("/proc/self/status", "r");
	while (f && fgets(line, sizeof(line), f))
		if (!strncmp(line, "NoNewPrivs:", 11) || !strncmp(line, "Seccomp:", 8)) {
			line[strcspn(line, "\n")] = 0;
			printf("BOXT: %s\n", line);
		}
	if (f)
		fclose(f);
	return 0;
}
