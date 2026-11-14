/* disk0init.c - process 1 of gate disk0 (X1): the layout (D26), case folding (D27), verity (D9)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Runs from slot A (ext4 with case folding, read-only, under dm-verity), sets up what INIT will
 * set up from X2 on (Data at /var, the two overlays, /home, the case-folded tmpfs mounts) and
 * prints one "DISK0 key value" line per finding for tests/qemu/disk0.py, then powers off.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef FS_CASEFOLD_FL
#define FS_CASEFOLD_FL 0x40000000
#endif

static void say(const char *key, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void say(const char *key, const char *fmt, ...)
{
	va_list ap;

	printf("DISK0 %s ", key);
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	fflush(stdout);
}

static const char *yes(int ok)
{
	return ok ? "yes" : "no";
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

static int casefold_flag(const char *path)
{
	int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	int flags = 0, r;

	if (fd < 0)
		return -1;
	r = ioctl(fd, FS_IOC_GETFLAGS, &flags);
	close(fd);
	return r ? -1 : !!(flags & FS_CASEFOLD_FL);
}

static int same_file(const char *a, const char *b)
{
	struct stat sa, sb;

	return stat(a, &sa) == 0 && stat(b, &sb) == 0 && sa.st_ino == sb.st_ino && sa.st_dev == sb.st_dev;
}

/* the block device whose partition name (GPT label) is NAME, as /dev/vdaN */
static int find_partition(const char *name, char *dev, size_t len)
{
	DIR *d = opendir("/sys/class/block");
	struct dirent *e;
	char path[512], buf[1024];

	if (!d)
		return -1;
	while ((e = readdir(d))) {
		snprintf(path, sizeof(path), "/sys/class/block/%s/uevent", e->d_name);
		if (read_file(path, buf, sizeof(buf)))
			continue;
		char want[128];
		snprintf(want, sizeof(want), "PARTNAME=%s\n", name);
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

static const char *link_of(const char *path)
{
	static char buf[256];
	ssize_t n = readlink(path, buf, sizeof(buf) - 1);

	if (n < 0)
		return "(none)";
	buf[n] = 0;
	return buf;
}

static int cmpstr(const void *a, const void *b)
{
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void root_listing(void)
{
	DIR *d = opendir("/");
	struct dirent *e;
	char *names[64], out[1024] = "";
	int n = 0;

	if (!d) {
		say("root-listing", "(error %d)", errno);
		return;
	}
	while ((e = readdir(d)) && n < 64)
		if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
			names[n++] = strdup(e->d_name);
	closedir(d);
	qsort(names, n, sizeof(char *), cmpstr);
	for (int i = 0; i < n; i++) {
		strcat(out, i ? " " : "");
		strcat(out, names[i]);
	}
	say("root-listing", "%s", out);
}

static void root_mount(void)
{
	FILE *f = fopen("/proc/self/mountinfo", "re");
	char line[1024];

	/* "ID PARENT MAJ:MIN ROOT MOUNTPOINT OPTS [optional...] - FSTYPE SOURCE SUPEROPTS" */
	while (f && fgets(line, sizeof(line), f)) {
		char majmin[32], root[256], mp[256], opts[256], fstype[64];
		char *dash = strstr(line, " - ");

		if (!dash || sscanf(line, "%*d %*d %31s %255s %255s %255s", majmin, root, mp, opts) != 4 ||
		    sscanf(dash + 3, "%63s", fstype) != 1)
			continue;
		if (strcmp(mp, "/") == 0) {
			say("root-mount", "%s %s %s", fstype, majmin, opts);
			break;
		}
	}
	if (f)
		fclose(f);
}

/* make the root of a fresh case-folding tmpfs fold (chattr +F on the empty directory) */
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

/* read the whole verity device: a block whose hash doesn't match gives EIO */
static void verity_read(void)
{
	char buf[65536];
	long long total = 0;
	ssize_t n;
	int fd = open("/dev/dm-0", O_RDONLY | O_CLOEXEC);

	if (fd < 0) {
		say("verity-read", "no (open %d)", errno);
		return;
	}
	while ((n = read(fd, buf, sizeof(buf))) > 0)
		total += n;
	say("verity-read", "%s %lld", n == 0 ? "ok" : "error", total);
	close(fd);
}

int main(void)
{
	char buf[1024], dev[64];
	int r;

	mount("proc", "/proc", "proc", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	mount("sysfs", "/sys", "sysfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL);
	/* keep the kernel's messages off the console: they cut into our lines */
	write_file("/proc/sys/kernel/printk", "1");
	say("hello", "pid %d", getpid());

	/* the slot: ext4 under dm-verity, read-only */
	root_mount();
	say("dm-name", "%s", read_file("/sys/block/dm-0/dm/name", buf, sizeof(buf)) ? "(none)" : buf);
	say("dm-dev", "%s", read_file("/sys/block/dm-0/dev", buf, sizeof(buf)) ? "(none)" : buf);
	verity_read();
	r = mkdir("/probe", 0755);
	say("root-writable", "%s", yes(r == 0 || errno != EROFS));

	/* D26: the root, the links */
	root_listing();
	say("link-bin", "%s", link_of("/bin"));
	say("link-usr", "%s", link_of("/usr"));
	say("link-etc", "%s", link_of("/etc"));
	{
		struct stat st;

		say("init-mode", "%o", stat("/System/bin/init", &st) ? 0 : (unsigned)(st.st_mode & 07777));
	}

	/* D27 on the slot */
	say("slot-casefold-flag", "%d", casefold_flag("/System"));
	say("slot-fold-lookup", "%s", yes(same_file("/system/gem/APPLICATIONS", "/System/GEM/Applications")));
	say("slot-fold-file", "%s", yes(access("/SYSTEM/SETTINGS/HOSTNAME", R_OK) == 0));
	say("exact-flag", "%d", casefold_flag("/System/include"));
	say("exact-two-files", "%s", yes(read_file("/System/include/linux/xt_mark.h", buf, sizeof(buf)) == 0 &&
					 strcmp(buf, "lower") == 0 &&
					 read_file("/System/include/linux/xt_MARK.h", buf, sizeof(buf)) == 0 &&
					 strcmp(buf, "upper") == 0));
	say("exact-no-fold", "%s", yes(access("/System/include/linux/XT_mark.h", F_OK) != 0 && errno == ENOENT));

	/* Data at /var */
	if (find_partition("Gem-X-Data", dev, sizeof(dev)) == 0) {
		r = mount(dev, "/var", "ext4", MS_NOSUID | MS_NODEV, NULL);
		say("data-mount", "%s %s", dev, r ? strerror(errno) : "ok");
	} else {
		say("data-mount", "no partition");
	}
	say("data-casefold-flag", "%d", casefold_flag("/var"));
	r = write_file("/var/home/Ann.txt", "hi");
	say("data-fold", "%s", yes(r == 0 && read_file("/var/HOME/ANN.TXT", buf, sizeof(buf)) == 0 && strcmp(buf, "hi") == 0));

	/* the overlays */
	r = mount("overlay", "/Applications", "overlay", MS_NOSUID | MS_NODEV,
		  "lowerdir=/System/GEM/Applications,upperdir=/var/Applications,workdir=/var/.overlay/Applications");
	say("apps-overlay", "%s", r ? strerror(errno) : "ok");
	say("apps-lower-seen", "%s", yes(access("/Applications/NOTEPAD.GBX/Notepad.prg", F_OK) == 0));
	r = mkdir("/Applications/Paint.gbx", 0755);
	say("apps-install", "%s", yes(r == 0 && access("/var/Applications/paint.GBX", F_OK) == 0 &&
				       access("/applications/PAINT.gbx", F_OK) == 0));
	r = mount("overlay", "/System/Settings", "overlay", MS_NOSUID | MS_NODEV | MS_NOEXEC,
		  "lowerdir=/System/Settings,upperdir=/var/Settings,workdir=/var/.overlay/Settings");
	say("settings-overlay", "%s", r ? strerror(errno) : "ok");
	r = write_file("/etc/hostname", "gemx-gate");
	say("settings-change", "%s", yes(r == 0 && read_file("/var/Settings/HOSTNAME", buf, sizeof(buf)) == 0 &&
					  strcmp(buf, "gemx-gate") == 0));

	/* /home, /tmp, /Media */
	r = mount("/var/home", "/home", NULL, MS_BIND, NULL);
	if (!r)
		r = mount(NULL, "/home", NULL, MS_REMOUNT | MS_BIND | MS_NOSUID | MS_NODEV, NULL);
	say("home-bind", "%s", yes(r == 0 && access("/home/ann.TXT", F_OK) == 0));
	r = mount("tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=1777,casefold");
	if (!r)
		r = fold_dir("/tmp");
	say("tmp-mount", "%s", r ? strerror(errno) : "ok");
	r = write_file("/tmp/Foo.txt", "x");
	say("tmp-fold", "%s", yes(r == 0 && access("/tmp/FOO.TXT", F_OK) == 0));
	r = mount("tmpfs", "/Media", "tmpfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, "mode=0755,casefold");
	if (!r)
		r = fold_dir("/Media");
	say("media-mount", "%s", r ? strerror(errno) : "ok");
	r = mkdir("/Media/Stick", 0755);
	say("media-fold", "%s", yes(r == 0 && access("/media/STICK", F_OK) == 0));

	sync();
	umount("/home");
	umount("/System/Settings");
	umount("/Applications");
	umount("/var");
	say("done", "powering off");
	reboot(RB_POWER_OFF);
	return 0;
}
