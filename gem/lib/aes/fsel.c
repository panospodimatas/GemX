/* GemX -- AES.SLB's file selectors: fsel_input, fsel_exinput (G5g1) and
 * MagiC's fslx_* (G5g3), design.md D50.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A dialog the AES builds itself: its title, the directory with its mask
 * (the folder /tmp/G5 and the mask *.PRG, GEM's way) and the selection, both edited; the folders
 * (a '\' after each) and the files the mask takes, in nine lines, sorted
 * (the folders first), moved through by the arrows, the track and the
 * slider; the parent folder's box; OK and Cancel.  A folder clicked is
 * gone into, a file clicked is the selection (twice: OK); a directory
 * typed in and OK lists it.  Long names, UTF-8, as the DOS gives them
 * (opendir).  It gives back the directory with the mask, the selection,
 * and 1 OK or 0 Cancel.
 *
 * fsel_* run it by form_do, as an alert is.  MagiC's fslx_* add: its
 * patterns (the first the mask), a sort by name, date, size, type or
 * none, the program's filter of files, more than one file chosen
 * (GETMULTI: a click marks or unmarks one; fslx_getnxtfile gives each),
 * and a window of its own (fslx_open, fslx_evnt: a window dialog, wdlg.c,
 * in the program's loop) beside fslx_do's form_do.  One at a time.
 *
 * Since the NetBSD edition (N6f): paths are the system's, '/' between folders, no drive
 * letters ("/home/name/" and a mask "*.TXT"); a folder in the list has a '/' after it;
 * with no path the current folder's.
 */
#include <ctype.h>
#include <stdio.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <aes.h>
#include "aes_int.h"
#include "objacc.h"

#define LINES           9                   /* names shown at once */
#define DIRW            38                  /* the directory field's characters */
#define SELW            30                  /* the selection field's */
#define MAXNAMES        512
#define SEP             '/'                 /* the folders' separator (the bare-metal edition's '\\') */

enum {
    FS_BOX, FS_TITLE, FS_DIRL, FS_DIR, FS_SELL, FS_SEL, FS_PARENT, FS_LIST,
    FS_N0, FS_NLAST = FS_N0 + LINES - 1,
    FS_UP, FS_TRACK, FS_THUMB, FS_DOWN, FS_OK, FS_CANCEL, FS_COUNT
};

static OBJECT t[FS_COUNT];
static TEDINFO tdir, tsel;
static char vdir[DIRW + 1], mdir[DIRW + 1], ldir[DIRW + 1];  /* text, template, validation */
static char vsel[SELW + 1], msel[SELW + 1], lsel[SELW + 1];
static char line[LINES][80];
static char title[80];
static char **names;                        /* each "name" or "name\" for a folder */
static char *marked;                        /* GETMULTI: each name's mark */
static int nnames, top, chosen = -1;
static char mask[64];
static char cur[200];                       /* the directory with its mask, as listed */
static int sortmode = SORTBYNAME, multi, ok;
static XFSL_FILTER filter;
static DIALOG *wd;                          /* fslx_open's window dialog; NULL: form_do's */
static int nextpick;                        /* fslx_getnxtfile's place */
static short fslx_flags;

/* ---- the names ---------------------------------------------------------------------- */

/* GEM's wildcards, without case: '*' any run, '?' one character */
static int match(const char *m, const char *s)
{
    for (; *m; m++, s++) {
        if (*m == '*') {
            for (const char *k = s; ; k++) {
                if (match(m + 1, k))
                    return 1;
                if (!*k)
                    return 0;
            }
        }
        if (!*s || (*m != '?' && toupper((unsigned char)*m) != toupper((unsigned char)*s)))
            return 0;
    }
    return !*s;
}

static int is_folder(const char *s)
{
    return s[strlen(s) - 1] == SEP;
}

static int by_name(const void *a, const void *b)
{
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    int dx = is_folder(x), dy = is_folder(y);
    if (dx != dy)
        return dy - dx;                     /* the folders first */
    return strcasecmp(x, y);
}

static int by_type(const void *a, const void *b)
{
    const char *x = *(char *const *)a, *y = *(char *const *)b;
    int dx = is_folder(x), dy = is_folder(y);
    if (dx != dy)
        return dy - dx;
    const char *ex = strrchr(x, '.'), *ey = strrchr(y, '.');
    int c = strcasecmp(ex ? ex : "", ey ? ey : "");
    return c ? c : strcasecmp(x, y);
}

/* by size or date: each name's key, the folders first */
struct keyed {
    char *name;
    long long key;
};

static int by_key(const void *a, const void *b)
{
    const struct keyed *x = a, *y = b;
    int dx = is_folder(x->name), dy = is_folder(y->name);
    if (dx != dy)
        return dy - dx;
    if (x->key != y->key)
        return x->key < y->key ? -1 : 1;
    return strcasecmp(x->name, y->name);
}

static void forget(void)
{
    for (int k = 0; k < nnames; k++)
        free(names[k]);
    nnames = 0;
    free(marked);
    marked = NULL;
}

/* the directory part of a path with its mask: "/tmp/G5/" of "/tmp/G5/" + "*.PRG" */
static size_t dir_len(const char *path)
{
    size_t n = strlen(path);
    while (n && path[n - 1] != SEP)
        n--;
    return n;
}

static void sort_names(const char *dir)
{
    if (sortmode == SORTBYNONE)
        return;
    if (sortmode != SORTBYSIZE && sortmode != SORTBYDATE) {
        qsort(names, (size_t)nnames, sizeof(*names), sortmode == SORTBYTYPE ? by_type : by_name);
        return;
    }
    struct keyed *k = malloc((size_t)nnames * sizeof(*k));
    if (!k) {
        qsort(names, (size_t)nnames, sizeof(*names), by_name);
        return;
    }
    for (int i = 0; i < nnames; i++) {
        char p[300];
        struct stat st;
        snprintf(p, sizeof(p), "%s%s", dir, names[i]);
        k[i].name = names[i];
        k[i].key = 0;
        if (!is_folder(names[i]) && stat(p, &st) == 0)
            k[i].key = sortmode == SORTBYSIZE ? (long long)st.st_size : (long long)st.st_mtime;
    }
    qsort(k, (size_t)nnames, sizeof(*k), by_key);
    for (int i = 0; i < nnames; i++)
        names[i] = k[i].name;
    free(k);
}

static void read_dir(const char *path)
{
    forget();
    if (!names)
        names = calloc(MAXNAMES, sizeof(*names));
    size_t n = dir_len(path);
    char dir[200];
    if (n >= sizeof(dir))
        n = sizeof(dir) - 1;
    memcpy(dir, path, n);
    dir[n] = 0;
    strncpy(mask, path + n, sizeof(mask) - 1);
    mask[sizeof(mask) - 1] = 0;
    if (!mask[0])
        strcpy(mask, "*.*");
    DIR *d = opendir(n ? dir : ".");
    struct dirent *e;
    while (d && names && (e = readdir(d)) && nnames < MAXNAMES) {
        int folder = e->d_type == DT_DIR;
        if (folder ? !strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")
                   : !match(!strcmp(mask, "*.*") ? "*" : mask, e->d_name))
            continue;
        if (!folder && filter && !filter(dir, e->d_name, NULL))
            continue;                       /* the program's filter: 0 hides it */
        size_t l = strlen(e->d_name);
        char *s = malloc(l + 2);
        if (!s)
            break;
        memcpy(s, e->d_name, l);
        s[l] = folder ? SEP : 0;
        s[l + 1] = 0;
        names[nnames++] = s;
    }
    if (d)
        closedir(d);
    sort_names(dir);
    marked = calloc((size_t)(nnames ? nnames : 1), 1);
    top = 0;
    chosen = -1;
}

/* ---- the dialog ---------------------------------------------------------------------- */

static void ted(TEDINFO *te, char *text, char *tmpl, char *valid, int w)
{
    memset(tmpl, '_', (size_t)w);
    tmpl[w] = 0;
    memset(valid, 'X', (size_t)w);
    valid[w] = 0;
    *te = (TEDINFO){ text, tmpl, valid, IBM, 0, TE_LEFT, 0x1180, 0, 0, (short)(w + 1), (short)(w + 1) };
}

static void show_lines(void)
{
    for (int k = 0; k < LINES; k++) {
        int i = top + k;
        snprintf(line[k], sizeof(line[k]), " %s", i < nnames ? names[i] : "");
        unsigned st = ob_state(t, (short)(FS_N0 + k)) & ~(unsigned)OS_SELECTED;
        int on = i < nnames && (multi ? marked && marked[i] : i == chosen);
        set_state(t, (short)(FS_N0 + k), on ? st | OS_SELECTED : st);
    }
    /* the slider: its size and place in the track */
    GRECT tr;
    ob_rect(t, FS_TRACK, &tr);
    int h = nnames > LINES ? tr.g_h * LINES / nnames : tr.g_h;
    if (h < 8)
        h = 8;
    int room = tr.g_h - h, most = nnames - LINES;
    t[FS_THUMB].ob_height = (short)h;
    t[FS_THUMB].ob_y = (short)(most > 0 ? room * top / most : 0);
}

static void draw(short obj)
{
    short x, y;
    GRECT r;
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    GRECT a = { (short)(x - 1), (short)(y - 1), (short)(r.g_w + 2), (short)(r.g_h + 2) };
    if (wd)
        aes_wdlg_redraw(wd, &a, FS_BOX, MAX_DEPTH);
    else
        aes_objc_draw(t, FS_BOX, MAX_DEPTH, a.g_x, a.g_y, a.g_w, a.g_h);
}

static void build(void)
{
    const int cw = 8, ch = 16, W = 46 * cw, listw = 40 * cw;
    int y = ch / 2;
    t[FS_BOX] = (OBJECT){ -1, FS_TITLE, FS_CANCEL, G_BOX, 0, (unsigned short)(wd ? 0 : OS_OUTLINED),
                          { .index = (1L << 16) | 0x1100 }, 0, 0, (short)W, 0 };
    t[FS_TITLE] = (OBJECT){ FS_DIRL, -1, -1, G_STRING, 0, 0, { .free_string = title }, (short)(2 * cw), (short)y,
                            (short)(W - 4 * cw), (short)ch };
    y += ch + ch / 2;
    t[FS_DIRL] = (OBJECT){ FS_DIR, -1, -1, G_STRING, 0, 0, { .free_string = A_("Directory:") }, (short)(2 * cw),
                           (short)y, (short)(12 * cw), (short)ch };
    y += ch;
    t[FS_DIR] = (OBJECT){ FS_SELL, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &tdir }, (short)(2 * cw), (short)y,
                          (short)(DIRW * cw), (short)ch };
    y += ch + ch / 2;
    t[FS_SELL] = (OBJECT){ FS_SEL, -1, -1, G_STRING, 0, 0, { .free_string = A_("Selection:") }, (short)(2 * cw),
                           (short)y, (short)(12 * cw), (short)ch };
    y += ch;
    t[FS_SEL] = (OBJECT){ FS_PARENT, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &tsel }, (short)(2 * cw),
                          (short)y, (short)(SELW * cw), (short)ch };
    y += ch + ch / 2;
    int ly = y;
    t[FS_PARENT] = (OBJECT){ FS_LIST, -1, -1, G_BOXCHAR | (OT_X_PARENT << 8), OF_TOUCHEXIT, 0, { .index = (0x04L << 24) | (1L << 16) | 0x1180 },
                             (short)(2 * cw), (short)ly, (short)(2 * cw), (short)ch };
    t[FS_LIST] = (OBJECT){ FS_UP, FS_N0, FS_NLAST, G_BOX, 0, 0, { .index = (1L << 16) | 0x1170 }, (short)(4 * cw),
                           (short)ly, (short)listw, (short)(LINES * ch) };
    for (int k = 0; k < LINES; k++)
        t[FS_N0 + k] = (OBJECT){ (short)(k + 1 < LINES ? FS_N0 + k + 1 : FS_LIST), -1, -1, G_STRING, OF_TOUCHEXIT, 0,
                                 { .free_string = line[k] }, 0, (short)(k * ch), (short)listw, (short)ch };
    int ax = 4 * cw + listw;
    t[FS_UP] = (OBJECT){ FS_TRACK, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = (0x01L << 24) | (1L << 16) | 0x1180 },
                         (short)ax, (short)ly, (short)(2 * cw), (short)ch };
    t[FS_TRACK] = (OBJECT){ FS_DOWN, FS_THUMB, FS_THUMB, G_BOX, OF_TOUCHEXIT, 0, { .index = (1L << 16) | 0x1111 },
                            (short)ax, (short)(ly + ch), (short)(2 * cw), (short)((LINES - 2) * ch) };
    t[FS_THUMB] = (OBJECT){ FS_TRACK, -1, -1, G_BOX, OF_TOUCHEXIT | OF_FL3DACT, 0, { .index = (1L << 16) | 0x1170 }, 0, 0,
                            (short)(2 * cw), (short)ch };
    t[FS_DOWN] = (OBJECT){ FS_OK, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = (0x02L << 24) | (1L << 16) | 0x1180 },
                           (short)ax, (short)(ly + (LINES - 1) * ch), (short)(2 * cw), (short)ch };
    y = ly + LINES * ch + ch;
    t[FS_OK] = (OBJECT){ FS_CANCEL, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT, 0,
                         { .free_string = A_("OK") }, (short)(W - 22 * cw), (short)y, (short)(9 * cw), (short)ch };
    t[FS_CANCEL] = (OBJECT){ FS_BOX, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, 0,
                             { .free_string = A_("Cancel") }, (short)(W - 11 * cw), (short)y, (short)(9 * cw), (short)ch };
    t[FS_BOX].ob_height = (short)(y + ch + ch);
    ted(&tdir, vdir, mdir, ldir, DIRW);
    ted(&tsel, vsel, msel, lsel, SELW);
}

/* GemX: a drive's view (ot_fsel_drive, GEM68's C:, D31): its folder's paths shown as LETTER:\..., names typed so
 * understood, the parent button stopping at its root; "" none, the system's own paths */
static char droot[200];                     /* the drive's folder, no / at its end */
static char dletter = 'C';

short ot_fsel_drive(const char *root, char letter)
{
    snprintf(droot, sizeof(droot), "%s", root ? root : "");
    size_t n = strlen(droot);
    while (n > 1 && droot[n - 1] == SEP)
        droot[--n] = 0;
    dletter = letter ? letter : 'C';
    return 1;
}

/* a path as the field shows it: the drive's "C:\A\*.C", or as it is */
static void shown(const char *path, char *out, size_t n)
{
    size_t l = strlen(droot);
    if (!l || strncmp(path, droot, l) || (path[l] != SEP && path[l])) {
        snprintf(out, n, "%s", path);
        return;
    }
    snprintf(out, n, "%c:%s", dletter, path[l] ? path + l : "\\");
    for (char *c = out + 2; *c; c++)
        if (*c == SEP)
            *c = '\\';
}

/* a path typed in the drive's way ("C:\A\*.C", "\A\*.C") as its folder's: never above the root */
static void unshown(const char *in, char *out, size_t n)
{
    if (!droot[0]) {
        snprintf(out, n, "%s", in);
        return;
    }
    const char *p = in;
    if (((p[0] | 32) >= 'a' && (p[0] | 32) <= 'z') && p[1] == ':')
        p += 2;
    char t[200], *seg[32];
    int k = 0;
    snprintf(t, sizeof(t), "%s", p);
    for (char *c = t; *c; c++)
        if (*c == '\\')
            *c = SEP;
    for (char *w = strtok(t, "/"); w && k < 32; w = strtok(NULL, "/")) {
        if (!strcmp(w, "."))
            continue;
        if (!strcmp(w, "..")) {
            if (k)
                k--;
            continue;
        }
        seg[k++] = w;
    }
    snprintf(out, n, "%s", droot);
    for (int i = 0; i < k; i++)
        snprintf(out + strlen(out), n - strlen(out), "/%s", seg[i]);
    if (!k)
        snprintf(out + strlen(out), n - strlen(out), "/*.*");
}

/* the path's text into the field, its end if it is too long */
static void put_dir(const char *path)
{
    char v[200];
    shown(path, v, sizeof(v));
    size_t n = strlen(v);
    strncpy(vdir, n > DIRW ? v + n - DIRW : v, DIRW);
    vdir[DIRW] = 0;
}

/* cur from a path given ("" the current directory, every file) */
static void start_at(const char *path, const char *pattern)
{
    if (!path || !path[0]) {
        if (!getcwd(cur, sizeof(cur) - 70))
            strcpy(cur, "/");
        size_t n = strlen(cur);
        if (n && cur[n - 1] != SEP)
            cur[n++] = SEP;
        cur[n] = 0;
    } else {
        strncpy(cur, path, sizeof(cur) - 70);
        cur[sizeof(cur) - 70] = 0;
    }
    /* a pattern of fslx's for a path given without a mask */
    size_t d = dir_len(cur);
    if (!cur[d])
        strcat(cur, pattern && pattern[0] ? pattern : "*.*");
}

static void begin(const char *label, const char *file)
{
    snprintf(title, sizeof(title), "%s", label && label[0] ? label : A_("Select a file"));
    build();
    strncpy(vsel, file ? file : "", SELW);
    vsel[SELW] = 0;
    put_dir(cur);
    read_dir(cur);
    show_lines();
    ok = 0;
}

/* an object the dialog gave back: 1 it ends (ok set) */
static int act(short r)
{
    int twice = (r & 0x8000) != 0;
    r &= 0x7FFF;
    if (r == FS_CANCEL) {
        ok = 0;
        return 1;
    }
    if (r == FS_OK) {
        set_state(t, FS_OK, ob_state(t, FS_OK) & ~(unsigned)OS_SELECTED);
        char v[200];
        shown(cur, v, sizeof(v));
        if (strncmp(vdir, v + (strlen(v) > DIRW ? strlen(v) - DIRW : 0), DIRW)) {
            unshown(vdir, cur, sizeof(cur) - 1);    /* a directory typed in: listed */
            read_dir(cur);
            show_lines();
            draw(FS_OK);
            draw(FS_LIST);
            draw(FS_TRACK);
            return 0;
        }
        ok = 1;
        return 1;
    }
    int moved = 0;
    if (r >= FS_N0 && r <= FS_NLAST) {
        int i = top + r - FS_N0;
        if (i >= nnames)
            return 0;
        size_t l = strlen(names[i]);
        if (is_folder(names[i])) {          /* a folder: into it */
            size_t d = dir_len(cur);
            char next[200];
            if (d + l + strlen(mask) + 1 > sizeof(next))
                return 0;
            memcpy(next, cur, d);
            strcpy(next + d, names[i]);
            strcat(next, mask);
            strcpy(cur, next);
            put_dir(cur);
            read_dir(cur);
            draw(FS_DIR);
        } else {                            /* a file: the selection (GETMULTI: marked) */
            chosen = i;
            if (multi && marked)
                marked[i] = !marked[i];
            strncpy(vsel, names[i], SELW);
            vsel[SELW] = 0;
            draw(FS_SEL);
            if (twice) {
                ok = 1;
                return 1;
            }
        }
        moved = 1;
    } else if (r == FS_PARENT) {
        size_t d = dir_len(cur);
        if (droot[0] && d <= strlen(droot) + 1)
            d = 0;                              /* (a drive's root: no further) */
        if (d >= 2 && cur[d - 1] == SEP) {
            size_t p = d - 1;
            while (p && cur[p - 1] != SEP)
                p--;
            if (p) {
                char next[200];
                memcpy(next, cur, p);
                strcpy(next + p, mask);
                strcpy(cur, next);
                put_dir(cur);
                read_dir(cur);
                draw(FS_DIR);
                moved = 1;
            }
        }
    } else if (r == FS_UP || r == FS_DOWN || r == FS_TRACK || r == FS_THUMB) {
        int most = nnames > LINES ? nnames - LINES : 0, was = top;
        if (r == FS_UP)
            top = top > 0 ? top - 1 : 0;
        else if (r == FS_DOWN)
            top = top < most ? top + 1 : most;
        else if (r == FS_THUMB)
            top = most * aes_graf_slidebox(t, FS_TRACK, FS_THUMB, 1) / 1000;
        else {
            short mx, my, mb, ks, tx, ty;
            graf_mkstate(&mx, &my, &mb, &ks);
            aes_objc_offset(t, FS_THUMB, &tx, &ty);
            top = my < ty ? (top > LINES ? top - LINES : 0) : (top + LINES < most ? top + LINES : most);
        }
        moved = top != was;
    }
    if (moved) {
        show_lines();
        draw(FS_LIST);
        draw(FS_TRACK);
    }
    return 0;
}

/* the dialog by form_do, centred, what is under it kept */
static void run_modal(void)
{
    short x, y, w, h;
    aes_form_center(t, &x, &y, &w, &h);
    aes_form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    aes_objc_draw(t, ROOT, MAX_DEPTH, (short)(x - 3), (short)(y - 3), (short)(w + 6), (short)(h + 6));
    while (!act(aes_form_do(t, FS_SEL)))
        ;
    aes_form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
}

short aes_fsel_exinput(char *path, char *file, short *button, const char *label)
{
    wd = NULL, multi = 0, filter = NULL, sortmode = SORTBYNAME;
    start_at(path, NULL);
    begin(label, file);
    run_modal();
    if (ok) {
        strcpy(path, cur);
        if (file)
            strcpy(file, vsel);
    }
    forget();
    *button = (short)ok;
    return 1;
}

short aes_fsel_input(char *path, char *file, short *button)
{
    return aes_fsel_exinput(path, file, button, NULL);
}

/* ---- fslx_* (MagiC) --------------------------------------------------------------------- */

static char *out_path, *out_name;
static short out_pathlen, out_namelen;
static const char *patterns_given;
static int fslx_open_now;

/* the marked files' count (GETMULTI), or one: the selection's */
static short count_files(void)
{
    short n = 0;
    for (int i = 0; multi && marked && i < nnames; i++)
        n += marked[i] != 0;
    return n ? n : (short)(vsel[0] != 0);
}

static void give_back(short *button, short *nfiles, short *sort_mode, char **pattern)
{
    if (ok && out_path) {
        strncpy(out_path, cur, (size_t)(out_pathlen > 0 ? out_pathlen : 1) - 1);
        out_path[(out_pathlen > 0 ? out_pathlen : 1) - 1] = 0;
    }
    if (ok && out_name) {
        strncpy(out_name, vsel, (size_t)(out_namelen > 0 ? out_namelen : 1) - 1);
        out_name[(out_namelen > 0 ? out_namelen : 1) - 1] = 0;
    }
    if (button)
        *button = (short)ok;
    if (nfiles)
        *nfiles = ok ? count_files() : 0;
    if (sort_mode)
        *sort_mode = (short)sortmode;
    if (pattern)
        *pattern = (char *)patterns_given;
    nextpick = 0;
}

static void fslx_setup(const char *title_, char *path, short pathlen, char *fname, short fnamelen,
                       const char *patterns, XFSL_FILTER filt, short sort_mode, short flags)
{
    out_path = path, out_pathlen = pathlen, out_name = fname, out_namelen = fnamelen;
    patterns_given = patterns;
    filter = filt;
    sortmode = sort_mode >= SORTBYNAME && sort_mode <= SORTBYNONE ? sort_mode : SORTBYNAME;
    multi = (flags & GETMULTI) != 0;
    start_at(path, patterns && patterns[0] ? patterns : NULL);
    begin(title_, fname);
}

void *aes_fslx_do(const char *title_, char *path, short pathlen, char *fname, short fnamelen, const char *patterns,
                  XFSL_FILTER filt, char *paths, short *sort_mode, short flags, short *button, short *nfiles,
                  char **pattern)
{
    (void)paths;
    if (fslx_open_now)
        return NULL;
    wd = NULL;
    fslx_setup(title_, path, pathlen, fname, fnamelen, patterns, filt, sort_mode ? *sort_mode : SORTBYNAME, flags);
    run_modal();
    give_back(button, nfiles, sort_mode, pattern);
    fslx_open_now = 1;                      /* until fslx_close: fslx_getnxtfile's names */
    return &fslx_open_now;
}

static short fslx_handler(DIALOG *d, EVNT *ev, short obj, short clicks, void *data)
{
    (void)d, (void)ev, (void)data;
    if (obj == HNDL_CLSD) {
        ok = 0;
        return 0;
    }
    if (obj < 0)
        return 1;
    return act((short)(obj | (clicks > 1 ? 0x8000 : 0))) ? 0 : 1;
}

void *aes_fslx_open(const char *title_, short x, short y, short *handle, char *path, short pathlen, char *fname,
                    short fnamelen, const char *patterns, XFSL_FILTER filt, char *paths, short sort_mode,
                    short flags)
{
    (void)paths;
    if (fslx_open_now)
        return NULL;
    wd = aes_wdlg_create(fslx_handler, t, NULL, 0, NULL, 0);
    if (!wd)
        return NULL;
    fslx_setup(title_, path, pathlen, fname, fnamelen, patterns, filt, sort_mode, flags);
    short h = aes_wdlg_open(wd, title, NAME | MOVER | CLOSER, x, y, 0, NULL);
    if (handle)
        *handle = h;
    aes_wdlg_set(0, wd, FS_SEL, NULL);
    fslx_open_now = 1;
    return &fslx_open_now;
}

/* the window's events: 0 once OK or Cancel ended it (its answers out) */
short aes_fslx_evnt(void *fsd, EVNT *ev, char *path, char *fname, short *button, short *nfiles, short *sort_mode,
                    char **pattern)
{
    if (fsd != &fslx_open_now || !wd)
        return 0;
    if (aes_wdlg_evnt(wd, ev))
        return 1;
    if (path)
        out_path = path;
    if (fname)
        out_name = fname;
    give_back(button, nfiles, sort_mode, pattern);
    return 0;
}

short aes_fslx_close(void *fsd)
{
    if (fsd != &fslx_open_now)
        return 0;
    if (wd) {
        aes_wdlg_close(wd, NULL, NULL);
        aes_wdlg_delete(wd);
        wd = NULL;
    }
    forget();
    fslx_open_now = 0;
    return 1;
}

/* GETMULTI: the next marked file's name; 0 none left */
short aes_fslx_getnxtfile(void *fsd, char *fname)
{
    if (fsd != &fslx_open_now || !marked)
        return 0;
    for (; nextpick < nnames; nextpick++)
        if (marked[nextpick]) {
            strcpy(fname, names[nextpick++]);
            return 1;
        }
    return 0;
}

short aes_fslx_set_flags(short flags, short *oldval)
{
    if (oldval)
        *oldval = fslx_flags;
    fslx_flags = flags;
    return 1;
}
