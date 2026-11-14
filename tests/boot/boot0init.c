/* boot0init.c - X0's test program: process 1 on the first Gem-X disk (gate boot0)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Built static with musl and clang in the build VM.  Mounts /proc and /sys, prints what the
 * gate checks (the kernel, the CPUs it brought up, preemption, the hardening it reports),
 * writes and reads a file on a tmpfs, starts a second thread on every CPU, then powers the
 * machine off.  Every line the gate reads starts with "BOOT0 ".
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>

static void say(const char *fmt, const char *a)
{
	printf("BOOT0 ");
	printf(fmt, a);
	printf("\n");
	fflush(stdout);
}

static const char *first_line(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "r");
	if (!f)
		return "(none)";
	if (!fgets(buf, (int)n, f))
		buf[0] = 0;
	fclose(f);
	buf[strcspn(buf, "\n")] = 0;
	return buf;
}

static void *spin(void *arg)
{
	long cpu = (long)arg;
	cpu_set_t set;
	CPU_ZERO(&set);
	CPU_SET(cpu, &set);
	if (sched_setaffinity(0, sizeof set, &set) != 0)
		return (void *)1;
	sched_yield();
	return sched_getcpu() == cpu ? NULL : (void *)2;
}

int main(void)
{
	struct utsname u;
	char buf[256], num[32];
	long ncpu, ok = 0;

	mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mount("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=1777");
	mount("securityfs", "/sys/kernel/security", "securityfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);

	uname(&u);
	say("hello from process 1 (pid %s)", getpid() == 1 ? "1" : "not 1");
	say("kernel %s", u.release);
	say("version %s", u.version);
	say("machine %s", u.machine);
	say("cmdline %s", first_line("/proc/cmdline", buf, sizeof buf));
	say("root %s", first_line("/proc/self/mountinfo", buf, sizeof buf));
	say("lockdown %s", first_line("/sys/kernel/security/lockdown", buf, sizeof buf));
	say("lsm %s", first_line("/sys/kernel/security/lsm", buf, sizeof buf));

	/* the root is read-only: writing there must fail, the tmpfs must work */
	int fd = open("/gemx-write-test", O_CREAT | O_WRONLY, 0644);
	say("root read-only %s", fd < 0 && errno == EROFS ? "yes" : "NO");
	if (fd >= 0)
		close(fd);
	fd = open("/tmp/t", O_CREAT | O_RDWR, 0600);
	if (fd >= 0 && write(fd, "gemx", 4) == 4 && lseek(fd, 0, SEEK_SET) == 0 &&
	    read(fd, buf, 4) == 4 && memcmp(buf, "gemx", 4) == 0)
		say("tmpfs %s", "ok");
	else
		say("tmpfs %s", "FAILED");

	/* SMP: one thread pinned to each CPU the kernel brought up */
	ncpu = sysconf(_SC_NPROCESSORS_ONLN);
	snprintf(num, sizeof num, "%ld", ncpu);
	say("cpus %s", num);
	for (long i = 0; i < ncpu && i < 64; i++) {
		pthread_t t;
		void *r = (void *)3;
		if (pthread_create(&t, NULL, spin, (void *)i) == 0)
			pthread_join(t, &r);
		if (r == NULL)
			ok++;
	}
	snprintf(num, sizeof num, "%ld/%ld", ok, ncpu);
	say("threads ran on cpus %s", num);

	say("%s", "done, powering off");
	sync();
	reboot(RB_POWER_OFF);
	for (;;)
		pause();
}
