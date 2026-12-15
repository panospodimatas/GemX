/* sysinstall.c - GemX's installer, its root half (X24c): the live system put on a disk of the machine; and
 * GemX-Data grown to the disk's end (X28d)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/sysinstall, on the live system (X24b: started from the ISO, its slot's dm-verity device
 * gemx-live) only:
 *   sysinstall disks         the machine's disks, one a line, for anyone (INSTALL.PRG's list):
 *                              need<TAB>BYTES                   the smallest disk GemX goes on
 *                              disk<TAB>NAME<TAB>BYTES<TAB>REMOVABLE<TAB>IN USE<TAB>MODEL<TAB>WHAT IS ON IT
 *                            -- every disk but the one the live system started from, CDs, loop, RAM and
 *                            device-mapper disks; WHAT IS ON IT the partitions' names, or "-"
 *   sysinstall install DISK  root's (admind's SYSTEM install, asked by INSTALL.PRG): DISK erased and GemX
 *                            put on it.  The input: the first person, "name = ann" and "password = ...".
 *
 * and on an installed system (X28d: a Pi's card, a disk written from an image smaller than it):
 *   sysinstall grow -n       what grow would do, for anyone (the Welcome form, Settings > Disks):
 *                              data<TAB>BYTES NOW<TAB>BYTES THEN   (THEN = NOW: nothing to grow)
 *   sysinstall grow          root's (admind's SYSTEM grow): GemX-Data, the disk's last partition, to the disk's
 *                            end -- the GPT's backup moved there and Data's entry widened (the backup first, then
 *                            the primary; both read back), the kernel told (BLKPG), the mounted ext4 grown on
 *                            line (EXT4_IOC_RESIZE_FS, as resize2fs does).  Data not the last partition: refused;
 *                            Data already at the end: nothing done, 0.
 *
 * What install writes, as the gate disks have it (tools/mkdisk.py base0):
 *   - a new GPT: EFI (the ESP), GemX-A, GemX-B, GemX-Swap and GemX-Data, each on a 1 MiB boundary;
 *   - the EFI partition: the ISO's INSTALL.IMG whole (tools/mkiso.py: the installed system's ESP -- gemxboot,
 *     each slot's kernel with its slot's dm-verity table, the boot picture);
 *   - GemX-A: the ISO's live slot (its ext4 and its hash tree, as the slots are the same system), read once
 *     from the medium; GemX-B: GemX-A read back (the buffer cache flushed first) and copied, the two SHA-256
 *     sums compared, so slot A is checked as written;
 *   - GemX-Swap: its first MiB cleared (INIT makes its header at each start, under dm-crypt);
 *   - GemX-Data: ext4 with case folding (D27), its top folder folded, /db/gem/first-person (the name, an
 *     admin, the password), which INIT turns into the account at the first start and deletes; INIT makes
 *     Data's other folders;
 *   - the firmware's boot entries, Boot0A00 and Boot0B00 for the new disk, GemX A first in BootOrder (the
 *     updater's: update entries DISK).
 * The live medium is found from the root file system down: the dm-verity device, the device under it (the
 * CD's dm-linear over /dev/sr0, or the stick's GemX-Live partition), its disk; the ISO's GPT (in its system
 * area, read the same on a CD and a stick) names GemX-Live and GemX-Install.  A disk with a file system
 * mounted, swap on, or a device built over it, is refused, as is the medium itself.
 *
 * What happens is said on the output, on the console ("GemX INSTALL: ...") and in /var/log/install.log; the
 * progress, for INSTALL.PRG's bar, in /run/sysinstall.progress ("PERCENT TEXT").  Exit codes below.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/blkpg.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include <openssl/evp.h>

#include "console.h"

#define LOG		"/var/log/install.log"
#define PROGRESS	"/run/sysinstall.progress"
#define WORK		"/run/sysinstall"
#define MKE2FS		"/System/bin/mke2fs"
#define UPDATE		"/System/libexec/update"
#define MB		(1024ull * 1024)
#define GB		(1024ull * MB)
#define ESP_MIN		(64 * MB)
#define DATA_MIN	(2 * GB)
#define SWAP_MIN	(512 * MB)
#define SWAP_MAX	(4 * GB)
#define CHUNK		(4 * MB)

/* exit codes */
#define E_OK		0
#define E_USAGE		2
#define E_PERSON	3	/* the first person's name or password cannot be used */
#define E_DISK		4	/* no such disk, the medium, in use, or too small */
#define E_WRITE		5	/* a write, a read or a check failed: the disk is not usable as it is */
#define E_DATA		6	/* Data could not be made (grow: its ext4 not grown) */
#define E_NOTLIVE	20	/* not the live system */

static const char ESP_TYPE[] = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B";
static const char LINUX_TYPE[] = "0FC63DAF-8483-4772-8E79-3D69D8477DE4";
static const char SWAP_TYPE[] = "0657FD6D-A4AB-43C4-84E5-0933C84B4F4F";

static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

static void say(const char *fmt, ...)
{
	char msg[512];
	va_list ap;
	FILE *f;
	time_t now = time(NULL);
	struct tm tm;

	va_start(ap, fmt);
	vsnprintf(msg, sizeof(msg), fmt, ap);
	va_end(ap);
	printf("%s\n", msg);
	fflush(stdout);
	int c = console_open();
	if (c >= 0) {
		dprintf(c, "GemX INSTALL: %s\n", msg);
		close(c);
	}
	if ((f = fopen(LOG, "ae")) != NULL) {
		localtime_r(&now, &tm);
		fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		    tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
		fclose(f);
	}
}

/* INSTALL.PRG's bar: PERCENT and what is being done, replaced whole */
static void progress(int pct, const char *what)
{
	FILE *f = fopen(PROGRESS ".tmp", "we");

	if (!f)
		return;
	fchmod(fileno(f), 0644);
	fprintf(f, "%d %s\n", pct, what);
	if (fclose(f) == 0)
		rename(PROGRESS ".tmp", PROGRESS);
}

static int read_text(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r = fd >= 0 ? read(fd, buf, n - 1) : -1;

	if (fd >= 0)
		close(fd);
	if (r < 0)
		return -1;
	buf[r] = 0;
	while (r > 0 && (buf[r - 1] == '\n' || buf[r - 1] == ' '))
		buf[--r] = 0;
	return (int)r;
}

static unsigned long long sys_num(const char *fmt, const char *name)
{
	char path[300], text[64];

	snprintf(path, sizeof(path), fmt, name);
	return read_text(path, text, sizeof(text)) > 0 ? strtoull(text, NULL, 10) : 0;
}

/* the live system: its slot's dm-verity device is gemx-live (tools/mkiso.py) */
static int live(void)
{
	char cmd[4096];

	return read_text("/proc/cmdline", cmd, sizeof(cmd)) > 0 && strstr(cmd, "gemx-live,") != NULL;
}

static int run(char *const argv[])
{
	int st = 0;
	pid_t pid = fork();

	if (pid == 0) {
		int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
		if (nul >= 0)
			dup2(nul, 0);
		execv(argv[0], argv);
		_exit(127);
	}
	while (pid > 0 && waitpid(pid, &st, 0) < 0 && errno == EINTR)
		;
	return pid > 0 && WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* ---- the live medium ---------------------------------------------------------------------------------- */

/* a block device's name from its number (/sys/dev/block/MAJ:MIN's folder) */
static int block_name(dev_t d, char *out, size_t n)
{
	char path[64], real[PATH_MAX];

	snprintf(path, sizeof(path), "/sys/dev/block/%u:%u", major(d), minor(d));
	if (!realpath(path, real))
		return -1;
	snprintf(out, n, "%s", strrchr(real, '/') + 1);
	return 0;
}

/* the disk a partition is on (its folder's parent), or the name itself */
static void disk_of(const char *name, char *out, size_t n)
{
	char path[300], real[PATH_MAX];

	snprintf(path, sizeof(path), "/sys/class/block/%s/partition", name);
	snprintf(out, n, "%s", name);
	if (access(path, F_OK) != 0)
		return;
	snprintf(path, sizeof(path), "/sys/class/block/%s", name);
	if (!realpath(path, real))
		return;
	*strrchr(real, '/') = 0;
	snprintf(out, n, "%s", strrchr(real, '/') + 1);
}

/* the disk the live system started from: the root's dm-verity device, the devices under it, their disk */
static int medium(char *disk, size_t n)
{
	struct stat st;
	char name[64];

	if (stat("/", &st) != 0 || block_name(st.st_dev, name, sizeof(name)) != 0)
		return -1;
	for (int depth = 0; depth < 8 && !strncmp(name, "dm-", 3); depth++) {
		char path[128];
		struct dirent *e;
		DIR *d;

		snprintf(path, sizeof(path), "/sys/class/block/%s/slaves", name);
		if (!(d = opendir(path)))
			return -1;
		name[0] = 0;
		while ((e = readdir(d)) != NULL)
			if (e->d_name[0] != '.') {
				snprintf(name, sizeof(name), "%s", e->d_name);
				break;
			}
		closedir(d);
		if (!name[0])
			return -1;
	}
	disk_of(name, disk, n);
	return 0;
}

static uint32_t get32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t get64(const unsigned char *p) { return get32(p) | (uint64_t)get32(p + 4) << 32; }

struct span {
	uint64_t at, size;	/* bytes */
};

/* the medium's GPT (512-byte sectors, tools/mkiso.py): where GemX-Live and GemX-Install are */
static int medium_parts(int fd, struct span *slot, struct span *esp)
{
	unsigned char hdr[512], ent[128];

	memset(slot, 0, sizeof(*slot));
	memset(esp, 0, sizeof(*esp));
	if (pread(fd, hdr, sizeof(hdr), 512) != (ssize_t)sizeof(hdr) || memcmp(hdr, "EFI PART", 8))
		return -1;
	uint64_t at = get64(hdr + 72) * 512;
	uint32_t count = get32(hdr + 80), esize = get32(hdr + 84);
	if (esize < sizeof(ent) || count > 256)
		return -1;
	for (uint32_t k = 0; k < count; k++) {
		char name[37];
		if (pread(fd, ent, sizeof(ent), (off_t)(at + (uint64_t)k * esize)) != (ssize_t)sizeof(ent))
			return -1;
		for (int c = 0; c < 36; c++)
			name[c] = (char)(ent[56 + 2 * c] < 128 && !ent[57 + 2 * c] ? ent[56 + 2 * c] : '?');
		name[36] = 0;
		struct span s = { get64(ent + 32) * 512, (get64(ent + 40) - get64(ent + 32) + 1) * 512 };
		if (!strcmp(name, "GemX-Live"))
			*slot = s;
		else if (!strcmp(name, "GemX-Install"))
			*esp = s;
	}
	return slot->size && esp->size ? 0 : -1;
}

/* ---- the disks -------------------------------------------------------------------------------------- */

static int not_a_disk(const char *name)
{
	static const char *const skip[] = { "loop", "ram", "zram", "dm-", "sr", "md", "fd", "nbd", "mtdblock" };

	for (size_t k = 0; k < sizeof(skip) / sizeof(skip[0]); k++)
		if (!strncmp(name, skip[k], strlen(skip[k])))
			return 1;
	return 0;
}

/* something of the disk's (itself or a partition) in /proc/mounts or /proc/swaps, or a device over it */
static int in_use(const char *disk)
{
	char path[300], line[1024];
	struct dirent *e;
	DIR *d;
	int used = 0;

	snprintf(path, sizeof(path), "/sys/block/%s", disk);
	if (!(d = opendir(path)))
		return 0;
	while (!used && (e = readdir(d)) != NULL) {
		if (strncmp(e->d_name, disk, strlen(disk)) && strcmp(e->d_name, "holders"))
			continue;
		char holders[300];
		if (!strcmp(e->d_name, "holders"))
			snprintf(holders, sizeof(holders), "/sys/block/%s/holders", disk);
		else
			snprintf(holders, sizeof(holders), "/sys/block/%s/%s/holders", disk, e->d_name);
		DIR *h = opendir(holders);
		struct dirent *he;
		while (h && (he = readdir(h)) != NULL)
			used |= he->d_name[0] != '.';
		if (h)
			closedir(h);
		const char *dev = strcmp(e->d_name, "holders") ? e->d_name : disk;
		for (int t = 0; t < 2 && !used; t++) {
			FILE *f = fopen(t ? "/proc/swaps" : "/proc/mounts", "re");
			while (f && fgets(line, sizeof(line), f)) {
				char want[80];
				snprintf(want, sizeof(want), "/dev/%s ", dev);
				used |= !strncmp(line, want, strlen(want));
			}
			if (f)
				fclose(f);
		}
	}
	closedir(d);
	return used;
}

static void model_of(const char *disk, char *out, size_t n)
{
	char path[300], vendor[64] = "", model[128] = "";

	snprintf(path, sizeof(path), "/sys/block/%s/device/vendor", disk);
	read_text(path, vendor, sizeof(vendor));
	snprintf(path, sizeof(path), "/sys/block/%s/device/model", disk);
	read_text(path, model, sizeof(model));
	if (!strcmp(vendor, "ATA"))			/* (libata's: no vendor) */
		vendor[0] = 0;
	snprintf(out, n, "%s%s%s", vendor, vendor[0] && model[0] ? " " : "", model);
	for (char *c = out; *c; c++)
		if (*c == '\t' || (unsigned char)*c < ' ')
			*c = ' ';
}

/* the disk's partitions: their names (GPT's), "partition N" for one with none; "-" no partitions */
static void parts_of(const char *disk, char *out, size_t n)
{
	char path[300], text[1024];
	struct dirent *e;
	DIR *d;
	size_t l = 0;

	out[0] = 0;
	snprintf(path, sizeof(path), "/sys/block/%s", disk);
	if (!(d = opendir(path)))
		return;
	while ((e = readdir(d)) != NULL) {
		if (strncmp(e->d_name, disk, strlen(disk)))
			continue;
		snprintf(path, sizeof(path), "/sys/block/%s/%s/uevent", disk, e->d_name);
		if (read_text(path, text, sizeof(text)) < 0)
			continue;
		char *pn = strstr(text, "PARTNAME="), *num = strstr(text, "PARTN=");
		char one[80];
		if (pn) {
			pn += 9;
			pn[strcspn(pn, "\n\t")] = 0;
			snprintf(one, sizeof(one), "%s", pn);
		} else
			snprintf(one, sizeof(one), "partition %d", num ? atoi(num + 6) : 0);
		l += (size_t)snprintf(out + l, l < n ? n - l : 0, "%s%s", l ? ", " : "", one);
		if (l >= n)
			break;
	}
	closedir(d);
	if (!out[0])
		snprintf(out, n, "-");
}

/* ---- the layout -------------------------------------------------------------------------------------- */

struct layout {
	uint64_t esp, slot_part, swap, data;	/* the partitions' sizes, bytes, whole MiB */
	uint64_t at[5];				/* where each starts */
};

static uint64_t up_mb(uint64_t n) { return (n + MB - 1) / MB * MB; }

static uint64_t ram(void)
{
	long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGESIZE);

	return pages > 0 && size > 0 ? (uint64_t)pages * (uint64_t)size : 0;
}

/* the partitions for a disk of total bytes: 0, or -1 too small (*need the smallest) */
static int plan(uint64_t total, const struct span *slot, const struct span *esp, struct layout *l, uint64_t *need)
{
	l->esp = up_mb(esp->size > ESP_MIN ? esp->size : ESP_MIN);
	l->slot_part = up_mb(slot->size * 5 / 4) + 8 * MB;	/* the image and a quarter more (an update may grow) */
	*need = MB + l->esp + 2 * l->slot_part + SWAP_MIN + DATA_MIN + MB;
	if (total < *need)
		return -1;
	uint64_t swap = up_mb(ram() / 2);
	if (swap < SWAP_MIN)
		swap = SWAP_MIN;
	if (swap > SWAP_MAX)
		swap = SWAP_MAX;
	if (swap > total / 16 && total / 16 >= SWAP_MIN)
		swap = total / 16 / MB * MB;
	if (*need - SWAP_MIN + swap > total)
		swap = SWAP_MIN;
	l->swap = swap;
	l->at[0] = MB;
	l->at[1] = l->at[0] + l->esp;
	l->at[2] = l->at[1] + l->slot_part;
	l->at[3] = l->at[2] + l->slot_part;
	l->at[4] = l->at[3] + l->swap;
	l->data = (total - MB) / MB * MB - l->at[4];		/* the rest; the last MiB the backup GPT's */
	return 0;
}

/* ---- the GPT ----------------------------------------------------------------------------------------- */

static void put16(unsigned char *p, uint16_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static void put64(unsigned char *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }

/* a GUID's text as the GPT keeps it (the first three parts little-endian) */
static void guid_bytes(const char *s, unsigned char out[16])
{
	static const int order[16] = { 3, 2, 1, 0, 5, 4, 7, 6, 8, 9, 10, 11, 12, 13, 14, 15 };
	unsigned char b[16];
	int k = 0;

	for (const char *c = s; *c && k < 16; c++) {
		if (*c == '-')
			continue;
		int hi = isdigit((unsigned char)c[0]) ? c[0] - '0' : (c[0] | 0x20) - 'a' + 10;
		int lo = isdigit((unsigned char)c[1]) ? c[1] - '0' : (c[1] | 0x20) - 'a' + 10;
		b[k++] = (unsigned char)(hi << 4 | lo);
		c++;
	}
	for (k = 0; k < 16; k++)
		out[k] = b[order[k]];
}

static void guid_random(unsigned char out[16])
{
	if (getrandom(out, 16, 0) != 16)
		for (int k = 0; k < 16; k++)
			out[k] = (unsigned char)rand();
	out[7] = (unsigned char)((out[7] & 0x0f) | 0x40);	/* version 4 */
	out[8] = (unsigned char)((out[8] & 0x3f) | 0x80);
}

static int pwrite_all(int fd, const void *buf, size_t n, uint64_t at)
{
	const unsigned char *p = buf;

	while (n) {
		ssize_t w = pwrite(fd, p, n, (off_t)at);
		if (w < 0 && errno == EINTR)
			continue;
		if (w <= 0)
			return -1;
		p += w;
		n -= (size_t)w;
		at += (uint64_t)w;
	}
	return 0;
}

static int zero(int fd, uint64_t at, uint64_t n)
{
	static unsigned char z[MB];

	while (n) {
		size_t k = n > sizeof(z) ? sizeof(z) : (size_t)n;
		if (pwrite_all(fd, z, k, at) != 0)
			return -1;
		at += k;
		n -= k;
	}
	return 0;
}

/* the protective MBR, the GPT and its backup for the layout on a disk of total bytes, sectors of ss */
static int write_gpt(int fd, uint64_t total, unsigned ss, const struct layout *l)
{
	static const char *const names[5] = { "EFI", "GemX-A", "GemX-B", "GemX-Swap", "GemX-Data" };
	const char *types[5] = { ESP_TYPE, LINUX_TYPE, LINUX_TYPE, SWAP_TYPE, LINUX_TYPE };
	uint64_t sizes[5] = { l->esp, l->slot_part, l->slot_part, l->swap, l->data };
	enum { COUNT = 128, ESIZE = 128 };
	unsigned char entries[COUNT * ESIZE], disk_guid[16];
	uint64_t last = total / ss - 1, esec = sizeof(entries) / ss;

	memset(entries, 0, sizeof(entries));
	for (int k = 0; k < 5; k++) {
		unsigned char *e = entries + k * ESIZE;
		guid_bytes(types[k], e);
		guid_random(e + 16);
		put64(e + 32, l->at[k] / ss);
		put64(e + 40, (l->at[k] + sizes[k]) / ss - 1);
		for (int c = 0; names[k][c]; c++)
			put16(e + 56 + 2 * c, (uint16_t)names[k][c]);
	}
	uint32_t ecrc = (uint32_t)crc32(0, entries, sizeof(entries));
	guid_random(disk_guid);
	unsigned char *sector = calloc(1, ss);
	if (!sector)
		return -1;
	/* the protective MBR */
	unsigned char *m = sector + 446;
	m[1] = 0; m[2] = 2; m[3] = 0; m[4] = 0xEE; m[5] = m[6] = m[7] = 0xFF;
	put32(m + 8, 1);
	put32(m + 12, last > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)last);
	sector[510] = 0x55;
	sector[511] = 0xAA;
	int rc = pwrite_all(fd, sector, ss, 0);
	for (int backup = 0; backup < 2 && rc == 0; backup++) {
		uint64_t self = backup ? last : 1, other = backup ? 1 : last, at = backup ? last - esec : 2;
		memset(sector, 0, ss);
		memcpy(sector, "EFI PART", 8);
		put32(sector + 8, 0x00010000);
		put32(sector + 12, 92);
		put64(sector + 24, self);
		put64(sector + 32, other);
		put64(sector + 40, 2 + esec);			/* the first usable */
		put64(sector + 48, last - esec - 1);		/* the last */
		memcpy(sector + 56, disk_guid, 16);
		put64(sector + 72, at);
		put32(sector + 80, COUNT);
		put32(sector + 84, ESIZE);
		put32(sector + 88, ecrc);
		put32(sector + 16, (uint32_t)crc32(0, sector, 92));
		rc = pwrite_all(fd, entries, sizeof(entries), at * ss) || pwrite_all(fd, sector, ss, self * ss) ? -1 : 0;
	}
	free(sector);
	return rc;
}

/* the kernel told of the new table, and partition n's device found: its name */
static int part_name(const char *disk, int n, char *out, size_t on)
{
	char path[300], text[32];
	struct dirent *e;

	for (int tries = 0; tries < 100; tries++) {
		DIR *d;
		snprintf(path, sizeof(path), "/sys/block/%s", disk);
		if ((d = opendir(path)) != NULL) {
			while ((e = readdir(d)) != NULL) {
				if (strncmp(e->d_name, disk, strlen(disk)))
					continue;
				snprintf(path, sizeof(path), "/sys/block/%s/%s/partition", disk, e->d_name);
				char dev[80];
				snprintf(dev, sizeof(dev), "/dev/%s", e->d_name);
				if (read_text(path, text, sizeof(text)) > 0 && atoi(text) == n && access(dev, F_OK) == 0) {
					snprintf(out, on, "%s", e->d_name);
					closedir(d);
					return 0;
				}
			}
			closedir(d);
		}
		usleep(100000);
	}
	return -1;
}

/* ---- copying ---------------------------------------------------------------------------------------- */

/* n bytes from in at from to out at to, SHA-256 of them into sha, the bar from p0 to p1 */
static int copy(int in, uint64_t from, int out, uint64_t to, uint64_t n, EVP_MD_CTX *sha, int p0, int p1,
		const char *what)
{
	unsigned char *buf = malloc(CHUNK);
	uint64_t done = 0;
	int last = -1;

	if (!buf)
		return -1;
	while (done < n) {
		size_t k = n - done > CHUNK ? CHUNK : (size_t)(n - done);
		size_t got = 0;
		while (got < k) {
			ssize_t r = pread(in, buf + got, k - got, (off_t)(from + done + got));
			if (r < 0 && errno == EINTR)
				continue;
			if (r <= 0) {
				say("%s: a read at %llu failed: %s", what, (unsigned long long)(from + done + got),
				    r < 0 ? strerror(errno) : "the end");
				free(buf);
				return -1;
			}
			got += (size_t)r;
		}
		if (sha)
			EVP_DigestUpdate(sha, buf, k);
		if (pwrite_all(out, buf, k, to + done) != 0) {
			say("%s: a write at %llu failed: %s", what, (unsigned long long)(to + done), strerror(errno));
			free(buf);
			return -1;
		}
		done += k;
		int pct = p0 + (int)((uint64_t)(p1 - p0) * done / n);
		if (pct != last) {
			char text[128];
			snprintf(text, sizeof(text), "%s (%llu of %llu MB)", what, (unsigned long long)(done / MB),
				 (unsigned long long)(n / MB));
			progress(pct, text);
			last = pct;
		}
	}
	free(buf);
	if (fdatasync(out) != 0) {
		say("%s: %s", what, strerror(errno));
		return -1;
	}
	return 0;
}

static int open_part(const char *name, int flags)
{
	char dev[80];

	snprintf(dev, sizeof(dev), "/dev/%s", name);
	return open(dev, flags | O_CLOEXEC);
}

/* ---- the first person ---------------------------------------------------------------------------------- */

/* account.c's rule: a lowercase letter, then letters, digits, - and _; 1 to 16 */
static int good_name(const char *s)
{
	size_t n = strlen(s);

	if (n < 1 || n > 16 || !(s[0] >= 'a' && s[0] <= 'z'))
		return 0;
	for (size_t k = 1; k < n; k++)
		if (!((s[k] >= 'a' && s[k] <= 'z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '-' || s[k] == '_'))
			return 0;
	return strcmp(s, "root") && strcmp(s, "live");
}

/* the installed system's language, keyboard and time zone (X28a: the live session's, INSTALL.PRG's) */
struct choices {
	char locale[16], keyboard[8], keyboards[80], zone[72];
};

/* letters, digits and _ , / + - alone (a locale, keyboards, a zone's name), no "..": else "" */
static void clean(char *s)
{
	for (const char *c = s; *c; c++)
		if (!(isalnum((unsigned char)*c) || strchr("_,/+-", *c))) {
			s[0] = 0;
			return;
		}
	if (strstr(s, "..") || s[0] == '/')
		s[0] = 0;
}

static int read_person(char *name, size_t nn, char *pw, size_t pn, struct choices *ch)
{
	char line[512];

	name[0] = pw[0] = 0;
	memset(ch, 0, sizeof(*ch));
	while (fgets(line, sizeof(line), stdin)) {
		char *v = strchr(line, '=');
		if (!v || line[0] == ';' || line[0] == '#')
			continue;
		*v++ = 0;
		if (*v == ' ')
			v++;
		v[strcspn(v, "\r\n")] = 0;
		line[strcspn(line, " \t")] = 0;
		if (!strcmp(line, "name"))
			snprintf(name, nn, "%s", v);
		else if (!strcmp(line, "password"))
			snprintf(pw, pn, "%s", v);
		else if (!strcmp(line, "locale"))
			snprintf(ch->locale, sizeof(ch->locale), "%s", v);
		else if (!strcmp(line, "keyboard"))
			snprintf(ch->keyboard, sizeof(ch->keyboard), "%s", v);
		else if (!strcmp(line, "keyboards"))
			snprintf(ch->keyboards, sizeof(ch->keyboards), "%s", v);
		else if (!strcmp(line, "zone"))
			snprintf(ch->zone, sizeof(ch->zone), "%s", v);
	}
	explicit_bzero(line, sizeof(line));
	clean(ch->locale);
	clean(ch->keyboard);
	clean(ch->keyboards);
	clean(ch->zone);
	return good_name(name) && pw[0] && !strchr(pw, '\n') ? 0 : -1;
}

/* ---- Data ---------------------------------------------------------------------------------------------- */

static int make_data(const char *part, const char *name, const char *pw, const struct choices *ch)
{
	char dev[80], mnt[] = WORK "/data", path[300];
	int fd, flags = 0, rc = -1;

	snprintf(dev, sizeof(dev), "/dev/%s", part);
	char *mk[] = { MKE2FS, "-q", "-F", "-t", "ext4", "-O", "casefold", "-E", "encoding=utf8", "-L", "GemX-Data",
		       dev, NULL };
	if (run(mk) != 0) {
		say("Data: mke2fs %s failed", dev);
		return -1;
	}
	mkdir(WORK, 0700);
	mkdir(mnt, 0700);
	if (mount(dev, mnt, "ext4", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0) {
		say("Data: %s could not be mounted: %s", dev, strerror(errno));
		return -1;
	}
	/* its top folder folded (D27): only an empty folder takes the flag, so lost+found is made again after */
	snprintf(path, sizeof(path), "%s/lost+found", mnt);
	rmdir(path);
	if ((fd = open(mnt, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) >= 0) {
		if (ioctl(fd, FS_IOC_GETFLAGS, &flags) == 0) {
			flags |= FS_CASEFOLD_FL;
			if (ioctl(fd, FS_IOC_SETFLAGS, &flags) != 0)
				say("Data: its top folder not folded: %s", strerror(errno));
		}
		close(fd);
	}
	mkdir(path, 0700);
	snprintf(path, sizeof(path), "%s/db", mnt);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/db/gem", mnt);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/db/gem/first-person", mnt);
	FILE *f = fopen(path, "we");
	if (f) {
		fchmod(fileno(f), 0600);
		fprintf(f, "; the installer's (X24c): the first person, made by INIT at the first start\n"
			   "name = %s\nadmin = yes\npassword = %s\n", name, pw);
		/* (X28a) the live session's language and keyboard: INIT writes them into the person's LANG.INF */
		if (ch->locale[0])
			fprintf(f, "locale = %s\n", ch->locale);
		if (ch->keyboard[0])
			fprintf(f, "keyboard = %s\nkeyboards = %s\n", ch->keyboard, ch->keyboards[0] ? ch->keyboards : ch->keyboard);
		rc = fflush(f) == 0 && fsync(fileno(f)) == 0 ? 0 : -1;
		rc |= fclose(f);
	}
	if (rc)
		say("Data: the first person not written: %s", strerror(errno));
	/* (X28a) the machine's time zone, as admind's TIMEZONE makes it: Data's db/gem/localtime */
	if (ch->zone[0]) {
		char target[160];
		struct stat zs;
		snprintf(target, sizeof(target), "/System/share/zoneinfo/%s", ch->zone);
		snprintf(path, sizeof(path), "%s/db/gem/localtime", mnt);
		if (stat(target, &zs) == 0 && S_ISREG(zs.st_mode) && symlink(target, path) == 0)
			say("Data: the time zone %s", ch->zone);
		else
			say("Data: the time zone %s not set", ch->zone);
	}
	sync();
	if (umount(mnt) != 0) {
		say("Data: %s: %s", mnt, strerror(errno));
		rc = -1;
	}
	rmdir(mnt);
	return rc;
}

/* ---- the commands ------------------------------------------------------------------------------------ */

static int cmd_disks(void)
{
	char med[64], text[512], model[160];
	struct span slot, esp;
	struct layout l;
	uint64_t need = 0;
	int fd;

	if (medium(med, sizeof(med)) != 0) {
		fprintf(stderr, "sysinstall: the live medium not found\n");
		return E_DISK;
	}
	snprintf(text, sizeof(text), "/dev/%s", med);
	if ((fd = open(text, O_RDONLY | O_CLOEXEC)) < 0 || medium_parts(fd, &slot, &esp) != 0) {
		fprintf(stderr, "sysinstall: %s: no GemX-Live and GemX-Install\n", text);
		if (fd >= 0)
			close(fd);
		return E_DISK;
	}
	close(fd);
	plan(0, &slot, &esp, &l, &need);
	printf("need\t%llu\n", (unsigned long long)need);
	DIR *d = opendir("/sys/block");
	struct dirent *e;
	while (d && (e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.' || not_a_disk(e->d_name) || !strcmp(e->d_name, med))
			continue;
		uint64_t bytes = sys_num("/sys/block/%s/size", e->d_name) * 512;
		if (!bytes)
			continue;
		model_of(e->d_name, model, sizeof(model));
		parts_of(e->d_name, text, sizeof(text));
		printf("disk\t%s\t%llu\t%d\t%d\t%s\t%s\n", e->d_name, (unsigned long long)bytes,
		       sys_num("/sys/block/%s/removable", e->d_name) == 1, in_use(e->d_name), model, text);
	}
	if (d)
		closedir(d);
	return E_OK;
}

static int cmd_install(const char *disk)
{
	char med[64], dev[80], name[32], pw[256], part[5][64];
	struct span slot, esp;
	struct layout l;
	uint64_t need = 0, total = 0;
	unsigned ss = 512;
	int mfd = -1, fd = -1, rc = E_WRITE;

	unlink(PROGRESS);
	struct choices ch;
	if (read_person(name, sizeof(name), pw, sizeof(pw), &ch) != 0) {
		say("the first person: a name (a small letter, then letters, digits, - and _; at most 16) and a password");
		return E_PERSON;
	}
	if (strchr(disk, '/') || not_a_disk(disk) || medium(med, sizeof(med)) != 0 || !strcmp(disk, med)) {
		say("%s: not a disk GemX can be put on", disk);
		return E_DISK;
	}
	snprintf(dev, sizeof(dev), "/dev/%s", med);
	if ((mfd = open(dev, O_RDONLY | O_CLOEXEC)) < 0 || medium_parts(mfd, &slot, &esp) != 0) {
		say("%s: the live medium's GemX-Live and GemX-Install not found", dev);
		goto out;
	}
	if (in_use(disk)) {
		say("%s is in use (a file system mounted, or swap): not erased", disk);
		rc = E_DISK;
		goto out;
	}
	snprintf(dev, sizeof(dev), "/dev/%s", disk);
	if ((fd = open(dev, O_RDWR | O_EXCL | O_CLOEXEC)) < 0 || ioctl(fd, BLKGETSIZE64, &total) != 0 ||
	    ioctl(fd, BLKSSZGET, &ss) != 0) {
		say("%s: %s", dev, strerror(errno));
		rc = E_DISK;
		goto out;
	}
	if (ss != 512 && ss != 4096) {
		say("%s: sectors of %u bytes", dev, ss);
		rc = E_DISK;
		goto out;
	}
	if (plan(total, &slot, &esp, &l, &need) != 0) {
		say("%s is %llu MB: GemX needs %llu MB", dev, (unsigned long long)(total / MB),
		    (unsigned long long)(need / MB));
		rc = E_DISK;
		goto out;
	}
	say("installing on %s (%llu MB) from %s: EFI %llu MB, GemX-A and GemX-B %llu MB each, swap %llu MB, Data %llu MB",
	    dev, (unsigned long long)(total / MB), med, (unsigned long long)(l.esp / MB),
	    (unsigned long long)(l.slot_part / MB), (unsigned long long)(l.swap / MB), (unsigned long long)(l.data / MB));
	/* 1. the partitions: what was there forgotten (the old tables, both ends), the new GPT */
	progress(1, "the partitions");
	if (zero(fd, 0, MB) || zero(fd, total / MB * MB - MB, MB) || write_gpt(fd, total, ss, &l) || fsync(fd)) {
		say("%s: the partition table could not be written: %s", dev, strerror(errno));
		goto out;
	}
	close(fd);
	fd = -1;
	int told = -1;
	for (int tries = 0; tries < 20 && told != 0; tries++) {
		int r = open(dev, O_RDONLY | O_CLOEXEC);
		told = r >= 0 ? ioctl(r, BLKRRPART) : -1;
		if (r >= 0)
			close(r);
		if (told != 0)
			usleep(250000);
	}
	for (int k = 0; k < 5; k++)
		if (told != 0 || part_name(disk, k + 1, part[k], sizeof(part[k])) != 0) {
			say("%s: the new partitions not seen by the kernel", dev);
			goto out;
		}
	say("partitions: %s %s %s %s %s", part[0], part[1], part[2], part[3], part[4]);
	/* 2. the EFI partition: INSTALL.IMG whole */
	int pfd = open_part(part[0], O_WRONLY);
	if (pfd < 0 || copy(mfd, esp.at, pfd, 0, esp.size, NULL, 2, 4, "the EFI partition") != 0) {
		if (pfd >= 0)
			close(pfd);
		goto out;
	}
	close(pfd);
	/* 3. GemX-A from the medium, GemX-B from GemX-A read back: the two sums the same */
	unsigned char sum[2][EVP_MAX_MD_SIZE];
	unsigned sl[2] = { 0, 0 };
	for (int k = 0; k < 2; k++) {
		EVP_MD_CTX *sha = EVP_MD_CTX_new();
		int a = k ? open_part(part[1], O_RDONLY) : mfd;
		int b = open_part(part[1 + k], O_WRONLY);
		int ok = sha && a >= 0 && b >= 0 && EVP_DigestInit_ex(sha, EVP_sha256(), NULL) == 1;
		if (ok && k)
			ioctl(a, BLKFLSBUF, 0);		/* slot A read from the disk, not the cache */
		ok = ok && copy(a, k ? 0 : slot.at, b, 0, slot.size, sha, k ? 50 : 4, k ? 92 : 50,
				k ? "GemX-B" : "GemX-A") == 0;
		ok = ok && EVP_DigestFinal_ex(sha, sum[k], &sl[k]) == 1;
		if (k && a >= 0)
			close(a);
		if (b >= 0)
			close(b);
		EVP_MD_CTX_free(sha);
		if (!ok) {
			say("GemX-%c could not be written", 'A' + k);
			goto out;
		}
		say("GemX-%c written (%llu MB)", 'A' + k, (unsigned long long)(slot.size / MB));
	}
	if (sl[0] != sl[1] || memcmp(sum[0], sum[1], sl[0])) {
		say("GemX-A reads back other than it was written: the disk is not to be trusted");
		goto out;
	}
	say("GemX-A read back: the same as the medium's slot");
	/* 4. swap and Data */
	progress(93, "swap and Data");
	for (int k = 3; k < 5; k++) {
		int z = open_part(part[k], O_WRONLY);
		if (z < 0 || zero(z, 0, MB) || fsync(z)) {
			say("%s: %s", part[k], strerror(errno));
			if (z >= 0)
				close(z);
			goto out;
		}
		close(z);
	}
	if (make_data(part[4], name, pw, &ch) != 0) {
		rc = E_DATA;
		goto out;
	}
	say("Data made, the first person %s (an admin) to be made at the first start", name);
	if (ch.locale[0] || ch.keyboard[0])
		say("the live session's language %s, keyboard %s, for %s", ch.locale[0] ? ch.locale : "-",
		    ch.keyboard[0] ? ch.keyboard : "-", name);
	/* 5. the firmware's boot entries: GemX A first */
	progress(98, "the firmware's boot entries");
	char *ent[] = { UPDATE, "entries", (char *)disk, NULL };
	if (run(ent) != 0)
		say("the firmware's boot entries were not made: start the computer from %s yourself", dev);
	else
		say("the firmware's boot entries made, GemX A first");
	sync();
	progress(100, "done");
	say("done: GemX is on %s", dev);
	rc = E_OK;
out:
	explicit_bzero(pw, sizeof(pw));
	if (fd >= 0)
		close(fd);
	if (mfd >= 0)
		close(mfd);
	if (rc != E_OK)
		progress(-1, "failed");
	return rc;
}

/* ---- grow: GemX-Data to the disk's end (X28d) --------------------------------------------------------- */

/* GemX-Data's partition: its name (vda5), number (5) */
static int data_part(char *part, size_t pn, int *num)
{
	DIR *d = opendir("/sys/class/block");
	struct dirent *e;
	char path[300], text[1024];

	if (!d)
		return -1;
	while ((e = readdir(d)) != NULL) {
		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "/sys/class/block/%s/uevent", e->d_name);
		if (read_text(path, text, sizeof(text)) <= 0)
			continue;
		strcat(text, "\n");
		if (!strstr(text, "PARTNAME=GemX-Data\n"))
			continue;
		snprintf(path, sizeof(path), "/sys/class/block/%s/partition", e->d_name);
		char n[16];
		if (read_text(path, n, sizeof(n)) <= 0)
			continue;
		snprintf(part, pn, "%s", e->d_name);
		*num = atoi(n);
		closedir(d);
		return 0;
	}
	closedir(d);
	return -1;
}

/* a GPT header at lba checked (its signature, size, CRC) and its entries read and checked: 0, or -1 */
static int gpt_read(int fd, unsigned ss, uint64_t lba, unsigned char *hdr, unsigned char **ent, size_t *elen)
{
	*ent = NULL;
	if (pread(fd, hdr, ss, (off_t)(lba * ss)) != (ssize_t)ss || memcmp(hdr, "EFI PART", 8))
		return -1;
	uint32_t hs = get32(hdr + 12), crc = get32(hdr + 16), count = get32(hdr + 80), esize = get32(hdr + 84);
	if (hs < 92 || hs > ss || esize < 128 || esize % 8 || count == 0 || (uint64_t)count * esize > MB)
		return -1;
	put32(hdr + 16, 0);
	uint32_t want = (uint32_t)crc32(0, hdr, hs);
	put32(hdr + 16, crc);
	if (want != crc)
		return -1;
	*elen = (size_t)count * esize;
	if (!(*ent = malloc(*elen)) || pread(fd, *ent, *elen, (off_t)(get64(hdr + 72) * ss)) != (ssize_t)*elen ||
	    (uint32_t)crc32(0, *ent, (uInt)*elen) != get32(hdr + 88)) {
		free(*ent);
		*ent = NULL;
		return -1;
	}
	return 0;
}

static void gpt_seal(unsigned char *hdr, const unsigned char *ent, size_t elen)
{
	put32(hdr + 88, (uint32_t)crc32(0, ent, (uInt)elen));
	put32(hdr + 16, 0);
	put32(hdr + 16, (uint32_t)crc32(0, hdr, get32(hdr + 12)));
}

#ifndef EXT4_IOC_RESIZE_FS
#define EXT4_IOC_RESIZE_FS	_IOW('f', 16, uint64_t)
#endif

/* sysinstall grow [-n]: GemX-Data, the disk's last partition, made to reach the disk's end (a card or a disk
 * written from an image smaller than it, X28d) -- the GPT's backup moved to the disk's end, Data's entry widened
 * (written once, read back), the kernel told (BLKPG), the mounted ext4 grown on line.  -n: what would be done,
 * "data<TAB>BYTES NOW<TAB>BYTES THEN" */
static int cmd_grow(int dry)
{
	char part[64], disk[64], dev[80];
	int num = 0, fd = -1, rc = E_DISK;
	unsigned char *hdr = NULL, *bhdr = NULL, *ent = NULL, *bent = NULL;
	size_t elen = 0, belen = 0;

	if (live()) {
		fprintf(stderr, "sysinstall: the live system's Data is in memory: nothing to grow\n");
		return E_DISK;
	}
	if (data_part(part, sizeof(part), &num) != 0 || num < 1) {
		fprintf(stderr, "sysinstall: no partition GemX-Data\n");
		return E_DISK;
	}
	disk_of(part, disk, sizeof(disk));
	unsigned ss = (unsigned)sys_num("/sys/block/%s/queue/logical_block_size", disk);
	uint64_t total = sys_num("/sys/block/%s/size", disk) * 512;
	if (ss < 512 || ss > 4096 || total < 4 * MB) {
		fprintf(stderr, "sysinstall: %s: its size is not known\n", disk);
		return E_DISK;
	}
	/* Data must be mounted on /var: the file system grows on line */
	struct stat vs, ds;
	snprintf(dev, sizeof(dev), "/dev/%s", part);
	if (stat("/var", &vs) != 0 || stat(dev, &ds) != 0 || vs.st_dev != ds.st_rdev) {
		fprintf(stderr, "sysinstall: %s is not mounted on /var\n", dev);
		return E_DISK;
	}
	snprintf(dev, sizeof(dev), "/dev/%s", disk);
	if ((fd = open(dev, (dry ? O_RDONLY : O_RDWR) | O_CLOEXEC)) < 0) {
		fprintf(stderr, "sysinstall: %s: %s\n", dev, strerror(errno));
		return E_DISK;
	}
	hdr = calloc(1, ss);
	bhdr = calloc(1, ss);
	if (!hdr || !bhdr || gpt_read(fd, ss, 1, hdr, &ent, &elen) != 0) {
		fprintf(stderr, "sysinstall: %s: no GPT, or a damaged one\n", dev);
		goto out;
	}
	uint32_t count = get32(hdr + 80), esize = get32(hdr + 84);
	if ((uint32_t)num > count) {
		fprintf(stderr, "sysinstall: %s: partition %d is not in its GPT\n", dev, num);
		goto out;
	}
	unsigned char *de = ent + (size_t)(num - 1) * esize;
	uint64_t start = get64(de + 32), end = get64(de + 40);
	if (start * ss != sys_num("/sys/class/block/%s/start", part) * 512) {
		fprintf(stderr, "sysinstall: %s: the GPT's partition %d is not the kernel's %s\n", dev, num, part);
		goto out;
	}
	for (uint32_t k = 0; k < count; k++) {
		const unsigned char *e = ent + (size_t)k * esize;
		static const unsigned char none[16];
		if (k != (uint32_t)num - 1 && memcmp(e, none, 16) && get64(e + 40) > end) {
			fprintf(stderr, "sysinstall: GemX-Data is not the disk's last partition: it cannot grow\n");
			goto out;
		}
	}
	uint64_t last = total / ss - 1, esec = (elen + ss - 1) / ss, align = MB / ss;
	uint64_t usable = last - esec - 1, new_end = (usable + 1) / align * align - 1;
	uint64_t now = (end - start + 1) * ss, then = new_end > end ? (new_end - start + 1) * ss : now;
	if (dry) {
		printf("data\t%llu\t%llu\n", (unsigned long long)now, (unsigned long long)(then - now >= MB ? then : now));
		rc = E_OK;
		goto out;
	}
	if (new_end <= end || then - now < MB) {
		say("grow: GemX-Data (%s) already reaches the disk's end: %llu MB", part, (unsigned long long)(now / MB));
		rc = E_OK;
		goto out;
	}
	uint64_t old_backup = get64(hdr + 32);
	say("grow: GemX-Data (%s) from %llu MB to %llu MB, the disk %s %llu MB", part, (unsigned long long)(now / MB),
	    (unsigned long long)(then / MB), disk, (unsigned long long)(total / MB));
	/* the table: Data's end, the last usable sector, the backup at the disk's end -- the backup written first
	 * (beyond the old table's disk, nothing there), then the primary's entries and its header, one sector */
	put64(de + 40, new_end);
	put64(hdr + 32, last);
	put64(hdr + 48, usable);
	memcpy(bhdr, hdr, ss);
	put64(bhdr + 24, last);
	put64(bhdr + 32, 1);
	put64(bhdr + 72, last - esec);
	gpt_seal(hdr, ent, elen);
	gpt_seal(bhdr, ent, elen);
	rc = E_WRITE;
	if (pwrite_all(fd, ent, elen, (last - esec) * ss) || pwrite_all(fd, bhdr, ss, last * ss) || fsync(fd) ||
	    pwrite_all(fd, ent, elen, get64(hdr + 72) * ss) || pwrite_all(fd, hdr, ss, 1 * ss) || fsync(fd)) {
		say("grow: writing the GPT: %s", strerror(errno));
		goto out;
	}
	/* the old backup header, now inside Data, cleared; a protective MBR (one 0xEE entry) made to cover the disk
	 * -- a hybrid one (the Pis': the boot partition, then 0xEE over the GPT's own sectors) stays */
	if (old_backup < last && old_backup > 1)
		zero(fd, old_backup * ss, ss);
	unsigned char *mbr = calloc(1, ss);
	if (mbr && pread(fd, mbr, ss, 0) == (ssize_t)ss && mbr[446 + 4] == 0xEE && !mbr[462 + 4] && !mbr[478 + 4] &&
	    !mbr[494 + 4]) {
		put32(mbr + 446 + 12, last > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)last);
		pwrite_all(fd, mbr, ss, 0);
	}
	free(mbr);
	fsync(fd);
	/* read back: both headers and their entries, Data's new end in each */
	free(ent);
	ent = NULL;
	if (ioctl(fd, BLKFLSBUF, 0) != 0 && errno != ENOTTY)
		say("grow: flushing %s's cache: %s", dev, strerror(errno));
	if (gpt_read(fd, ss, 1, hdr, &ent, &elen) != 0 || gpt_read(fd, ss, last, bhdr, &bent, &belen) != 0 ||
	    get64(ent + (size_t)(num - 1) * esize + 40) != new_end || get64(bent + (size_t)(num - 1) * esize + 40) != new_end ||
	    get64(hdr + 32) != last) {
		say("grow: the GPT read back is not what was written");
		goto out;
	}
	say("grow: the GPT written and read back: GemX-Data ends at sector %llu, the backup at %llu",
	    (unsigned long long)new_end, (unsigned long long)last);
	/* the kernel's partition, its table busy (Data mounted): resized alone */
	struct blkpg_partition bp = { .start = (long long)(start * ss), .length = (long long)(then), .pno = num };
	struct blkpg_ioctl_arg ba = { .op = BLKPG_RESIZE_PARTITION, .datalen = sizeof(bp), .data = &bp };
	if (ioctl(fd, BLKPG, &ba) != 0) {
		say("grow: BLKPG on %s: %s (the larger Data at the next start)", dev, strerror(errno));
		goto out;
	}
	/* ext4, mounted, grown on line by the kernel (what resize2fs asks it) */
	int vfd = open("/var", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	struct statvfs before, after;
	if (vfd < 0 || fstatvfs(vfd, &before) != 0 || before.f_frsize == 0) {
		say("grow: /var: %s", strerror(errno));
		if (vfd >= 0)
			close(vfd);
		goto out;
	}
	uint64_t blocks = then / before.f_frsize;
	if (ioctl(vfd, EXT4_IOC_RESIZE_FS, &blocks) != 0) {
		say("grow: ext4 on /var to %llu blocks: %s", (unsigned long long)blocks, strerror(errno));
		close(vfd);
		rc = E_DATA;
		goto out;
	}
	fstatvfs(vfd, &after);
	close(vfd);
	say("grow: Data's ext4 from %llu MB to %llu MB", (unsigned long long)(before.f_blocks * before.f_frsize / MB),
	    (unsigned long long)(after.f_blocks * after.f_frsize / MB));
	rc = E_OK;
out:
	free(ent);
	free(bent);
	free(hdr);
	free(bhdr);
	if (fd >= 0)
		close(fd);
	return rc;
}

int main(int argc, char **argv)
{
	setenv("PATH", "/System/bin", 1);
	umask(022);
	if ((argc == 2 || argc == 3) && !strcmp(argv[1], "grow")) {
		int dry = argc == 3 && !strcmp(argv[2], "-n");
		if (argc == 3 && !dry)
			goto usage;
		if (!dry && geteuid() != 0) {
			fprintf(stderr, "sysinstall: grow is root's\n");
			return E_USAGE;
		}
		return cmd_grow(dry);
	}
	if (!live()) {
		fprintf(stderr, "sysinstall: GemX is installed from the live system (the ISO) only\n");
		return E_NOTLIVE;
	}
	if (argc == 2 && !strcmp(argv[1], "disks"))
		return cmd_disks();
	if (argc == 3 && !strcmp(argv[1], "install")) {
		if (geteuid() != 0) {
			fprintf(stderr, "sysinstall: install is root's\n");
			return E_USAGE;
		}
		return cmd_install(argv[2]);
	}
usage:
	fprintf(stderr, "usage: sysinstall disks | install DISK (the first person on the input) | grow [-n]\n");
	return E_USAGE;
}
