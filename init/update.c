/*	update.c - GemX's updater (X8c; the NetBSD edition's N11): a signed system written
 *	into the other slot, tried once at the next start, confirmed by INIT or
 *	rolled back
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	/System/libexec/update, root's (admind's UPDATE runs it for an admin):
 *	  update status            the slots, the one running, the firmware's
 *	                           order, a trial
 *	  update verify FILE       an update file's signature and its system's
 *	                           checksums
 *	  update install FILE|-    verified, written into the other slot (its
 *	                           kernel into the EFI partition), checked again,
 *	                           and tried at the next start (BootNext); - the
 *	                           file open on the input (admind opens it as
 *	                           the admin's asker).  Refused, 19, when its
 *	                           system is not newer than the running one (no
 *	                           downgrade); 16 when it is larger than the slot,
 *	                           before anything is written
 *	  update rollback          the other slot first in the firmware's order
 *	                           again (not one whose trial failed)
 *	  update boot              INIT's, once it is up: the boot entries made
 *	                           or mended; a trial confirmed (the new slot
 *	                           first in BootOrder) once GEM.PRG takes
 *	                           connections -- or at once with GEM off -- or
 *	                           failed: the old slot first again, the machine
 *	                           restarted on it
 *	  update entries DISK      the installer's (sysinstall, X24c): a disk just
 *	                           installed given the two boot entries, GemX A
 *	                           first in BootOrder, and (X24e) GemX's BIOS
 *	                           code and boot block, A first
 *
 *	An update file, as tools/mkupdate.py writes it:
 *	  GemX update 1                 text lines, LF
 *	  version = 0.8.1                the system's (/System/GEM/share/SystemVersion)
 *	  size = N                       the slot's image, bytes (a multiple of 4096)
 *	  sha256 = HEX                   the image's
 *	  kernel.a = N HEX               the kernel for GemX-A, its size and SHA-256
 *	  kernel.b = N HEX               the kernel for GemX-B
 *	  signer = BASE64                the signing key's DER (SubjectPublicKeyInfo)
 *	  signature = BASE64             ECDSA P-256 (SHA-256, DER) over the lines above it
 *	  (an empty line)
 *	  the image, kernel A, kernel B, gzip
 *	The signer must be trusted (sysseal.h: GemX's keys, and with the
 *	developer setting the person's own).  Nothing is written before the whole
 *	stream has been read and its checksums found to be the signed ones; the
 *	slot is read back and checked once written.
 *
 *	Each slot's kernel holds the slot's dm-verity table in its built-in
 *	command line (CMDLINE_OVERRIDE: the firmware's options are not read), so
 *	a kernel and its slot are one signed thing.  The slots are the GPT's
 *	GemX-A and GemX-B; the one running is the one /proc/cmdline names.  The
 *	firmware starts EFI/GEMX/A.EFI or B.EFI through its boot entries Boot0A00
 *	("GemX A") and Boot0B00 ("GemX B"), which this program makes: GemX's
 *	boot program (boot/gemxboot.c), which shows the boot screen
 *	(EFI/GEMX/BOOT.IMG) and starts its slot's kernel, EFI/GEMX/KERNELA.EFI or
 *	KERNELB.EFI -- the file an update writes.  A trial is one start through
 *	BootNext, and a confirmed slot goes first in BootOrder; then its kernel
 *	is also the fallback path's (EFI/BOOT/KERNEL.EFI, started by the boot
 *	program as EFI/BOOT/BOOTX64.EFI), and the boot program and the picture on
 *	the ESP are the confirmed system's (/System/share/boot).  The EFI
 *	partition is mounted at /run/esp only while it changes.
 *	On a PC without UEFI (X24e) the boot entries are GemX's BIOS code and its
 *	boot block on the disk instead (boot/biosmbr.S, boot/gemxbios.S): the
 *	slot first and a slot once, kept by the same commands.  So on a Mac
 *	(X24d): its firmware starts the disk's removable path whatever BootOrder
 *	and BootNext say, and the boot program there reads the block.  A slot once
 *	is put in the block on every machine (the boot program takes it off, and
 *	this program at the start if the firmware's BootNext was used instead).
 *	A trial is kept in /var/db/update/state (Data): "trial = SLOT", "from =
 *	SLOT", "version = ..."; a slot whose trial failed is "failed = SLOT" until
 *	a new system is written into it.  What happens is said on the output and
 *	in /var/log/update.log.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#include <openssl/evp.h>

#include "sysseal.h"
#include "console.h"

#define STATE_DIR	"/var/db/update"
#define STATE		STATE_DIR "/state"
#define LOG		"/var/log/update.log"
#define ESP		"/run/esp"
#define EFIVARS		"/sys/firmware/efi/efivars"
#define GLOBAL_GUID	"8be4df61-93ca-11d2-aa0d-00e098032b8c"
#define VERSION_FILE	"/System/GEM/share/SystemVersion"
#define GEM_SOCKET	"/run/gem/socket"
#define GEM_OFF		"/var/db/gem/GEM.OFF"
#define CONFIRM_SECS	120
#define KERNEL_MAX	(64u << 20)

/* exit codes */
#define E_OK		0
#define E_USAGE		2
#define E_NOFILE	10	/* not there, or not an update file */
#define E_UNTRUSTED	13	/* signed by a key that is not trusted */
#define E_SIGNATURE	14	/* the signature does not match */
#define E_CHECKSUM	15	/* the system does not match its signed checksum */
#define E_SLOT		16	/* the slots: not found, too small, a write failed */
#define E_BOOT		17	/* the firmware's boot entries could not be changed */
#define E_REFUSED	18	/* a rollback to a slot that failed, or none to roll back to */
#define E_OLDER		19	/* a system not newer than the one running (no downgrade) */

static const char *const SLOT_NAME[2] = { "GemX-A", "GemX-B" };
static const char *const SLOT_PROGRAM[2] = { "EFI/GEMX/A.EFI", "EFI/GEMX/B.EFI" };	/* the boot entries' */
static const char *const SLOT_KERNEL[2] = { "EFI/GEMX/KERNELA.EFI", "EFI/GEMX/KERNELB.EFI" };
static const char *const SLOT_LABEL[2] = { "GemX A", "GemX B" };
static const uint16_t SLOT_ENTRY[2] = { 0x0A00, 0x0B00 };

static int background;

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
	if (background) {
		int c = console_open();	/* (the kernel's log where the console is the screen: console.h) */
		if (c >= 0) {
			dprintf(c, "GemX UPDATE: %s\n", msg);
			close(c);
		}
	} else {
		printf("GemX UPDATE: %s\n", msg);
		fflush(stdout);
	}
	if ((f = fopen(LOG, "a")) != NULL) {
		localtime_r(&now, &tm);
		fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d %s\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
		    tm.tm_hour, tm.tm_min, tm.tm_sec, msg);
		fclose(f);
	}
}

static int run(const char *path, ...)
{
	char *argv[16];
	va_list ap;
	int n = 0, status;

	argv[n++] = (char *)path;
	va_start(ap, path);
	while (n < 15 && (argv[n] = va_arg(ap, char *)) != NULL)
		n++;
	va_end(ap);
	argv[n] = NULL;
	pid_t pid = fork();
	if (pid == 0) {
		execv(path, argv);
		_exit(127);
	}
	if (pid < 0)
		return -1;
	while (waitpid(pid, &status, 0) < 0)
		if (errno != EINTR)
			return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* ---- the partitions: /sys/class/block's ---- */

struct part {
	char dev[32];		/* vda2 */
	char disk[32];		/* vda */
	int number;		/* the GPT's entry, from 1 */
	uint64_t sectors;	/* 512-byte */
};

static struct part esp, slot[2];
static int running = -1;	/* 0 A, 1 B */
static const char *only_disk;	/* entries DISK's: the partitions of that disk alone */

static int read_text(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r = fd >= 0 ? read(fd, buf, n - 1) : -1;

	if (fd >= 0)
		close(fd);
	if (r < 0)
		return -1;
	buf[r] = 0;
	return (int)r;
}

static int find_parts(void)
{
	DIR *d = opendir("/sys/class/block");
	struct dirent *e;
	char path[300], text[1024], cmd[4096];

	if (!d) {
		say("/sys/class/block: %s", strerror(errno));
		return -1;
	}
	while ((e = readdir(d)) != NULL) {
		struct part p;
		char *name;

		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof(path), "/sys/class/block/%s/uevent", e->d_name);
		if (read_text(path, text, sizeof(text)) < 0 || (name = strstr(text, "PARTNAME=")) == NULL)
			continue;
		name += 9;
		name[strcspn(name, "\n")] = 0;
		memset(&p, 0, sizeof(p));
		snprintf(p.dev, sizeof(p.dev), "%s", e->d_name);
		char *pn = strstr(text, "PARTN=");
		p.number = pn ? atoi(pn + 6) : 0;
		snprintf(path, sizeof(path), "/sys/class/block/%s/size", e->d_name);
		if (read_text(path, cmd, sizeof(cmd)) > 0)
			p.sectors = strtoull(cmd, NULL, 10);
		/* the disk: the folder the partition's is in (/sys/devices/.../vda/vda2) */
		snprintf(path, sizeof(path), "/sys/class/block/%s", e->d_name);
		char real[PATH_MAX];
		if (realpath(path, real)) {
			char *s = strrchr(real, '/');
			if (s) {
				*s = 0;
				s = strrchr(real, '/');
				snprintf(p.disk, sizeof(p.disk), "%s", s ? s + 1 : real);
			}
		}
		if (only_disk && strcmp(p.disk, only_disk))
			continue;		/* (entries DISK: that disk's alone) */
		if (!strcmp(name, "EFI"))
			esp = p;
		for (int k = 0; k < 2; k++)
			if (!strcmp(name, SLOT_NAME[k]))
				slot[k] = p;
	}
	closedir(d);
	if (!esp.dev[0] || !slot[0].dev[0] || !slot[1].dev[0]) {
		say("the partitions EFI, GemX-A and GemX-B: not all found");
		return -1;
	}
	if (only_disk)
		return 0;		/* (a disk just installed: no slot of it running) */
	if (read_text("/proc/cmdline", cmd, sizeof(cmd)) > 0)
		running = strstr(cmd, "PARTLABEL=GemX-B") ? 1 : strstr(cmd, "PARTLABEL=GemX-A") ? 0 : -1;
	if (running < 0) {
		say("the slot running: not in /proc/cmdline");
		return -1;
	}
	return 0;
}

static int slot_of(const char *name)
{
	return !strcmp(name, SLOT_NAME[0]) ? 0 : !strcmp(name, SLOT_NAME[1]) ? 1 : -1;
}

/* ---- the state: trial, from, version, failed ---- */

static struct {
	char trial[16], from[16], version[128], failed[16];
} st;

static void read_state(void)
{
	char line[256];
	FILE *f = fopen(STATE, "r");

	memset(&st, 0, sizeof(st));
	while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
		char *v = strchr(line, '=');
		if (v == NULL || line[0] == '#')
			continue;
		*v++ = 0;
		while (*v == ' ')
			v++;
		v[strcspn(v, "\r\n")] = 0;
		line[strcspn(line, " ")] = 0;
		if (strcmp(line, "trial") == 0)
			snprintf(st.trial, sizeof(st.trial), "%s", v);
		else if (strcmp(line, "from") == 0)
			snprintf(st.from, sizeof(st.from), "%s", v);
		else if (strcmp(line, "version") == 0)
			snprintf(st.version, sizeof(st.version), "%s", v);
		else if (strcmp(line, "failed") == 0)
			snprintf(st.failed, sizeof(st.failed), "%s", v);
	}
	if (f != NULL)
		fclose(f);
}

static int write_state(void)
{
	FILE *f;

	mkdir(STATE_DIR, 0700);
	if ((f = fopen(STATE ".new", "w")) == NULL)
		return -1;
	fprintf(f, "# GemX's updater (X8c): a trial of a new system, a slot whose trial failed\n");
	if (st.trial[0])
		fprintf(f, "trial = %s\nfrom = %s\nversion = %s\n", st.trial, st.from, st.version);
	if (st.failed[0])
		fprintf(f, "failed = %s\n", st.failed);
	fflush(f);
	fsync(fileno(f));
	fclose(f);
	return rename(STATE ".new", STATE);
}

/* ---- the version: SystemVersion's first line, dotted numbers ---- */

static char *version(char *buf, size_t n)
{
	if (read_text(VERSION_FILE, buf, n) < 0)
		snprintf(buf, n, "?");
	buf[strcspn(buf, "\r\n")] = 0;
	return buf;
}

static int version_cmp(const char *a, const char *b)
{
	while (*a || *b) {
		unsigned long x = strtoul(a, (char **)&a, 10), y = strtoul(b, (char **)&b, 10);
		if (x != y)
			return x < y ? -1 : 1;
		while (*a && !isdigit((unsigned char)*a))
			a++;
		while (*b && !isdigit((unsigned char)*b))
			b++;
	}
	return 0;
}

/* ---- the firmware's variables (efivarfs) ---- */

static int efivars(void)
{
	char probe[300];

	snprintf(probe, sizeof(probe), "%s/BootCurrent-%s", EFIVARS, GLOBAL_GUID);
	if (access(probe, F_OK) == 0)
		return 0;
	if (mount("efivarfs", EFIVARS, "efivarfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) != 0 && errno != EBUSY) {
		say("%s: %s (no UEFI?)", EFIVARS, strerror(errno));
		return -1;
	}
	return 0;
}

static void var_path(char *out, size_t n, const char *name)
{
	snprintf(out, n, "%s/%s-%s", EFIVARS, name, GLOBAL_GUID);
}

/* a variable's data (after its 4 attribute bytes) into buf: its length, -1 not there */
static ssize_t var_read(const char *name, void *buf, size_t n)
{
	char path[300], tmp[4096];
	var_path(path, sizeof(path), name);
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t r = fd >= 0 ? read(fd, tmp, sizeof(tmp)) : -1;

	if (fd >= 0)
		close(fd);
	if (r < 4)
		return -1;
	r -= 4;
	if ((size_t)r > n)
		r = (ssize_t)n;
	memcpy(buf, tmp + 4, (size_t)r);
	return r;
}

/* a variable written whole (non-volatile, boot and run time), its immutable flag taken off first */
static int var_write(const char *name, const void *data, size_t len)
{
	char path[300], buf[4096];
	uint32_t attr = 7;	/* NON_VOLATILE | BOOTSERVICE_ACCESS | RUNTIME_ACCESS */

	if (len + 4 > sizeof(buf))
		return -1;
	var_path(path, sizeof(path), name);
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd >= 0) {
		int flags;
		if (ioctl(fd, FS_IOC_GETFLAGS, &flags) == 0 && (flags & FS_IMMUTABLE_FL)) {
			flags &= ~FS_IMMUTABLE_FL;
			ioctl(fd, FS_IOC_SETFLAGS, &flags);
		}
		close(fd);
	}
	memcpy(buf, &attr, 4);
	memcpy(buf + 4, data, len);
	fd = open(path, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
	if (fd < 0 || write(fd, buf, len + 4) != (ssize_t)(len + 4)) {
		say("%s: %s", name, strerror(errno));
		if (fd >= 0)
			close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

/* ---- the boot entries: EFI_LOAD_OPTION, an HD node and a file path ---- */

static void put16(unsigned char *p, uint16_t v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static void put64(unsigned char *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }
static uint32_t get32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t get64(const unsigned char *p) { return get32(p) | (uint64_t)get32(p + 4) << 32; }

/* the EFI partition's GPT entry: its unique GUID, first LBA and size, read from the disk */
static int esp_entry(unsigned char guid[16], uint64_t *first, uint64_t *size)
{
	char dev[64];
	unsigned char hdr[512], ent[128];
	snprintf(dev, sizeof(dev), "/dev/%s", esp.disk);
	int fd = open(dev, O_RDONLY | O_CLOEXEC);

	if (fd < 0 || pread(fd, hdr, sizeof(hdr), 512) != (ssize_t)sizeof(hdr) || memcmp(hdr, "EFI PART", 8)) {
		say("%s: no GPT", dev);
		if (fd >= 0)
			close(fd);
		return -1;
	}
	uint64_t at = get64(hdr + 72) * 512;
	uint32_t esize = get32(hdr + 84);
	int ok = esize >= sizeof(ent) &&
	    pread(fd, ent, sizeof(ent), (off_t)(at + (uint64_t)(esp.number - 1) * esize)) == (ssize_t)sizeof(ent);
	close(fd);
	if (!ok)
		return -1;
	memcpy(guid, ent + 16, 16);
	*first = get64(ent + 32);
	*size = get64(ent + 40) - *first + 1;
	return 0;
}

/* slot k's load option into buf: its length */
static size_t load_option(int k, unsigned char *buf, const unsigned char guid[16], uint64_t first, uint64_t size)
{
	size_t n = 6, dp;
	const char *label = SLOT_LABEL[k], *file = SLOT_PROGRAM[k];

	put32(buf, 1);					/* LOAD_OPTION_ACTIVE */
	for (const char *c = label; *c; c++, n += 2)
		put16(buf + n, (uint16_t)*c);
	put16(buf + n, 0);
	n += 2;
	dp = n;
	/* HARDDRIVE_DEVICE_PATH: type 4, subtype 1, 42 bytes */
	buf[n] = 4; buf[n + 1] = 1; put16(buf + n + 2, 42);
	put32(buf + n + 4, (uint32_t)esp.number);
	put64(buf + n + 8, first);
	put64(buf + n + 16, size);
	memcpy(buf + n + 24, guid, 16);
	buf[n + 40] = 2;				/* GPT */
	buf[n + 41] = 2;				/* a GUID signature */
	n += 42;
	/* FILEPATH_DEVICE_PATH: type 4, subtype 4, \EFI\GEMX\A.EFI in UTF-16 */
	size_t fl = (strlen(file) + 2) * 2;
	buf[n] = 4; buf[n + 1] = 4; put16(buf + n + 2, (uint16_t)(4 + fl));
	size_t q = n + 4;
	put16(buf + q, '\\');
	q += 2;
	for (const char *c = file; *c; c++, q += 2)
		put16(buf + q, (uint16_t)(*c == '/' ? '\\' : *c));
	put16(buf + q, 0);
	n += 4 + fl;
	/* the end */
	buf[n] = 0x7f; buf[n + 1] = 0xff; put16(buf + n + 2, 4);
	n += 4;
	put16(buf + 4, (uint16_t)(n - dp));		/* FilePathListLength */
	return n;
}

static void entry_name(char *out, size_t n, uint16_t num)
{
	snprintf(out, n, "Boot%04X", num);
}

/* ---- a PC without UEFI (X24e): GemX's BIOS code and its boot block on the disk ----
 *
 * A BIOS has no boot entries.  GemX's MBR code (boot/biosmbr.S, the protective MBR's first 440 bytes) starts the
 * BIOS loader (boot/gemxbios.S, at sector BIOS_LOADER_LBA, between the GPT's entries and the EFI partition), which
 * reads the boot block at sector BIOS_BLOCK_LBA: "GEMXBOOT", its version (1), the slot started first (BootOrder's),
 * a slot started once (BootNext's: the loader takes it off the block before the kernel starts, so a trial that
 * fails starts the first slot again) and the EFI partition's first sector; it starts EFI/GEMX/KERNELA.EFI or
 * KERNELB.EFI, found in that FAT16 by name.  On a machine without /sys/firmware/efi the updater keeps the block
 * as it keeps BootOrder and BootNext elsewhere; the code is the confirmed system's (/System/share/boot), as the
 * boot program on the ESP is.  entries DISK (the installer) writes both on any machine, so an installed disk
 * starts on either kind of PC; on UEFI the block's first slot is kept in step with BootOrder.
 */
#define BIOS_BLOCK_LBA	40
#define BIOS_LOADER_LBA	48
#define BIOS_LOADER_MAX	4096
#define BIOS_MBR	"/System/share/boot/biosmbr.bin"
#define BIOS_LOADER	"/System/share/boot/gemxbios.bin"
#define NO_SLOT		0xff

static int bios_machine(void)
{
#if defined(__x86_64__) || defined(__i386__)
	static int b = -1;

	if (b < 0)
		b = access("/sys/firmware/efi", F_OK) != 0;
	return b;
#else
	return 0;	/* (an ARM machine without UEFI: a Raspberry Pi's firmware, pi_machine) */
#endif
}

/* X24d: a Mac's firmware (DMI's maker Apple) starts the disk's removable path, BootOrder and BootNext unread */
static int apple_firmware(void)
{
	static int a = -1;

	if (a < 0) {
		char v[64] = "";
		FILE *f = fopen("/sys/class/dmi/id/sys_vendor", "r");
		if (f) {
			if (!fgets(v, sizeof(v), f))
				v[0] = 0;
			fclose(f);
		}
		a = !bios_machine() && strncmp(v, "Apple", 5) == 0;
	}
	return a;
}

/*
 * X27: the Raspberry Pis (and any ARM machine without UEFI) -- their firmware starts what config.txt's kernel=
 * line names, at the ESP's top (KERNELA.IMG or KERNELB.IMG: the slot first), and once, after a restart
 * with "0 tryboot" (the kernel's gemx-rpi-tryboot.patch sets the firmware's flag), what tryboot.txt names
 * (the slot once).  The flag is the firmware's and lasts one start: a trial that does not start comes back
 * to config.txt's slot, as BootNext does.  INIT restarts with "0 tryboot" while TRYBOOT_FLAG is there
 * (init.c), so a trial is tried at the next restart; a machine switched off first starts config.txt's.
 */
static const char *const PI_KERNEL[2] = { "KERNELA.IMG", "KERNELB.IMG" };
#define PI_CONFIG	"config.txt"
#define PI_TRYBOOT	"tryboot.txt"
#define TRYBOOT_FLAG	"/run/tryboot"

static int pi_machine(void)
{
#if defined(__arm__) || defined(__aarch64__)
	static int p = -1;

	if (p < 0)
		p = access("/sys/firmware/efi", F_OK) != 0;
	return p;
#else
	return 0;
#endif
}

static int esp_mount(int on);
static int esp_write(const char *rel, const void *data, size_t len);

/* the slot ESP/name's kernel= line starts: 0, 1, -1 none (or no such file); the ESP mounted */
static int pi_slot(const char *name)
{
	char path[300], line[256];
	int k = -1;
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", ESP, name);
	if (!(f = fopen(path, "r")))
		return -1;
	while (fgets(line, sizeof(line), f))
		if (strncmp(line, "kernel=", 7) == 0)
			k = strncmp(line + 7, PI_KERNEL[1], strlen(PI_KERNEL[1])) == 0 ? 1 :
			    strncmp(line + 7, PI_KERNEL[0], strlen(PI_KERNEL[0])) == 0 ? 0 : -1;
	fclose(f);
	return k;
}

/* ESP/name made config.txt with its kernel= line slot k's (tryboot.txt: the whole of config.txt, as the
 * firmware reads one or the other); the ESP mounted */
static int pi_write(const char *name, int k)
{
	char path[300], line[256], out[16384];
	size_t o = 0;
	FILE *f;

	snprintf(path, sizeof(path), "%s/%s", ESP, PI_CONFIG);
	if (!(f = fopen(path, "r"))) {
		say("%s: %s", PI_CONFIG, strerror(errno));
		return -1;
	}
	while (fgets(line, sizeof(line), f)) {
		int n = strncmp(line, "kernel=", 7) == 0 ?
			snprintf(out + o, sizeof(out) - o, "kernel=%s\n", PI_KERNEL[k]) :
			snprintf(out + o, sizeof(out) - o, "%s", line);
		if (n < 0 || (size_t)n >= sizeof(out) - o) {
			fclose(f);
			say("%s: too long", PI_CONFIG);
			return -1;
		}
		o += (size_t)n;
	}
	fclose(f);
	return esp_write(name, out, o);
}

/* with the ESP mounted around it: 0 the order (config.txt) slot k's, 1 the slot once (tryboot.txt) k, 2 once off */
static int pi_set(int what, int k)
{
	int rc;

	if (esp_mount(1) != 0)
		return -1;
	if (what == 0)
		rc = pi_slot(PI_CONFIG) == k ? 0 : pi_write(PI_CONFIG, k);
	else if (what == 1)
		rc = pi_write(PI_TRYBOOT, k);
	else {
		char path[300];
		snprintf(path, sizeof(path), "%s/%s", ESP, PI_TRYBOOT);
		rc = unlink(path) == 0 || errno == ENOENT ? 0 : -1;
	}
	if (esp_mount(0) != 0)
		rc = -1;
	if (what == 1 && rc == 0) {
		int fd = open(TRYBOOT_FLAG, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
		if (fd < 0 || close(fd) != 0)
			rc = -1;
	} else if (what == 2)
		unlink(TRYBOOT_FLAG);
	return rc;
}

/* config.txt's slot (once 0), or tryboot.txt's (once 1) */
static int pi_get(int once)
{
	if (esp_mount(1) != 0)
		return -1;
	int k = pi_slot(once ? PI_TRYBOOT : PI_CONFIG);
	esp_mount(0);
	return k;
}

/* the boot block is the firmware's order and its next start: a BIOS's, a Mac's */
static int block_machine(void)
{
	return bios_machine() || apple_firmware();
}

static int disk_open(int flags)
{
	char dev[64];

	snprintf(dev, sizeof(dev), "/dev/%s", esp.disk);
	int fd = open(dev, flags | O_CLOEXEC);
	if (fd < 0)
		say("%s: %s", dev, strerror(errno));
	return fd;
}

/* the block's slot first and slot once (NO_SLOT: none), the EFI partition's sector it names: -1 no block */
static int block_read(int *first, int *next, uint32_t *esp_at)
{
	unsigned char b[512];
	int fd = disk_open(O_RDONLY), ok;

	if (fd < 0)
		return -1;
	ok = pread(fd, b, sizeof(b), BIOS_BLOCK_LBA * 512) == (ssize_t)sizeof(b) && !memcmp(b, "GEMXBOOT", 8) && b[8] == 1;
	close(fd);
	if (!ok)
		return -1;
	*first = b[9] <= 1 ? b[9] : 0;
	*next = b[10] <= 1 ? b[10] : NO_SLOT;
	*esp_at = get32(b + 12);
	return 0;
}

static int block_write(int first, int next)
{
	unsigned char b[512], guid[16];
	uint64_t at, size;
	int fd, rc;

	if (esp_entry(guid, &at, &size) != 0 || (fd = disk_open(O_RDWR)) < 0)
		return -1;
	memset(b, 0, sizeof(b));
	memcpy(b, "GEMXBOOT", 8);
	b[8] = 1;
	b[9] = (unsigned char)first;
	b[10] = (unsigned char)next;
	put32(b + 12, (uint32_t)at);
	rc = pwrite(fd, b, sizeof(b), BIOS_BLOCK_LBA * 512) == (ssize_t)sizeof(b) && fsync(fd) == 0 ? 0 : -1;
	if (rc)
		say("the boot block: %s", strerror(errno));
	close(fd);
	return rc;
}

/* GemX's BIOS code on the disk: the running system's, written when force or when it is not there */
static int bios_code(int force)
{
	size_t mlen = 0, llen = 0;
	unsigned char *m = seal_slurp(BIOS_MBR, 4096, &mlen), *l = seal_slurp(BIOS_LOADER, BIOS_LOADER_MAX, &llen);
	unsigned char mbr[512], hdr[512], code[440], want[BIOS_LOADER_MAX], have[BIOS_LOADER_MAX], guid[16];
	uint64_t at, size;
	int fd = -1, rc = -1, bad = 0;

	if (!m || !l || mlen > sizeof(code) || mlen < 24 || memcmp(m + 2, "GXMBR1", 6) || llen > BIOS_LOADER_MAX ||
	    llen < 36 || memcmp(l + 8, "GXBIOS1", 8)) {
		say("the BIOS code (%s, %s): not there, or not GemX's", BIOS_MBR, BIOS_LOADER);
		goto out;
	}
	if (esp_entry(guid, &at, &size) != 0 || (fd = disk_open(O_RDWR)) < 0)
		goto out;
	/* a protective MBR; room after the GPT's entries and before the EFI partition */
	if (pread(fd, mbr, 512, 0) != 512 || pread(fd, hdr, 512, 512) != 512 || mbr[450] != 0xEE ||
	    get64(hdr + 72) + ((uint64_t)get32(hdr + 80) * get32(hdr + 84) + 511) / 512 > BIOS_BLOCK_LBA ||
	    at < BIOS_LOADER_LBA + BIOS_LOADER_MAX / 512) {
		say("/dev/%s: no room for the BIOS code before its EFI partition", esp.disk);
		goto out;
	}
	if (pread(fd, have, sizeof(have), BIOS_LOADER_LBA * 512) != (ssize_t)sizeof(have))
		goto out;
	if (!force && !memcmp(mbr + 2, "GXMBR1", 6) && !memcmp(have + 8, "GXBIOS1", 8)) {
		rc = 0;			/* there: the confirmed system's (an update replaces it once confirmed) */
		goto out;
	}
	memset(want, 0, sizeof(want));
	memcpy(want, l, llen);
	memset(want + 16, 0, 16);	/* the table: no live system's kernels; the boot block's sector */
	put32(want + 32, BIOS_BLOCK_LBA);
	memset(code, 0, sizeof(code));
	memcpy(code, m, mlen);
	code[8] = 16;			/* the DAP: the loader's sectors from BIOS_LOADER_LBA to 0000:7C00 */
	code[9] = 0;
	put16(code + 10, BIOS_LOADER_MAX / 512);
	put16(code + 12, 0x7c00);
	put16(code + 14, 0);
	put64(code + 16, BIOS_LOADER_LBA);
	if (memcmp(mbr, code, sizeof(code))) {
		memcpy(mbr, code, sizeof(code));	/* (the disk signature and the partition table kept) */
		bad |= pwrite(fd, mbr, 512, 0) != 512;
	}
	if (memcmp(have, want, sizeof(want)))
		bad |= pwrite(fd, want, sizeof(want), BIOS_LOADER_LBA * 512) != (ssize_t)sizeof(want);
	rc = bad || fsync(fd) != 0 ? -1 : 0;
	if (rc)
		say("/dev/%s: the BIOS code: %s", esp.disk, strerror(errno));
out:
	if (fd >= 0)
		close(fd);
	free(m);
	free(l);
	return rc;
}

/* a BIOS's "boot entries": the code there, the block made, or mended when the EFI partition moved */
static int bios_entries(void)
{
	int first, next;
	uint32_t esp_at;
	unsigned char guid[16];
	uint64_t at, size;

	if (bios_code(0) != 0 || esp_entry(guid, &at, &size) != 0)
		return -1;
	if (block_read(&first, &next, &esp_at) != 0) {
		say("the boot block: made, %s first", SLOT_NAME[running > 0]);
		return block_write(running > 0, NO_SLOT);
	}
	return esp_at == at ? 0 : block_write(first, next);
}

/* slot k started once, at the next start (BootNext) */
static int next_once(int k)
{
	int first, next;
	uint32_t esp_at;

	if (pi_machine())
		return pi_set(1, k);
	if (block_machine())
		return block_read(&first, &next, &esp_at) != 0 ? -1 : block_write(first, k);
	uint16_t n = SLOT_ENTRY[k];
	int rc = var_write("BootNext", &n, 2);
	if (rc == 0 && block_read(&first, &next, &esp_at) == 0 && next != k)
		block_write(first, k);		/* (X24d: whatever the firmware starts, the boot program reads it) */
	return rc;
}

/* the slot started once at the next start: 0, 1, -1 none, 2 another of the firmware's entries */
static int next_slot(void)
{
	int first, next;
	uint32_t esp_at;
	uint16_t n;

	if (pi_machine())
		return access(TRYBOOT_FLAG, F_OK) == 0 ? pi_get(1) : -1;
	if (block_machine())
		return block_read(&first, &next, &esp_at) != 0 || next == NO_SLOT ? -1 : next;
	if (var_read("BootNext", &n, 2) != 2)
		return -1;
	return n == SLOT_ENTRY[0] ? 0 : n == SLOT_ENTRY[1] ? 1 : 2;
}

/* Boot0A00 and Boot0B00 as they should be: made, or mended when the partition moved (a BIOS: its code and block) */
static int entries(void)
{
	unsigned char guid[16], want[512], have[512];
	uint64_t first, size;
	char name[16];

	if (pi_machine())
		return 0;		/* (config.txt is the disk's from the start) */
	if (block_machine())
		return bios_entries();
	if (efivars() != 0 || esp_entry(guid, &first, &size) != 0)
		return -1;
	for (int k = 0; k < 2; k++) {
		size_t n = load_option(k, want, guid, first, size);
		entry_name(name, sizeof(name), SLOT_ENTRY[k]);
		ssize_t h = var_read(name, have, sizeof(have));
		if (h == (ssize_t)n && !memcmp(have, want, n))
			continue;
		if (var_write(name, want, n) != 0)
			return -1;
		say("boot entry %s: %s, %s", name, SLOT_LABEL[k], SLOT_PROGRAM[k]);
	}
	return 0;
}

/* BootOrder with slot k's entry first and the other slot's second, the firmware's own after them */
static int order_first(int k)
{
	uint16_t order[128], out[130];
	size_t o = 0;
	int first, next, rc;
	uint32_t esp_at;

	if (pi_machine())
		return pi_set(0, k);
	if (block_machine())
		return block_read(&first, &next, &esp_at) != 0 ? -1 : block_write(k, next);
	ssize_t n = var_read("BootOrder", order, sizeof(order));
	out[o++] = SLOT_ENTRY[k];
	out[o++] = SLOT_ENTRY[!k];
	for (ssize_t i = 0; i < n / 2; i++)
		if (order[i] != SLOT_ENTRY[0] && order[i] != SLOT_ENTRY[1] && o < 130)
			out[o++] = order[i];
	rc = var_write("BootOrder", out, o * 2);
	if (rc == 0 && block_read(&first, &next, &esp_at) == 0 && first != k)
		block_write(k, next);		/* (the disk's block too: it may go to a PC with a BIOS) */
	return rc;
}

/* which slot BootOrder starts first: 0, 1, -1 neither before the firmware's own */
static int order_slot(void)
{
	uint16_t order[128];
	int first, next;
	uint32_t esp_at;

	if (pi_machine())
		return pi_get(0);
	if (block_machine())
		return block_read(&first, &next, &esp_at) != 0 ? -1 : first;
	ssize_t n = var_read("BootOrder", order, sizeof(order));

	for (ssize_t i = 0; i < n / 2; i++)
		if (order[i] == SLOT_ENTRY[0] || order[i] == SLOT_ENTRY[1])
			return order[i] == SLOT_ENTRY[1];
	return -1;
}

/* ---- the EFI partition ---- */

static int esp_mount(int on)
{
	char dev[64];

	if (!on) {
		sync();
		if (umount(ESP) != 0)
			return -1;
		rmdir(ESP);
		return 0;
	}
	mkdir(ESP, 0700);
	snprintf(dev, sizeof(dev), "/dev/%s", esp.dev);
	if (mount(dev, ESP, "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC, "umask=077,shortname=mixed") != 0) {
		say("the EFI partition (%s) could not be mounted: %s", esp.dev, strerror(errno));
		rmdir(ESP);
		return -1;
	}
	return 0;
}

/* data written as ESP/rel, whole (REL.NEW first, then renamed over it) */
static int esp_write(const char *rel, const void *data, size_t len)
{
	char path[300], tmp[310];
	snprintf(path, sizeof(path), "%s/%s", ESP, rel);
	snprintf(tmp, sizeof(tmp), "%s.NEW", path);
	char dir[300];
	snprintf(dir, sizeof(dir), "%s", path);
	*strrchr(dir, '/') = 0;
	mkdir(dir, 0700);
	int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (fd < 0 || write(fd, data, len) != (ssize_t)len || fsync(fd) != 0 || close(fd) != 0 || rename(tmp, path) != 0) {
		say("%s could not be written: %s", rel, strerror(errno));
		unlink(tmp);
		return -1;
	}
	return 0;
}

/* ESP/from copied to ESP/to */
static int esp_copy(const char *from, const char *to)
{
	char path[300];
	snprintf(path, sizeof(path), "%s/%s", ESP, from);
	size_t len;
	unsigned char *data = seal_slurp(path, KERNEL_MAX, &len);
	int rc = data ? esp_write(to, data, len) : -1;

	free(data);
	return rc;
}

/* ---- an update file ---- */

struct header {
	char version[128];
	uint64_t size, ksize[2];
	unsigned char sha256[32], ksha[2][32];
	unsigned char signer[512], sig[256];
	size_t signer_len, sig_len;
	size_t signed_len;	/* the lines the signature covers */
	off_t data;		/* where the gzip stream starts */
	char text[4096];
};

static int hexval(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	c |= 0x20;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int hex32(const char *v, unsigned char out[32])
{
	for (int k = 0; k < 32; k++) {
		int hi = hexval(v[2 * k]), lo = hi < 0 ? -1 : hexval(v[2 * k + 1]);
		if (lo < 0)
			return -1;
		out[k] = (unsigned char)(hi << 4 | lo);
	}
	return v[64] && v[64] != ' ' ? -1 : 0;
}

static size_t base64(const char *s, unsigned char *out, size_t max)
{
	size_t l = strlen(s), pad;
	int n;

	if (l < 4 || l % 4 != 0 || l / 4 * 3 > max)
		return 0;
	pad = (s[l - 1] == '=') + (s[l - 2] == '=');
	n = EVP_DecodeBlock(out, (const unsigned char *)s, (int)l);
	return n < 0 ? 0 : (size_t)n - pad;
}

static int read_header(int fd, struct header *h)
{
	ssize_t n;
	char *l, *end;
	int hashed = 0, kern = 0;

	memset(h, 0, sizeof(*h));
	n = pread(fd, h->text, sizeof(h->text) - 1, 0);
	if (n <= 0 || strncmp(h->text, "GemX update 1\n", 14) != 0)
		return -1;
	h->text[n] = 0;
	if ((end = strstr(h->text, "\n\n")) == NULL)
		return -1;
	h->data = end + 2 - h->text;
	for (l = h->text; l < end + 1;) {
		char *e = strchr(l, '\n'), *v;
		*e = 0;
		if ((v = strstr(l, " = ")) != NULL) {
			*v = 0;
			v += 3;
			if (strcmp(l, "version") == 0)
				snprintf(h->version, sizeof(h->version), "%s", v);
			else if (strcmp(l, "size") == 0)
				h->size = strtoull(v, NULL, 10);
			else if (strcmp(l, "sha256") == 0 && strlen(v) == 64)
				hashed = hex32(v, h->sha256) == 0;
			else if (strcmp(l, "kernel.a") == 0 || strcmp(l, "kernel.b") == 0) {
				int k = l[7] == 'b';
				char *sp;
				h->ksize[k] = strtoull(v, &sp, 10);
				if (*sp == ' ' && hex32(sp + 1, h->ksha[k]) == 0)
					kern |= 1 << k;
			} else if (strcmp(l, "signer") == 0)
				h->signer_len = base64(v, h->signer, sizeof(h->signer));
			else if (strcmp(l, "signature") == 0) {
				h->signed_len = (size_t)(l - h->text);
				h->sig_len = base64(v, h->sig, sizeof(h->sig));
			}
			v[-3] = ' ';
		}
		*e = '\n';
		l = e + 1;
	}
	if (!hashed || kern != 3 || !h->size || h->size % 4096 || !h->ksize[0] || h->ksize[0] > KERNEL_MAX ||
	    !h->ksize[1] || h->ksize[1] > KERNEL_MAX || !h->signer_len || !h->sig_len || !h->signed_len)
		return -1;
	return 0;
}

/* the stream inflated, every part's checksum checked; the image written to `to` (>= 0) and the kernel for
 * slot kk (0, 1; -1 none) kept in *kernel (malloc'd).  E_OK or why not */
static int inflate_all(int fd, const struct header *h, int to, int kk, unsigned char **kernel)
{
	static unsigned char in[256 * 1024], out[1024 * 1024];
	z_stream z;
	EVP_MD_CTX *sh[3] = { EVP_MD_CTX_new(), EVP_MD_CTX_new(), EVP_MD_CTX_new() };
	const uint64_t end[3] = { h->size, h->size + h->ksize[0], h->size + h->ksize[0] + h->ksize[1] };
	uint64_t total = 0, written = 0;
	size_t fill = 0;	/* image bytes in out not yet written */
	off_t at = h->data;
	int zr = Z_OK, rc = E_OK;
	unsigned char *kbuf = kk >= 0 ? malloc(h->ksize[kk]) : NULL;

	memset(&z, 0, sizeof(z));
	for (int k = 0; k < 3; k++)
		if (!sh[k] || !EVP_DigestInit_ex(sh[k], EVP_sha256(), NULL))
			rc = E_NOFILE;
	if (rc != E_OK || (kk >= 0 && !kbuf) || inflateInit2(&z, 16 + MAX_WBITS) != Z_OK) {
		rc = E_NOFILE;
		goto out;
	}
	while (zr != Z_STREAM_END && rc == E_OK) {
		ssize_t n = pread(fd, in, sizeof(in), at);
		if (n <= 0) {
			rc = E_CHECKSUM;	/* the stream ends early */
			break;
		}
		at += n;
		z.next_in = in;
		z.avail_in = (uInt)n;
		while (z.avail_in > 0 && zr != Z_STREAM_END && rc == E_OK) {
			z.next_out = out + fill;
			z.avail_out = (uInt)(sizeof(out) - fill);
			zr = inflate(&z, Z_NO_FLUSH);
			if (zr != Z_OK && zr != Z_STREAM_END && zr != Z_BUF_ERROR) {
				rc = E_CHECKSUM;
				break;
			}
			size_t got = sizeof(out) - fill - z.avail_out;
			if (total + got > end[2]) {
				rc = E_CHECKSUM;
				break;
			}
			/* the new bytes, part by part: the image's stay in out (fill), the kernels' go on */
			unsigned char *p = out + fill;
			size_t left = got, img = 0;
			while (left > 0) {
				int part = total < end[0] ? 0 : total < end[1] ? 1 : 2;
				size_t take = (size_t)(end[part] - total) < left ? (size_t)(end[part] - total) : left;
				EVP_DigestUpdate(sh[part], p, take);
				if (part == 0)
					img += take;
				else if (part - 1 == kk)
					memcpy(kbuf + (total - end[part - 1]), p, take);
				total += take;
				p += take;
				left -= take;
			}
			fill += img;
			/* a raw disk takes whole blocks: the buffer goes out full (1 MB) or at the image's end */
			if (fill == sizeof(out) || (fill > 0 && total >= end[0])) {
				if (to >= 0 && pwrite(to, out, fill, (off_t)written) != (ssize_t)fill) {
					say("writing at %llu: %s", (unsigned long long)written, strerror(errno));
					rc = E_SLOT;
				}
				written += fill;
				fill = 0;
			}
		}
	}
	if (rc == E_OK && total != end[2])
		rc = E_CHECKSUM;
	for (int k = 0; k < 3 && rc == E_OK; k++) {
		unsigned char got[32];
		unsigned int gl = 0;
		EVP_DigestFinal_ex(sh[k], got, &gl);
		if (gl != 32 || memcmp(got, k ? h->ksha[k - 1] : h->sha256, 32) != 0)
			rc = E_CHECKSUM;
	}
	inflateEnd(&z);
out:
	for (int k = 0; k < 3; k++)
		EVP_MD_CTX_free(sh[k]);
	if (rc == E_OK && kernel)
		*kernel = kbuf;
	else
		free(kbuf);
	return rc;
}

/* the slot read back: its first size bytes' SHA-256 the signed one */
static int read_back(int fd, const struct header *h)
{
	static unsigned char buf[1024 * 1024];
	EVP_MD_CTX *sh = EVP_MD_CTX_new();
	unsigned char got[32];
	unsigned int gl = 0;
	uint64_t at = 0;

	if (!sh || !EVP_DigestInit_ex(sh, EVP_sha256(), NULL))
		return -1;
	posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
	while (at < h->size) {
		size_t want = h->size - at < sizeof(buf) ? (size_t)(h->size - at) : sizeof(buf);
		if (pread(fd, buf, want, (off_t)at) != (ssize_t)want)
			break;
		EVP_DigestUpdate(sh, buf, want);
		at += want;
	}
	EVP_DigestFinal_ex(sh, got, &gl);
	EVP_MD_CTX_free(sh);
	return at == h->size && gl == 32 && !memcmp(got, h->sha256, 32) ? 0 : -1;
}

/* an update file opened ("-": the input) and its signature checked: the fd, or -(exit code) */
static int open_update(const char *path, struct header *h)
{
	char who[300];
	struct stat sb;
	int fd = strcmp(path, "-") ? open(path, O_RDONLY | O_CLOEXEC) : dup(0), r;

	if (fd < 0 || fstat(fd, &sb) != 0 || !S_ISREG(sb.st_mode)) {
		say("%s: %s", path, fd < 0 ? strerror(errno) : "not a file");
		if (fd >= 0)
			close(fd);
		return -E_NOFILE;
	}
	if (read_header(fd, h) != 0) {
		say("%s: not a GemX update file", path);
		close(fd);
		return -E_NOFILE;
	}
	r = seal_verify(h->text, h->signed_len, h->sig, h->sig_len, h->signer, h->signer_len, who, sizeof(who));
	if (r != SEAL_OK) {
		say("%s: refused: %s", path, r == SEAL_UNTRUSTED ?
		    "signed by a key that is not trusted" : "its signature does not match");
		close(fd);
		return r == SEAL_UNTRUSTED ? -E_UNTRUSTED : -E_SIGNATURE;
	}
	say("%s: GemX %s, signed by %s", path, h->version, who);
	return fd;
}

static int cmd_verify(const char *path)
{
	struct header h;
	int fd = open_update(path, &h), rc;

	if (fd < 0)
		return -fd;
	rc = inflate_all(fd, &h, -1, -1, NULL);
	close(fd);
	if (rc != E_OK)
		say("%s: refused: its system does not match the signed checksums", path);
	else
		say("%s: verified, %llu MB", path, (unsigned long long)(h.size >> 20));
	return rc;
}

static int cmd_install(const char *path)
{
	struct header h;
	char dev[64], now[128];
	unsigned char *kernel = NULL;
	int fd, to, rc, other;

	if (find_parts() != 0)
		return E_SLOT;
	other = !running;
	read_state();
	if (st.trial[0] && slot_of(st.trial) == running) {
		say("this system (%s) is on trial: it is confirmed or rolled back first", st.trial);
		return E_REFUSED;
	}
	if ((fd = open_update(path, &h)) < 0)
		return -fd;
	/* no downgrade: a signed system older than the one running, or the same, is refused (an old one would
	 * bring back what a newer one fixed) */
	version(now, sizeof(now));
	if (isdigit((unsigned char)h.version[0]) && isdigit((unsigned char)now[0]) && version_cmp(h.version, now) <= 0) {
		say("%s: refused: GemX %s is not newer than the running %s", path, h.version, now);
		close(fd);
		return E_OLDER;
	}
	/* before anything is read further or written: the slots are fixed partitions */
	if (h.size > slot[other].sectors * 512) {
		say("%s: refused: its system is %llu MB and does not fit %s (%llu MB); nothing was written",
		    path, (unsigned long long)((h.size + (1 << 20) - 1) >> 20), SLOT_NAME[other],
		    (unsigned long long)(slot[other].sectors >> 11));
		close(fd);
		return E_SLOT;
	}
	/* the whole stream read and checked before the other slot is touched */
	if ((rc = inflate_all(fd, &h, -1, -1, NULL)) != E_OK) {
		say("%s: refused: its system does not match the signed checksums", path);
		close(fd);
		return rc;
	}
	if (entries() != 0) {
		close(fd);
		return E_BOOT;
	}
	snprintf(dev, sizeof(dev), "/dev/%s", slot[other].dev);
	if ((to = open(dev, O_RDWR | O_CLOEXEC)) < 0) {
		say("%s: %s", dev, strerror(errno));
		close(fd);
		return E_SLOT;
	}
	say("writing GemX %s into %s (%s)", h.version, SLOT_NAME[other], slot[other].dev);
	rc = inflate_all(fd, &h, to, other, &kernel);
	close(fd);
	if (rc == E_OK && (fsync(to) != 0 || read_back(to, &h) != 0)) {
		say("%s: read back, it is not what was written", SLOT_NAME[other]);
		rc = E_SLOT;
	}
	if (rc == E_OK) {
		if (esp_mount(1) != 0)
			rc = E_BOOT;
		else {
			if (esp_write(SLOT_KERNEL[other], kernel, h.ksize[other]) != 0)
				rc = E_BOOT;
			/* (X27: a Pi's firmware starts the ESP's top's, KERNELA.IMG or KERNELB.IMG) */
			if (rc == E_OK && pi_machine() && esp_write(PI_KERNEL[other], kernel, h.ksize[other]) != 0)
				rc = E_BOOT;
			if (esp_mount(0) != 0)
				rc = E_BOOT;
		}
	}
	free(kernel);
	if (rc != E_OK) {
		/* half a system: its superblocks wiped, so that nothing mounts or starts it */
		static unsigned char zero[256 * 1024];
		if (pwrite(to, zero, sizeof(zero), 0) < 0)
			;
		close(to);
		say("%s: the write failed: the slot left empty", SLOT_NAME[other]);
		snprintf(st.failed, sizeof(st.failed), "%s", SLOT_NAME[other]);
		st.trial[0] = 0;
		write_state();
		return rc;
	}
	close(to);
	if (next_once(other) != 0)
		return E_BOOT;
	snprintf(st.trial, sizeof(st.trial), "%s", SLOT_NAME[other]);
	snprintf(st.from, sizeof(st.from), "%s", SLOT_NAME[running]);
	snprintf(st.version, sizeof(st.version), "%s", h.version);
	if (strcmp(st.failed, SLOT_NAME[other]) == 0)
		st.failed[0] = 0;
	write_state();
	say("GemX %s is in %s: it is tried at the next start", h.version, SLOT_NAME[other]);
	return E_OK;
}

static int cmd_rollback(void)
{
	int other;

	if (find_parts() != 0)
		return E_SLOT;
	other = !running;
	read_state();
	if (strcmp(st.failed, SLOT_NAME[other]) == 0) {
		say("refused: %s's system failed its trial", SLOT_NAME[other]);
		return E_REFUSED;
	}
	if (st.trial[0]) {
		say("refused: %s is on trial", st.trial);
		return E_REFUSED;
	}
	if (entries() != 0 || order_first(other) != 0)
		return E_BOOT;
	say("%s is started from now on: restart to use it", SLOT_NAME[other]);
	return E_OK;
}

static int cmd_status(void)
{
	char v[128];

	if (find_parts() != 0)
		return E_SLOT;
	read_state();
	if (!block_machine() && !pi_machine())
		efivars();
	int b = order_slot();
	printf("running: %s (%s), GemX %s\n", SLOT_NAME[running], slot[running].dev, version(v, sizeof(v)));
	printf("other: %s (%s), %llu MB%s\n", SLOT_NAME[!running], slot[!running].dev,
	    (unsigned long long)(slot[!running].sectors >> 11),
	    strcmp(st.failed, SLOT_NAME[!running]) == 0 ? ", its trial failed" : "");
	printf("the firmware starts: %s\n", b < 0 ? "its own entries (no slot first)" : SLOT_NAME[b]);
	int nx = next_slot();
	if (nx >= 0)
		printf("next start only: %s\n", nx < 2 ? SLOT_NAME[nx] : "another entry");
	printf("boot: %s\n", pi_machine() ? "a Raspberry Pi's firmware, config.txt and tryboot.txt" :
	    bios_machine() ? "a BIOS, GemX's boot block" :
	    apple_firmware() ? "a Mac's firmware, GemX's boot block" : "UEFI's boot entries");
	if (st.trial[0])
		printf("trial: %s, GemX %s, from %s\n", st.trial, st.version, st.from);
	printf("developer setting (own keys): %s\n", seal_own_keys() ? "on" : "off");
	return E_OK;
}

/* ---- INIT's: a trial confirmed or rolled back ---- */

static int gem_up(void)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0), ok;

	if (s < 0)
		return 0;
	snprintf(a.sun_path, sizeof(a.sun_path), "%s", GEM_SOCKET);
	ok = connect(s, (struct sockaddr *)&a, sizeof(a)) == 0;
	close(s);
	return ok;
}

/* the fallback path (UEFI's removable-media name for this machine): the boot program, the running slot's
 * kernel beside it */
#if defined(__x86_64__)
#define FALLBACK_EFI	"EFI/BOOT/BOOTX64.EFI"
#elif defined(__aarch64__)
#define FALLBACK_EFI	"EFI/BOOT/BOOTAA64.EFI"
#elif defined(__riscv) && __riscv_xlen == 64
#define FALLBACK_EFI	"EFI/BOOT/BOOTRISCV64.EFI"	/* (QEMU's virt with edk2, X27h) */
#elif defined(__riscv)
#define FALLBACK_EFI	"EFI/BOOT/BOOTRISCV32.EFI"	/* (none starts it: QEMU starts rv32's kernel, X27g) */
#elif defined(__i386__)
#define FALLBACK_EFI	"EFI/BOOT/BOOTIA32.EFI"	/* (the 32-bit PCs' IA-32 UEFI, X27e) */
#elif defined(__arm__)
#define FALLBACK_EFI	"EFI/BOOT/BOOTARM.EFI"	/* (QEMU's virt with edk2; the Pi 1 to 3 start from config.txt, X18c) */
#else
#error "update: UEFI's fallback name for this architecture"
#endif
#define FALLBACK_KERNEL	"EFI/BOOT/KERNEL.EFI"
#define BOOT_PROGRAM	"/System/share/boot/GEMXBOOT.EFI"
#define BOOT_IMAGE	"/System/share/boot/boot.img"
#define MAC_ICON	"/System/share/boot/VolumeIcon.icns"	/* (X24d: GemX's icon in a Mac's boot picker) */

/* ESP/rel made DATA, unless it is already */
static int esp_same(const char *rel, const unsigned char *data, size_t len)
{
	char path[300];
	size_t have;

	snprintf(path, sizeof(path), "%s/%s", ESP, rel);
	unsigned char *old = seal_slurp(path, KERNEL_MAX, &have);
	int same = old && have == len && memcmp(old, data, len) == 0;
	free(old);
	return same ? 0 : esp_write(rel, data, len);
}

/* the confirmed system's boot program and picture on the ESP (the running slot's: dm-verity's, so its
 * signed system's), its kernel the fallback path's */
static void fallback_kernel(void)
{
	size_t plen = 0, ilen = 0;
	unsigned char *prog = seal_slurp(BOOT_PROGRAM, KERNEL_MAX, &plen);
	unsigned char *img = seal_slurp(BOOT_IMAGE, KERNEL_MAX, &ilen);
	size_t clen = 0;
	unsigned char *icon = seal_slurp(MAC_ICON, KERNEL_MAX, &clen);

	if (esp_mount(1) == 0) {
		if (esp_copy(SLOT_KERNEL[running], FALLBACK_KERNEL) != 0)
			say("%s not replaced", FALLBACK_KERNEL);
		if (prog && (esp_same(FALLBACK_EFI, prog, plen) != 0 || esp_same(SLOT_PROGRAM[0], prog, plen) != 0 ||
			     esp_same(SLOT_PROGRAM[1], prog, plen) != 0))
			say("the boot program not replaced");
		if (img && esp_same("EFI/GEMX/BOOT.IMG", img, ilen) != 0)
			say("the boot screen's picture not replaced");
		if (icon && esp_same(".VolumeIcon.icns", icon, clen) != 0)
			say("the Mac's icon not replaced");
		esp_mount(0);
	}
	free(prog);
	free(img);
	free(icon);
	int first, next;
	uint32_t esp_at;
	if ((bios_machine() || block_read(&first, &next, &esp_at) == 0) && bios_code(1) != 0)
		say("the BIOS code not replaced");
}

static void confirm(void)
{
	if (order_first(running) != 0)
		say("BootOrder could not be changed: %s stays a trial's", st.trial);
	else {
		fallback_kernel();
		say("%s confirmed: GemX %s", st.trial, st.version);
		st.trial[0] = st.from[0] = st.version[0] = 0;
		write_state();
	}
}

/* the trial failed while it runs: the old slot first again, the machine restarted on it */
static void fail_back(const char *why)
{
	int from = slot_of(st.from);

	say("%s's trial failed (%s): back to %s", st.trial, why, st.from);
	snprintf(st.failed, sizeof(st.failed), "%s", st.trial);
	st.trial[0] = st.version[0] = 0;
	if (from >= 0)
		order_first(from);
	st.from[0] = 0;
	write_state();
	sync();
	run("/System/bin/reboot", NULL);
}

static int cmd_boot(void)
{
	char v[128];

	if (find_parts() != 0)
		return E_SLOT;
	if (entries() != 0)
		say("the boot entries could not be made");
	int bf, bn;
	uint32_t be;
	if (pi_machine()) {
		if (pi_get(1) >= 0 && pi_set(2, 0) == 0)
			say("tryboot.txt taken off (the firmware read it once, or the trial was not started)");
	} else if (block_read(&bf, &bn, &be) == 0 && bn != NO_SLOT && block_write(bf, NO_SLOT) == 0)
		say("the boot block's slot once taken off (the firmware's BootNext started this one)");
	read_state();
	if (!st.trial[0]) {
		say("running %s, GemX %s", SLOT_NAME[running], version(v, sizeof(v)));
		if (order_slot() < 0)	/* the first start: the firmware started its fallback path */
			order_first(running);
		return E_OK;
	}
	if (slot_of(st.trial) != running) {
		/* the firmware started the old slot (the new one did not start): the trial failed */
		say("%s's trial failed: %s was started instead", st.trial, SLOT_NAME[running]);
		snprintf(st.failed, sizeof(st.failed), "%s", st.trial);
		st.trial[0] = st.from[0] = st.version[0] = 0;
		order_first(running);
		write_state();
		return E_OK;
	}
	if (access(GEM_OFF, F_OK) == 0) {
		confirm();	/* no GEM on this machine: the start-up itself is enough */
		return E_OK;
	}
	/* GEM's start waited for in the background: INIT goes on */
	say("%s on trial: confirmed once GEM.PRG takes connections", st.trial);
	pid_t pid = fork();
	if (pid != 0)
		return pid > 0 ? E_OK : E_SLOT;
	setsid();
	background = 1;
	for (int k = 0; k < CONFIRM_SECS; k++) {
		if (gem_up()) {
			confirm();
			_exit(0);
		}
		sleep(1);
	}
	fail_back("GEM.PRG took no connections");
	_exit(1);
}

/* entries DISK: the installer's (init/sysinstall.c, X24c) -- a disk just installed given its boot entries,
 * GemX A first in BootOrder, so the firmware starts it next */
static int cmd_entries(const char *disk)
{
	only_disk = disk;
	if (find_parts() != 0)
		return E_SLOT;
	if (entries() != 0 || order_first(0) != 0) {
		say("the boot entries could not be made");
		return E_BOOT;
	}
	/* GemX's BIOS code and block on any machine (on a BIOS's, entries() began it): the disk starts on both */
	if (bios_code(1) != 0 || block_write(0, NO_SLOT) != 0) {
		if (block_machine())
			return E_BOOT;
		say("%s: no BIOS code: it starts on PCs with UEFI only", disk);
	}
	say("%s: GemX A first in the firmware's order", disk);
	return E_OK;
}

int main(int argc, char **argv)
{
	setenv("PATH", "/System/bin", 1);
	umask(022);
	if (argc == 3 && strcmp(argv[1], "verify") == 0)
		return cmd_verify(argv[2]);
	if (geteuid() != 0 && argc >= 2) {
		fprintf(stderr, "update: %s is root's\n", argv[1]);
		return E_USAGE;
	}
	if (argc == 3 && strcmp(argv[1], "install") == 0)
		return cmd_install(argv[2]);
	if (argc == 2 && strcmp(argv[1], "status") == 0)
		return cmd_status();
	if (argc == 2 && strcmp(argv[1], "rollback") == 0)
		return cmd_rollback();
	if (argc == 2 && strcmp(argv[1], "boot") == 0)
		return cmd_boot();
	if (argc == 3 && strcmp(argv[1], "entries") == 0)
		return cmd_entries(argv[2]);
	fprintf(stderr, "usage: update status | verify FILE | install FILE|- | rollback | boot | entries DISK\n");
	return E_USAGE;
}
