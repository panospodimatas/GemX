/* GemX -- GEM68's TRAP #1: GEMDOS, an Atari program's, over the system's
 * (G11, design.md D13, D77); the bare-metal edition's (C9c): over its own GEMDOS.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The arguments are on the program's stack, big-endian, the function's
 * number first; D0 the answer, TOS's error codes, as GemX's GEMDOS
 * gives them.  Names are the Atari's character set, UTF-8 to the system;
 * a DTA is TOS's 44 bytes, big-endian, its name 8.3 in the set; buffers
 * are the program's memory, bytes as they are.  Memory is the ST's:
 * Malloc and Mxalloc from the TPA's top (gem68.c).  The drives are the
 * system's own (C9b2: no T:).
 */
#include <ctype.h>
#include <limits.h>
#include <osbind.h>
#include <pwd.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include "gem68.h"
#include "m68k.h"

/* The ST font's pictures below 32 that GEM's strings use, as Unicode's: the arrows (01h Shift in a menu's keys),
 * 07h's diamond in a box (HiSoft's and Pure C's Alternate, Pure C's folders) as a black diamond, the tick, the note.
 * GEM's fonts have no glyph for a control character: a missing glyph's box was drawn (2026-12-01).  Only the AES's
 * strings: the console's 08h is still a backspace */
static const uint16_t low_glyph[32] = {
    [0x01] = 0x21E7, [0x02] = 0x21E9, [0x03] = 0x21E8, [0x04] = 0x21E6, [0x07] = 0x25C6, [0x08] = 0x2713,
    [0x0B] = 0x266A,
};

/* a string of the program's, the Atari's set, as UTF-8 */
void to_utf8(uint32_t addr, char *out, size_t cap)
{
    size_t k = 0;
    for (uint32_t a = addr; addr && k + 4 < cap; a++) {
        uint8_t c = rb(a);
        if (!c)
            break;
        unsigned u = c < 0x20 && low_glyph[c] ? low_glyph[c] : c < 0x80 ? c : G.cs[c - 0x80];
        if (!u)
            u = '?';
        if (u < 0x80)
            out[k++] = (char)u;
        else if (u < 0x800)
            out[k++] = (char)(0xC0 | u >> 6), out[k++] = (char)(0x80 | (u & 0x3F));
        else
            out[k++] = (char)(0xE0 | u >> 12), out[k++] = (char)(0x80 | ((u >> 6) & 0x3F)),
            out[k++] = (char)(0x80 | (u & 0x3F));
    }
    out[k] = 0;
}

/* UTF-8 into the program's memory in its set, at most room bytes with the NUL -> its length */
size_t from_utf8(const char *in, uint32_t addr, size_t room)
{
    size_t k = 0;
    const unsigned char *p = (const unsigned char *)in;
    while (*p && k + 1 < room) {
        unsigned u = *p++;
        if (u >= 0xC0 && *p) {
            int more = u >= 0xF0 ? 3 : u >= 0xE0 ? 2 : 1;
            u &= 0x3F >> more;
            for (; more && *p; more--)
                u = u << 6 | (*p++ & 0x3F);
        }
        uint8_t b = '?';
        if (u < 0x80)
            b = (uint8_t)u;
        else {
            for (int i = 0; i < 128; i++)
                if (G.cs[i] == u)
                    b = (uint8_t)(0x80 + i);
            for (int i = 1; i < 32; i++)    /* (the pictures back to their bytes) */
                if (low_glyph[i] == u)
                    b = (uint8_t)i;
        }
        wb(addr + k++, b);
    }
    wb(addr + k, 0);
    return k;
}

/* ---- GemX: drive C:, the program's only one (X12; one folder, always, since 2026-11-21) ----
 * C: is the person's folder ~/Atari -- made with the account (init/account.c), made again here if it is gone, so
 * it is always there.  An Atari program runs only from inside it: its folder, the links resolved, must be C:'s
 * root or a folder in it (a link from elsewhere to a program in C: is fine; a link in C: to a program elsewhere
 * is not), and that folder is C:'s current path.  A program's names -- "C:\GAMES\HI.DAT", "\DATA",
 * "SCORES.DAT", with or without a drive, \ or / -- are taken from C:'s root or its current path, "." and ".."
 * resolved (never above the root), then given to libtos as the folder's Linux path; the kernel's case folding
 * makes HI.DAT the hi.dat there.  Fsfirst's names come back the old way: upper case, 8.3.  drive68.c keeps GEM68
 * itself to C: (Landlock), so a link in C: leads nowhere outside it either. */
static char croot[PATH_MAX];                /* C:'s root, a Linux path, no / at its end */
static char chome[PATH_MAX];                /* the person's home */
static char cpath[256];                     /* its current path, "\GAMES" ("" its root) */
/* X15c (D32): drive A:, a floppy's image mediad mounted on /Media/A -- there while a disk is in, its own current
 * path; the current drive C: (2) or A: (0) */
#define AROOT "/Media/A"
static char apath[256];
static int cur_drv = 2;

/* a disk in A: -- /Media/A a mount point, another file system than /Media's */
static int a_in(void)
{
    struct stat a, m;
    return stat(AROOT, &a) == 0 && stat("/Media", &m) == 0 && S_ISDIR(a.st_mode) && a.st_dev != m.st_dev;
}

uint32_t gem68_drives(void)
{
    return (1u << 2) | (a_in() ? 1u : 0);
}

/* a drive's number (0 A:, 2 C:) from GEMDOS's (0 the current, 1 A:, 3 C:); -1 none */
static int drv_of(uint16_t d)
{
    if (d == 0)
        return cur_drv;
    if (d == 1 && a_in())
        return 0;
    return d == 3 ? 2 : -1;
}

const char *gem68_croot(void)
{
    return croot;
}

const char *gem68_home(void)
{
    return chome;
}

/* C: found (made if it is gone) and the program in it: 0; -1 not on C: (or no C:) */
int gem68_drive(const char *program)
{
    char prog[PATH_MAX], atari[PATH_MAX + 8];
    const char *home = getenv("HOME");
    struct passwd *pw = getpwuid(getuid());
    if (!home || home[0] != '/')
        home = pw && pw->pw_dir[0] == '/' ? pw->pw_dir : NULL;
    if (!home || !realpath(home, chome))
        return -1;
    snprintf(atari, sizeof(atari), "%s/Atari", chome);
    mkdir(atari, 0755);                     /* (gone: made again, empty) */
    if (!realpath(atari, croot))
        return -1;
    if (!realpath(program, prog))
        return -1;
    char *sl = strrchr(prog, '/');
    if (!sl)
        return -1;
    *sl = 0;                                /* (its folder) */
    size_t l = strlen(croot), al = strlen(AROOT);
    if (!strncmp(prog, AROOT, al) && (prog[al] == '/' || prog[al] == 0) && strlen(prog + al) < sizeof(apath) &&
        a_in()) {                           /* X15c: a program on the disk in A:, A: its current drive */
        snprintf(apath, sizeof(apath), "%s", prog + al);
        for (char *c = apath; *c; c++)
            if (*c == '/')
                *c = '\\';
        cur_drv = 0;
        snprintf(G.prog, sizeof(G.prog), "A:%s\\%s", apath, sl + 1);
        snprintf(G.dir, sizeof(G.dir), "%s", prog);
        return 0;
    }
    if (strncmp(prog, croot, l) || (prog[l] != '/' && prog[l] != 0) || strlen(prog + l) >= sizeof(cpath))
        return -1;
    /* the current path: where it was started when that is on C: (a shell's folder, as TOS keeps the shell's path for
     * the programs it starts; the Desktop starts one in its own folder or the top window's), else its own folder */
    char cwd[PATH_MAX];
    if (getcwd(cwd, sizeof(cwd)) && realpath(cwd, atari) && !strncmp(atari, croot, l) &&
        (atari[l] == '/' || atari[l] == 0) && strlen(atari + l) < sizeof(cpath))
        snprintf(cpath, sizeof(cpath), "%s", atari + l);
    else
        snprintf(cpath, sizeof(cpath), "%s", prog + l);
    for (char *c = cpath; *c; c++)
        if (*c == '/')
            *c = '\\';
    /* the program as it sees itself, "C:\GAMES\HI.PRG" (shel_read's), and its folder's Linux path (its .RSC beside it) */
    snprintf(G.prog, sizeof(G.prog), "C:%s\\%s", cpath, sl + 1);
    snprintf(G.dir, sizeof(G.dir), "%s", prog);
    return 0;
}

/* the drive of TOS's NAME: 0 A: (its letter, a disk in), else 2 C: (any other letter C:'s, as before); none the
 * current drive */
static int name_drv(const char *p)
{
    if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':')
        return (p[0] == 'A' || p[0] == 'a') && a_in() ? 0 : 2;
    return cur_drv;
}

static const char *drv_root(int d)
{
    return d == 0 ? AROOT : croot;
}

/* TOS's NAME on its drive (C:, or A:) as its path from the drive's root, "\A\B" ("" the root): "." and ".."
 * resolved */
static void tos_abs(const char *name, char *out, size_t cap)
{
    char t[600], *seg[64];
    int n = 0;
    const char *p = name;
    int d = name_drv(p);
    if (((p[0] >= 'A' && p[0] <= 'Z') || (p[0] >= 'a' && p[0] <= 'z')) && p[1] == ':')
        p += 2;
    if (*p == '\\' || *p == '/')
        snprintf(t, sizeof(t), "%s", p);
    else
        snprintf(t, sizeof(t), "%s\\%s", d == 0 ? apath : cpath, p);
    for (char *s = strtok(t, "\\/"); s && n < 64; s = strtok(NULL, "\\/")) {
        if (!strcmp(s, "."))
            continue;
        if (!strcmp(s, "..")) {
            if (n)
                n--;
            continue;
        }
        seg[n++] = s;
    }
    out[0] = 0;
    for (int k = 0; k < n; k++)
        snprintf(out + strlen(out), cap - strlen(out), "\\%s", seg[k]);
}

/* PATH, with its links followed, still on the drive whose root is ROOT: the longest part of it that is there,
 * resolved, is ROOT or in it; a link that leads nowhere (its file not made yet) is not followed at all.  Landlock
 * (drive68.c) lets GEM68 make files in ~/Documents for Print to PDF (D47), so a link in C: to ~/Documents must be
 * refused here, before a program's Fcreate makes a file there through it. */
static int on_drive(const char *path, const char *root)
{
    char probe[PATH_MAX], real[PATH_MAX], rroot[PATH_MAX];
    struct stat st;
    if (!realpath(root, rroot))
        return 1;                           /* no drive (A: without a disk): libtos answers */
    snprintf(probe, sizeof(probe), "%s", path);
    while (!realpath(probe, real)) {
        if (lstat(probe, &st) == 0 && S_ISLNK(st.st_mode))
            return 0;                       /* a link to nothing yet: Fcreate would make its file, wherever */
        char *sl = strrchr(probe, '/');
        if (!sl || sl == probe)
            return 1;
        *sl = 0;
    }
    size_t l = strlen(rroot);
    return !strncmp(real, rroot, l) && (real[l] == '/' || !real[l]);
}

/* a name of the program's (the Atari's set) as the Linux path of its file in C:'s folder; "" (no file: libtos's
 * "not found") when a link in C: leads outside it */
static void name_of(uint32_t addr, char *out, size_t cap)
{
    char t[512], rel[600];
    to_utf8(addr, t, sizeof(t));
    tos_abs(t, rel, sizeof(rel));
    const char *root = drv_root(name_drv(t));
    snprintf(out, cap, "%s%s", root, rel);
    for (char *c = out + strlen(root); *c; c++)
        if (*c == '\\')
            *c = '/';
    if (!on_drive(out, root))
        out[0] = 0;
}

/* a name in UTF-8 (an AES call's, the file selector's path) as its Linux path on C:, as name_of makes one */
void gem68_path(const char *name, char *out, size_t cap)
{
    char rel[600];
    tos_abs(name, rel, sizeof(rel));
    const char *root = drv_root(name_drv(name));
    snprintf(out, cap, "%s%s", root, rel);
    for (char *c = out + strlen(root); *c; c++)
        if (*c == '\\')
            *c = '/';
    if (!out[strlen(root)])
        snprintf(out + strlen(root), cap - strlen(root), "/");
}

/* a Linux path back as the program sees it: C:\A\B (C:'s root C:\); one outside C: is C:'s root */
void gem68_cname(const char *path, char *out, size_t cap)
{
    size_t l = strlen(croot), al = strlen(AROOT);
    int a = !strncmp(path, AROOT, al) && (path[al] == '/' || !path[al]);
    const char *rest = a ? path + al : !strncmp(path, croot, l) && (path[l] == '/' || !path[l]) ? path + l : "/";
    snprintf(out, cap, "%c:%s", a ? 'A' : 'C', rest[0] ? rest : "/");
    for (char *c = out + 2; *c; c++)
        if (*c == '/')
            *c = '\\';
}

/* a long name as TOS's 8.3, upper case ("Report 2026.txt": "REPORT 2.TXT"; a name with no dot as it is, cut) */
static void name83(const char *in, char *out, size_t cap)
{
    const char *dot = strrchr(in, '.');
    size_t base = dot && dot != in ? (size_t)(dot - in) : strlen(in), k = 0;
    for (size_t i = 0; i < base && i < 8 && k + 1 < cap; i++)
        out[k++] = (char)toupper((unsigned char)in[i]);
    if (dot && dot != in && dot[1])
        for (size_t i = 0; dot[i] && i < 4 && k + 1 < cap; i++)
            out[k++] = (char)toupper((unsigned char)dot[i]);
    out[k] = 0;
}

/* mint68.c's: the name as gemdos.c makes it */
void gem68_name(uint32_t addr, char *out, size_t cap)
{
    name_of(addr, out, cap);
}

static uint32_t dta;                        /* Fsetdta's: TOS's DTA in the program's memory */
static _DTA native_dta;                     /* GemX's, where its GEMDOS writes */

/* GemX's DTA into TOS's: the reserved bytes as they are (the search's
 * own), the attribute, time, date, size big-endian, the name in the set
 * in its 14 bytes (a long name cut: TOS's are 8.3) */
static void dta_out(void)
{
    if (!dta)
        return;
    memcpy(G.mem + A(dta), native_dta.dta_reserved, 21);
    wb(dta + 21, native_dta.dta_attribute);
    ww(dta + 22, native_dta.dta_time);
    ww(dta + 24, native_dta.dta_date);
    wl(dta + 26, native_dta.dta_size);
    char n83[16];
    if (!strcmp(native_dta.dta_name, ".") || !strcmp(native_dta.dta_name, ".."))
        snprintf(n83, sizeof(n83), "%s", native_dta.dta_name);
    else
        name83(native_dta.dta_name, n83, sizeof(n83));  /* (GemX, X12: the old view of C:) */
    from_utf8(n83, dta + 30, 14);
}

static uint32_t gemdos_do(uint32_t sp);

/* GEM68TRACE: each GEMDOS call and its answer */
uint32_t gemdos68(uint32_t sp)
{
    static int tracing = -1;
    if (tracing < 0)
        tracing = getenv("GEM68TRACE") != NULL;
    uint16_t fn = rw(sp);
    char name[160] = "";
    if (tracing) {                          /* a call that takes a name: the name too (Fopen, Fcreate, Fsfirst ...) */
        uint32_t at = fn == 0x3C || fn == 0x3D || fn == 0x3B || fn == 0x39 || fn == 0x3A || fn == 0x41 ||
                      fn == 0x43 || fn == 0x4E ? rl(sp + 2) : fn == 0x4B || fn == 0x56 ? rl(sp + 4) : 0;
        for (int k = 0; at && k < (int)sizeof(name) - 1 && rb(at + (uint32_t)k); k++)
            name[k] = (char)rb(at + (uint32_t)k), name[k + 1] = 0;
    }
    uint32_t r = gemdos_do(sp);
    if (tracing)
        fprintf(stderr, "GEM68: GEMDOS %02Xh (%04X %04X %04X %04X %04X)%s%s%s -> %d\n", fn, rw(sp + 2), rw(sp + 4),
                rw(sp + 6), rw(sp + 8), rw(sp + 10), name[0] ? " \"" : "", name, name[0] ? "\"" : "", (int)r);
    return r;
}

/* a native answer as the program's D0 */
static uint32_t ans(long r)
{
    return (uint32_t)r;
}

/* a file a program makes with a program's name (.PRG .TOS .TTP .APP .ACC .GTP) runnable, as the name alone made it on the
 * Atari: a linker's output runs from the Desktop and a shell at once */
static void runnable(const char *path)
{
    static const char *const ext[] = { "PRG", "TOS", "TTP", "APP", "ACC", "GTP" };
    const char *d = strrchr(path, '.');
    if (!d || strchr(d, '/'))
        return;
    for (size_t k = 0; k < sizeof(ext) / sizeof(ext[0]); k++)
        if (!strcasecmp(d + 1, ext[k])) {
            chmod(path, 0755);
            return;
        }
}

static uint32_t gemdos_do(uint32_t sp)
{
    uint16_t fn = rw(sp);
    char n1[512], n2[512];
    long r;
    switch (fn) {
    case 0x00:                              /* Pterm0 */
        G.exit_code = 0;
        G.ended = 1;
        m68k_end_timeslice();
        return 0;
    case 0x4C:                              /* Pterm(code) */
        G.exit_code = (int16_t)rw(sp + 2);
        G.ended = 1;
        m68k_end_timeslice();
        return 0;
    case 0x31:                              /* Ptermres: no resident programs here */
        G.exit_code = (int16_t)rw(sp + 6);
        G.ended = 1;
        m68k_end_timeslice();
        return 0;
    case 0x01: {                            /* Cconin */
        int k = con_in(1);
        con_out((const uint8_t *)&(uint8_t){ (uint8_t)k }, 1);
        return (uint32_t)k;
    }
    case 0x02: {                            /* Cconout(c) */
        uint8_t c = (uint8_t)rw(sp + 2);
        con_out(&c, 1);
        return 0;
    }
    case 0x03:                              /* Cauxin */
        return (uint32_t)(Cauxin() & 0xFF);
    case 0x04:                              /* Cauxout */
        Cauxout(rw(sp + 2) & 0xFF);
        return 0;
    case 0x05:                              /* Cprnout */
        return ans(Cprnout(rw(sp + 2) & 0xFF));
    case 0x06: {                            /* Crawio(c): FFh reads */
        uint16_t c = rw(sp + 2);
        if ((c & 0xFF) == 0xFF) {
            int k = con_in(0);
            return k < 0 ? 0 : (uint32_t)k;
        }
        uint8_t b = (uint8_t)c;
        con_out(&b, 1);
        return 0;
    }
    case 0x07:                              /* Crawcin */
    case 0x08:                              /* Cnecin */
        return (uint32_t)con_in(1);
    case 0x09: {                            /* Cconws(string) */
        uint32_t s = rl(sp + 2);
        size_t len = 0;
        while (s && rb(s + len) && len < 65536)
            len++;
        con_out(G.mem + A(s), len);
        return (uint32_t)len;
    }
    case 0x0A: {                            /* Cconrs(buffer): room, count, the line */
        uint32_t b = rl(sp + 2);
        int room = rb(b), k = 0;
        for (;;) {
            int c = con_in(1) & 0xFF;
            if (c == '\r' || c == '\n')
                break;
            if (c == 8) {
                if (k) {
                    k--;
                    con_out((const uint8_t *)"\b \b", 3);
                }
                continue;
            }
            if (k < room) {
                wb(b + 2 + k++, (uint8_t)c);
                con_out((const uint8_t *)&(uint8_t){ (uint8_t)c }, 1);
            }
        }
        wb(b + 1, (uint8_t)k);
        con_out((const uint8_t *)"\r\n", 2);
        return (uint32_t)k;
    }
    case 0x0B:                              /* Cconis */
        return con_in(-1) > 0 ? 0xFFFFFFFFu : 0;
    case 0x0E:                              /* Dsetdrv(drive) -> the drives: C:, A: while a disk is in (D32) */
        if (rw(sp + 2) == 2 || (rw(sp + 2) == 0 && a_in()))
            cur_drv = rw(sp + 2);
        return gem68_drives();
    case 0x10: case 0x11: case 0x12: case 0x13:     /* Cconos, Cprnos, Cauxis, Cauxos */
        return 0xFFFFFFFFu;
    case 0x19:                              /* Dgetdrv: C:, or A: */
        if (cur_drv == 0 && !a_in())
            cur_drv = 2;                    /* (the disk taken out: C: again) */
        return (uint32_t)cur_drv;
    case 0x1A:                              /* Fsetdta(dta) */
        dta = rl(sp + 2);
        return 0;
    case 0x2F:                              /* Fgetdta */
        return dta ? dta : G.basepage + 0x80;
    case 0x20: {                            /* Super(stack): the supervisor mode, its stack */
        uint32_t s = rl(sp + 2);
        uint32_t sr = m68k_get_reg(NULL, M68K_REG_SR);
        if (s == 1)
            return sr & 0x2000 ? 0xFFFFFFFFu : 0;
        if (!(sr & 0x2000)) {               /* user -> supervisor: SSP the user's, or s */
            uint32_t usp = m68k_get_reg(NULL, M68K_REG_A7);
            uint32_t old_ssp = m68k_get_reg(NULL, M68K_REG_ISP);
            m68k_set_reg(M68K_REG_USP, usp);
            m68k_set_reg(M68K_REG_SR, sr | 0x2000);
            m68k_set_reg(M68K_REG_A7, s ? s : usp);
            return old_ssp;
        }
        uint32_t cur = m68k_get_reg(NULL, M68K_REG_A7);   /* back to user mode: the stack goes on as */
        m68k_set_reg(M68K_REG_SR, sr & ~0x2000u);           /* it was (USP the SP now, TOS's way), SSP */
        m68k_set_reg(M68K_REG_A7, cur);                     /* the one given */
        m68k_set_reg(M68K_REG_ISP, s);
        return 0;
    }
    case 0x2A: {                            /* Tgetdate: DOS's packed date */
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        return (uint32_t)((tm->tm_year - 80) << 9 | (tm->tm_mon + 1) << 5 | tm->tm_mday);
    }
    case 0x2C: {                            /* Tgettime */
        time_t t = time(NULL);
        struct tm *tm = localtime(&t);
        return (uint32_t)(tm->tm_hour << 11 | tm->tm_min << 5 | tm->tm_sec / 2);
    }
    case 0x2B: case 0x2D:                   /* Tsetdate, Tsettime: the system's clock is the system's */
        return 0;
    case 0x30:                              /* Sversion: GEMDOS 0.30 (TOS 2.06's), bytes swapped */
        return 0x3000;
    case 0x36: {                            /* Dfree(buf, drive): free clusters, all, sector size, per cluster */
        /* C:'s file system, in 1 KiB clusters of two 512-byte sectors, each count at most 1 GiB's: old programs
         * multiply the three in 32 bits (Papyrus's installer: "not enough disk space" on a disk of today's size) */
        struct statvfs sv;
        uint32_t b = rl(sp + 2);
        uint16_t d = rw(sp + 6);
        int dv = drv_of(d);                 /* (0 the current drive, 1 A:, 3 C:) */
        if (dv < 0)
            return (uint32_t)-46;           /* EDRIVE */
        if (statvfs(drv_root(dv), &sv) != 0)
            return (uint32_t)-1;
        unsigned long long fr = (unsigned long long)sv.f_bavail * sv.f_frsize / 1024,
                           all = (unsigned long long)sv.f_blocks * sv.f_frsize / 1024;
        wl(b, (uint32_t)(fr > 1048576 ? 1048576 : fr)), wl(b + 4, (uint32_t)(all > 1048576 ? 1048576 : all));
        wl(b + 8, 512), wl(b + 12, 2);
        return 0;
    }
    case 0x39:                              /* Dcreate */
        name_of(rl(sp + 2), n1, sizeof(n1));
        return ans(Dcreate(n1));
    case 0x3A:                              /* Ddelete */
        name_of(rl(sp + 2), n1, sizeof(n1));
        return ans(Ddelete(n1));
    case 0x3B: {                            /* Dsetpath: its drive's current path (C:'s, A:'s), a folder there */
        char t[512], rel[600];
        struct stat st;
        to_utf8(rl(sp + 2), t, sizeof(t));
        tos_abs(t, rel, sizeof(rel));
        name_of(rl(sp + 2), n1, sizeof(n1));
        if (stat(n1, &st) != 0 || !S_ISDIR(st.st_mode) || strlen(rel) >= sizeof(cpath))
            return (uint32_t)-34;           /* EPTHNF */
        snprintf(name_drv(t) == 0 ? apath : cpath, sizeof(cpath), "%s", rel);
        return 0;
    }
    case 0x3C:                              /* Fcreate(name, attr) */
        name_of(rl(sp + 2), n1, sizeof(n1));
        r = Fcreate(n1, rw(sp + 6));
        if (r >= 0)
            runnable(n1);
        return ans(r);
    case 0x3D:                              /* Fopen(name, mode) */
        name_of(rl(sp + 2), n1, sizeof(n1));
        {                                   /* no name, or a folder's: not found, as TOS (Linux opens a folder --
                                             * Calamus's Create Document read it, failed, and tried for ever) */
            struct stat st;
            if (!rb(rl(sp + 2)) || (stat(n1, &st) == 0 && S_ISDIR(st.st_mode)))
                return (uint32_t)-33;
        }
        if ((rw(sp + 6) & 0xF) == 1) {      /* write only: TOS reads it as well (CIRMAKER's USERLIBM, opened so) */
            int32_t h = Fopen(n1, (rw(sp + 6) & 0xF0) | 2);
            if (h >= 0)
                return (uint32_t)h;
        }
        return ans(Fopen(n1, rw(sp + 6) & 0xFF));
    case 0x3E:                              /* Fclose(handle): the standard ones stay */
        if ((int16_t)rw(sp + 2) < 6)
            return 0;
        return ans(Fclose((int16_t)rw(sp + 2)));
    case 0x3F: {                            /* Fread(handle, count, buf) */
        int h = (int16_t)rw(sp + 2);
        uint32_t n = rl(sp + 4), b = rl(sp + 8);
        if (A(b) + n > MEM_SIZE)
            return (uint32_t)-40;
        if (h == 0) {                       /* the console's: a line, as GEMDOS reads one */
            uint32_t k = 0;
            while (k < n) {
                int c = con_in(1) & 0xFF;
                con_out((const uint8_t *)&(uint8_t){ (uint8_t)c }, 1);
                wb(b + k++, (uint8_t)c);
                if (c == '\r') {
                    if (k < n)
                        wb(b + k++, '\n');
                    con_out((const uint8_t *)"\n", 1);
                    break;
                }
            }
            return k;
        }
        return ans(Fread(h, n, G.mem + A(b)));
    }
    case 0x40: {                            /* Fwrite(handle, count, buf) */
        int h = (int16_t)rw(sp + 2);
        uint32_t n = rl(sp + 4), b = rl(sp + 8);
        if (A(b) + n > MEM_SIZE)
            return (uint32_t)-40;
        if (h == 1 || h == 2 || h == -1) {  /* the console's: VT52, the Atari's set */
            con_out(G.mem + A(b), n);
            return n;
        }
        return ans(Fwrite(h, n, G.mem + A(b)));
    }
    case 0x41:                              /* Fdelete */
        name_of(rl(sp + 2), n1, sizeof(n1));
        return ans(Fdelete(n1));
    case 0x42:                              /* Fseek(offset, handle, mode) */
        return ans(Fseek((int32_t)rl(sp + 2), (int16_t)rw(sp + 6), rw(sp + 8)));
    case 0x43:                              /* Fattrib(name, set, attr) */
        name_of(rl(sp + 2), n1, sizeof(n1));
        return ans(Fattrib(n1, rw(sp + 6), rw(sp + 8)));
    case 0x44:                              /* Mxalloc(amount, mode): ST-RAM, Fast RAM, or either */
    case 0x48: {                            /* Malloc(amount): -1 the largest; Fast RAM first if the program's flags say so */
        int32_t n = (int32_t)rl(sp + 2);
        int mode = fn == 0x44 ? rw(sp + 6) & 3 : (G.prgflags & 4 ? 3 : 0);
        if (n == -1)
            return g68_largest_mode(mode);
        return g68_alloc_mode((uint32_t)n, mode);
    }
    case 0x49:                              /* Mfree(block) */
        return (uint32_t)g68_free(rl(sp + 2));
    case 0x4A:                              /* Mshrink(0, block, size): a TPA's rest given back (gem68.c) */
        return (uint32_t)g68_shrink(rl(sp + 4), rl(sp + 8));
    case 0x45:                              /* Fdup */
        return ans(Fdup((int16_t)rw(sp + 2)));
    case 0x46:                              /* Fforce(std, handle) */
        return ans(Fforce((int16_t)rw(sp + 2), (int16_t)rw(sp + 4)));
    case 0x47: {                            /* Dgetpath(buf, drive): C:'s current path */
        int dv = drv_of(rw(sp + 6));        /* (0 the current drive, 1 A:, 3 C:) */
        if (dv < 0)
            return (uint32_t)-46;           /* EDRIVE */
        from_utf8(dv == 0 ? apath : cpath, rl(sp + 2), 128);
        return 0;
    }
    case 0x4B: {                            /* Pexec(mode, name, tail, env): 0 load and go */
        uint16_t mode = rw(sp + 2);
        if (mode == 3) {                    /* load, don't go: an overlay in the program's own memory */
            name_of(rl(sp + 4), n1, sizeof(n1));
            return g68_pexec_load(3, n1, rl(sp + 8), rl(sp + 12));
        }
        if (mode == 5 || mode == 7)         /* a basepage alone */
            return g68_pexec_load(mode, NULL, rl(sp + 8), rl(sp + 12));
        if (mode == 4 || mode == 6) {       /* go: the basepage (Pexec 3's, 5's, 7's) at 8(sp), run here */
            uint32_t bp = rl(sp + 8), parent_dta = dta;
            if (!bp)
                return (uint32_t)-36;       /* EACCDN */
            dta = bp + 0x80;                /* the child's DTA its own, the parent's again after */
            uint32_t code = g68_pexec_go(mode, bp);
            dta = parent_dta;
            return code;
        }
        if (mode != 0)
            return (uint32_t)-32;           /* EINVFN */
        name_of(rl(sp + 4), n1, sizeof(n1));
        uint32_t t = rl(sp + 8);
        char tail[130];
        int len = t ? rb(t) : 0;
        if (len > 125)
            len = 125;
        tail[0] = (char)len;
        for (int i = 0; i < len; i++)
            tail[1 + i] = (char)rb(t + 1 + i);
        tail[1 + len] = 0;
        if (!strncmp(n1, AROOT "/", sizeof(AROOT))) {
            /* X15c (D32): a program on A: -- /Media/A, where nothing is run -- given to GEM68 itself, its path
             * GEM68's first argument (as binfmt_misc gives one from C:) */
            char t2[400];
            snprintf(t2, sizeof(t2), " %s%s%s", n1, len ? " " : "", tail + 1);
            size_t l2 = strlen(t2);
            char *tl = malloc(l2 + 3);
            if (!tl)
                return (uint32_t)-39;       /* ENSMEM */
            if (l2 <= 125)
                tl[0] = (char)l2, memcpy(tl + 1, t2, l2 + 1);
            else
                tl[0] = (char)0xFF, memcpy(tl + 1, t2 + 1, l2);    /* (MagiC's long line: ARGV=) */
            r = Pexec(0, "/System/GEM/libexec/GEM68.PRG", tl, NULL);
            free(tl);
            return ans(r);
        }
        if (G.connected)                    /* (the child's Console window gets its keys: the screen let go) */
            g68_locks_release();
        r = Pexec(0, n1, tail, NULL);       /* an Atari program GEM68 again, in a process of its own */
        if (G.connected)
            g68_locks_retake();
        return ans(r);
    }
    case 0x4E: {                            /* Fsfirst(pattern, attr) */
        name_of(rl(sp + 2), n1, sizeof(n1));
        Fsetdta(&native_dta);
        if (!dta)
            dta = G.basepage + 0x80;
        r = Fsfirst(n1, rw(sp + 6));
        if (r >= 0)
            dta_out();
        return ans(r);
    }
    case 0x4F:                              /* Fsnext */
        Fsetdta(&native_dta);
        r = Fsnext();
        if (r >= 0)
            dta_out();
        return ans(r);
    case 0x56:                              /* Frename(0, old, new) */
        name_of(rl(sp + 4), n1, sizeof(n1));
        name_of(rl(sp + 8), n2, sizeof(n2));
        r = Frename(0, n1, n2);
        if (r >= 0)
            runnable(n2);
        return ans(r);
    case 0x57: {                            /* Fdatime(timeptr, handle, set): time, date words */
        uint32_t p = rl(sp + 2);
        unsigned short td[2] = { rw(p), rw(p + 2) };
        r = Fdatime(td, (int16_t)rw(sp + 6), rw(sp + 8));
        if (r < 0)
            return ans(r);
        if (!rw(sp + 8))
            ww(p, td[0]), ww(p + 2, td[1]);
        return 0;
    }
    default: {                              /* FreeMiNT's and the rest (mint68.c) */
        int done;
        uint32_t x = mint68(sp, &done);
        return done ? x : (uint32_t)-32;    /* EINVFN */
    }
    }
}
