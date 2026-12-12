/* sandbox.c - GemX's application sandbox (X8d): Landlock and seccomp for a bundle that asks for rights
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   /System/libexec/sandbox PROGRAM [ARG ...]
 *
 * PROGRAM is a bundle's program (NAME.axf/NAME.PRG); its NAME.INF's "rights =" line (tools/mkaxf.py's
 * inf(): a comma list, or "none") says what it may do beyond its own:
 *
 *   always         read and run /System (the system: its programs, libraries, settings, fonts) and the
 *                  bundle itself; read /proc, /sys and /run, ~/Fonts (the person's fonts), ~/.config/gemx (their GEM
 *                  settings: theme, language); read and write its own data, ~/.local/share/NAME and
 *                  ~/.cache/NAME (made here), the clipboard (GEM's scrap folder,
 *                  ~/.local/share/gemx/clipboard: gem/server/shel.c), /tmp, /run/gem (GEM.PRG's socket) and the devices a GEM
 *                  program uses (null, zero, random, the terminal, shared memory, sound); nothing it
 *                  can write can it run
 *   files.user     the person's home folder, read and write
 *   files.media    /Media, read and write
 *   net.client     TCP connections out (else none; UDP is not Landlock's)
 *   net.server     TCP ports listened on (else none)
 *   gpu            the GPUs' render nodes (/dev/dri/renderDN) and the NPUs (/dev/accel/accelN): GL, Vulkan, video
 *                  decoding and AI on the GPU (X26 G2, D42); without it its GL is Mesa's CPU driver, and no
 *                  bundle ever opens /dev/dri/card0, the display (GEM.PRG's)
 *
 * and, whatever its rights, it may not signal a process outside its sandbox, connect to an abstract
 * UNIX socket outside it, or make device files; seccomp refuses (EPERM) the calls no application
 * needs: ptrace and the other process-memory calls, modules, kexec, mounts and namespaces, swap,
 * reboot, BPF, perf events, the kernel keyring, userfaultfd, iopl/ioperm, file handles.  No new
 * privileges either way (setuid programs run as their caller).  The rules hold for every program it
 * starts.  Without Landlock in the kernel the program is not run (it asked for a sandbox).
 *
 * libtos's Pexec (lib/tos/proc.c) starts every bundle whose NAME.INF has a rights line through this
 * program -- so the Desktop, the dock and shel_write do; a bundle without one runs as before.
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include <limits.h>
#include <pwd.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define FS_RO	(LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR)
#define FS_RX	(FS_RO | LANDLOCK_ACCESS_FS_EXECUTE)
#define FS_RW	(FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_DIR | \
		 LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | \
		 LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_SYM | \
		 LANDLOCK_ACCESS_FS_REFER | LANDLOCK_ACCESS_FS_TRUNCATE)
#define FS_DEV	(FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_TRUNCATE | LANDLOCK_ACCESS_FS_IOCTL_DEV)
#define FS_ALL	(FS_RW | LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_MAKE_CHAR | \
		 LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_IOCTL_DEV)

enum { R_FILES_USER = 1, R_FILES_MEDIA = 2, R_NET_CLIENT = 4, R_NET_SERVER = 8, R_GPU = 16 };

static int abi;
static uint64_t fs_mask = FS_ALL;

static void die(const char *fmt, const char *a)
{
	fprintf(stderr, "sandbox: ");
	fprintf(stderr, fmt, a);
	fputc('\n', stderr);
	exit(126);
}

/* the bundle's NAME.INF's rights: -1 no rights line (not a sandboxed bundle), else the R_ bits */
static int rights_of(const char *prog, char *bundle, size_t bn, char *name, size_t nn)
{
	char real[PATH_MAX], inf[PATH_MAX + 8], line[512];

	if (!realpath(prog, real))
		return -1;
	char *slash = strrchr(real, '/');
	if (!slash)
		return -1;
	*slash = 0;
	size_t l = strlen(real);
	char *base = strrchr(real, '/');
	base = base ? base + 1 : real;
	if (l < 4 || strcasecmp(real + l - 4, ".axf"))
		return -1;
	snprintf(bundle, bn, "%s", real);
	snprintf(name, nn, "%.*s", (int)(strlen(base) - 4), base);
	snprintf(inf, sizeof(inf), "%s/%s.INF", real, name);	/* the volumes fold case: .inf too */
	FILE *f = fopen(inf, "r");
	int r = -1;
	while (f && fgets(line, sizeof(line), f)) {
		char *v = strchr(line, '=');
		if (!v || strncasecmp(line, "rights", 6) || (line[6] != ' ' && line[6] != '=' && line[6] != '\t'))
			continue;
		r = 0;
		for (char *t = strtok(v + 1, ", \t\r\n"); t; t = strtok(NULL, ", \t\r\n"))
			r |= !strcasecmp(t, "files.user") ? R_FILES_USER : !strcasecmp(t, "files.media") ? R_FILES_MEDIA :
			     !strcasecmp(t, "net.client") ? R_NET_CLIENT : !strcasecmp(t, "net.server") ? R_NET_SERVER :
			     !strcasecmp(t, "gpu") ? R_GPU : 0;
	}
	if (f)
		fclose(f);
	return r;
}

static void allow(int rs, const char *path, uint64_t access)
{
	struct landlock_path_beneath_attr pb = { .allowed_access = access & fs_mask };
	struct stat sb;

	pb.parent_fd = open(path, O_PATH | O_CLOEXEC);
	if (pb.parent_fd < 0)
		return;					/* not there: nothing to let in */
	if (fstat(pb.parent_fd, &sb) == 0 && !S_ISDIR(sb.st_mode))
		pb.allowed_access &= LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE |
				     LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_TRUNCATE |
				     LANDLOCK_ACCESS_FS_IOCTL_DEV;
	if (syscall(SYS_landlock_add_rule, rs, LANDLOCK_RULE_PATH_BENEATH, &pb, 0) != 0)
		die("a rule for %s refused", path);
	close(pb.parent_fd);
}

/* the gpu right (X26 G2, D42): the GPUs' render nodes, each by name -- never /dev/dri itself, whose card0 sets
 * the modes (GEM.PRG's alone) -- and the NPUs' /dev/accel; a GPU plugged in after the program started is not its */
static void gpu_nodes(int rs)
{
	DIR *d = opendir("/dev/dri");
	struct dirent *e;
	char p[300];

	while (d && (e = readdir(d))) {
		if (strncmp(e->d_name, "renderD", 7))
			continue;
		snprintf(p, sizeof(p), "/dev/dri/%s", e->d_name);
		allow(rs, p, FS_DEV);
	}
	if (d)
		closedir(d);
	allow(rs, "/dev/accel", FS_DEV);
}

static void landlock(const char *bundle, const char *name, int rights)
{
	char p[PATH_MAX];
	const char *home = getenv("HOME");
	struct passwd *pw = getpwuid(getuid());

	if (!home || !home[0])
		home = pw ? pw->pw_dir : "/nonexistent";
	abi = (int)syscall(SYS_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
	if (abi < 1)
		die("%s: no Landlock in this kernel: not run", bundle);
	if (abi < 2)
		fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_REFER;
	if (abi < 3)
		fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_TRUNCATE;
	if (abi < 5)
		fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_IOCTL_DEV;
	struct landlock_ruleset_attr ra = { .handled_access_fs = FS_ALL & fs_mask };
	if (abi >= 4) {
		ra.handled_access_net = (rights & R_NET_CLIENT ? 0 : LANDLOCK_ACCESS_NET_CONNECT_TCP) |
					(rights & R_NET_SERVER ? 0 : LANDLOCK_ACCESS_NET_BIND_TCP);
	}
	if (abi >= 6)
		ra.scoped = LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET | LANDLOCK_SCOPE_SIGNAL;
	size_t rsz = abi >= 6 ? sizeof(ra) : abi >= 4 ? offsetof(struct landlock_ruleset_attr, scoped) :
		     offsetof(struct landlock_ruleset_attr, handled_access_net);
	int rs = (int)syscall(SYS_landlock_create_ruleset, &ra, rsz, 0);
	if (rs < 0)
		die("%s: the Landlock rule set refused", bundle);

	allow(rs, "/System", FS_RX);
	allow(rs, bundle, FS_RX);
	allow(rs, "/proc", FS_RO);
	allow(rs, "/sys", FS_RO);
	allow(rs, "/run", FS_RO);
	allow(rs, "/run/gem", FS_RW);
	allow(rs, "/tmp", FS_RW);
	allow(rs, "/dev/shm", FS_RW);
	allow(rs, "/dev/pts", FS_DEV);
	allow(rs, "/dev/snd", FS_DEV);
	static const char *const devs[] = { "/dev/null", "/dev/zero", "/dev/random", "/dev/urandom", "/dev/tty",
					     "/dev/ptmx", "/dev/full" };
	for (size_t k = 0; k < sizeof(devs) / sizeof(devs[0]); k++)
		allow(rs, devs[k], FS_DEV);
	snprintf(p, sizeof(p), "%s/.config/gemx", home);
	allow(rs, p, FS_RO);
	snprintf(p, sizeof(p), "%s/Fonts", home);
	allow(rs, p, FS_RO);			/* the person's fonts: the VDI reads them in the program */
	for (int k = 0; k < 2; k++) {		/* its own data and cache, made first */
		snprintf(p, sizeof(p), "%s/%s", home, k ? ".cache" : ".local");
		mkdir(p, 0700);
		if (!k) {
			snprintf(p, sizeof(p), "%s/.local/share", home);
			mkdir(p, 0700);
		}
		snprintf(p, sizeof(p), "%s/%s/%s", home, k ? ".cache" : ".local/share", name);
		mkdir(p, 0700);
		allow(rs, p, FS_RW);
	}
	snprintf(p, sizeof(p), "%s/.local/share/gemx", home);
	mkdir(p, 0700);
	snprintf(p, sizeof(p), "%s/.local/share/gemx/clipboard", home);
	mkdir(p, 0700);
	allow(rs, p, FS_RW);			/* the clipboard: the scrap folder GEM.PRG gives (scrp_read), made here first */
	if (rights & R_FILES_USER)
		allow(rs, home, FS_RW);
	if (rights & R_FILES_MEDIA)
		allow(rs, "/Media", FS_RW);
	if (rights & R_GPU)
		gpu_nodes(rs);
	if (syscall(SYS_landlock_restrict_self, rs, 0) != 0)
		die("%s: Landlock refused the sandbox", bundle);
	close(rs);
}

/* seccomp: the calls no application needs answered EPERM; another architecture's calls end it */
#if defined(__x86_64__)
#define SANDBOX_ARCH	AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define SANDBOX_ARCH	AUDIT_ARCH_AARCH64
#elif defined(__arm__) && defined(__ARMEL__)
#define SANDBOX_ARCH	AUDIT_ARCH_ARM
/* musl names 32-bit ARM's old-time calls by their 32-bit time (its own use the 64-bit ones, denied below) */
#define SYS_settimeofday	SYS_settimeofday_time32
#define SYS_clock_settime	SYS_clock_settime32
#elif defined(__riscv) && __riscv_xlen == 64
#define SANDBOX_ARCH	AUDIT_ARCH_RISCV64
#elif defined(__riscv) && __riscv_xlen == 32
#define SANDBOX_ARCH	AUDIT_ARCH_RISCV32
/* (RISC-V 32 has only the 64-bit time calls, X27g: those named for the old ones, listed twice) */
#define SYS_settimeofday	SYS_clock_settime64
#define SYS_clock_settime	SYS_clock_settime64
#define SYS_adjtimex		SYS_clock_adjtime64
#define SYS_clock_adjtime	SYS_clock_adjtime64
#elif defined(__i386__)
#define SANDBOX_ARCH	AUDIT_ARCH_I386
/* (the 32-bit PCs, X27e: musl's names for the old-time calls as on 32-bit ARM) */
#define SYS_settimeofday	SYS_settimeofday_time32
#define SYS_clock_settime	SYS_clock_settime32
#else
#error "sandbox: the seccomp filter's architecture"
#endif

static void seccomp(void)
{
	static const int deny[] = {
		SYS_ptrace, SYS_process_vm_readv, SYS_process_vm_writev, SYS_kexec_load,
#ifdef SYS_kexec_file_load
		SYS_kexec_file_load,			/* (i386 has none, X27e) */
#endif
		SYS_init_module, SYS_finit_module, SYS_delete_module, SYS_mount, SYS_umount2, SYS_pivot_root,
		SYS_swapon, SYS_swapoff, SYS_reboot, SYS_bpf, SYS_perf_event_open, SYS_keyctl, SYS_add_key,
		SYS_request_key, SYS_userfaultfd, SYS_open_by_handle_at, SYS_name_to_handle_at,
#ifdef SYS_iopl
		SYS_iopl, SYS_ioperm,			/* (x86's port I/O; arm64 has none) */
#endif
		SYS_unshare, SYS_setns, SYS_open_tree, SYS_move_mount, SYS_fsopen, SYS_fsconfig, SYS_fsmount,
		SYS_fspick, SYS_mount_setattr, SYS_acct, SYS_settimeofday, SYS_clock_settime, SYS_adjtimex,
		SYS_sethostname, SYS_setdomainname, SYS_quotactl, SYS_lookup_dcookie, SYS_vhangup,
#ifdef SYS_clock_settime64
		SYS_clock_settime64, SYS_clock_adjtime64,	/* (32-bit ARM: musl's 64-bit time calls, X18) */
#endif
		SYS_clock_adjtime,
	};
	enum { N = sizeof(deny) / sizeof(deny[0]) };
	struct sock_filter f[4 + 2 * N + 1];
	int k = 0;

	f[k++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch));
	f[k++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SANDBOX_ARCH, 1, 0);
	f[k++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
	f[k++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr));
	for (int i = 0; i < N; i++) {
		f[k++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, (unsigned)deny[i], 0, 1);
		f[k++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | (EPERM & SECCOMP_RET_DATA));
	}
	f[k++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
	struct sock_fprog prog = { .len = (unsigned short)k, .filter = f };
	if (syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, 0, &prog) != 0)
		die("%s", "seccomp refused its filter: not run");
}

int main(int argc, char **argv)
{
	char bundle[PATH_MAX], name[NAME_MAX + 1];

	if (argc < 2) {
		fprintf(stderr, "usage: sandbox PROGRAM [ARG ...]   (a bundle's program, its NAME.INF's rights)\n");
		return 2;
	}
	int rights = rights_of(argv[1], bundle, sizeof(bundle), name, sizeof(name));
	if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0)
		die("%s", "no_new_privs refused");
	if (rights >= 0) {
		landlock(bundle, name, rights);
		seccomp();
	}
	execv(argv[1], argv + 1);
	die("%s: not started", argv[1]);
	return 126;
}
