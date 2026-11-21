/* deskvol.c - the Desktop's volumes and the user's files' places, on GemX (X5f; the NetBSD edition's N6f)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bare-metal edition's Desktop showed a drive's icon for each letter Dsetdrv's map
 * had.  GemX has one tree (plan, D26), so the desktop shows its volumes
 * instead: the system's disk "/" (GemX), the user's Home, Applications,
 * the Atari's C: (~/Atari, GEM68's drive, 2026-11-21), and each file system mounted under /Media (a USB stick, a card).  A
 * volume's DESKTOP.INF line (#M) keeps its label in the line's first
 * field, as the ST kept a drive's, and its path in the second, where the
 * ST kept nothing; the letter's place holds a blank.
 *
 * The user's settings files are in ~/.config/gemx (pref_path, N11b),
 * where the bare-metal edition kept them in C:\USER.  The system's disk shows D26's four
 * root names alone (Applications, home, Media, System), Linux's folders
 * hidden; Applications is one folder, the system's bundles and those
 * installed together (an overlay, INIT's).
 */
#include <mntent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include "desktop_i.h"
#include "appinst.h"

const char *pref_path(const char *name)
{
    static char buf[4][PBUF];
    static int next;
    char *p = buf[next++ & 3];
    const char *h = getenv("HOME");
    char dir[PBUF];
    snprintf(dir, sizeof(dir), "%s/.config", h && *h ? h : "/tmp");     /* N11b: XDG's place */
    mkdir(dir, 0755);
    snprintf(dir + strlen(dir), sizeof(dir) - strlen(dir), "/gemx");
    mkdir(dir, 0755);
    snprintf(p, PBUF, "%s/%s", dir, name);
    return p;
}

int same_volume(const char *a, const char *b)
{
    struct stat sa, sb;
    char pa[PBUF], pb[PBUF];
    bare(pa, sizeof(pa), a);
    bare(pb, sizeof(pb), b);
    if (stat(pa, &sa) || stat(pb, &sb))
        return 0;
    return sa.st_dev == sb.st_dev;
}

/* the volumes there are, in order: path (with its '/' last), label, icon number (IG_*), kind (ICON_*) */
int volumes(struct volume *v, int max)
{
    int n = 0;
    const char *h = getenv("HOME");
    if (n < max)
        v[n++] = (struct volume){ "/", "GemX", IG_SYSTEM, ICON_DISK };
    if (h && *h && strcmp(h, "/") && n < max) {
        snprintf(v[n].path, sizeof(v[n].path), "%s/", h);
        snprintf(v[n].label, sizeof(v[n].label), "Home");
        v[n].icon = IG_HOME, v[n].kind = ICON_DISK;
        n++;
    }
    if (n < max) {
        v[n++] = (struct volume){ "/Applications/", "Applications", IG_APPS, ICON_DISK };
    }
    /* GemX: the Atari's C: -- ~/Atari, GEM68's only drive (gem/gem68/drive68.c): always there, made again if gone */
    if (h && *h && strcmp(h, "/") && n < max) {
        snprintf(v[n].path, sizeof(v[n].path), "%s/Atari/", h);
        if (access(v[n].path, F_OK))
            mkdir(v[n].path, 0755);
        snprintf(v[n].label, sizeof(v[n].label), "Atari C:");
        v[n].icon = IG_HARD, v[n].kind = ICON_DISK;
        n++;
    }
    /* GemX: what is mounted under /Media, from the kernel's table */
    FILE *mf = setmntent("/proc/self/mounts", "r");
    struct mntent *me;
    while (mf && (me = getmntent(mf)) && n < max) {
        if (strncmp(me->mnt_dir, "/Media/", 7) || strchr(me->mnt_dir + 7, '/'))
            continue;
        snprintf(v[n].path, sizeof(v[n].path), "%s/", me->mnt_dir);
        snprintf(v[n].label, sizeof(v[n].label), "%s", me->mnt_dir + 7);
        int ram = !strcmp(me->mnt_type, "tmpfs");
        v[n].icon = ram ? IG_RAM : IG_REMOV, v[n].kind = ram ? ICON_RAM : ICON_CARD;
        n++;
    }
    if (mf)
        endmntent(mf);
    return n;
}

/* the volume whose path is path ('/' last or not); -1 none there now */
int volume_of(const char *path, struct volume *out)
{
    struct volume v[16];
    int n = volumes(v, 16);
    char a[PBUF], b[PBUF];
    bare(a, sizeof(a), path);
    for (int k = 0; k < n; k++) {
        bare(b, sizeof(b), v[k].path);
        if (!strcmp(a, b)) {
            if (out)
                *out = v[k];
            return k;
        }
    }
    return -1;
}

int is_volume_path(const char *path)
{
    return path[0] && volume_of(path, NULL) >= 0;
}
