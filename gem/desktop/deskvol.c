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
#include <errno.h>
#include <fcntl.h>
#include <mntent.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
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
        if (!strcmp(me->mnt_dir, "/Media/A")) {     /* X15c (D32): drive A:, an Atari disk's image in it */
            snprintf(v[n].label, sizeof(v[n].label), "Atari A:");
            v[n].icon = IG_FLOPPY;
        }
        n++;
    }
    if (mf)
        endmntent(mf);
    return n;
}

/* ---- X15c (D32): drive A: -- an Atari floppy's image (.ST, .DIM, .MSA) mounted by mediad at /Media/A ----
 * An .ST is the disk's sectors as they are, a .DIM the same after a 32-byte header; both go in as they are, written
 * as a floppy is.  An .MSA is packed track by track (runs of a byte: E5h, the byte, a count): unpacked into
 * ~/.cache/gemx/floppy/NAME.st for the drive, and packed again into the .MSA when the disk is taken out, if it was
 * written.  ~/.cache/gemx/floppy/A.INF remembers which: the .MSA, its unpacked file, its geometry, when unpacked. */

static void cache_dir(char *out, size_t n)
{
    const char *h = getenv("HOME");
    char p[PBUF];
    snprintf(p, sizeof(p), "%s/.cache", h ? h : "");
    mkdir(p, 0700);
    snprintf(p, sizeof(p), "%s/.cache/gemx", h ? h : "");
    mkdir(p, 0700);
    snprintf(out, n, "%s/.cache/gemx/floppy", h ? h : "");
    mkdir(out, 0700);
}

static unsigned be16(const unsigned char *b)
{
    return (unsigned)(b[0] << 8 | b[1]);
}

/* an .MSA unpacked into st; its sectors a track, sides, first and last track; 0 done */
static int msa_unpack(const char *msa, const char *st, unsigned *spt, unsigned *sides, unsigned *t0, unsigned *t1)
{
    FILE *f = fopen(msa, "rb"), *o = NULL;
    unsigned char h[10], *trk = NULL, *raw = NULL;
    int rc = -1;
    if (!f || fread(h, 1, 10, f) != 10 || be16(h) != 0x0E0F)
        goto out;
    *spt = be16(h + 2), *sides = be16(h + 4) + 1, *t0 = be16(h + 6), *t1 = be16(h + 8);
    if (!*spt || *spt > 64 || *sides > 2 || *t1 < *t0 || *t1 > 100)
        goto out;
    size_t tl = (size_t)*spt * 512;
    if (!(trk = malloc(tl)) || !(raw = malloc(tl)) || !(o = fopen(st, "wb")))
        goto out;
    for (unsigned t = 0; t < *t0 * *sides; t++)     /* (tracks before the first: blank) */
        if (memset(raw, 0, tl), fwrite(raw, 1, tl, o) != tl)
            goto out;
    for (unsigned t = *t0; t <= *t1; t++)
        for (unsigned s = 0; s < *sides; s++) {
            unsigned char lb[2];
            if (fread(lb, 1, 2, f) != 2)
                goto out;
            size_t len = be16(lb);
            if (len > tl || fread(trk, 1, len, f) != len)
                goto out;
            if (len == tl) {
                memcpy(raw, trk, tl);
            } else {
                size_t i = 0, k = 0;
                while (i < len && k < tl) {
                    if (trk[i] == 0xE5) {
                        if (i + 3 >= len)
                            goto out;
                        size_t c = be16(trk + i + 2);
                        while (c-- && k < tl)
                            raw[k++] = trk[i + 1];
                        i += 4;
                    } else
                        raw[k++] = trk[i++];
                }
                if (k != tl)
                    goto out;
            }
            if (fwrite(raw, 1, tl, o) != tl)
                goto out;
        }
    rc = 0;
out:
    if (f)
        fclose(f);
    if (o && fclose(o) != 0)
        rc = -1;
    free(trk);
    free(raw);
    return rc;
}

/* st packed into the .MSA msa again (a temporary file renamed over it); 0 done */
static int msa_pack(const char *st, const char *msa, unsigned spt, unsigned sides, unsigned t0, unsigned t1)
{
    char tmp[PBUF + 8];
    snprintf(tmp, sizeof(tmp), "%s.new", msa);
    FILE *f = fopen(st, "rb"), *o = fopen(tmp, "wb");
    size_t tl = (size_t)spt * 512;
    unsigned char *raw = malloc(tl), *pk = malloc(tl * 2 + 8);
    int rc = -1;
    if (!f || !o || !raw || !pk)
        goto out;
    unsigned char h[10] = { 0x0E, 0x0F, (unsigned char)(spt >> 8), (unsigned char)spt, 0, (unsigned char)(sides - 1),
                            (unsigned char)(t0 >> 8), (unsigned char)t0, (unsigned char)(t1 >> 8), (unsigned char)t1 };
    if (fwrite(h, 1, 10, o) != 10 || fseek(f, (long)(t0 * sides * tl), SEEK_SET))
        goto out;
    for (unsigned t = t0; t <= t1; t++)
        for (unsigned s = 0; s < sides; s++) {
            if (fread(raw, 1, tl, f) != tl)
                goto out;
            size_t i = 0, k = 0;
            while (i < tl) {
                size_t r = 1;
                while (i + r < tl && raw[i + r] == raw[i] && r < 65535)
                    r++;
                if (r >= 4 || raw[i] == 0xE5) {     /* a run, or E5h itself (always a run) */
                    pk[k++] = 0xE5, pk[k++] = raw[i], pk[k++] = (unsigned char)(r >> 8), pk[k++] = (unsigned char)r;
                    i += r;
                } else
                    pk[k++] = raw[i++];
            }
            const unsigned char *d = k < tl ? pk : raw;
            size_t n = k < tl ? k : tl;
            unsigned char lb[2] = { (unsigned char)(n >> 8), (unsigned char)n };
            if (fwrite(lb, 1, 2, o) != 2 || fwrite(d, 1, n, o) != n)
                goto out;
        }
    rc = 0;
out:
    if (f)
        fclose(f);
    if (o && fclose(o) != 0)
        rc = -1;
    free(raw);
    free(pk);
    if (rc == 0 && rename(tmp, msa) != 0)
        rc = -1;
    if (rc)
        unlink(tmp);
    return rc;
}

/* the disk taken out of A: (mediad answered "ok"): an .MSA's written disk packed again, its unpacked file gone */
void floppy_ejected(void)
{
    char d[PBUF], inf[PBUF + 8], msa[PBUF], st[PBUF];
    unsigned spt, sides, t0, t1;
    long long when;
    cache_dir(d, sizeof(d));
    snprintf(inf, sizeof(inf), "%s/A.INF", d);
    FILE *f = fopen(inf, "r");
    if (!f)
        return;
    int ok = fscanf(f, "%u %u %u %u %lld\n", &spt, &sides, &t0, &t1, &when) == 5 && fgets(msa, sizeof(msa), f) &&
             fgets(st, sizeof(st), f);
    fclose(f);
    unlink(inf);
    if (!ok)
        return;
    msa[strcspn(msa, "\n")] = 0, st[strcspn(st, "\n")] = 0;
    struct stat sb;
    if (stat(st, &sb) == 0 && (long long)sb.st_mtime != when) {
        int r = msa_pack(st, msa, spt, sides, t0, t1);
        printf("DESKTOP: A: %s packed again%s\n", msa, r ? ": FAILED" : "");
        fflush(stdout);
        if (r) {
            char a[300];
            snprintf(a, sizeof(a), _("[1][The disk's changes could not|be written back to|%.40s.|They are kept in %.40s.][ OK ]"),
                     msa, st);
            form_alert(1, a);
            return;
        }
    }
    unlink(st);
}

/* an Atari disk's image into drive A: (mediad: "floppy OFFSET" and the image); 0 in, else said why not */
int floppy_insert(const char *path)
{
    char d[PBUF], st[PBUF], ans[128] = "";
    const char *img = path, *e = strrchr(path, '.');
    unsigned spt = 0, sides = 0, t0 = 0, t1 = 0;
    long off = e && !strcasecmp(e, ".DIM") ? 32 : 0;
    int msa = e && !strcasecmp(e, ".MSA");
    struct stat sb;
    if (msa) {                                  /* unpacked for the drive */
        cache_dir(d, sizeof(d));
        const char *b = strrchr(path, '/');
        snprintf(st, sizeof(st), "%s/%s.st", d, b ? b + 1 : path);
        if (msa_unpack(path, st, &spt, &sides, &t0, &t1) != 0) {
            form_alert(1, _("[1][This .MSA disk could not|be unpacked.][ OK ]"));
            return -1;
        }
        img = st;
    }
    int fd = open(img, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        fd = open(img, O_RDONLY | O_CLOEXEC);   /* (the image read-only: the disk write-protected) */
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/run/mediad.sock");
    if (fd < 0)
        snprintf(ans, sizeof(ans), "%s", strerror(errno));
    else if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0)
        snprintf(ans, sizeof(ans), "no mount server");
    else {
        char req[32], cm[CMSG_SPACE(sizeof(int))];
        snprintf(req, sizeof(req), "floppy %ld\n", off);
        struct iovec iov = { req, strlen(req) };
        struct msghdr mh = { .msg_iov = &iov, .msg_iovlen = 1, .msg_control = cm, .msg_controllen = sizeof(cm) };
        memset(cm, 0, sizeof(cm));
        struct cmsghdr *h = CMSG_FIRSTHDR(&mh);
        h->cmsg_level = SOL_SOCKET, h->cmsg_type = SCM_RIGHTS, h->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(h), &fd, sizeof(int));
        if (sendmsg(s, &mh, 0) > 0) {
            ssize_t n = read(s, ans, sizeof(ans) - 1);
            ans[n > 0 ? n : 0] = 0;
            ans[strcspn(ans, "\r\n")] = 0;
        }
    }
    if (s >= 0)
        close(s);
    if (fd >= 0)
        close(fd);
    printf("DESKTOP: A: %s: %s\n", path, ans);
    fflush(stdout);
    if (strcmp(ans, "ok")) {
        char a[300];
        snprintf(a, sizeof(a), _("[1][The disk did not go into|drive A:: %.40s][ OK ]"), ans);
        form_alert(1, a);
        if (msa)
            unlink(st);
        return -1;
    }
    floppy_ejected();                           /* (the disk that was in A: before, taken out by mediad) */
    if (msa && stat(st, &sb) == 0) {
        char inf[PBUF + 8];
        cache_dir(d, sizeof(d));
        snprintf(inf, sizeof(inf), "%s/A.INF", d);
        FILE *f = fopen(inf, "w");
        if (f) {
            fprintf(f, "%u %u %u %u %lld\n%s\n%s\n", spt, sides, t0, t1, (long long)sb.st_mtime, path, st);
            fclose(f);
        }
    }
    return 0;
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
