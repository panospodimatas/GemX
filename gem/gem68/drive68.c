/* GemX -- GEM68's C:, the Atari's drive: an Atari program inside it or not at all, and nothing outside it
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * C: is the person's folder ~/Atari (gemdos.c's gem68_drive: made with the account, made again if it is gone).  An
 * Atari program runs only from inside it, or from a disk image in A: (D32): GEM68 refuses one elsewhere -- on a
 * stick's /Media folder too (gem68_refuse: a line on the standard error,
 * and GEM's alert when no terminal shows it -- a program the Desktop started).  Once it runs, GEM68 is held by
 * Landlock (gem68_confine) to what an Atari's C: is: C:'s files, read, written and run; the system read and run
 * (its libraries, fonts, themes, settings); GEM's socket, shared memory and the devices a GEM program uses; the
 * person's GEM settings (~/.config/gemx: GEM.CFG, the NVRAM); the printers.  Nothing else of the person's -- a link
 * in C: to ~/Documents is refused when followed, as a name with ".." never climbs above C:'s root.  The rules hold
 * for every program it starts (Pexec: another Atari program from C:, a domain of its own inside this one).
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <linux/landlock.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <aes.h>
#include "gem68.h"

#define FS_RO	(LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR)
#define FS_RX	(FS_RO | LANDLOCK_ACCESS_FS_EXECUTE)
#define FS_RW	(FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_DIR | \
		 LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | \
		 LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_SYM | \
		 LANDLOCK_ACCESS_FS_REFER | LANDLOCK_ACCESS_FS_TRUNCATE)
#define FS_C	(FS_RW | LANDLOCK_ACCESS_FS_EXECUTE)
#define FS_DEV	(FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_TRUNCATE | LANDLOCK_ACCESS_FS_IOCTL_DEV)
#define FS_ALL	(FS_C | LANDLOCK_ACCESS_FS_MAKE_CHAR | LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_IOCTL_DEV)

static uint64_t fs_mask = ~(uint64_t)0;

static int allow(int rs, const char *path, uint64_t access)
{
    struct landlock_path_beneath_attr pb = { .allowed_access = access & fs_mask };
    struct stat sb;
    pb.parent_fd = open(path, O_PATH | O_CLOEXEC);
    if (pb.parent_fd < 0)
        return 0;                           /* not there: nothing to let in */
    if (fstat(pb.parent_fd, &sb) == 0 && !S_ISDIR(sb.st_mode))
        pb.allowed_access &= LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_READ_FILE |
                             LANDLOCK_ACCESS_FS_TRUNCATE | LANDLOCK_ACCESS_FS_IOCTL_DEV;
    int r = (int)syscall(SYS_landlock_add_rule, rs, LANDLOCK_RULE_PATH_BENEATH, &pb, 0);
    close(pb.parent_fd);
    return r;
}

/* GEM68 held to C: and what a GEM program needs; 0, or -1 (said) */
int gem68_confine(const char *croot, const char *home)
{
    char p[1100];
    int abi = (int)syscall(SYS_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
    if (abi < 1) {
        fprintf(stderr, "GEM68: no Landlock in this kernel: C: cannot be kept to itself\n");
        return -1;
    }
    if (abi < 2)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_REFER;
    if (abi < 3)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_TRUNCATE;
    if (abi < 5)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_IOCTL_DEV;
    struct landlock_ruleset_attr ra = { .handled_access_fs = FS_ALL & fs_mask };
    int rs = (int)syscall(SYS_landlock_create_ruleset, &ra, offsetof(struct landlock_ruleset_attr, handled_access_net), 0);
    if (rs < 0) {
        fprintf(stderr, "GEM68: Landlock's rule set refused (%s)\n", strerror(errno));
        return -1;
    }
    int bad = allow(rs, croot, FS_C);
    bad |= allow(rs, "/Media/A", FS_RW);    /* X15c (D32): drive A:, a disk's image mediad mounts there */
    bad |= allow(rs, "/System", FS_RX);
    bad |= allow(rs, "/proc", FS_RO);
    bad |= allow(rs, "/sys", FS_RO);
    bad |= allow(rs, "/run", FS_RO);
    bad |= allow(rs, "/run/gem", FS_RW);
    bad |= allow(rs, "/dev/shm", FS_RW);
    bad |= allow(rs, "/dev/pts", FS_DEV);
    bad |= allow(rs, "/dev/snd", FS_DEV);
    static const char *const devs[] = { "/dev/null", "/dev/zero", "/dev/random", "/dev/urandom", "/dev/tty",
                                         "/dev/ptmx", "/dev/full", "/dev/console" };
    for (size_t k = 0; k < sizeof(devs) / sizeof(devs[0]); k++)
        bad |= allow(rs, devs[k], FS_DEV);
    snprintf(p, sizeof(p), "%s/.config/gemx", home);
    bad |= allow(rs, p, FS_RW);             /* GEM.CFG, the NVRAM */
    snprintf(p, sizeof(p), "%s/Fonts", home);
    bad |= allow(rs, p, FS_RO);             /* the person's fonts (the VDI's, read in this process) */
    /* ~/Documents: Print to PDF's files (D47) -- its folders listed (the save dialog), a file made and written; no
     * file in it read, removed or run */
    snprintf(p, sizeof(p), "%s/Documents", home);
    bad |= allow(rs, p, LANDLOCK_ACCESS_FS_READ_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_WRITE_FILE |
                        LANDLOCK_ACCESS_FS_TRUNCATE);
    bad |= allow(rs, "/var/db/gem/printers", FS_RO);
    bad |= allow(rs, "/var/spool/gem", FS_RW);
    if (bad) {
        fprintf(stderr, "GEM68: a Landlock rule refused (%s)\n", strerror(errno));
        close(rs);
        return -1;
    }
    /* no new privileges (Landlock's condition for one without CAP_SYS_ADMIN: nothing setuid it starts gains any);
     * a program Pexec started: its parent's rules hold already, so Landlock's 16 layers deep is enough as it is */
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 ||
        (syscall(SYS_landlock_restrict_self, rs, 0) != 0 && errno != E2BIG)) {
        fprintf(stderr, "GEM68: Landlock refused C:'s rules (%s)\n", strerror(errno));
        close(rs);
        return -1;
    }
    close(rs);
    return 0;
}

/* an Atari program outside C: -- said on the standard error; GEM's alert too when no terminal shows it */
void gem68_refuse(const char *program, const char *croot)
{
    fprintf(stderr, "GEM68: %s: not on C: or A: -- Atari programs run only from the Atari C: folder, %s, or from "
            "a disk image in A:; one on a stick is copied to C: first\n", program, croot[0] ? croot : "~/Atari");
    if (isatty(2) || appl_init() < 0)
        return;
    form_alert(1, "[3][This Atari program is not on|C: or A:. Atari programs run|only from the Atari C: folder,|"
                  "Home/Atari, or a disk in A:.|Copy it to C: to run it.][ OK ]");
    appl_exit();
}
