/* mediad.c - GemX's mount server: USB sticks, cards and CDs in /Media (X9b; the NetBSD edition's N10 on Linux)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/mediad, started by INIT as root.  It mounts each file system of a removable disk -- a
 * USB stick or card reader (sd*, mmcblk*), a CD or DVD (sr*) -- under /Media, named by its label (FAT's,
 * ISO 9660's volume id, ext2/3/4's; else the device's name), the person at the screen's (the owner of
 * /run/gem, sessiond's; else the first person's) to read and write: FAT, exFAT and NTFS files theirs by the
 * mount's options; never set-id, devices or programs (nosuid, nodev, noexec: writable places run nothing,
 * plan section 9).  A disc is mounted read-only.  It learns of disks from the kernel's uevents (netlink:
 * add, remove; a CD drive's change, polled by the block layer every two seconds, when a disc goes in or
 * out) and unmounts a file system whose disk went.  A disk with a file system mounted already (the
 * machine's own) is left alone.
 *
 * A session started, sessiond says so ("session" on the socket, root's alone) and waits for the answer: what was
 * mounted before -- a stick in place since the machine's start, or since the last person's session -- becomes the
 * new person's, mounted again as theirs; one in use stays as it is.  The last person's floppy image is not theirs:
 * it is taken out of drive A:.
 *
 * A disk's file systems: its partitions (GPT's, an MBR's), else the whole disk (a stick formatted with no
 * partition table).  Each one's kind is read from its first sectors.
 *
 * The Desktop ejects one (a volume dragged onto the Trash) through /run/mediad.sock: "eject /Media/NAME"
 * from the volume's owner, an admin (wheel) or root -- unmounted unless in use, a disc's tray opened; the
 * answer "ok" or why not.  Its lines go to /var/log/mediad.log ("MEDIAD: ...").
 *
 * Drive A: (X15c, D32): an Atari floppy's image double-clicked goes into drive A: -- the Desktop sends
 * "floppy OFFSET" with the image itself, open (SCM_RIGHTS: opened by the person, so theirs to read and, opened
 * for writing, to write), and it is put on a loop device (the image's sectors from OFFSET, a .DIM's 32-byte
 * header passed over) and mounted as FAT at /Media/A, the person's, as a stick is; a disk already in A: taken
 * out first, as an ST's drive takes one disk.  "eject /Media/A" takes it out; the loop device goes with the
 * mount (autoclear).  /Media/A stays, empty with no disk in (GEM68's Landlock rule is on it).
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/cdrom.h>
#include <linux/loop.h>
#include <limits.h>
#include <linux/netlink.h>
#include <poll.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <unistd.h>

#define MEDIA	"/Media"
#define SOCK	"/run/mediad.sock"
#define MAXM	32

static struct mounted {
	char disk[32];			/* sdb, sr0 */
	char dev[32];			/* sdb1, sdb, sr0 */
	char path[160];			/* /Media/NAME */
	char kind[12];
	uid_t owner;
	unsigned long flags;		/* the mount's */
} mt[MAXM];
static int nmt;
static char left[MAXM][32];		/* a device ejected, or whose mount failed: alone until its disk goes */
static int nleft;

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...)
{
	va_list ap;

	printf("MEDIAD: ");
	va_start(ap, fmt);
	vprintf(fmt, ap);
	va_end(ap);
	printf("\n");
	fflush(stdout);
}

static int read_line(const char *path, char *buf, size_t len)
{
	FILE *f = fopen(path, "re");

	buf[0] = 0;
	if (!f)
		return -1;
	if (!fgets(buf, (int)len, f))
		buf[0] = 0;
	fclose(f);
	buf[strcspn(buf, "\n")] = 0;
	return 0;
}

static long long sys_long(const char *disk, const char *dev, const char *file)
{
	char path[256], buf[64];

	if (dev && strcmp(dev, disk))
		snprintf(path, sizeof(path), "/sys/class/block/%s/%s", dev, file);
	else
		snprintf(path, sizeof(path), "/sys/block/%s/%s", disk, file);
	return read_line(path, buf, sizeof(buf)) == 0 ? strtoll(buf, NULL, 10) : -1;	/* (a disk past 1 TB in 512-byte sectors) */
}

static int in_use(const char *dev);

/* the disk GemX runs from: a partition of it named GemX-... and in use (Data on /var, a slot under
 * dm-verity) -- a USB stick that is the system (mac0's) is not media */
static int system_disk(const char *disk)
{
	char path[300], buf[1024];
	struct dirent *e;
	DIR *d;
	int yes = 0;

	snprintf(path, sizeof(path), "/sys/block/%s", disk);
	if (!(d = opendir(path)))
		return 0;
	while (!yes && (e = readdir(d))) {
		if (strncmp(e->d_name, disk, strlen(disk)))
			continue;
		snprintf(path, sizeof(path), "/sys/block/%s/%s/uevent", disk, e->d_name);
		if (read_line(path, buf, sizeof(buf)) != 0)
			continue;
		FILE *f = fopen(path, "re");
		if (!f)
			continue;
		while (fgets(buf, sizeof(buf), f))
			if (!strncmp(buf, "PARTNAME=GemX-", 14) && in_use(e->d_name))
				yes = 1;
		fclose(f);
	}
	closedir(d);
	return yes;
}

/* removable: the kernel says so, or it hangs off USB (a USB disk says "not removable"), or a CD; never the
 * system's own disk */
static int removable(const char *disk)
{
	char path[256], link[512];
	ssize_t n;

	if (!strncmp(disk, "sr", 2))
		return 1;
	if (strncmp(disk, "sd", 2) && strncmp(disk, "mmcblk", 6))
		return 0;
	if (system_disk(disk))
		return 0;
	if (sys_long(disk, NULL, "removable") == 1)
		return 1;
	snprintf(path, sizeof(path), "/sys/block/%s", disk);
	n = readlink(path, link, sizeof(link) - 1);
	link[n > 0 ? n : 0] = 0;
	return strstr(link, "/usb") != NULL;
}

/* a device somewhere in the mount table already (the machine's own, or ours) */
static int in_use(const char *dev)
{
	char path[64], buf[32], line[1024];
	unsigned maj, min;
	FILE *f;
	int used = 0;

	snprintf(path, sizeof(path), "/sys/class/block/%s/dev", dev);
	if (read_line(path, buf, sizeof(buf)) || sscanf(buf, "%u:%u", &maj, &min) != 2)
		return 0;
	f = fopen("/proc/self/mountinfo", "re");
	while (f && !used && fgets(line, sizeof(line), f)) {
		unsigned a, b;

		if (sscanf(line, "%*u %*u %u:%u", &a, &b) == 2 && a == maj && b == min)
			used = 1;
	}
	if (f)
		fclose(f);
	return used;
}

/* a file system's kind and label from its first sectors; 0 none we mount */
static int probe(const char *dev, char *kind, size_t klen, char *label, size_t llen)
{
	unsigned char b[34816];
	char path[64];
	int fd;
	ssize_t n;

	snprintf(path, sizeof(path), "/dev/%s", dev);
	fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
	if (fd < 0)
		return 0;
	n = pread(fd, b, sizeof(b), 0);
	close(fd);
	label[0] = 0;
	if (n >= 34816 && b[32768] == 1 && !memcmp(b + 32769, "CD001", 5)) {
		snprintf(kind, klen, "iso9660");
		snprintf(label, llen, "%.32s", (char *)b + 32768 + 40);
	} else if (n >= 512 && !memcmp(b + 3, "EXFAT   ", 8)) {
		snprintf(kind, klen, "exfat");
	} else if (n >= 512 && !memcmp(b + 3, "NTFS    ", 8)) {
		snprintf(kind, klen, "ntfs3");
	} else if (n >= 512 && b[510] == 0x55 && b[511] == 0xaa && !memcmp(b + 0x52, "FAT32", 5)) {
		snprintf(kind, klen, "vfat");
		snprintf(label, llen, "%.11s", (char *)b + 0x47);
	} else if (n >= 512 && b[510] == 0x55 && b[511] == 0xaa && !memcmp(b + 0x36, "FAT1", 4)) {
		snprintf(kind, klen, "vfat");
		snprintf(label, llen, "%.11s", (char *)b + 0x2b);
	} else if (n >= 1088 && b[1080] == 0x53 && b[1081] == 0xef) {
		snprintf(kind, klen, "ext4");
		snprintf(label, llen, "%.16s", (char *)b + 1024 + 120);
	} else {
		return 0;
	}
	/* trailing spaces off; "NO NAME" is FAT's no label */
	for (size_t k = strlen(label); k > 0 && (label[k - 1] == ' ' || !label[k - 1]); k--)
		label[k - 1] = 0;
	if (!strcmp(label, "NO NAME"))
		label[0] = 0;
	for (char *c = label; *c; c++)
		if (*c == '/' || (unsigned char)*c < ' ')
			*c = '_';
	return 1;
}

/* the person at the screen: /run/gem's owner (sessiond gives it at log in); else -- no one there, or the login
 * form, which is _gem's, the system's own -- uid 1000's */
static void person(uid_t *uid, gid_t *gid)
{
	struct stat st;
	struct passwd *pw;

	if (stat("/run/gem", &st) == 0 && st.st_uid >= 1000) {
		*uid = st.st_uid, *gid = st.st_gid;
		return;
	}
	pw = getpwuid(1000);
	*uid = pw ? pw->pw_uid : 0, *gid = pw ? pw->pw_gid : 0;
}

static int is_left(const char *dev)
{
	for (int k = 0; k < nleft; k++)
		if (!strcmp(left[k], dev))
			return 1;
	return 0;
}

static void leave(const char *dev)
{
	if (!is_left(dev) && nleft < MAXM)
		snprintf(left[nleft++], sizeof(left[0]), "%s", dev);
}

static int mounted_at(const char *dev)
{
	for (int k = 0; k < nmt; k++)
		if (!strcmp(mt[k].dev, dev))
			return k;
	return -1;
}

/* the options that make a volume of kind uid's ("": a file system with owners of its own, ext4) */
static void owner_opts(const char *kind, uid_t uid, gid_t gid, char *opts, size_t len)
{
	opts[0] = 0;
	if (!strcmp(kind, "vfat"))
		snprintf(opts, len, "uid=%u,gid=%u,fmask=0133,dmask=0022,shortname=mixed,utf8=1", uid, gid);
	else if (!strcmp(kind, "exfat") || !strcmp(kind, "ntfs3"))
		snprintf(opts, len, "uid=%u,gid=%u,fmask=0133,dmask=0022,iocharset=utf8", uid, gid);
	else if (!strcmp(kind, "iso9660"))
		snprintf(opts, len, "uid=%u,gid=%u", uid, gid);
}

static void mount_one(const char *disk, const char *dev)
{
	char kind[12], label[40], name[48], path[160], opts[128];
	unsigned long flags = MS_NOSUID | MS_NODEV | MS_NOEXEC;
	struct stat st;
	uid_t uid;
	gid_t gid;

	if (nmt >= MAXM || mounted_at(dev) >= 0 || is_left(dev) || in_use(dev))
		return;
	if (!probe(dev, kind, sizeof(kind), label, sizeof(label)))
		return;
	person(&uid, &gid);
	snprintf(name, sizeof(name), "%s", label[0] ? label : dev);
	snprintf(path, sizeof(path), MEDIA "/%s", name);
	for (int k = 2; stat(path, &st) == 0 && k < 10; k++)	/* two sticks named alike */
		snprintf(path, sizeof(path), MEDIA "/%s %d", name, k);
	owner_opts(kind, uid, gid, opts, sizeof(opts));
	if (!strcmp(kind, "iso9660") || !strncmp(dev, "sr", 2))
		flags |= MS_RDONLY;
	char devpath[48];
	snprintf(devpath, sizeof(devpath), "/dev/%s", dev);
	if (mkdir(path, 0755) && errno != EEXIST) {
		say("%s: %s: %s", dev, path, strerror(errno));
		leave(dev);
		return;
	}
	if (mount(devpath, path, kind, flags, opts[0] ? opts : NULL) != 0) {
		say("%s (%s): not mounted: %s", dev, kind, strerror(errno));
		rmdir(path);
		leave(dev);
		return;
	}
	struct mounted *m = &mt[nmt++];
	snprintf(m->disk, sizeof(m->disk), "%s", disk);
	snprintf(m->dev, sizeof(m->dev), "%s", dev);
	snprintf(m->path, sizeof(m->path), "%s", path);
	snprintf(m->kind, sizeof(m->kind), "%s", kind);
	m->owner = uid;
	m->flags = flags;
	say("%s (%s) on %s, uid %u's%s", dev, kind, path, uid, flags & MS_RDONLY ? ", read-only" : "");
}

/* every file system of disk: its partitions, else the whole disk */
static void mount_disk(const char *disk)
{
	char path[160];
	struct dirent *e;
	DIR *d;
	int parts = 0;

	if (!removable(disk) || sys_long(disk, NULL, "size") <= 0)
		return;
	snprintf(path, sizeof(path), "/sys/block/%s", disk);
	d = opendir(path);
	while (d && (e = readdir(d))) {
		char p[300];

		if (strncmp(e->d_name, disk, strlen(disk)))
			continue;
		snprintf(p, sizeof(p), "%s/%s/partition", path, e->d_name);
		if (access(p, F_OK) == 0) {
			parts++;
			mount_one(disk, e->d_name);
		}
	}
	if (d)
		closedir(d);
	if (!parts)
		mount_one(disk, disk);
}

#define FLOPPY	MEDIA "/A"

static int unmount(int k, int flags)
{
	if (umount2(mt[k].path, flags) != 0)
		return -1;
	if (strcmp(mt[k].path, FLOPPY))		/* (drive A: stays, empty) */
		rmdir(mt[k].path);
	say("%s off %s", mt[k].dev, mt[k].path);
	mt[k] = mt[--nmt];
	return 0;
}

/* a session started: what is mounted already, the person's (the head of this file).  The kernel has no other way
 * to change FAT's owner than to mount it again. */
static void session(void)
{
	uid_t uid;
	gid_t gid;

	person(&uid, &gid);
	for (int k = nmt - 1; k >= 0; k--) {
		struct mounted *m = &mt[k];
		char opts[128], devpath[48];

		if (m->owner == uid)
			continue;
		if (!strcmp(m->path, FLOPPY)) {
			if (unmount(k, 0) != 0)
				say("%s: still uid %u's: %s", FLOPPY, m->owner, strerror(errno));
			continue;
		}
		owner_opts(m->kind, uid, gid, opts, sizeof(opts));
		if (opts[0]) {
			snprintf(devpath, sizeof(devpath), "/dev/%s", m->dev);
			if (umount2(m->path, 0) != 0) {
				say("%s: still uid %u's: %s", m->path, m->owner, strerror(errno));
				continue;
			}
			if (mount(devpath, m->path, m->kind, m->flags, opts) != 0) {
				say("%s: not mounted again: %s", m->path, strerror(errno));
				rmdir(m->path);
				leave(m->dev);
				mt[k] = mt[--nmt];
				continue;
			}
		}
		m->owner = uid;
		say("%s now uid %u's", m->path, uid);
	}
}

/* a disk gone, or its disc taken out: its file systems unmounted (lazily: nothing left to write to) */
static void disk_gone(const char *disk)
{
	for (int k = nmt - 1; k >= 0; k--)
		if (!strcmp(mt[k].disk, disk))
			unmount(k, MNT_DETACH);
	for (int k = nleft - 1; k >= 0; k--)
		if (!strncmp(left[k], disk, strlen(disk)))
			memmove(left[k], left[--nleft], sizeof(left[0]));
}

/* a CD drive's tray opened */
static void open_tray(const char *disk)
{
	char p[48];
	int fd;

	snprintf(p, sizeof(p), "/dev/%s", disk);
	fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd >= 0) {
		if (ioctl(fd, CDROMEJECT, 0) != 0)
			say("%s: the tray: %s", disk, strerror(errno));
		close(fd);
	}
}

/* the disks there at the start */
static void scan(void)
{
	DIR *d = opendir("/sys/block");
	struct dirent *e;

	while (d && (e = readdir(d)))
		if (e->d_name[0] != '.')
			mount_disk(e->d_name);
	if (d)
		closedir(d);
}

/* a CD drive's disc noticed: the block layer polls the drive (the kernel default is never) */
static void poll_drives(void)
{
	DIR *d = opendir("/sys/block");
	struct dirent *e;
	char path[300];

	int fd = open("/sys/module/block/parameters/events_dfl_poll_msecs", O_WRONLY | O_CLOEXEC);

	if (fd >= 0 && write(fd, "2000", 4) < 0)
		say("the block layer's polling not set");
	if (fd >= 0)
		close(fd);
	while (d && (e = readdir(d))) {
		int fd;

		if (strncmp(e->d_name, "sr", 2))
			continue;
		snprintf(path, sizeof(path), "/sys/block/%s/events_poll_msecs", e->d_name);
		fd = open(path, O_WRONLY | O_CLOEXEC);
		if (fd >= 0 && write(fd, "2000", 4) < 0)
			say("%s: no polling", e->d_name);
		if (fd >= 0)
			close(fd);
	}
	if (d)
		closedir(d);
}

/* a uevent: "ACTION@DEVPATH\0KEY=VALUE\0..." */
static void uevent(char *buf, size_t n)
{
	const char *action = NULL, *subsystem = "", *devtype = "", *devname = "", *media = NULL, *eject = NULL;
	char disk[32];

	for (size_t k = 0; k < n; k += strlen(buf + k) + 1) {
		char *v = buf + k;

		if (!strncmp(v, "ACTION=", 7))
			action = v + 7;
		else if (!strncmp(v, "SUBSYSTEM=", 10))
			subsystem = v + 10;
		else if (!strncmp(v, "DEVTYPE=", 8))
			devtype = v + 8;
		else if (!strncmp(v, "DEVNAME=", 8))
			devname = v + 8;
		else if (!strncmp(v, "DISK_MEDIA_CHANGE=", 18))
			media = v + 18;
		else if (!strncmp(v, "DISK_EJECT_REQUEST=", 19))
			eject = v + 19;
	}
	if (!action || strcmp(subsystem, "block") || !devname[0] || strchr(devname, '/'))
		return;
	snprintf(disk, sizeof(disk), "%s", devname);
	if (!strcmp(devtype, "partition")) {
		char path[160], real[PATH_MAX];

		/* the partition's disk: its sysfs folder's parent */
		snprintf(path, sizeof(path), "/sys/class/block/%s/..", devname);
		if (realpath(path, real) && strrchr(real, '/'))
			snprintf(disk, sizeof(disk), "%s", strrchr(real, '/') + 1);
		else
			disk[strcspn(disk, "0123456789")] = 0;
	}
	if (!strcmp(action, "remove")) {
		if (!strcmp(devtype, "disk"))
			disk_gone(disk);
		else {
			int k = mounted_at(devname);
			if (k >= 0)
				unmount(k, MNT_DETACH);
		}
	} else if (!strcmp(action, "add")) {
		if (!strcmp(devtype, "disk")) {
			if (!strncmp(devname, "sr", 2))
				poll_drives();
			mount_disk(disk);
		} else if (!strcmp(devtype, "partition") && removable(disk)) {
			mount_one(disk, devname);
		}
	} else if (!strcmp(action, "change") && !strcmp(devtype, "disk")) {
		if (eject && !strcmp(eject, "1")) {			/* the drive's button */
			disk_gone(disk);
			open_tray(disk);
		} else if (media && !strcmp(media, "1")) {		/* a disc in, or out */
			if (sys_long(disk, NULL, "size") <= 0)
				disk_gone(disk);
			else
				mount_disk(disk);
		}
	}
}

/* drive A: (D32): the image open as fd, from its sector at off, on a loop device mounted at /Media/A, the
 * person's; ans the answer */
static void floppy(int fd, long off, uid_t who, char *ans, size_t alen)
{
	struct stat st;
	int k = -1, ro, lc, n, ld;
	uid_t uid;
	gid_t gid;
	char dev[32], devpath[48], opts[128];

	person(&uid, &gid);
	if (who != 0 && who != uid) {			/* the person at the screen's drive */
		snprintf(ans, alen, "not yours");
		return;
	}
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || off < 0 || off >= st.st_size ||
	    st.st_size - off > 3 * 1024 * 1024) {	/* a floppy's: 2.88 MB at most */
		snprintf(ans, alen, "not a floppy's image");
		return;
	}
	ro = (fcntl(fd, F_GETFL) & O_ACCMODE) == O_RDONLY;
	for (int i = 0; i < nmt; i++)
		if (!strcmp(mt[i].path, FLOPPY))
			k = i;
	if (k >= 0 && unmount(k, 0) != 0) {		/* the disk in A: taken out first */
		snprintf(ans, alen, errno == EBUSY ? "A: in use" : "%s", strerror(errno));
		return;
	}
	lc = open("/dev/loop-control", O_RDWR | O_CLOEXEC);
	n = lc >= 0 ? ioctl(lc, LOOP_CTL_GET_FREE) : -1;
	if (lc >= 0)
		close(lc);
	if (n < 0) {
		snprintf(ans, alen, "no loop device: %s", strerror(errno));
		return;
	}
	snprintf(dev, sizeof(dev), "loop%d", n);
	snprintf(devpath, sizeof(devpath), "/dev/%s", dev);
	ld = open(devpath, (ro ? O_RDONLY : O_RDWR) | O_CLOEXEC);
	struct loop_config lcfg = { .fd = (unsigned)fd, .block_size = 512 };
	lcfg.info.lo_offset = (unsigned long long)off;
	lcfg.info.lo_flags = LO_FLAGS_AUTOCLEAR | (ro ? LO_FLAGS_READ_ONLY : 0);
	snprintf((char *)lcfg.info.lo_file_name, sizeof(lcfg.info.lo_file_name), "floppy");
	if (ld < 0 || ioctl(ld, LOOP_CONFIGURE, &lcfg) != 0) {
		snprintf(ans, alen, "%s: %s", devpath, strerror(errno));
		if (ld >= 0)
			close(ld);
		return;
	}
	/* the kernel refuses a mount of a device open for writing (BLK_DEV_WRITE_MOUNTED off): held read-only
	 * instead -- the loop device kept (autoclear only at the last close) -- the write one let go */
	int rd = open(devpath, O_RDONLY | O_CLOEXEC);
	if (rd >= 0) {
		close(ld);
		ld = rd;
	}
	mkdir(FLOPPY, 0755);
	snprintf(opts, sizeof(opts), "uid=%u,gid=%u,fmask=0133,dmask=0022,shortname=mixed,flush", uid, gid);
	if (mount(devpath, FLOPPY, "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC | (ro ? MS_RDONLY : 0), opts) != 0) {
		snprintf(ans, alen, "not an Atari or PC floppy (%s)", strerror(errno));
		ioctl(ld, LOOP_CLR_FD);
		close(ld);
		return;
	}
	close(ld);					/* (autoclear: the loop device goes with the mount) */
	if (nmt < MAXM) {
		struct mounted *m = &mt[nmt++];
		snprintf(m->disk, sizeof(m->disk), "%s", dev);
		snprintf(m->dev, sizeof(m->dev), "%s", dev);
		snprintf(m->path, sizeof(m->path), FLOPPY);
		snprintf(m->kind, sizeof(m->kind), "vfat");
		m->owner = uid;
	}
	say("%s (a floppy's image) on " FLOPPY ", uid %u's%s", dev, uid, ro ? ", read-only" : "");
	snprintf(ans, alen, "ok");
}

/* "eject /Media/NAME" from its owner, an admin or root; "floppy OFFSET" with an image (D32); "session", sessiond's */
static void request(int c)
{
	char buf[256], ans[128] = "not a request";
	struct ucred cr;
	socklen_t cl = sizeof(cr);
	char cmsg[CMSG_SPACE(sizeof(int))];
	struct iovec iov = { buf, sizeof(buf) - 1 };
	struct msghdr mh = { .msg_iov = &iov, .msg_iovlen = 1, .msg_control = cmsg, .msg_controllen = sizeof(cmsg) };
	ssize_t n = recvmsg(c, &mh, MSG_CMSG_CLOEXEC);
	int fd = -1;

	struct cmsghdr *h = n >= 0 ? CMSG_FIRSTHDR(&mh) : NULL;	/* (one descriptor: the image's) */
	if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS && h->cmsg_len == CMSG_LEN(sizeof(int)))
		memcpy(&fd, CMSG_DATA(h), sizeof(int));
	buf[n > 0 ? n : 0] = 0;
	buf[strcspn(buf, "\r\n")] = 0;
	if (fd >= 0 && !strncmp(buf, "floppy ", 7) &&
	    getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl) == 0) {
		floppy(fd, atol(buf + 7), cr.uid, ans, sizeof(ans));
	} else if (!strcmp(buf, "session") && getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl) == 0) {
		if (cr.uid == 0)
			session();
		snprintf(ans, sizeof(ans), cr.uid == 0 ? "ok" : "not yours");
	} else if (getsockopt(c, SOL_SOCKET, SO_PEERCRED, &cr, &cl) == 0 && !strncmp(buf, "eject ", 6)) {
		int k = -1;

		for (int i = 0; i < nmt; i++)
			if (!strcasecmp(mt[i].path, buf + 6))	/* /Media folds case (D27) */
				k = i;
		struct group *wheel = getgrnam("wheel");
		int admin = 0;
		if (wheel) {
			struct passwd *pw = getpwuid(cr.uid);
			for (char **m = wheel->gr_mem; pw && *m; m++)
				admin |= !strcmp(*m, pw->pw_name);
			admin |= pw && pw->pw_gid == wheel->gr_gid;
		}
		if (k < 0)
			snprintf(ans, sizeof(ans), "not a volume of the mount server's");
		else if (cr.uid != 0 && cr.uid != mt[k].owner && !admin)
			snprintf(ans, sizeof(ans), "not yours");
		else {
			char disk[32], dev[32];

			snprintf(disk, sizeof(disk), "%s", mt[k].disk);
			snprintf(dev, sizeof(dev), "%s", mt[k].dev);
			if (unmount(k, 0) != 0) {
				snprintf(ans, sizeof(ans), errno == EBUSY ? "in use" : "%s", strerror(errno));
			} else {
				leave(dev);
				if (!strncmp(disk, "sr", 2))
					open_tray(disk);
				say("%s ejected (uid %u)", dev, cr.uid);
				snprintf(ans, sizeof(ans), "ok");
			}
		}
	}
	if (fd >= 0)
		close(fd);
	strcat(ans, "\n");
	if (write(c, ans, strlen(ans)) < 0)
		;
}

int main(void)
{
	struct sockaddr_nl nl = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	struct sockaddr_un sa = { .sun_family = AF_UNIX };
	int ev, ls;

	umask(022);
	ev = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
	if (ev < 0 || bind(ev, (struct sockaddr *)&nl, sizeof(nl)) != 0) {
		say("no uevents: %s", strerror(errno));
		return 1;
	}
	snprintf(sa.sun_path, sizeof(sa.sun_path), SOCK);
	unlink(SOCK);
	ls = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	if (ls < 0 || bind(ls, (struct sockaddr *)&sa, sizeof(sa)) != 0 || chmod(SOCK, 0666) || listen(ls, 4)) {
		say("%s: %s", SOCK, strerror(errno));
		return 1;
	}
	poll_drives();
	mkdir(MEDIA, 0755);
	mkdir(FLOPPY, 0755);				/* drive A:, empty until a disk goes in (D32) */
	scan();
	say("ready: %d mounted", nmt);
	for (;;) {
		struct pollfd p[2] = { { ev, POLLIN, 0 }, { ls, POLLIN, 0 } };
		char buf[8192];

		if (poll(p, 2, -1) < 0)
			continue;
		if (p[0].revents & POLLIN) {
			struct sockaddr_nl from;
			socklen_t fl = sizeof(from);
			ssize_t n = recvfrom(ev, buf, sizeof(buf) - 1, 0, (struct sockaddr *)&from, &fl);

			/* the kernel's alone (pid 0), not another process's on the group */
			if (n > 0 && from.nl_pid == 0) {
				buf[n] = 0;
				uevent(buf, (size_t)n);
			}
		}
		if (p[1].revents & POLLIN) {
			int c = accept4(ls, NULL, NULL, SOCK_CLOEXEC);

			if (c >= 0) {
				struct pollfd q = { c, POLLIN, 0 };
				if (poll(&q, 1, 2000) > 0)
					request(c);
				close(c);
			}
		}
	}
}
