/* GemX -- ATARIRUN.PRG: an Atari game, demo or program that wants the whole screen, run in Hatari (X15c, D32)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   ATARIRUN.PRG DISK.ST          a floppy image (.ST .MSA .STX .DIM): booted in drive A:, as an ST boots a game
 *   ATARIRUN.PRG ~/Atari/X/G.PRG  a program in C: (.PRG .TOS .TTP .APP .GTP): EmuTOS started with C: and the
 *                                 program run at once (Hatari's --auto); when it ends Hatari ends (--auto-quit,
 *                                 recipes/hatari/auto-quit.patch) and the person is back in GemX
 *
 * The person never sees EmuTOS's desktop (the user's, 2026-11-23): Hatari full screen (SDL3's GEM driver gives it
 * the whole of GEM's screen, X15b) and EmuTOS's memory test skipped (--fast-boot).  Hatari's own settings (the
 * machine, the TOS, the sound, its keys: F12 its options, AltGr+N a set's next disk, AltGr+Q quit) are the person's,
 * ~/.config/hatari/hatari.cfg.
 *
 * Hatari runs held by Landlock as GEM68 is (gem/gem68/drive68.c): the system read and run; GEM's socket and shared
 * memory; the sound, the gamepads (/dev/input, read); its settings; C: (~/Atari), and for a disk its own folder (a
 * set's other disks, and a disk written as a floppy is) -- nothing else of the person's.  A program outside C: is
 * refused, as GEM68 refuses one.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/landlock.h>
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
#include <aes.h>

#define HATARI  "/System/bin/hatari"

#define FS_RO   (LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR)
#define FS_RX   (FS_RO | LANDLOCK_ACCESS_FS_EXECUTE)
#define FS_RW   (FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_REMOVE_DIR | \
                 LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | \
                 LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_SYM | \
                 LANDLOCK_ACCESS_FS_REFER | LANDLOCK_ACCESS_FS_TRUNCATE)
#define FS_DEV  (FS_RO | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_TRUNCATE | LANDLOCK_ACCESS_FS_IOCTL_DEV)
#define FS_IN   (FS_RO | LANDLOCK_ACCESS_FS_IOCTL_DEV)
#define FS_ALL  (FS_RW | LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_MAKE_CHAR | \
                 LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_IOCTL_DEV)

static uint64_t fs_mask = ~(uint64_t)0;

/* said: on the standard error, and as GEM's alert when no terminal shows it (a program the Desktop started) */
static void say(const char *alert, const char *line)
{
    fprintf(stderr, "ATARIRUN: %s\n", line);
    if (!isatty(2) && appl_init() >= 0) {
        form_alert(1, alert);
        appl_exit();
    }
}

static int allow(int rs, const char *path, uint64_t access)
{
    struct landlock_path_beneath_attr pb = { .allowed_access = access & fs_mask };
    struct stat st;
    pb.parent_fd = open(path, O_PATH | O_CLOEXEC);
    if (pb.parent_fd < 0)
        return 0;                           /* not there (no sound card): nothing to allow */
    if (fstat(pb.parent_fd, &st) == 0 && !S_ISDIR(st.st_mode))
        pb.allowed_access &= LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_READ_FILE |
                             LANDLOCK_ACCESS_FS_TRUNCATE | LANDLOCK_ACCESS_FS_IOCTL_DEV;
    int r = (int)syscall(SYS_landlock_add_rule, rs, LANDLOCK_RULE_PATH_BENEATH, &pb, 0);
    close(pb.parent_fd);
    return r != 0;
}

/* Hatari held to what it needs: croot C:, disk_dir a disk's folder (or NULL) */
static int confine(const char *home, const char *croot, const char *disk_dir)
{
    char p[PATH_MAX + 32];
    int abi = (int)syscall(SYS_landlock_create_ruleset, NULL, 0, LANDLOCK_CREATE_RULESET_VERSION);
    if (abi < 1)
        return -1;
    if (abi < 2)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_REFER;
    if (abi < 3)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_TRUNCATE;
    if (abi < 5)
        fs_mask &= ~(uint64_t)LANDLOCK_ACCESS_FS_IOCTL_DEV;
    struct landlock_ruleset_attr ra = { .handled_access_fs = FS_ALL & fs_mask };
    int rs = (int)syscall(SYS_landlock_create_ruleset, &ra, offsetof(struct landlock_ruleset_attr, handled_access_net), 0);
    if (rs < 0)
        return -1;
    int bad = allow(rs, "/System", FS_RX);
    bad |= allow(rs, "/proc", FS_RO);
    bad |= allow(rs, "/sys", FS_RO);
    bad |= allow(rs, "/run", FS_RO);
    bad |= allow(rs, "/run/gem", FS_RW);
    bad |= allow(rs, "/dev/shm", FS_RW);
    bad |= allow(rs, "/dev/snd", FS_DEV);
    bad |= allow(rs, "/dev/input", FS_IN);  /* the gamepads, the ST's joysticks (SDL's) */
    bad |= allow(rs, "/tmp", FS_RW);        /* Hatari's DESKTOP.INF for --auto (tmpfile) */
    bad |= allow(rs, "/etc/localtime", FS_RO);
    static const char *const devs[] = { "/dev/null", "/dev/zero", "/dev/random", "/dev/urandom", "/dev/tty", "/dev/full" };
    for (size_t k = 0; k < sizeof(devs) / sizeof(devs[0]); k++)
        bad |= allow(rs, devs[k], FS_DEV);
    snprintf(p, sizeof(p), "%s/.config/hatari", home);
    bad |= allow(rs, p, FS_RW);
    snprintf(p, sizeof(p), "%s/.config/gemx", home);
    bad |= allow(rs, p, FS_RO);             /* GEM's settings (libaes's: the theme, the language) */
    if (croot)
        bad |= allow(rs, croot, FS_RW);
    if (disk_dir)
        bad |= allow(rs, disk_dir, FS_RW);
    if (bad || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0 ||
        (syscall(SYS_landlock_restrict_self, rs, 0) != 0 && errno != E2BIG)) {
        close(rs);
        return -1;
    }
    close(rs);
    return 0;
}

static int ext_is(const char *path, const char *const *exts)
{
    const char *dot = strrchr(path, '.'), *sl = strrchr(path, '/');
    if (!dot || (sl && dot < sl))
        return 0;
    for (; *exts; exts++)
        if (!strcasecmp(dot + 1, *exts))
            return 1;
    return 0;
}

int main(int argc, char **argv)
{
    static const char *const disks[] = { "ST", "MSA", "STX", "DIM", NULL };
    static const char *const progs[] = { "PRG", "TOS", "TTP", "APP", "GTP", NULL };
    char file[PATH_MAX], croot[PATH_MAX], home[PATH_MAX], dir[PATH_MAX], atari[PATH_MAX + 4], line[PATH_MAX + 80];
    const char *h = getenv("HOME");
    int a = 1;
    if (a < argc && !strcmp(argv[a], "--"))
        a++;
    if (a >= argc || !h || !realpath(h, home)) {
        fprintf(stderr, "usage: ATARIRUN.PRG DISK.ST | ~/Atari/PROGRAM.PRG\n");
        return 2;
    }
    if (!realpath(argv[a], file)) {
        snprintf(line, sizeof(line), "%s: %s", argv[a], strerror(errno));
        say("[1][The Atari disk or program|is not there.][ OK ]", line);
        return 1;
    }
    snprintf(dir, sizeof(dir), "%s", file);
    char *sl = strrchr(dir, '/');
    if (sl)
        *sl = 0;
    snprintf(line, sizeof(line), "%s/Atari", home);
    mkdir(line, 0755);                      /* C:, always there (GEM68's, gemdos.c) */
    if (!realpath(line, croot))
        snprintf(croot, sizeof(croot), "%s", line);
    snprintf(line, sizeof(line), "%s/.config", home);
    mkdir(line, 0700);
    snprintf(line, sizeof(line), "%s/.config/hatari", home);
    mkdir(line, 0700);

    const char *args[24];
    int n = 0;
    args[n++] = "hatari";
    args[n++] = "--fullscreen";
    args[n++] = "--fast-boot";
    args[n++] = "true";
    int disk = ext_is(file, disks);
    if (disk) {                             /* a disk booted in A:, no C: (an ST booting a game) */
        args[n++] = "--harddrive";
        args[n++] = "none";
        args[n++] = "--disk-a";
        args[n++] = file;
    } else if (ext_is(file, progs)) {
        size_t cl = strlen(croot);
        if (strncmp(file, croot, cl) || file[cl] != '/') {
            snprintf(line, sizeof(line), "%s is not on C: (%s)", file, croot);
            say("[1][An Atari program runs from|C:, the Atari folder in|your home folder.][ OK ]", line);
            return 126;
        }
        /* its Atari name: C:\FOLDER\NAME.PRG, as Hatari's GEMDOS drive shows C: */
        snprintf(atari, sizeof(atari), "C:%s", file + cl);
        for (char *c = atari; *c; c++)
            if (*c == '/')
                *c = '\\';
        args[n++] = "--harddrive";
        args[n++] = croot;
        args[n++] = "--auto";
        args[n++] = atari;
        args[n++] = "--auto-quit";
        args[n++] = "true";
    } else {
        snprintf(line, sizeof(line), "%s: not an Atari disk (.ST .MSA .STX .DIM) or program (.PRG .TOS .TTP .APP)", file);
        say("[1][That is not an Atari disk|or program.][ OK ]", line);
        return 2;
    }
    args[n] = NULL;
    setenv("SDL_VIDEO_DRIVER", "gem", 1);
    if (chdir(disk ? dir : croot) != 0)
        (void)!chdir(home);
    if (confine(home, disk ? NULL : croot, disk ? dir : NULL) != 0) {
        say("[1][Hatari could not be kept|to its own files (Landlock).][ OK ]", "Landlock's rules refused");
        return 1;
    }
    fprintf(stderr, "ATARIRUN: %s %s\n", disk ? "booting" : "running", file);
    execv(HATARI, (char *const *)args);
    snprintf(line, sizeof(line), HATARI ": %s", strerror(errno));
    say("[1][Hatari could not be|started.][ OK ]", line);
    return 1;
}
