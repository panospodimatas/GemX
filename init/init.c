/* init.c - GemX's INIT: process 1 (X2; from the NetBSD edition's init/init.c, D11)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/init, started by the kernel (init= in its built-in command line).  It does the
 * start-up, each step a line on the console ("GemX INIT: ..."), in this order:
 *   1. the kernel's file systems: /proc, /sys, /dev (devtmpfs), /dev/pts, /dev/shm, /run
 *      Then the boot screen (/System/libexec/bootscreen): the firmware's framebuffer first, the GPU's card
 *      once the modules bring its driver; GEM.PRG takes the screen from it, or, with GEM off, INIT ends
 *      it before "ready".  Where the console is the screen (a VT), INIT's lines go into the kernel's log
 *      meanwhile (console_to_log), so no text reaches the screen.
 *   2. the modules: every device's MODALIAS matched against /System/Modules/modules.alias, the
 *      module and what it depends on (modules.dep) loaded with finit_module; again while new
 *      devices appear, and later for each device the kernel adds (its uevents).  No kmod, no helper
 *      the kernel starts (CONFIG_MODPROBE_PATH is empty).  The firmware the drivers ask for comes
 *      from /System/Drivers/Firmware (D8).
 *   3. Data (the partition labelled GemX-Data): e2fsck -p, then /var; its folders; the two
 *      overlays, /Applications (/System/GEM/Applications + /var/Applications) and
 *      /System/Settings (the slot's defaults + /var/Settings); /home from /var/home; /tmp and
 *      /Media as case-folded tmpfs (D26, D27; what disk0init proved in X1).  The live system (X24b:
 *      the ISO's slot, its dm-verity device gemx-live) without a GemX-Data: Data in memory, a
 *      case-folded tmpfs on /var, and in it the live person, an admin with no password whose session
 *      starts without the login form.  The clock set from Data's saved time when it is behind it (X28g: a
 *      Raspberry Pi has no clock of its own); the time saved again at the shutdown and every hour.  The slot's
 *      system accounts (_dhcpcd, _gem, _chrony ...) added to Data's account files where they lack one
 *   4. swap: the partition GemX-Swap through dm-crypt (AES-XTS, a random key made at each
 *      boot and never stored), a fresh swap header, swapon
 *   5. the machine's name and the network (network.inf, the Desktop's Settings): lo up; the modules
 *      modules.inf names; address = dhcp: dhcpcd, or A.B.C.D/N: that address on the wired interface,
 *      router and dns; wifi and wifi_key: wpa_supplicant on each wireless interface (X9a); network time,
 *      chronyd from time's servers (X28g: pool.ntp.org's pool unless network.inf names others; off: none)
 *   6. the first person, when Data holds /var/db/gem/first-person (a headless install: the
 *      gates, a server): the account made by /System/libexec/account, their SSH key added
 *      then the firewall (nftables): in, only replies, DHCP, ICMP and SSH when it is on; out, everything
 *   7. sshd when network.inf says ssh = on: keys only (/System/share/ssh/sshd_config), the host key made
 *      once on Data (/var/db/ssh)
 *   8. GEM: sessiond (/System/libexec/sessiond: the login form, the person's GEM.PRG), unless
 *      /var/db/gem/GEM.OFF is there -- then the display and /run/gem are the first person's, for
 *      a GEM.PRG they start themselves (the gates, over SSH); admind (/System/libexec/admind: an
 *      admin's changes to the machine's settings, applications and accounts, asked with their
 *      password on /run/admin.sock -- no setuid programs, no root login)
 * and says "ready".  Then it reaps orphans, restarts a server that ends (at most 5 times a
 * minute), and listens on /run/init.ctl: "status" for anyone; "poweroff", "reboot",
 * "settime SECONDS" (libtos's Shutdown, Tsetdate, Tsettime) and "gem on|off" (GEM.OFF away or
 * made: GEM at the next start or not) for root and the admins (group
 * wheel), checked by the socket's peer credentials.  SIGTERM reboots,
 * SIGUSR2 powers off, Ctrl-Alt-Del (SIGINT) reboots.  The shutdown: the servers stopped, then
 * every process, swap off and its dm-crypt device removed, the file systems unmounted (Data
 * read-only if still busy), then the machine off or restarted.
 *
 * Run by any other name, or not as process 1, it is the client: poweroff, reboot, "init status".
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <ftw.h>
#include <grp.h>
#include <linux/dm-ioctl.h>
#include <linux/fs.h>
#include <linux/landlock.h>
#include <linux/netlink.h>
#include <linux/reboot.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <poll.h>
#include <pwd.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/random.h>
#include <sys/reboot.h>
#include <sys/signalfd.h>
#include <sys/klog.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/swap.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>
#include "console.h"

#ifndef FS_CASEFOLD_FL
#define FS_CASEFOLD_FL 0x40000000
#endif

#define CTL		"/run/init.ctl"
#define MODULES		"/System/Modules"
#define NETWORK_INF	"/etc/network.inf"
#define MODULES_INF	"/etc/modules.inf"
#define WPA_CONF	"/run/wpa_supplicant.conf"
#define WPA_DIR		"/run/wpa_supplicant"
#define CHRONY_DIR	"/run/chrony"
#define CHRONY_CONF	CHRONY_DIR "/chrony.conf"
#define TIME_FILE	"/var/db/time"		/* X28g: the time kept on Data, seconds since 1970 */
#define FIRST_PERSON	"/var/db/gem/first-person"
#define GEM_OFF		"/var/db/gem/GEM.OFF"
#define NFT		"/System/bin/nft"
#define UPDATE		"/System/libexec/update"
#define BOOTSCREEN	"/System/libexec/bootscreen"
#define ACCOUNT		"/System/libexec/account"
#define PATH		"/System/bin:/System/GEM/bin"

extern char **environ;

static int problems;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void say(const char *fmt, ...)
{
	va_list ap;

	printf("GemX INIT: ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	fflush(stdout);
}

static void step(const char *what, int ok)
{
	if (!ok) {
		problems++;
		say("%s: FAILED", what);
	}
}

static int read_file(const char *path, char *buf, size_t len)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0)
		return -1;
	n = read(fd, buf, len - 1);
	close(fd);
	if (n < 0)
		return -1;
	buf[n] = 0;
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == ' '))
		buf[--n] = 0;
	return 0;
}

static int write_file(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	ssize_t n;

	if (fd < 0)
		return -1;
	n = write(fd, text, strlen(text));
	close(fd);
	return n == (ssize_t)strlen(text) ? 0 : -1;
}

/* Where the console is the screen (a VT: the Mac mini's console=tty0) and the boot screen is there, INIT's
 * lines and its children's go into the kernel's log (dmesg, the boot log's kernel.log) instead: nothing is
 * written to the screen's console, so fbcon's deferred takeover never comes and the pictures stay, the
 * firmware's, the boot program's, bootscreen's, until GEM.PRG's.  (printk.devkmsg=on on that command line,
 * tools/mkdisk.py: every line kept; the kernel's loglevel=3 keeps them off the screen.)  Returns 1 if so. */
static int console_to_log(const char *bootscreen)
{
	int fd;

	if (access(bootscreen, X_OK) || !console_is_screen())
		return 0;
	if ((fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC)) < 0)
		return 0;
	fflush(stdout);
	dup2(fd, 1);
	dup2(fd, 2);
	close(fd);
	return 1;
}

/* the console back on INIT's output (with GEM off, once the boot screen has ended) */
static void console_back(void)
{
	int fd = open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);

	if (fd < 0)
		return;
	fflush(stdout);
	dup2(fd, 1);
	dup2(fd, 2);
	close(fd);
}

/* a program started, not waited for: its pid, or -1.  Its input is /dev/null (the account tool
 * reads a password from its input: never the console's), its signals INIT's blocked ones unblocked. */
static pid_t spawn(char *const argv[])
{
	const char *path = argv[0];
	pid_t pid;
	int err;
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t none;

	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawnattr_init(&at);
	sigemptyset(&none);
	posix_spawnattr_setsigmask(&at, &none);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK);
	err = posix_spawn(&pid, path, &fa, &at, argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (err) {
		say("%s: %s", path, strerror(err));
		return -1;
	}
	return pid;
}

/* a program and its arguments, waited for: its exit code, -1 if it didn't start or was killed */
static int run(const char *path, ...)
{
	char *argv[16];
	va_list ap;
	pid_t pid;
	int n = 0, status;

	argv[n++] = (char *)path;
	va_start(ap, path);
	while (n < 15 && (argv[n] = va_arg(ap, char *)) != NULL)
		n++;
	va_end(ap);
	argv[n] = NULL;
	if ((pid = spawn(argv)) < 0)
		return -1;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR)
			return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* a settings file's "key = value" (network.inf); DEF when it isn't there */
static void setting(const char *path, const char *key, char *out, size_t len, const char *def)
{
	FILE *f = fopen(path, "re");
	char line[512];

	snprintf(out, len, "%s", def);
	while (f && fgets(line, sizeof(line), f)) {
		char *eq = strchr(line, '='), *k = line, *v;

		if (!eq || line[0] == '#' || line[0] == ';')
			continue;
		*eq = 0;
		v = eq + 1;
		while (*k == ' ' || *k == '\t')
			k++;
		for (char *e = eq - 1; e >= k && (*e == ' ' || *e == '\t'); e--)
			*e = 0;
		while (*v == ' ' || *v == '\t')
			v++;
		v[strcspn(v, "\r\n")] = 0;
		for (char *e = v + strlen(v) - 1; e >= v && (*e == ' ' || *e == '\t'); e--)
			*e = 0;
		if (strcasecmp(k, key) == 0) {
			snprintf(out, len, "%s", v);
			break;
		}
	}
	if (f)
		fclose(f);
}

static int yes(const char *v)
{
	return !strcasecmp(v, "on") || !strcasecmp(v, "yes") || !strcmp(v, "1");
}

/* ---- 1. the kernel's file systems ------------------------------------------------------------- */

/* make the root of a fresh case-folding tmpfs fold (the +F flag on the empty folder, D27) */
static int fold_dir(const char *path)
{
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	int flags = 0, r = -1;

	if (fd < 0)
		return -1;
	if (ioctl(fd, FS_IOC_GETFLAGS, &flags) == 0) {
		flags |= FS_CASEFOLD_FL;
		r = ioctl(fd, FS_IOC_SETFLAGS, &flags);
	}
	close(fd);
	return r;
}

static int mounted(const char *what, const char *where, const char *type, unsigned long flags, const char *opts)
{
	if (mount(what, where, type, flags, opts) == 0 || errno == EBUSY)
		return 1;
	say("mount %s on %s: %s", type ? type : what, where, strerror(errno));
	return 0;
}

static void gem68_format(void);

static void kernel_fs(void)
{
	int ok = mounted("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, "hidepid=invisible") &
		 mounted("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) &
		 mounted("devtmpfs", "/dev", "devtmpfs", MS_NOSUID | MS_NOEXEC, "mode=0755");

	mkdir("/dev/pts", 0755);
	mkdir("/dev/shm", 01777);
	ok &= mounted("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "mode=0620,ptmxmode=0666,gid=5");
	ok &= mounted("tmpfs", "/dev/shm", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777");
	ok &= mounted("tmpfs", "/run", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755");
	/* the LSMs' files: lockdown's state, IPE's policies (X8d) */
	ok &= mounted("securityfs", "/sys/kernel/security", "securityfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	/* the TOS layer's PIPE:name (FIFOs) and SHM:name (/dev/shm): everyone's, sticky */
	if (mkdir("/run/pipe", 01777) == 0 || errno == EEXIST)
		chmod("/run/pipe", 01777);
	step("kernel file systems", ok);
	gem68_format();
}

/* X12: an Atari program (a TOS executable, 601Ah) is GEM68's to run, whoever starts it -- the Desktop, a
 * GEMDOS Pexec, a shell: the kernel's binfmt_misc gives it GEM68.PRG (its path its first argument).  F: the
 * interpreter opened now, root's, so no later change of the name reaches it */
static void gem68_format(void)
{
	static const char rule[] = ":GEM68:M::\\x60\\x1a::/System/GEM/libexec/GEM68.PRG:F";
	if (access("/System/GEM/libexec/GEM68.PRG", X_OK) != 0) {	/* a system without GEM (X13b's core slot) */
		say("Atari programs: no GEM68 in this system");
		return;
	}
	int ok = mounted("binfmt_misc", "/proc/sys/fs/binfmt_misc", "binfmt_misc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	if (ok && access("/proc/sys/fs/binfmt_misc/GEM68", F_OK) != 0) {
		int fd = open("/proc/sys/fs/binfmt_misc/register", O_WRONLY | O_CLOEXEC);
		ok = fd >= 0 && write(fd, rule, sizeof(rule) - 1) == (ssize_t)(sizeof(rule) - 1);
		if (fd >= 0)
			close(fd);
	}
	step("Atari programs given to GEM68 (binfmt_misc)", ok);
}

/* ---- 2. the modules --------------------------------------------------------------------------- */

struct alias {
	char *pattern, *module;
	size_t lit;			/* the pattern's plain start ("pci:v", "acpi"): compared before fnmatch */
};

static struct alias *aliases;
static int naliases, nloaded;
static char **seen;			/* the device aliases already matched (each one once: cpu0..cpuN share one) */
static int nseen, capseen;
static char **failed;			/* modules that would not load: not tried again */
static int nfailed, capfailed;

static void load_aliases(void)
{
	FILE *f = fopen(MODULES "/modules.alias", "re");
	char line[512], pat[300], mod[100];
	int cap = 0;

	while (f && fgets(line, sizeof(line), f)) {
		if (sscanf(line, "alias %299s %99s", pat, mod) != 2)
			continue;
		if (naliases == cap) {
			cap = cap ? cap * 2 : 1024;
			aliases = realloc(aliases, cap * sizeof(*aliases));
		}
		aliases[naliases].pattern = strdup(pat);
		aliases[naliases].module = strdup(mod);
		aliases[naliases].lit = strcspn(pat, "*?[\\");
		naliases++;
	}
	if (f)
		fclose(f);
}

static int in_list(char **list, int n, const char *s)
{
	for (int i = 0; i < n; i++)
		if (!strcmp(list[i], s))
			return 1;
	return 0;
}

static void add_list(char ***list, int *n, int *cap, const char *s)
{
	if (*n == *cap) {
		*cap = *cap ? *cap * 2 : 256;
		*list = realloc(*list, *cap * sizeof(**list));
	}
	(*list)[(*n)++] = strdup(s);
}

/* "virtio-net" and "virtio_net" are one module (the kernel's rule) */
static void module_name(char *s)
{
	for (; *s; s++)
		if (*s == '-')
			*s = '_';
}

static int module_live(const char *name)
{
	char path[160];
	struct stat st;

	snprintf(path, sizeof(path), "/sys/module/%s", name);
	return stat(path, &st) == 0;
}

static int load_module(const char *name, int depth);

/* the ESP's EFI/GEMX/BOOTLOG (a test stick's): each module said before it loads too, so the boot log shows
 * the one a machine hangs in */
static int modules_said;

/* modules.dep: "name: dep1 dep2" (names without .ko, made by tools/kernel.py); -1 if one of them did not load */
static int load_deps(const char *name, int depth)
{
	FILE *f = fopen(MODULES "/modules.dep", "re");
	char line[1024];
	size_t n = strlen(name);
	int r = 0;

	while (f && fgets(line, sizeof(line), f)) {
		if (strncmp(line, name, n) || line[n] != ':')
			continue;
		char *save;

		/* strtok_r: load_module comes back here for the dependency's own dependencies */
		for (char *t = strtok_r(line + n + 1, " \t\r\n", &save); t; t = strtok_r(NULL, " \t\r\n", &save)) {
			char dep[100];

			snprintf(dep, sizeof(dep), "%s", t);
			if (load_module(dep, depth + 1))
				r = -1;
		}
		break;
	}
	if (f)
		fclose(f);
	return r;
}

/* the module's parameters from the kernel's command line (MODULE.PARAM=VALUE, as modprobe takes them;
 * '-' and '_' the same in the name), space-separated into out; quoted values kept whole */
static void module_params(const char *name, char *out, size_t len)
{
	char line[4096];
	size_t n = strlen(name), o = 0;

	out[0] = 0;
	if (read_file("/proc/cmdline", line, sizeof(line)))
		return;
	for (char *p = line; *p; ) {
		while (*p == ' ')
			p++;
		char *t = p;
		int quoted = 0;
		while (*p && (quoted || *p != ' '))
			quoted ^= *p++ == '"';
		size_t tl = (size_t)(p - t), k;
		for (k = 0; k < n && k < tl; k++)
			if (t[k] != name[k] && !((t[k] == '-' || t[k] == '_') && (name[k] == '-' || name[k] == '_')))
				break;
		if (k == n && tl > n + 1 && t[n] == '.' && o + tl - n + 1 < len) {
			if (o)
				out[o++] = ' ';
			memcpy(out + o, t + n + 1, tl - n - 1);
			o += tl - n - 1;
			out[o] = 0;
		}
	}
}

/* HD Audio: a controller's driver (Intel HDA, Sound Open Firmware, AVS) binds each codec it finds as it starts,
 * to the generic codec driver for good when the codec's own isn't there yet -- so every codec module
 * (snd_hda_codec_*, a few dozen small ones) loads before a controller's does */
static int hda_controller(const char *name)
{
	return !strcmp(name, "snd_hda_intel") || !strncmp(name, "snd_sof_pci", 11) || !strncmp(name, "snd_soc_avs", 11);
}

static void hda_codecs(int depth)
{
	DIR *d = opendir(MODULES);
	struct dirent *e;
	char name[100];

	while (d && (e = readdir(d))) {
		if (strncmp(e->d_name, "snd_hda_codec_", 14))
			continue;
		snprintf(name, sizeof(name), "%s", e->d_name);
		char *dot = strchr(name, '.');
		if (dot)
			*dot = 0;
		load_module(name, depth + 1);
	}
	if (d)
		closedir(d);
}

#ifndef MODULE_INIT_COMPRESSED_FILE
#define MODULE_INIT_COMPRESSED_FILE 4
#endif

static int load_module(const char *mod, int depth)
{
	char name[100], path[200], params[512];
	int fd, r, flags = 0;

	snprintf(name, sizeof(name), "%s", mod);
	module_name(name);
	if (depth > 8 || module_live(name))
		return 0;
	if (in_list(failed, nfailed, name))
		return -1;
	/* a dependency that did not load leaves the module's symbols unknown (finit_module: ENOENT): said, not
	 * tried, not a failed step -- the dependency's own failure counted if it was one (edac_mce_amd finds no
	 * device in a VM on an AMD CPU, amd64_edac needs it) */
	if (load_deps(name, depth)) {
		say("module %s: a module it needs did not load", name);
		add_list(&failed, &nfailed, &capfailed, name);
		return -1;
	}
	if (hda_controller(name))
		hda_codecs(depth);
	/* D8: the PC's modules are zstd-compressed (name.ko.zst), the kernel unpacks them */
	snprintf(path, sizeof(path), MODULES "/%s.ko.zst", name);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) >= 0)
		flags = MODULE_INIT_COMPRESSED_FILE;
	else {
		snprintf(path, sizeof(path), MODULES "/%s.ko", name);
		fd = open(path, O_RDONLY | O_CLOEXEC);
	}
	if (fd < 0) {
		say("module %s: %s", name, strerror(errno));
		add_list(&failed, &nfailed, &capfailed, name);
		return -1;
	}
	module_params(name, params, sizeof(params));
	if (modules_said)
		say("module %s: loading", name);
	r = syscall(SYS_finit_module, fd, params, flags);
	close(fd);
	if (r && errno != EEXIST) {
		/* with every driver (D8), a module whose alias matched may find no device of its kind there
		 * (a laptop's driver on a desktop, a CPU feature's on another CPU), or its device already taken:
		 * said, not a failed step */
		int quiet = errno == ENODEV || errno == ENXIO || errno == EBUSY;
		say("module %s: %s", name, strerror(errno));
		add_list(&failed, &nfailed, &capfailed, name);
		if (!quiet)
			problems++;
		return -1;
	}
	say("module %s%s%s", name, params[0] ? " " : "", params);
	nloaded++;
	return 0;
}

/* a device's alias (its MODALIAS) against modules.alias: every module it names, once per alias */
static void match_alias(const char *ma)
{
	if (!ma[0] || in_list(seen, nseen, ma))
		return;
	add_list(&seen, &nseen, &capseen, ma);
	for (int a = 0; a < naliases; a++)
		if (!strncmp(aliases[a].pattern, ma, aliases[a].lit) && fnmatch(aliases[a].pattern, ma, 0) == 0)
			load_module(aliases[a].module, 0);
}

static int collect_modalias(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
	char ma[512];

	(void)st;
	if (type == FTW_F && strcmp(path + ftw->base, "modalias") == 0 && read_file(path, ma, sizeof(ma)) == 0)
		match_alias(ma);
	return 0;
}

/* the kernel's uevents (netlink), open before the first look at /sys so no device is missed between */
static int uevents = -1;

static void uevent_socket(void)
{
	struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	int size = 4 << 20;

	uevents = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, NETLINK_KOBJECT_UEVENT);
	if (uevents < 0 || bind(uevents, (struct sockaddr *)&a, sizeof(a)) < 0) {
		say("no uevents: %s", strerror(errno));
		if (uevents >= 0)
			close(uevents);
		uevents = -1;
		return;
	}
	setsockopt(uevents, SOL_SOCKET, SO_RCVBUFFORCE, &size, sizeof(size));
}

/* a display, input, sound or USB printer device that came after the console was given out (session_devices;
 * sessiond at a log-in) follows the console: its owner is the display's, /dev/dri/card0's -- _gem's while the login form
 * shows, the person's in a session, root's before either (then nothing is changed) */
static void device_follows_console(const char *devname)
{
	struct stat st;
	char path[300];

	if (strncmp(devname, "dri/card", 8) && strncmp(devname, "dri/renderD", 11) && strncmp(devname, "accel/accel", 11) &&
	    strncmp(devname, "input/event", 11) && strncmp(devname, "snd/", 4) && strncmp(devname, "usb/lp", 6))
		return;
	if (stat("/dev/dri/card0", &st) || st.st_uid == 0)
		return;
	snprintf(path, sizeof(path), "/dev/%s", devname);
	if (chown(path, st.st_uid, st.st_gid) == 0 && chmod(path, 0600) == 0)
		say("%s for uid %u", path, (unsigned)st.st_uid);
}

/* devices that came since: an "add" with a MODALIAS brings its module (a USB stick's radio, a game pad, a
 * USB sound card or printer plugged in later); one with a device file follows the console (devtmpfs made it, root's,
 * before the kernel sent the uevent) */
static void uevents_read(void)
{
	char buf[8192];
	ssize_t n;

	while (uevents >= 0 && (n = recv(uevents, buf, sizeof(buf) - 1, 0)) > 0) {
		buf[n] = 0;
		if (strncmp(buf, "add@", 4))
			continue;
		for (char *p = buf + strlen(buf) + 1; p < buf + n; p += strlen(p) + 1) {
			if (!strncmp(p, "MODALIAS=", 9))
				match_alias(p + 9);
			else if (!strncmp(p, "DEVNAME=", 8))
				device_follows_console(p + 8);
		}
	}
}

static void modules(void)
{
	int before, round = 0;

	/* D8: the firmware files the drivers ask for, from the slot (IPE lets the kernel read them only there) */
	write_file("/sys/module/firmware_class/parameters/path", "/System/Drivers/Firmware");
	uevent_socket();
	load_aliases();
	if (!naliases) {
		say("modules: none in " MODULES);
		return;
	}
	do {
		before = nloaded;
		nftw("/sys/devices", collect_modalias, 32, FTW_PHYS);
		uevents_read();
	} while (nloaded > before && ++round < 8);	/* a driver may bring new devices */
	say("modules: %d loaded for %d devices", nloaded, nseen);
}

/* ---- 3. Data, the overlays, /home, /tmp, /Media ----------------------------------------------- */

/* the block device whose GPT partition name is NAME, as /dev/vdaN */
static int find_partition(const char *name, char *dev, size_t len)
{
	DIR *d = opendir("/sys/class/block");
	struct dirent *e;
	char path[512], buf[1024], want[128];

	if (!d)
		return -1;
	snprintf(want, sizeof(want), "PARTNAME=%s\n", name);
	while ((e = readdir(d))) {
		snprintf(path, sizeof(path), "/sys/class/block/%s/uevent", e->d_name);
		if (read_file(path, buf, sizeof(buf) - 1))
			continue;
		strcat(buf, "\n");
		if (strstr(buf, want)) {
			snprintf(dev, len, "/dev/%s", e->d_name);
			closedir(d);
			return 0;
		}
	}
	closedir(d);
	return -1;
}

static void folder(const char *path, mode_t mode, uid_t uid)
{
	if (mkdir(path, mode) == 0 || errno == EEXIST) {
		chmod(path, mode);
		chown(path, uid, 0);
	}
}

/* the live system (X24b): started from the ISO's slot (tools/mkiso.py: its dm-verity device is gemx-live) */
static int live(void)
{
	static int is = -1;
	char cmd[4096];
	FILE *f;

	if (is < 0) {
		is = 0;
		if ((f = fopen("/proc/cmdline", "re"))) {
			is = fgets(cmd, sizeof(cmd), f) && strstr(cmd, "gemx-live,") != NULL;
			fclose(f);
		}
	}
	return is;
}

static void data_folders(void);

/* Data in memory: a case-folded tmpfs on /var, the live person to be made (first_person) and their session started
 * at once (LOGIN.INF) -- nothing of it kept when the machine stops */
static int data_in_memory(void)
{
	FILE *f;

	if (!mounted("tmpfs", "/var", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755,size=50%,casefold") || fold_dir("/var")) {
		step("Data: in memory", 0);
		return 0;
	}
	data_folders();
	if ((f = fopen(FIRST_PERSON, "w"))) {
		fchmod(fileno(f), 0600);
		fputs("; the live system: its person, an admin, no password\nname = live\nadmin = yes\n", f);
		fclose(f);
	}
	if ((f = fopen("/var/db/gem/LOGIN.INF", "w"))) {
		fputs("; the live system: the live person's session at the start, no login form\nautologin = live\n", f);
		fclose(f);
	}
	say("Data: in memory (the live system)");
	return 1;
}

static int data(void)
{
	char dev[64];
	int r;

	if (find_partition("GemX-Data", dev, sizeof(dev))) {
		if (live())
			return data_in_memory();
		step("Data: no partition GemX-Data", 0);
		return 0;
	}
	if (access("/System/bin/e2fsck", X_OK) == 0) {
		r = run("/System/bin/e2fsck", "-p", dev, NULL);
		say("Data: e2fsck -p %s: %d", dev, r);
		if (r >= 4 || r < 0)
			problems++;
	}
	if (mount(dev, "/var", "ext4", MS_NOSUID | MS_NODEV | MS_NOATIME, NULL)) {
		say("Data: mount %s on /var: %s", dev, strerror(errno));
		problems++;
		return 0;
	}
	data_folders();
	say("Data: %s on /var", dev);
	return 1;
}

static void data_folders(void)
{
	/* Data's folders (D26): what an older Data lacks is made, never removed */
	static const struct { const char *path; mode_t mode; } dirs[] = {
		{ "/var/home", 0755 }, { "/var/Applications", 0755 }, { "/var/Settings", 0755 },
		{ "/var/.overlay", 0700 }, { "/var/.overlay/Applications", 0700 }, { "/var/.overlay/Settings", 0700 },
		{ "/var/db", 0755 }, { "/var/db/gem", 0755 }, { "/var/db/ssh", 0755 }, { "/var/log", 0755 },
		{ "/var/cache", 0755 }, { "/var/tmp", 01777 }, { "/var/root", 0700 }, { "/var/empty", 0755 },
		{ "/var/chroot", 0755 }, { "/var/chroot/ssh", 0755 }, { "/var/chroot/dhcpcd", 0755 },
		{ "/var/lib", 0755 }, { "/var/lib/dhcpcd", 0755 },
	};
	for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++)
		folder(dirs[i].path, dirs[i].mode, 0);
}

/* X28g: the slot's system accounts in Data's account files too.  /etc is an overlay: once a person is added, Data's
 * passwd, group and shadow hide the slot's, so an account a newer slot brings (_chrony) would never be seen.  Each
 * line of the slot's whose name Data's file lacks is added to it, written whole beside it and renamed over it, before
 * the overlay is mounted (account.c's way); a name Data has is left as Data has it */
static void system_accounts(void)
{
	static const char *const files[] = { "passwd", "group", "shadow" };

	for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++) {
		char slot[64], mine[64], tmp[72], line[512], *have;
		struct stat st;
		FILE *s, *f;
		int added = 0;

		snprintf(slot, sizeof(slot), "/System/Settings/%s", files[i]);
		snprintf(mine, sizeof(mine), "/var/Settings/%s", files[i]);
		snprintf(tmp, sizeof(tmp), "%s.new", mine);
		if (stat(mine, &st) || st.st_size > (1 << 20) || !(have = calloc(1, (size_t)st.st_size + 2)))
			continue;			/* none on Data: the slot's own is seen */
		if (read_file(mine, have + 1, (size_t)st.st_size + 1) || !(s = fopen(slot, "re"))) {
			free(have);
			continue;
		}
		have[0] = '\n';			/* every name looked for as "\nNAME:" */
		f = NULL;
		while (fgets(line, sizeof(line), s)) {
			char key[80], *colon = strchr(line, ':');

			if (!colon || colon == line || colon - line > 64)
				continue;
			snprintf(key, sizeof(key), "\n%.*s:", (int)(colon - line), line);
			if (strstr(have, key))
				continue;
			if (!f) {
				int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, st.st_mode & 07777);

				if (fd < 0 || !(f = fdopen(fd, "w"))) {
					if (fd >= 0)
						close(fd);
					break;
				}
				fchown(fd, st.st_uid, st.st_gid);
				fprintf(f, "%s\n", have + 1);
			}
			fputs(line, f);
			if (!strchr(line, '\n'))
				fputc('\n', f);
			added++;
		}
		fclose(s);
		free(have);
		if (f && (fflush(f) || fsync(fileno(f)) || fclose(f) || rename(tmp, mine))) {
			step(mine, 0);
			unlink(tmp);
		} else if (f) {
			say("accounts: %d of the slot's added to Data's %s", added, files[i]);
		}
	}
}

static void overlays(void)
{
	system_accounts();

	int ok = mounted("overlay", "/Applications", "overlay", MS_NOSUID | MS_NODEV,
			 "lowerdir=/System/GEM/Applications,upperdir=/var/Applications,workdir=/var/.overlay/Applications");

	ok &= mounted("overlay", "/System/Settings", "overlay", MS_NOSUID | MS_NODEV | MS_NOEXEC,
		      "lowerdir=/System/Settings,upperdir=/var/Settings,workdir=/var/.overlay/Settings");
	step("overlays", ok);
	if (mount("/var/home", "/home", NULL, MS_BIND, NULL) == 0)
		ok = mount(NULL, "/home", NULL, MS_REMOUNT | MS_BIND | MS_NOSUID | MS_NODEV, NULL) == 0;
	else
		ok = 0;
	step("/home", ok);
	ok = mounted("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777,casefold") && fold_dir("/tmp") == 0;
	ok &= mounted("tmpfs", "/Media", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0755,casefold") &&
	      fold_dir("/Media") == 0;
	step("/tmp, /Media", ok);
	if (ok)
		say("overlays /Applications, /System/Settings; /home, /tmp, /Media");
}

/* ---- 4. swap through dm-crypt ----------------------------------------------------------------- */

static int dm(int ctl, unsigned long cmd, struct dm_ioctl *io, size_t size, const char *name)
{
	io->version[0] = DM_VERSION_MAJOR;
	io->version[1] = 0;
	io->version[2] = 0;
	io->data_size = size;
	io->data_start = sizeof(*io);
	snprintf(io->name, sizeof(io->name), "%s", name);
	return ioctl(ctl, cmd, io);
}

/* ---- the sound cards' mixers (X5j) ---------------------------------------------------------------- */

/* every card's playback switches on and its playback volumes at their top (0 dB on HD Audio: the samples
 * as the programs wrote them) -- a codec starts muted, and GemX has no alsactl to restore a level.  A
 * program's own volume is its stream's (<sound.h>'s snd_volume), the person's the Desktop's later. */
static void sound_defaults(void)
{
	int cards = 0, set = 0;

	for (int c = 0; c < 8; c++) {
		char path[32];
		struct snd_ctl_elem_list list;
		struct snd_ctl_elem_id *ids = NULL;
		int fd;

		snprintf(path, sizeof(path), "/dev/snd/controlC%d", c);
		if ((fd = open(path, O_RDWR | O_CLOEXEC)) < 0)
			continue;
		cards++;
		memset(&list, 0, sizeof(list));
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0 && list.count &&
		    (ids = calloc(list.count, sizeof(*ids)))) {
			list.space = list.count;
			list.pids = ids;
			if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0)
				for (unsigned k = 0; k < list.used; k++) {
					struct snd_ctl_elem_info info = { .id = ids[k] };
					struct snd_ctl_elem_value v = { .id = ids[k] };
					const char *n = (const char *)ids[k].name;

					if (ids[k].iface != SNDRV_CTL_ELEM_IFACE_MIXER ||
					    (!strstr(n, "Playback Switch") && !strstr(n, "Playback Volume")) ||
					    ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) ||
					    !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) || info.count > 128)
						continue;
					if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN)
						for (unsigned i = 0; i < info.count; i++)
							v.value.integer.value[i] = 1;
					else if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER)
						for (unsigned i = 0; i < info.count; i++)
							v.value.integer.value[i] = info.value.integer.max;
					else
						continue;
					if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) == 0)
						set++;
				}
		}
		free(ids);
		close(fd);
	}
	if (cards)
		say("sound: %d card%s, %d playback controls on and up", cards, cards == 1 ? "" : "s", set);
}

static char swapdev[32];

static void swap(void)
{
	char dev[64], params[256], hex[129];
	unsigned char key[64], page[4096];
	unsigned long long bytes;
	union { struct dm_ioctl io; char buf[4096]; } u;
	struct dm_target_spec *t;
	struct stat st;
	int fd, ctl;

	if (find_partition("GemX-Swap", dev, sizeof(dev))) {
		say("swap: no partition GemX-Swap");
		return;
	}
	if ((fd = open(dev, O_RDONLY | O_CLOEXEC)) < 0 || ioctl(fd, BLKGETSIZE64, &bytes) || fstat(fd, &st)) {
		step("swap: its partition", 0);
		if (fd >= 0)
			close(fd);
		return;
	}
	close(fd);
	if (getrandom(key, sizeof(key), 0) != sizeof(key)) {
		step("swap: a random key", 0);
		return;
	}
	for (int i = 0; i < 64; i++)
		sprintf(hex + 2 * i, "%02x", key[i]);
	explicit_bzero(key, sizeof(key));
	if ((ctl = open("/dev/mapper/control", O_RDWR | O_CLOEXEC)) < 0) {
		step("swap: /dev/mapper/control", 0);
		return;
	}
	memset(&u, 0, sizeof(u));
	if (dm(ctl, DM_DEV_CREATE, &u.io, sizeof(u), "swap")) {
		step("swap: dm create", 0);
		close(ctl);
		return;
	}
	memset(&u, 0, sizeof(u));
	u.io.target_count = 1;
	t = (struct dm_target_spec *)(u.buf + sizeof(u.io));
	t->sector_start = 0;
	t->length = bytes / 512;
	snprintf(t->target_type, sizeof(t->target_type), "crypt");
	snprintf(params, sizeof(params), "aes-xts-plain64 %s 0 %u:%u 0", hex, major(st.st_rdev), minor(st.st_rdev));
	explicit_bzero(hex, sizeof(hex));
	snprintf((char *)(t + 1), sizeof(u.buf) - sizeof(u.io) - sizeof(*t), "%s", params);
	explicit_bzero(params, sizeof(params));
	t->next = 0;
	int ok = dm(ctl, DM_TABLE_LOAD, &u.io, sizeof(u), "swap") == 0;
	explicit_bzero(&u, sizeof(u));
	ok = ok && dm(ctl, DM_DEV_SUSPEND, &u.io, sizeof(u), "swap") == 0;	/* no suspend flag: resume */
	if (!ok) {
		step("swap: dm-crypt table", 0);
		close(ctl);
		return;
	}
	snprintf(swapdev, sizeof(swapdev), "/dev/dm-%u", minor(u.io.dev));
	close(ctl);

	/* the swap header (mkswap's): version 1, the last page, no bad pages, the magic at the end */
	memset(page, 0, sizeof(page));
	unsigned int hdr[3] = { 1, (unsigned int)(bytes / sizeof(page) - 1), 0 };
	memcpy(page + 1024, hdr, sizeof(hdr));
	getrandom(page + 1024 + 12, 16, 0);
	memcpy(page + 1024 + 28, "gemx-swap", 9);
	memcpy(page + sizeof(page) - 10, "SWAPSPACE2", 10);
	ok = (fd = open(swapdev, O_WRONLY | O_CLOEXEC)) >= 0 && write(fd, page, sizeof(page)) == sizeof(page) &&
	     fsync(fd) == 0;
	if (fd >= 0)
		close(fd);
	ok = ok && swapon(swapdev, 0) == 0;
	step("swap", ok);
	if (ok)
		say("swap: %s through dm-crypt on %s, %llu MB", swapdev, dev, bytes >> 20);
}

/* ---- 5. the name, the network ----------------------------------------------------------------- */

static int if_up(int s, const char *name)
{
	struct ifreq ifr;

	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", name);
	if (ioctl(s, SIOCGIFFLAGS, &ifr) != 0)
		return -1;
	ifr.ifr_flags |= IFF_UP;
	return ioctl(s, SIOCSIFFLAGS, &ifr);
}

static void network(void)
{
	char name[64], buf[64];
	int s;

	if (read_file("/etc/hostname", buf, sizeof(buf)) || !buf[0])
		snprintf(buf, sizeof(buf), "gemx");
	setting(NETWORK_INF, "name", name, sizeof(name), buf);
	step("hostname", sethostname(name, strlen(name)) == 0);
	s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	step("lo", s >= 0 && if_up(s, "lo") == 0);
	if (s >= 0)
		close(s);
	say("name %s; lo up", name);
}

/* modules.inf's "modules = a b": drivers no device asks for (X9a: QEMU's simulated radios) */
static void named_modules(void)
{
	char list[256], *save;

	setting(MODULES_INF, "modules", list, sizeof(list), "");
	/* strtok_r: load_module's own strtok_r runs between */
	for (char *t = strtok_r(list, " ,\t", &save); t; t = strtok_r(NULL, " ,\t", &save))
		load_module(t, 0);
}

/* the interfaces: the first wired one (Ethernet, not a radio) by name, every wireless one */
static char wired[IFNAMSIZ], wireless[3][IFNAMSIZ];
static int nwireless;

static void interfaces(void)
{
	DIR *d = opendir("/sys/class/net");
	struct dirent *e;
	char path[300], type[16];

	while (d && (e = readdir(d))) {
		if (e->d_name[0] == '.' || strcmp(e->d_name, "lo") == 0 || strlen(e->d_name) >= IFNAMSIZ)
			continue;
		snprintf(path, sizeof(path), "/sys/class/net/%s/wireless", e->d_name);
		if (access(path, F_OK) == 0) {
			if (nwireless < 3)
				snprintf(wireless[nwireless++], IFNAMSIZ, "%s", e->d_name);
			continue;
		}
		snprintf(path, sizeof(path), "/sys/class/net/%s/type", e->d_name);
		if (read_file(path, type, sizeof(type)) == 0 && atoi(type) == 1 /* ARPHRD_ETHER */ &&
		    (!wired[0] || strcmp(e->d_name, wired) < 0))
			snprintf(wired, sizeof(wired), "%s", e->d_name);
	}
	if (d)
		closedir(d);
	/* by name: the same order at every start (readdir's is not) */
	for (int i = 1; i < nwireless; i++)
		for (int k = i; k > 0 && strcmp(wireless[k - 1], wireless[k]) > 0; k--) {
			char t[IFNAMSIZ];

			memcpy(t, wireless[k], IFNAMSIZ);
			memcpy(wireless[k], wireless[k - 1], IFNAMSIZ);
			memcpy(wireless[k - 1], t, IFNAMSIZ);
		}
}

/* network.inf's fixed address (address = A.B.C.D/N): on the wired interface, the router as the default
 * route, the name servers (dns = a b) in /etc/resolv.conf -- no DHCP there */
static void fixed_address(const char *addr)
{
	char a[40], router[40], dns[160], *slash, *save;
	struct in_addr ip, mask, gw;
	struct sockaddr_in *sin;
	struct ifreq ifr;
	struct rtentry rt;
	int prefix = 24, s, ok;

	setting(NETWORK_INF, "router", router, sizeof(router), "");
	setting(NETWORK_INF, "dns", dns, sizeof(dns), "");
	snprintf(a, sizeof(a), "%s", addr);
	if ((slash = strchr(a, '/')))
		*slash = 0, prefix = atoi(slash + 1);
	if (!wired[0] || inet_pton(AF_INET, a, &ip) != 1 || prefix < 1 || prefix > 32 ||
	    (router[0] && inet_pton(AF_INET, router, &gw) != 1)) {
		say("address %s: %s", addr, wired[0] ? "not an address (A.B.C.D/N), or the router's not" :
		    "no wired interface");
		problems++;
		return;
	}
	mask.s_addr = htonl(prefix == 32 ? 0xffffffffu : ~(0xffffffffu >> prefix));
	s = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
	memset(&ifr, 0, sizeof(ifr));
	snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", wired);
	sin = (struct sockaddr_in *)&ifr.ifr_addr;
	sin->sin_family = AF_INET;
	sin->sin_addr = ip;
	ok = s >= 0 && ioctl(s, SIOCSIFADDR, &ifr) == 0;
	sin->sin_addr = mask;
	ok = ok && ioctl(s, SIOCSIFNETMASK, &ifr) == 0 && if_up(s, wired) == 0;
	step("the address", ok);
	if (ok && router[0]) {
		memset(&rt, 0, sizeof(rt));
		((struct sockaddr_in *)&rt.rt_dst)->sin_family = AF_INET;
		((struct sockaddr_in *)&rt.rt_genmask)->sin_family = AF_INET;
		sin = (struct sockaddr_in *)&rt.rt_gateway;
		sin->sin_family = AF_INET;
		sin->sin_addr = gw;
		rt.rt_flags = RTF_UP | RTF_GATEWAY;
		step("the router", ioctl(s, SIOCADDRT, &rt) == 0);
	}
	if (s >= 0)
		close(s);
	if (dns[0]) {
		FILE *f = fopen("/etc/resolv.conf", "we");

		if (f) {
			fprintf(f, "# GemX INIT, from network.inf\n");
			for (char *t = strtok_r(dns, " ,\t", &save); t; t = strtok_r(NULL, " ,\t", &save))
				fprintf(f, "nameserver %s\n", t);
			fclose(f);
		}
		step("resolv.conf", f != NULL);
	}
	say("address %s/%d on %s, router %s", a, prefix, wired, router[0] ? router : "none");
}

/* network.inf's Wi-Fi network (wifi, wifi_key): wpa_supplicant on each wireless interface; its
 * configuration made at each start, root's alone; its control socket the admins' (wheel: wpa_cli) */
static int wifi(char **argv)
{
	char ssid[64], key[128];
	int fd, n = 1;
	FILE *f;

	setting(NETWORK_INF, "wifi", ssid, sizeof(ssid), "");
	setting(NETWORK_INF, "wifi_key", key, sizeof(key), "");
	if (!ssid[0])
		return 0;
	if (!nwireless) {
		say("Wi-Fi %s: no wireless interface", ssid);
		return 0;
	}
	if (strpbrk(ssid, "\"\\") || strpbrk(key, "\"\\") || (key[0] && (strlen(key) < 8 || strlen(key) > 63))) {
		say("Wi-Fi %s: the name or the password cannot be used (a password is 8 to 63 characters)", ssid);
		problems++;
		return 0;
	}
	unlink(WPA_CONF);
	fd = open(WPA_CONF, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
	f = fd >= 0 ? fdopen(fd, "w") : NULL;
	if (!f) {
		step("wpa_supplicant.conf", 0);
		return 0;
	}
	fprintf(f, "# GemX INIT, from network.inf at each start (X9a)\nctrl_interface=DIR=" WPA_DIR " GROUP=wheel\n"
	    "update_config=0\n\nnetwork={\n\tssid=\"%s\"\n", ssid);
	if (key[0])
		fprintf(f, "\tpsk=\"%s\"\n\tkey_mgmt=WPA-PSK WPA-PSK-SHA256 SAE\n\tieee80211w=1\n", key);
	else
		fprintf(f, "\tkey_mgmt=NONE\n");
	fprintf(f, "}\n");
	fclose(f);
	/* wpa_supplicant -i A -c CONF [-N -i B -c CONF ...] */
	for (int i = 0; i < nwireless; i++) {
		if (i)
			argv[n++] = "-N";
		argv[n++] = "-i";
		argv[n++] = wireless[i];
		argv[n++] = "-c";
		argv[n++] = WPA_CONF;
	}
	argv[n] = NULL;
	say("Wi-Fi %s on %s%s%s", ssid, wireless[0], nwireless > 1 ? " and " : "", nwireless > 1 ? wireless[1] : "");
	return 1;
}

/* ---- the time (X28g) ------------------------------------------------------------------------------ */

static int data_ok;			/* Data mounted from its partition: the time kept there */

static const char *utc(time_t t)
{
	static char b[2][32];
	static int k;
	struct tm tm;

	k ^= 1;
	gmtime_r(&t, &tm);
	strftime(b[k], sizeof(b[k]), "%Y-%m-%d %H:%M:%S UTC", &tm);
	return b[k];
}

/* the clock set from Data's saved time when it is behind it -- a Raspberry Pi starts in 1970, a PC whose clock's
 * battery is flat in 2000 or so: near the right time at once, before the network's (HTTPS checks certificates
 * against it).  Never set back: a clock ahead of Data's is believed */
static void time_restore(void)
{
	char buf[32], *end;
	long long saved;
	time_t now = time(NULL);

	if (!data_ok || read_file(TIME_FILE, buf, sizeof(buf)))
		return;
	saved = strtoll(buf, &end, 10);
	if (*end || saved < 315532800)
		return;
	if (saved > (long long)now) {
		struct timespec ts = { (time_t)saved, 0 };

		if (clock_settime(CLOCK_REALTIME, &ts) == 0)
			say("time: %s from Data (the clock said %s)", utc((time_t)saved), utc(now));
		else
			step("time from Data", 0);
	} else {
		say("time: %s, the clock's (Data's %s)", utc(now), utc((time_t)saved));
	}
}

/* the time on Data: at the shutdown and every hour (a Pi is often stopped by its plug) */
static void time_save(void)
{
	char buf[32];
	int fd;

	if (!data_ok)
		return;
	snprintf(buf, sizeof(buf), "%lld\n", (long long)time(NULL));
	if ((fd = open(TIME_FILE ".new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644)) < 0)
		return;
	int ok = write(fd, buf, strlen(buf)) == (ssize_t)strlen(buf) && fsync(fd) == 0;
	close(fd);
	if (!ok || rename(TIME_FILE ".new", TIME_FILE))
		unlink(TIME_FILE ".new");
}

static long long mono(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec;
}

/* network time: chronyd from network.inf's time -- servers, NAME or NAME:PORT, apart by spaces; off: none; none
 * named: pool.ntp.org's pool -- its configuration made at each start.  A step allowed in its first three updates
 * (the clock Data's saved time, or a flat battery's), the RTC kept by the kernel's 11-minute mode where there is one
 * (rtcsync), no NTP served (port 0), chronyc on its socket alone (cmdport 0), _chrony's */
static int chrony(void)
{
	char servers[256], said[256], *save = NULL;
	struct passwd *pw = getpwnam("_chrony");
	int fd;
	FILE *f;

	setting(NETWORK_INF, "time", servers, sizeof(servers), "");
	if (!strcasecmp(servers, "off")) {
		say("time: no network time (network.inf: time = off)");
		return 0;
	}
	if (!pw) {
		step("time: no account _chrony", 0);
		return 0;
	}
	snprintf(said, sizeof(said), "%s", servers[0] ? servers : "pool.ntp.org");
	folder(CHRONY_DIR, 0750, pw->pw_uid);
	chown(CHRONY_DIR, pw->pw_uid, pw->pw_gid);
	folder("/var/lib/chrony", 0755, pw->pw_uid);
	chown("/var/lib/chrony", pw->pw_uid, pw->pw_gid);
	unlink(CHRONY_CONF);
	fd = open(CHRONY_CONF, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0644);
	f = fd >= 0 ? fdopen(fd, "w") : NULL;
	if (!f) {
		step("chrony.conf", 0);
		return 0;
	}
	fprintf(f, "# GemX INIT, from network.inf at each start (X28g)\n");
	if (!servers[0])
		fprintf(f, "pool pool.ntp.org iburst\n");
	for (char *s = strtok_r(servers, " ,\t", &save); s; s = strtok_r(NULL, " ,\t", &save)) {
		char *port = strrchr(s, ':');

		if (strpbrk(s, "\"\\#"))
			continue;
		if (port && port == strchr(s, ':') && port[1] && strspn(port + 1, "0123456789") == strlen(port + 1)) {
			*port++ = 0;
			fprintf(f, "server %s iburst port %s\n", s, port);
		} else {
			fprintf(f, "server %s iburst\n", s);	/* a name, an IPv4 or IPv6 address */
		}
	}
	fprintf(f, "makestep 1 3\ndriftfile /var/lib/chrony/drift\nrtcsync\nport 0\ncmdport 0\n");
	fclose(f);
	say("time: chronyd, from %s", said);
	return 1;
}

/* ---- the servers: started, restarted when they end -------------------------------------------- */

struct server {
	const char *name;
	char *argv[16];
	int on;
	pid_t pid;
	time_t starts[5];		/* the last five starts: more in a minute and it stays off */
	int nstarts;
	time_t again;			/* restart at */
};

static struct server servers[] = {
	{ "dhcpcd", { "/System/bin/dhcpcd", "-B", "-q", "-j", "/var/log/dhcpcd.log", NULL }, 0, 0, { 0 }, 0, 0 },
	{ "sshd", { "/System/bin/sshd", "-D", "-e", NULL }, 0, 0, { 0 }, 0, 0 },
	{ "sessiond", { "/System/libexec/sessiond", NULL }, 0, 0, { 0 }, 0, 0 },
	{ "admind", { "/System/libexec/admind", NULL }, 0, 0, { 0 }, 0, 0 },
	/* its interfaces put in by wifi() */
	{ "wpa_supplicant", { "/System/bin/wpa_supplicant", NULL }, 0, 0, { 0 }, 0, 0 },
	/* X9b: USB sticks, cards and discs in /Media */
	{ "mediad", { "/System/libexec/mediad", NULL }, 0, 0, { 0 }, 0, 0 },
	/* X28g: network time (chrony(): its configuration); -d in front, its lines in its log, as _chrony */
	{ "chronyd", { "/System/bin/chronyd", "-d", "-u", "_chrony", "-f", CHRONY_CONF, NULL }, 0, 0, { 0 }, 0, 0 },
};
#define NSERVERS (int)(sizeof(servers) / sizeof(servers[0]))

static void start(struct server *s)
{
	posix_spawn_file_actions_t fa;
	posix_spawnattr_t at;
	sigset_t none;
	char log[64];
	time_t now = time(NULL);

	if (s->nstarts == 5 && now - s->starts[0] < 60) {
		say("%s ended 5 times in a minute: left off", s->name);
		problems++;
		s->on = 0;
		return;
	}
	if (s->nstarts == 5)
		memmove(s->starts, s->starts + 1, 4 * sizeof(time_t)), s->nstarts = 4;
	s->starts[s->nstarts++] = now;
	snprintf(log, sizeof(log), "/var/log/%s.log", s->name);
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
	posix_spawn_file_actions_addopen(&fa, 1, log, O_WRONLY | O_CREAT | O_APPEND, 0640);
	posix_spawn_file_actions_adddup2(&fa, 1, 2);
	posix_spawnattr_init(&at);
	sigemptyset(&none);
	posix_spawnattr_setsigmask(&at, &none);
	posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSID);
	int err = posix_spawn(&s->pid, s->argv[0], &fa, &at, s->argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	posix_spawnattr_destroy(&at);
	if (err) {
		say("%s: %s", s->name, strerror(err));
		s->pid = 0;
		s->again = now + 2;
	}
}

/* the last line of /var/log/NAME.log: why a server ended, on the console */
static const char *last_line(const char *name)
{
	static char buf[4096];
	char path[64], *nl;
	ssize_t n;
	int fd;

	snprintf(path, sizeof(path), "/var/log/%s.log", name);
	if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0)
		return "(none)";
	off_t end = lseek(fd, 0, SEEK_END);
	n = pread(fd, buf, sizeof(buf) - 1, end > (off_t)sizeof(buf) - 1 ? end - (off_t)sizeof(buf) + 1 : 0);
	close(fd);
	if (n <= 0)
		return "(empty)";
	buf[n] = 0;
	while (n > 0 && buf[n - 1] == '\n')
		buf[--n] = 0;
	return (nl = strrchr(buf, '\n')) ? nl + 1 : buf;
}

static void sshd_setup(void)
{
	struct stat st;

	if (stat("/var/db/ssh/ssh_host_ed25519_key", &st) != 0)
		step("ssh-keygen", run("/System/bin/ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "",
				       "-f", "/var/db/ssh/ssh_host_ed25519_key", NULL) == 0);
}

/* ---- 6. the first person (a headless install) ------------------------------------------------- */

/* prog with text as its input: 0 when it ended well */
static int run_input(const char *prog, char *const argv[], const char *text)
{
	int p[2], st, r = -1;
	pid_t pid;
	posix_spawn_file_actions_t fa;

	if (pipe2(p, O_CLOEXEC))
		return -1;
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, p[0], 0);
	if (posix_spawn(&pid, prog, &fa, NULL, argv, environ) == 0) {
		close(p[0]);
		dprintf(p[1], "%s", text);
		close(p[1]);
		r = waitpid(pid, &st, 0) == pid && WIFEXITED(st) && !WEXITSTATUS(st) ? 0 : -1;
	} else {
		close(p[0]);
		close(p[1]);
	}
	posix_spawn_file_actions_destroy(&fa);
	return r;
}

/* the account tool with line as its input's first line: 0 when it did it */
static int account_with(char *const argv[], const char *line)
{
	char buf[1100];

	snprintf(buf, sizeof(buf), "%s\n", line);
	return run_input(ACCOUNT, argv, buf);
}

/* ---- the firewall (X8, plan section 9) --------------------------------------------------------- */

/* nftables' rules, loaded before any server starts: in, only replies to what the machine asked
 * (stateful), DHCP's and DHCPv6's answers, ICMP, and SSH when an admin turned it on; nothing routed
 * through; out, everything */
static void firewall(int ssh)
{
	char rules[1200];
	char *argv[] = { NFT, "-f", "-", NULL };

	snprintf(rules, sizeof(rules),
		 "flush ruleset\n"
		 "table inet gemx {\n"
		 "  chain input {\n"
		 "    type filter hook input priority 0; policy drop;\n"
		 "    iif lo accept\n"
		 "    ct state established,related accept\n"
		 "    ct state invalid drop\n"
		 "    meta l4proto icmp accept\n"
		 "    meta l4proto ipv6-icmp accept\n"
		 "    udp dport 68 accept\n"
		 "    udp dport 546 accept\n"
		 "%s"
		 "  }\n"
		 "  chain forward {\n"
		 "    type filter hook forward priority 0; policy drop;\n"
		 "  }\n"
		 "  chain output {\n"
		 "    type filter hook output priority 0; policy accept;\n"
		 "  }\n"
		 "}\n", ssh ? "    tcp dport 22 accept\n" : "");
	if (access(NFT, X_OK)) {
		say("firewall: no nft");
		problems++;
		return;
	}
	step("firewall", run_input(NFT, argv, rules) == 0);
	say("firewall: in, replies, DHCP, ICMP%s; out, everything", ssh ? ", SSH" : "");
}

/* ---- the kernel's guards (X8d): what the kernel enforces, said once ---------------------------- */

/* a small file's first line, its newline away; "" if it is not there */
static char *first_line(const char *path, char *buf, size_t n)
{
	FILE *f = fopen(path, "re");

	buf[0] = 0;
	if (f) {
		if (!fgets(buf, (int)n, f))
			buf[0] = 0;
		fclose(f);
	}
	buf[strcspn(buf, "\n")] = 0;
	return buf;
}

/* lockdown's mode (the one in brackets), IPE's active policy and whether it is enforced, Landlock's
 * ABI, Yama's ptrace scope */
static void guards(void)
{
	char lock[128], mode[32] = "?", ipe[96] = "none", path[512], v[64], yama[16];
	DIR *d;
	struct dirent *e;

	first_line("/sys/kernel/security/lockdown", lock, sizeof(lock));
	char *b = strchr(lock, '['), *c = b ? strchr(b, ']') : NULL;
	if (b && c && c - b - 1 < (long)sizeof(mode)) {
		memcpy(mode, b + 1, (size_t)(c - b - 1));
		mode[c - b - 1] = 0;
	}
	if ((d = opendir("/sys/kernel/security/ipe/policies")) != NULL) {
		while ((e = readdir(d)) != NULL) {
			if (e->d_name[0] == '.')
				continue;
			snprintf(path, sizeof(path), "/sys/kernel/security/ipe/policies/%s/active", e->d_name);
			if (!strcmp(first_line(path, v, sizeof(v)), "1")) {
				char ver[32];
				snprintf(path, sizeof(path), "/sys/kernel/security/ipe/policies/%s/version", e->d_name);
				snprintf(ipe, sizeof(ipe), "%.40s %.20s", e->d_name, first_line(path, ver, sizeof(ver)));
			}
		}
		closedir(d);
		strncat(ipe, strcmp(first_line("/sys/kernel/security/ipe/enforce", v, sizeof(v)), "1") ? ", permissive" :
			", enforcing", sizeof(ipe) - strlen(ipe) - 1);
	}
	long abi = syscall(SYS_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
	first_line("/proc/sys/kernel/yama/ptrace_scope", yama, sizeof(yama));
	say("guards: lockdown %s; IPE %s; Landlock ABI %ld; Yama ptrace %s", mode, ipe, abi, yama[0] ? yama : "?");
	if (strcmp(mode, "integrity") && strcmp(mode, "confidentiality"))
		step("lockdown", 0);
}

/* (X28a) the first person's language and keyboard, the installer's (the live session's): their LANG.INF, as the
 * Desktop's Settings write it -- ~/.config/gemx, theirs */
static void first_lang(const char *name, const char *loc, const char *kbd, const char *kbds)
{
	struct passwd *p = getpwnam(name);
	char path[512];
	int ok = 0;

	if (!p)
		return;
	uid_t uid = p->pw_uid;
	gid_t gid = p->pw_gid;
	snprintf(path, sizeof(path), "%s/.config", p->pw_dir);
	if ((mkdir(path, 0755) == 0 || errno == EEXIST) && lchown(path, uid, gid) == 0) {
		snprintf(path, sizeof(path), "%s/.config/gemx", p->pw_dir);
		if ((mkdir(path, 0755) == 0 || errno == EEXIST) && lchown(path, uid, gid) == 0) {
			snprintf(path, sizeof(path), "%s/.config/gemx/LANG.INF", p->pw_dir);
			FILE *f = fopen(path, "wxe");
			if (f) {
				fprintf(f, "# the language and locale, keyboard, region and code pages chosen in the Desktop "
					   "(D75, D103)\n");
				if (loc[0])
					fprintf(f, "language = %.*s\nlocale = %s\n", (int)strcspn(loc, "_"), loc, loc);
				if (kbd[0])
					fprintf(f, "keyboards = %s\nkeyboard = %s\n", kbds[0] ? kbds : kbd, kbd);
				ok = fchown(fileno(f), uid, gid) == 0;
				ok = fclose(f) == 0 && ok;
			}
		}
	}
	step("first person: their language and keyboard", ok);
	say("first person: language %s, keyboard %s", loc[0] ? loc : "-", kbd[0] ? kbd : "-");
}

/* first-person: "name = ann", "admin = yes", "key = ssh-ed25519 AAAA...", "password = ..." (none: keys
 * only), "locale = el_GR", "keyboard = GR", "keyboards = GR,US" (X28a, the installer's); the file is root's
 * (0600) and gone once read */
static void first_person(void)
{
	char name[64], admin[8], key[1024], pw[256], loc[16], kbd[8], kbds[80];

	if (access(FIRST_PERSON, R_OK))
		return;
	setting(FIRST_PERSON, "name", name, sizeof(name), "");
	setting(FIRST_PERSON, "admin", admin, sizeof(admin), "no");
	setting(FIRST_PERSON, "key", key, sizeof(key), "");
	setting(FIRST_PERSON, "password", pw, sizeof(pw), "");
	setting(FIRST_PERSON, "locale", loc, sizeof(loc), "");
	setting(FIRST_PERSON, "keyboard", kbd, sizeof(kbd), "");
	setting(FIRST_PERSON, "keyboards", kbds, sizeof(kbds), "");
	unlink(FIRST_PERSON);
	if (!name[0]) {
		step("first person: no name", 0);
		return;
	}
	char *add[] = { ACCOUNT, "add", name, yes(admin) ? "-a" : NULL, NULL };
	int made = account_with(add, pw) == 0;
	step("first person: account add", made);	/* (an empty line: keys only) */
	explicit_bzero(pw, sizeof(pw));
	if (made && (loc[0] || kbd[0]))
		first_lang(name, loc, kbd, kbds);
	if (key[0]) {
		char *argv[] = { ACCOUNT, "key", name, NULL };
		step("first person: their key", account_with(argv, key) == 0);
	}
	say("first person: %s%s", name, yes(admin) ? ", an admin" : "");
}

/* ---- the session's folder: GEM's socket (D16) -------------------------------------------------- */

/* the display, the input, the sound, the USB printers' and the NPUs' (/dev/accel, X26 G2) devices the person's (0600): GEM.PRG runs as them
 * and opens the DRM device and evdev's devices itself (D16); PRINTD.PRG, started by the person's programs,
 * writes to usblp's /dev/usb/lpN */
static void session_devices(uid_t uid, gid_t gid)
{
	static const char *const dirs[] = { "/dev/dri", "/dev/input", "/dev/snd", "/dev/usb", "/dev/accel" };
	int n = 0;

	for (size_t i = 0; i < sizeof(dirs) / sizeof(dirs[0]); i++) {
		DIR *d = opendir(dirs[i]);
		struct dirent *e;
		char path[300];

		while (d && (e = readdir(d))) {
			if (e->d_name[0] == '.' || e->d_type == DT_DIR)
				continue;
			if (i < 2 && strncmp(e->d_name, "card", 4) && strncmp(e->d_name, "renderD", 7) &&
			    strncmp(e->d_name, "event", 5))
				continue;
			if (i == 3 && strncmp(e->d_name, "lp", 2))
				continue;	/* (/dev/usb's others, hiddev: no one's) */
			snprintf(path, sizeof(path), "%s/%s", dirs[i], e->d_name);
			if (chown(path, uid, gid) == 0 && chmod(path, 0600) == 0)
				n++;
		}
		if (d)
			closedir(d);
	}
	say("%d display, input, sound and printer devices for uid %u", n, (unsigned)uid);
}

/* /run/gem, the session's person's alone (0700): GEM.PRG's socket; the devices theirs.  Until
 * sessiond chooses whose session it is (X5, usr0), the first person's: the lowest uid from 1000 */
static void session_folder(void)
{
	struct passwd *pw, *first = NULL;
	uid_t uid = (uid_t)-1;

	setpwent();
	while ((pw = getpwent()))
		if (pw->pw_uid >= 1000 && pw->pw_uid < 30000 && pw->pw_uid < uid) {
			uid = pw->pw_uid;
			first = pw;
		}
	gid_t gid = first ? first->pw_gid : 0;
	endpwent();
	if (uid == (uid_t)-1)
		return;
	if ((mkdir("/run/gem", 0700) && errno != EEXIST) || chown("/run/gem", uid, gid) || chmod("/run/gem", 0700))
		step("/run/gem", 0);
	else
		say("/run/gem for uid %u", (unsigned)uid);
	/* the print queue too (X9c; sessiond's spool_to with GEM on) */
	step("/var/spool/gem", chown("/var/spool/gem", uid, gid) == 0);
	session_devices(uid, gid);
}

/* ---- the control socket, the shutdown --------------------------------------------------------- */

static int admin(uid_t uid)
{
	struct passwd *pw;
	struct group *gr;

	if (uid == 0)
		return 1;
	if (!(pw = getpwuid(uid)) || !(gr = getgrnam("wheel")))
		return 0;
	if (pw->pw_gid == gr->gr_gid)
		return 1;
	for (char **m = gr->gr_mem; *m; m++)
		if (strcmp(*m, pw->pw_name) == 0)
			return 1;
	return 0;
}

static int control_socket(void)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);

	snprintf(a.sun_path, sizeof(a.sun_path), CTL);
	unlink(CTL);
	if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) || chmod(CTL, 0666) || listen(s, 4)) {
		step("control socket", 0);
		if (s >= 0)
			close(s);
		return -1;
	}
	return s;
}

static void reap_until(int sfd, time_t until)
{
	struct pollfd p = { sfd, POLLIN, 0 };
	struct signalfd_siginfo si;

	while (time(NULL) < until) {
		while (waitpid(-1, NULL, WNOHANG) > 0)
			;
		if (kill(-1, 0) && errno == ESRCH)
			return;			/* nothing left but us */
		if (poll(&p, 1, 200) > 0)
			while (read(sfd, &si, sizeof(si)) == sizeof(si))
				;
	}
}

static void unmount_all(void)
{
	static const char *const mp[] = { "/home", "/Media", "/tmp", "/System/Settings", "/Applications" };

	for (size_t i = 0; i < sizeof(mp) / sizeof(mp[0]); i++)
		if (umount2(mp[i], 0))
			umount2(mp[i], MNT_DETACH);
	if (umount2("/var", 0) == 0)
		say("Data unmounted");
	else if (mount(NULL, "/var", NULL, MS_REMOUNT | MS_RDONLY, NULL) == 0)
		say("Data read-only (still busy)");
	else
		say("Data: %s", strerror(errno));
}

static void stop_all(int sfd, int how)
{
	say("%s", how == RB_POWER_OFF ? "power off" : "restart");
	for (int i = 0; i < NSERVERS; i++) {
		servers[i].on = 0;
		if (servers[i].pid > 0)
			kill(servers[i].pid, SIGTERM);
	}
	reap_until(sfd, time(NULL) + 5);
	kill(-1, SIGTERM);
	reap_until(sfd, time(NULL) + 3);
	kill(-1, SIGKILL);
	reap_until(sfd, time(NULL) + 1);
	if (swapdev[0]) {
		union { struct dm_ioctl io; char buf[1024]; } u;
		int ctl;

		swapoff(swapdev);
		memset(&u, 0, sizeof(u));
		if ((ctl = open("/dev/mapper/control", O_RDWR | O_CLOEXEC)) >= 0) {
			dm(ctl, DM_DEV_REMOVE, &u.io, sizeof(u), "swap");
			close(ctl);
		}
	}
	/* X27: the updater's trial on a Raspberry Pi (update.c's TRYBOOT_FLAG): the restart sets the firmware's
	 * one-shot flag, so it starts tryboot.txt's slot once (the kernel's gemx-rpi-tryboot.patch) */
	int tryboot = how == RB_AUTOBOOT && access("/run/tryboot", F_OK) == 0;
	time_save();
	sync();
	unmount_all();
	sync();
	if (tryboot)
		syscall(SYS_reboot, LINUX_REBOOT_MAGIC1, LINUX_REBOOT_MAGIC2, LINUX_REBOOT_CMD_RESTART2, "0 tryboot");
	reboot(how);
	_exit(1);
}

static void serve_client(int fd, int sfd)
{
	struct ucred cr;
	socklen_t len = sizeof(cr);
	char cmd[32] = "";
	ssize_t n;
	struct pollfd p = { fd, POLLIN, 0 };

	if (poll(&p, 1, 1000) <= 0 || (n = read(fd, cmd, sizeof(cmd) - 1)) <= 0 ||
	    getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &len)) {
		close(fd);
		return;
	}
	cmd[n] = 0;
	cmd[strcspn(cmd, "\r\n")] = 0;
	if (strcmp(cmd, "status") == 0) {
		dprintf(fd, "problems %d\n", problems);
		for (int i = 0; i < NSERVERS; i++)
			dprintf(fd, "%s %s %d %d\n", servers[i].name, servers[i].on ? "on" : "off", (int)servers[i].pid,
				servers[i].nstarts);
	} else if (strcmp(cmd, "poweroff") == 0 || strcmp(cmd, "reboot") == 0) {
		if (!admin(cr.uid)) {
			dprintf(fd, "refused: not an admin\n");
		} else {
			dprintf(fd, "ok\n");
			close(fd);
			say("%s asked by uid %d", cmd, (int)cr.uid);
			stop_all(sfd, cmd[0] == 'p' ? RB_POWER_OFF : RB_AUTOBOOT);
		}
	} else if (strncmp(cmd, "settime ", 8) == 0) {
		/* the clock, for root and the admins (TOS's Tsetdate and Tsettime through libtos) */
		char *end;
		long long t = strtoll(cmd + 8, &end, 10);
		struct timespec ts = { (time_t)t, 0 };

		if (!admin(cr.uid))
			dprintf(fd, "refused: not an admin\n");
		else if (*end || t < 315532800)
			dprintf(fd, "bad time\n");
		else if (clock_settime(CLOCK_REALTIME, &ts))
			dprintf(fd, "failed: %s\n", strerror(errno));
		else
			dprintf(fd, "ok\n"), time_save();
	} else if (strcmp(cmd, "gem on") == 0 || strcmp(cmd, "gem off") == 0) {
		/* GEM at the next start: sessiond's (GEM.OFF away) or none (GEM.OFF), for the admins */
		int on = cmd[5] == 'n', f;

		if (!admin(cr.uid))
			dprintf(fd, "refused: not an admin\n");
		else if (on ? unlink(GEM_OFF) && errno != ENOENT :
			 (f = open(GEM_OFF, O_WRONLY | O_CREAT | O_CLOEXEC, 0644)) < 0 || close(f))
			dprintf(fd, "failed: %s\n", strerror(errno));
		else {
			sync();
			say("GEM %s at the next start, asked by uid %d", on ? "on" : "off", (int)cr.uid);
			dprintf(fd, "ok\n");
		}
	} else {
		dprintf(fd, "unknown: %s\n", cmd);
	}
	close(fd);
}

/* ---- the client (poweroff, reboot, init status) ----------------------------------------------- */

static int client(const char *cmd)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char buf[512];
	ssize_t n;
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0), refused = 0;

	snprintf(a.sun_path, sizeof(a.sun_path), CTL);
	if (s < 0 || connect(s, (struct sockaddr *)&a, sizeof(a))) {
		fprintf(stderr, "init: %s: %s\n", CTL, strerror(errno));
		return 1;
	}
	dprintf(s, "%s\n", cmd);
	while ((n = read(s, buf, sizeof(buf))) > 0) {
		fwrite(buf, 1, n, stdout);
		if (n >= 7 && memcmp(buf, "refused", 7) == 0)
			refused = 1;
	}
	close(s);
	return refused;
}

/* ---- the boot log on the ESP (mac0): a machine with no serial line leaves its state where Windows reads it -- */

#define BOOTLOG_ON	"/var/db/gem/BOOTLOG"

/* a file's contents into out, under a heading */
static void bootlog_file(FILE *out, const char *path)
{
	char buf[4096];
	size_t n;
	FILE *f = fopen(path, "re");

	fprintf(out, "\n==== %s\n", path);
	if (!f) {
		fprintf(out, "(%s)\n", strerror(errno));
		return;
	}
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		fwrite(buf, 1, n, out);
	fclose(f);
}

/* each file of a folder, by a pattern */
static void bootlog_folder(FILE *out, const char *dir, const char *pattern, const char *leaf)
{
	DIR *d = opendir(dir);
	struct dirent *e;
	char path[512];

	if (!d)
		return;
	while ((e = readdir(d)))
		if (e->d_name[0] != '.' && !fnmatch(pattern, e->d_name, 0)) {
			snprintf(path, sizeof(path), "%s/%s%s", dir, e->d_name, leaf);
			bootlog_file(out, path);
		}
	closedir(d);
}

/* the ESP's EFI/GEMX/BOOTLOG: the boot log from before the modules, Data or not (a machine that hangs in a
 * driver never reaches Data's switch) */
static int bootlog_early(void)
{
	char dev[64];
	int on;

	if (find_partition("EFI", dev, sizeof(dev)))
		return 0;
	mkdir("/run/esp", 0700);
	if (mount(dev, "/run/esp", "vfat", MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC, "utf8,umask=077"))
		return 0;
	on = access("/run/esp/EFI/GEMX/BOOTLOG", F_OK) == 0;
	umount("/run/esp");
	return on;
}

/* With Data's db/gem/BOOTLOG (or early, the ESP's): a child mounts the ESP and writes EFI/GEMX/BOOTLOG.TXT
 * every 5 seconds for 3 minutes -- the kernel's log (also /var/log/kernel.log), the modules, the network, DRM,
 * the servers' logs -- each time synced, so a machine that hangs or is switched off still leaves its last
 * state on the stick. */
static void bootlog(int early)
{
	char dev[64];

	if ((!early && access(BOOTLOG_ON, F_OK)) || find_partition("EFI", dev, sizeof(dev)))
		return;
	if (fork() != 0)
		return;
	sigset_t none;
	sigemptyset(&none);
	sigprocmask(SIG_SETMASK, &none, NULL);
	mkdir("/run/esp", 0700);
	if (mount(dev, "/run/esp", "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC, "utf8,umask=077")) {
		say("boot log: %s not mounted: %s", dev, strerror(errno));
		_exit(1);
	}
	mkdir("/run/esp/EFI/GEMX", 0700);
	int size = klogctl(10, NULL, 0);	/* SYSLOG_ACTION_SIZE_BUFFER */
	char *klog = malloc(size > 0 ? (size_t)size : 1 << 20);
	for (int round = 0; round < 36; round++) {
		FILE *out = fopen("/run/esp/EFI/GEMX/BOOTLOG.TXT", "we");
		if (!out)
			break;
		fprintf(out, "GemX boot log, round %d (%d s after Data and swap)\n", round, round * 5);
		int n = klog ? klogctl(3, klog, size > 0 ? size : 1 << 20) : -1;	/* SYSLOG_ACTION_READ_ALL */
		/* the kernel's log also in /var/log (a test stick's only: dmesg is root's), for mac0 and mac1 over
		 * SSH; the *.log pass below puts it into BOOTLOG.TXT */
		int kfd = open("/var/log/kernel.log", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
		if (kfd >= 0) {
			if (n > 0 && write(kfd, klog, (size_t)n) < 0)
				say("boot log: kernel.log: %s", strerror(errno));
			close(kfd);
		}
		bootlog_file(out, "/proc/modules");
		bootlog_file(out, "/proc/net/dev");
		bootlog_folder(out, "/sys/class/net", "*", "/operstate");
		bootlog_file(out, "/etc/resolv.conf");
		bootlog_folder(out, "/sys/class/drm", "card*", "/status");
		bootlog_folder(out, "/sys/class/drm", "card?", "/device/uevent");
		bootlog_file(out, "/proc/asound/cards");
		bootlog_folder(out, "/var/log", "*.log", "");
		fflush(out);
		fsync(fileno(out));
		fclose(out);
		sleep(5);
	}
	umount("/run/esp");
	_exit(0);
}

int main(int argc, char **argv)
{
	const char *me = strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0];
	sigset_t sigs;
	int sfd, ctl;

	if (getpid() != 1) {
		if (!strcmp(me, "poweroff") || !strcmp(me, "reboot"))
			return client(me);
		if (argc == 2 && (!strcmp(argv[1], "status") || !strcmp(argv[1], "poweroff") || !strcmp(argv[1], "reboot")))
			return client(argv[1]);
		if (argc == 3 && !strcmp(argv[1], "gem") && (!strcmp(argv[2], "on") || !strcmp(argv[2], "off")))
			return client(!strcmp(argv[2], "on") ? "gem on" : "gem off");
		fprintf(stderr, "usage: init status|poweroff|reboot|gem on|gem off\n");
		return 2;
	}

	setenv("PATH", PATH, 1);
	setenv("HOME", "/var/root", 1);
	umask(022);
	reboot(RB_DISABLE_CAD);			/* Ctrl-Alt-Del becomes SIGINT */
	sigemptyset(&sigs);
	sigaddset(&sigs, SIGCHLD);
	sigaddset(&sigs, SIGTERM);
	sigaddset(&sigs, SIGINT);
	sigaddset(&sigs, SIGUSR2);
	sigaddset(&sigs, SIGPIPE);
	sigprocmask(SIG_BLOCK, &sigs, NULL);
	sfd = signalfd(-1, &sigs, SFD_CLOEXEC | SFD_NONBLOCK);

	/* 1. the kernel's file systems; the console's messages kept to errors */
	kernel_fs();
	write_file("/proc/sys/kernel/printk", "3");
	/* every pid below 32768, as on a machine with 32 cores or fewer: an Atari program (GEM68) and FreeMiNT's
	 * ABI (Pwaitpid's pid in 16 bits) keep a pid in a short; Linux raises the limit on a bigger machine */
	write_file("/proc/sys/kernel/pid_max", "32768");
	/* ping (iputils, X28g) by ICMP datagram sockets, for everyone: no setuid ping, no file capabilities (D22) */
	write_file("/proc/sys/net/ipv4/ping_group_range", "0 2147483647");
	int logged = console_to_log(BOOTSCREEN);
	say("start%s", logged ? " (its lines in the kernel's log while the boot screen shows)" : "");

	/* the boot screen at once, on the firmware's framebuffer; it follows the display to the GPU's card
	 * when the modules bring its driver (bootscreen: GEM.PRG takes the screen from it, or INIT ends it
	 * at "ready" with GEM off) */
	pid_t boot_pid = -1;
	if (access(BOOTSCREEN, X_OK) == 0) {
		char *bargv[] = { BOOTSCREEN, NULL };
		boot_pid = spawn(bargv);
	}

	/* the ESP's BOOTLOG: the state on the ESP from here, each module said as it loads */
	int early = bootlog_early();
	if (early) {
		modules_said = 1;
		bootlog(1);
	}

	/* 2. the modules */
	modules();

	/* 3. Data, the overlays */
	if (data()) {
		data_ok = !live();
		overlays();
		time_restore();
	}

	/* 4. swap */
	swap();
	if (!early)
		bootlog(0);			/* (with Data's BOOTLOG: from here on, the state on the ESP) */

	/* the sound cards' mixers up (the cards were found with the modules) */
	sound_defaults();

	/* 5. the name, the network */
	network();
	named_modules();
	interfaces();
	char addr[40], ssh[8];
	setting(NETWORK_INF, "address", addr, sizeof(addr), "dhcp");
	setting(NETWORK_INF, "ssh", ssh, sizeof(ssh), "off");
	int fixed = strcasecmp(addr, "dhcp") != 0;
	if (fixed)
		fixed_address(addr);
	servers[4].on = access(servers[4].argv[0], X_OK) == 0 && wifi(servers[4].argv);
	/* DHCP everywhere; with a fixed address, only on the radios */
	servers[0].on = (!fixed || servers[4].on) && access(servers[0].argv[0], X_OK) == 0;
	if (fixed && servers[0].on && wired[0]) {
		servers[0].argv[5] = "-Z";		/* --denyinterfaces */
		servers[0].argv[6] = wired;
		servers[0].argv[7] = "-C";		/* --nohook: network.inf's name servers stay */
		servers[0].argv[8] = "resolv.conf";
		servers[0].argv[9] = NULL;
		say("DHCP on the radios alone: not on %s, resolv.conf network.inf's", wired);
	}

	/* 6. the first person */
	first_person();

	/* X9c: printing -- the machine's printers the admins' to set (wheel's, VDI and PRINTD write them; the
	 * others through admind), the print queue the person at the screen's (session_folder, sessiond) */
	struct group *wheel = getgrnam("wheel");
	folder("/var/spool", 0755, 0);
	step("/var/spool/gem", mkdir("/var/spool/gem", 0700) == 0 || errno == EEXIST);
	folder("/var/db/gem/printers", 02775, 0);
	step("/var/db/gem/printers", wheel && chown("/var/db/gem/printers", 0, wheel->gr_gid) == 0);

	/* 8. GEM: sessiond's, or (GEM.OFF) the session's folder the first person's */
	servers[2].on = access(GEM_OFF, F_OK) != 0 && access(servers[2].argv[0], X_OK) == 0;
	if (!servers[2].on)
		session_folder();
	/* admind: the admins' changes to what is root's (settings, installs, accounts) */
	servers[3].on = access(servers[3].argv[0], X_OK) == 0;
	servers[5].on = access(servers[5].argv[0], X_OK) == 0;
	servers[6].on = access(servers[6].argv[0], X_OK) == 0 && chrony();

	/* the firewall, before any server listens; the kernel's guards said */
	firewall(yes(ssh));
	guards();

	/* 7. SSH when an admin turned it on */
	servers[1].on = yes(ssh) && access(servers[1].argv[0], X_OK) == 0;
	if (servers[1].on)
		sshd_setup();
	for (int i = 0; i < NSERVERS; i++)
		if (servers[i].on)
			start(&servers[i]);
	say("%s; SSH %s; GEM %s", servers[0].on ? "dhcpcd" : "no DHCP", servers[1].on ? "on" : "off",
	    servers[2].on ? "by sessiond" : "off (GEM.OFF)");

	ctl = control_socket();
	/* 9. a new system on trial (X8c): the updater confirms it -- at once with GEM off, else once GEM.PRG
	 * takes connections -- or puts the old slot first again and restarts the machine; it also makes the
	 * firmware's boot entries for the two slots (none on the live system: no slots of its own) */
	if (access(UPDATE, X_OK) == 0 && !live())
		run(UPDATE, "boot", NULL);
	if (boot_pid > 0 && !servers[2].on) {	/* GEM off: the console (the screen's, if it has one) back */
		kill(boot_pid, SIGTERM);
		while (waitpid(boot_pid, NULL, 0) < 0 && errno == EINTR)
			;
	}
	if (logged && !servers[2].on)
		console_back();
	if (problems)
		say("ready, %d steps failed", problems);
	else
		say("ready");

	/* reap, restart, answer; the time saved on Data every hour (X28g) */
	long long save_due = mono() + 3600;
	for (;;) {
		struct pollfd p[3] = { { sfd, POLLIN, 0 }, { ctl, POLLIN, 0 }, { uevents, POLLIN, 0 } };
		struct signalfd_siginfo si;
		time_t now = time(NULL), next = 0;
		int status;
		pid_t pid;

		for (int i = 0; i < NSERVERS; i++)
			if (servers[i].on && !servers[i].pid && servers[i].again && (!next || servers[i].again < next))
				next = servers[i].again;
		int wait = next ? (next > now ? (int)(next - now) * 1000 : 0) : -1;
		long long left = save_due - mono();

		if (wait < 0 || left * 1000 < wait)
			wait = left > 0 ? (int)left * 1000 : 0;
		poll(p, 3, wait);					/* (a -1 fd is skipped) */
		if (mono() >= save_due) {
			time_save();
			save_due = mono() + 3600;
		}
		if (p[2].revents & POLLIN)
			uevents_read();
		while (read(sfd, &si, sizeof(si)) == sizeof(si)) {
			if (si.ssi_signo == SIGTERM || si.ssi_signo == SIGINT)
				stop_all(sfd, RB_AUTOBOOT);
			if (si.ssi_signo == SIGUSR2)
				stop_all(sfd, RB_POWER_OFF);
		}
		while ((pid = waitpid(-1, &status, WNOHANG)) > 0)
			for (int i = 0; i < NSERVERS; i++)
				if (servers[i].pid == pid) {
					servers[i].pid = 0;
					servers[i].again = time(NULL) + 1;
					if (servers[i].on)
						say("%s ended (%d): restarting; its log: %s", servers[i].name,
						    WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status),
						    last_line(servers[i].name));
				}
		now = time(NULL);
		for (int i = 0; i < NSERVERS; i++)
			if (servers[i].on && !servers[i].pid && servers[i].again && servers[i].again <= now) {
				servers[i].again = 0;
				start(&servers[i]);
			}
		if (ctl >= 0 && (p[1].revents & POLLIN)) {
			int fd = accept4(ctl, NULL, NULL, SOCK_CLOEXEC);

			if (fd >= 0)
				serve_client(fd, sfd);
		}
	}
}
