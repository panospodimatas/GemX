/* GemX -- the Desktop: folder windows, selecting and opening, dragging (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"

void topped(short h)
{
    int k = 0;
    while (k < norder && order[k] != h)
        k++;
    if (k == norder) {
        if (norder == MAXWIN)
            return;
        norder++;
    }
    for (; k > 0; k--)
        order[k] = order[k - 1];
    order[0] = h;
}

static void forget(short h)
{
    int k = 0;
    while (k < norder && order[k] != h)
        k++;
    for (; k + 1 < norder; k++)
        order[k] = order[k + 1];
    if (k < norder)
        norder--;
}

/* the folders first, then View's sort: by name, date (the newest first), size (the biggest first) or type */
static int by_order(const void *a, const void *b)
{
    const struct item *x = a, *y = b;
    if (x->folder != y->folder)
        return x->folder ? -1 : 1;
    int r = 0;
    if (sort_key == SORT_DATE)
        r = x->mtime < y->mtime ? 1 : x->mtime > y->mtime ? -1 : 0;
    else if (sort_key == SORT_SIZE)
        r = x->size < y->size ? 1 : x->size > y->size ? -1 : 0;
    else if (sort_key == SORT_TYPE)
        r = strcasecmp(ext_of(x->name), ext_of(y->name));
    return r ? r : strcasecmp(x->name, y->name);
}

void fw_layout(struct fwin *w)
{
    GRECT wk;
    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    /* Size to fit: as many columns as the window has room for; else as many as the work area's (the Desktop's) */
    w->cols = view_text ? 1 : ((prefs.fit ? wk.g_w : work.g_w) - 8) / CELL_W;
    if (w->cols < 1)
        w->cols = 1;
    w->rows = (w->n + w->cols - 1) / w->cols;
    int shown = wk.g_h / wcell_h();
    if (shown < 1)
        shown = 1;
    if (w->top > w->rows - shown)
        w->top = w->rows - shown;
    if (w->top < 0)
        w->top = 0;
    for (int k = 0; k < w->n; k++) {
        w->it[k].x = (short)(4 + (k % w->cols) * CELL_W);
        w->it[k].y = (short)(4 + (k / w->cols) * wcell_h());
        if (view_text)
            w->it[k].x = 4;
    }
    int size = w->rows > shown ? (int)(1000L * shown / w->rows) : 1000;
    int pos = w->rows > shown ? (int)(1000L * w->top / (w->rows - shown)) : 0;
    wind_set(w->h, WF_VSLSIZE, (short)size, 0, 0, 0);
    wind_set(w->h, WF_VSLIDE, (short)pos, 0, 0, 0);
}

void note_win(struct fwin *w)
{
    if (!T || !w)
        return;
    T->window = w->h;
    GRECT r;
    wind_get(w->h, WF_CURRXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    put_rect(&T->win_cur, r);
    wind_get(w->h, WF_WORKXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
    put_rect(&T->win_work, r);
    join(T->path, sizeof(T->path), w->path, "", "");
    T->nitems = w->n;
    for (int k = 0; k < w->n && k < DESK_ITEMS; k++) {
        T->item[k].r = view_text ? (struct desk_rect){ (short)(r.g_x + w->it[k].x),
                                                       (short)(r.g_y + w->it[k].y - w->top * ROW_H),
                                                       (short)(r.g_w - 8), ROW_H }
                                 : (struct desk_rect){ (short)(r.g_x + w->it[k].x + ICON_X),
                                                       (short)(r.g_y + w->it[k].y + ICON_Y - w->top * CELL_H), 32, 32 };
        T->item[k].kind = w->it[k].kind;
        T->item[k].sel = w->it[k].sel;
        join(T->item[k].name, sizeof(T->item[k].name), w->it[k].name, "", "");
    }
}

void fw_load(struct fwin *w, const char *path)
{
    join(w->path, sizeof(w->path), path, "", "");
    w->n = 0;
    w->top = 0;
    if (!w->it)
        w->it = malloc(MAXITEMS * sizeof(struct item));
    char dir[PBUF];
    join(dir, sizeof(dir), path, "", "");
    size_t l = strlen(dir);
    if (l > 1 && dir[l - 1] == '/')
        dir[l - 1] = 0;                             /* opendir's: no trailing \ but a root's */
    /* GemX (D26): the system's disk shows the four root names alone, Linux's folders hidden; Applications is
     * one folder (an overlay: the system's bundles and those installed), AI_APPS itself -- a second folder
     * only were AI_APPS elsewhere */
    int top = !strcmp(dir, "/"), apps = strcmp(AI_APPS, "/Applications") && !strcmp(dir, "/Applications");
    for (int pass = 0; pass < (apps ? 2 : 1); pass++) {
        const char *from = pass ? AI_APPS : dir;
        char base[PBUF];
        join(base, sizeof(base), pass ? AI_APPS "/" : path, "", "");
        DIR *d = w->it ? opendir(from) : NULL;
        struct dirent *e;
        while (d && (e = readdir(d)) && w->n < MAXITEMS) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
                continue;
            if (top && strcmp(e->d_name, "Applications") && strcmp(e->d_name, "home") &&
                strcmp(e->d_name, "Media") && strcmp(e->d_name, "System"))
                continue;
            if (e->d_type != DT_DIR && w->mask[0] && !wild(w->mask, e->d_name))
                continue;                           /* not the mask's (C9b5d) */
            item_from(&w->it[w->n++], base, e->d_name, e->d_type == DT_DIR);
        }
        if (d)
            closedir(d);
    }
    if (!prefs.nosort)                              /* No sort: the folder's own order (C9b5d) */
        qsort(w->it, (size_t)w->n, sizeof(struct item), by_order);
    if (w->mask[0] && strcmp(w->mask, "*") && strcmp(w->mask, "*.*"))
        join(w->title, sizeof(w->title), " ", w->path, w->mask);           /* the Desktop's: the folder and its mask, *.PRG */
    else
        join(w->title, sizeof(w->title), " ", w->path, " ");
    snprintf(w->info, sizeof(w->info), ngettext(" %d item", " %d items", (unsigned long)w->n), w->n);
    wind_set_str(w->h, WF_NAME, w->title);
    wind_set_str(w->h, WF_INFO, w->info);
    fw_layout(w);
}

/* a row of the text view: the name, the size at the right, the date -- each an object of the AES's, so that the
 * theme's colours and the selection are the icons' (View, Show as Text) */
static void draw_row(const struct item *it, short x, short y, short width, GRECT c)
{
    char name[NAME_MAX + 4], size[32] = "", date[32] = "";
    snprintf(name, sizeof(name), " %s%s", it->label[0] ? it->label : it->name, it->folder && !it->bundle ? "/" : "");
    if (!it->folder)
        snprintf(size, sizeof(size), "%llu ", it->size);
    time_t t = (time_t)it->mtime;
    struct tm *tm = localtime(&t);
    if (tm && it->mtime)
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M", tm);
    short wsize = 96, wdate = 130, wname = (short)(width - wsize - wdate);
    if (wname < 90) {                                   /* narrow: the name alone */
        wname = width;
        wsize = wdate = 0;
    }
    unsigned short st = it->sel ? OS_SELECTED : 0;
    TEDINFO te[3] = {
        { name, (char *)"", (char *)"", 3, 0, 0, 0x1100, 0, 0, (short)(strlen(name) + 1), 1 },
        { size, (char *)"", (char *)"", 3, 0, 1, 0x1100, 0, 0, (short)(strlen(size) + 1), 1 },
        { date, (char *)"", (char *)"", 3, 0, 0, 0x1100, 0, 0, (short)(strlen(date) + 1), 1 },
    };
    short xs[3] = { x, (short)(x + wname), (short)(x + wname + wsize) }, ws[3] = { wname, wsize, wdate };
    for (int k = 0; k < 3; k++) {
        if (!ws[k])
            continue;
        OBJECT o = { -1, -1, -1, G_TEXT, OF_LASTOB, st, { .tedinfo = &te[k] }, xs[k], y, ws[k], ROW_H };
        objc_draw(&o, 0, 0, c.g_x, c.g_y, c.g_w, c.g_h);
    }
}

void fw_redraw(struct fwin *w, GRECT c)
{
    GRECT v, a, wk;
    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(w->h, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    while (v.g_w && v.g_h) {
        if (isect(v, c, &a) && isect(a, wk, &a)) {
            clip(a);
            box_fill(a, LOOK_PEN(TC_WINDOW), FIS_SOLID, 0);
            for (int k = 0; k < w->n; k++) {
                short x = (short)(wk.g_x + w->it[k].x), y = (short)(wk.g_y + w->it[k].y - w->top * wcell_h());
                GRECT b, cl = view_text ? (GRECT){ x, y, (short)(wk.g_w - 8), ROW_H } : cell(x, y);
                if (isect(a, cl, &b)) {
                    if (view_text)
                        draw_row(&w->it[k], x, y, (short)(wk.g_w - 8), b);
                    else
                        draw_icon(&w->it[k], x, y, b, 0);
                }
            }
        }
        wind_get(w->h, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
    vs_clip(vh, 0, (short[4]){ 0 });
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

void fw_redraw_all(struct fwin *w)
{
    GRECT wk;
    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    fw_redraw(w, wk);
}

static GRECT item_box(const struct fwin *w, GRECT wk, int k);

/* the gates' view of a window: where each item is on the screen (C9b5d2) */
void log_items(struct fwin *w)
{
    if (!T || !w || !w->h)
        return;
    GRECT wk;
    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    for (int k = 0; k < w->n; k++) {
        GRECT b = item_box(w, wk, k);
        if (b.g_y >= wk.g_y && b.g_y + b.g_h <= wk.g_y + wk.g_h)
            printf("DESKTOP: window %d item %s at %d,%d\n", w->h, w->it[k].name, b.g_x + b.g_w / 2, b.g_y + b.g_h / 2);
        if (w->it[k].bundle)                        /* C12: app64.py's */
            printf("DESKTOP: window %d bundle %s: %s, %s icon\n", w->h, w->it[k].name, w->it[k].label,
                   w->it[k].bimg ? "its own" : "a program's");
    }
    fflush(stdout);
}

void fw_open(const char *path)
{
    struct fwin *w = NULL;
    for (int k = 0; k < MAXWIN && !w; k++)
        if (!win[k].h)
            w = &win[k];
    if (!w) {
        form_alert(1, _("[1][No more windows: close one|first.][ OK ]"));
        return;
    }
    int k = (int)(w - win);
    GRECT r = { (short)(work.g_x + 24 + k * 20), (short)(work.g_y + 16 + k * 20), (short)(work.g_w * 2 / 3),
                (short)(work.g_h * 2 / 3) };
    short h = wind_create(WKIND, work.g_x, work.g_y, work.g_w, work.g_h);
    if (h <= 0) {
        form_alert(1, _("[1][No more windows: close one|first.][ OK ]"));
        return;
    }
    w->h = h;
    w->full = 0;
    snprintf(w->mask, sizeof(w->mask), "*");
    wind_open(h, r.g_x, r.g_y, r.g_w, r.g_h);
    topped(h);
    fw_load(w, path);
    if (T) {
        T->opened++;
        T->nwin = norder;
        printf("DESKTOP: window %d opened: %s, %d items\n", h, w->path, w->n);   /* the gate's (C9b5b) */
        fflush(stdout);
    }
    note_win(w);
    log_items(w);
}

void fw_close(struct fwin *w)
{
    wind_close(w->h);
    wind_delete(w->h);
    forget(w->h);
    w->h = 0;
    free(w->it);
    w->it = NULL;
    w->n = 0;
    if (T) {
        T->closed++;
        T->nwin = norder;
        printf("DESKTOP: a window closed, %d open\n", norder);
        fflush(stdout);
        if (norder)
            note_win(fw_of(order[0]));
    }
}

/* the closer: up a folder, or the window closed at a drive's root */
void fw_up(struct fwin *w)
{
    size_t l = strlen(w->path);
    if (l <= 1 || is_volume_path(w->path)) {     /* a volume's top */
        fw_close(w);
        return;
    }
    char p[PBUF];
    memcpy(p, w->path, l - 1);
    p[l - 1] = 0;
    char *s = strrchr(p, '/');
    if (s)
        s[1] = 0;
    fw_load(w, p);
    fw_redraw_all(w);
    note_win(w);
    log_items(w);
}

void fw_scroll(struct fwin *w, int rows)
{
    int was = w->top;
    w->top += rows;
    fw_layout(w);
    if (w->top != was) {
        fw_redraw_all(w);
        note_win(w);
    }
}

/* ---- files moved and copied, the trash (G6b4) ------------------------------------------ */

/* what the trash holds */
int trash_items(void)
{
    char d[PBUF];
    join(d, sizeof(d), trash_dir, "", "");
    size_t l = strlen(d);
    if (l > 1 && d[l - 1] == '/')
        d[l - 1] = 0;
    DIR *dd = opendir(d);
    struct dirent *e;
    int n = 0;
    while (dd && (e = readdir(dd)))
        n += strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
    if (dd)
        closedir(dd);
    return n;
}

static void select_none(void)
{
    for (int k = 0; k < nd; k++)
        if (dicons[k].sel) {
            dicons[k].sel = 0;
            desk_icon_redraw(k);
        }
    for (int j = 0; j < MAXWIN; j++) {
        if (!win[j].h)
            continue;
        int any = 0;
        for (int k = 0; k < win[j].n; k++)
            if (win[j].it[k].sel)
                win[j].it[k].sel = 0, any = 1;
        if (any)
            fw_redraw_all(&win[j]);
    }
}

/* a command tail for shel_write: an MS-DOS one (its length first, CR) if it fits, else MagiC's long one
 * (0xFF, the line, NUL), which GEM.PRG gives the program as ARGV= (C9b5a) */
void make_tail(char *tail, size_t n, const char *line)
{
    size_t l = strlen(line);
    if (l <= 124) {
        tail[0] = (char)l;
        memcpy(tail + 1, line, l);
        tail[1 + l] = '\r';
        tail[2 + l] = 0;
    } else {
        tail[0] = (char)0xFF;
        snprintf(tail + 1, n - 1, "%s", line);
    }
}

/* an argument for a command line: in quotes if it has a blank (start.c's, the console's way) */
void add_arg(char *line, size_t n, const char *a)
{
    size_t k = strlen(line);
    snprintf(line + k, n - k, strchr(a, ' ') ? " \"%s\"" : " %s", a);
}

/* shel_write's start, in the folder dir if one is given (MultiTOS's SW_DEFDIR, C9b5d2) */
int shel_exec(const char *prog, const char *tail, const char *dir)
{
    if (!dir || !dir[0])
        return shel_write(SHW_EXEC, 1, 1, prog, tail);
    struct { char *newcmd; long psetlimit, prenice; char *defdir; char *env; short uid, gid; } x =
        { (char *)prog, 0, 0, (char *)dir, NULL, 0, 0 };         /* gemlib's SHELW */
    return shel_write(SHW_EXEC | SW_DEFDIR, 1, 1, &x, tail);
}

static int start_prog_in(const char *prog, const char *args, const char *dir);

int start_prog(const char *prog, const char *args)
{
    return start_prog_in(prog, args, NULL);
}

/* a program started -- an installed one with its arguments first, in its own folder or the top window's,
 * as Install application set it (C9b5d2); dir: a document's folder, when it is given its name alone */
static int start_prog_in(const char *prog, const char *args0, const char *dir)
{
    struct anode *an = app_node(prog);
    static char args[2 * PBUF];
    snprintf(args, sizeof(args), "%s%s%s", an && an->args[0] ? an->args : "", an && an->args[0] && args0[0] ? " " : "",
             args0);
    if (!dir && an && !an->appdir && top_fw())
        dir = top_fw()->path;
    int kind = appinfo_gem(prog);
    const char *e = ext_of(prog);
    /* C9c: an Atari ST GEM program under GEM too: Pexec gives it to GEM68 */
    int st_gem = kind < 0 && (!strcasecmp(e, "PRG") || !strcasecmp(e, "APP") || !strcasecmp(e, "GTP"));
    int gui = kind == 1 || st_gem;
    static char line[2 * PBUF], tail[2 * PBUF + 4];
    int ok;
    line[0] = 0;
    /* X15c (D32): an Atari program on a disk under /Media, where nothing is run, given to GEM68 itself, its path
     * GEM68's first argument (as binfmt_misc gives one from C:).  GEM68 runs one from A: (/Media/A); one on a stick
     * it refuses with an alert that says to copy it to C: */
    const char *run = prog;
    if (atari_prog(prog) && !strncmp(prog, "/Media/", 7)) {
        static char q[PBUF + 4], a2[2 * PBUF];
        q[0] = 0;
        add_arg(q, sizeof(q), prog);
        snprintf(a2, sizeof(a2), "%s%s%s", q + 1, args[0] ? " " : "", args);
        snprintf(args, sizeof(args), "%s", a2);
        run = "/System/GEM/libexec/GEM68.PRG";
    }
    if (gui) {
        if (args[0])
            snprintf(line, sizeof(line), " %s", args);
        make_tail(tail, sizeof(tail), line);
        ok = shel_exec(run, tail, dir);
    } else {
        /* a console program's window waits for a key at its end, so what it printed can be read -- but not
         * the shell (COMSPEC, the GemX console), ended by `exit` or the closer, and the window with it (D130) */
        const char *base = strrchr(prog, '/'), *cs = getenv("COMSPEC"), *csb = cs ? strrchr(cs, '/') : NULL;
        base = base ? base + 1 : prog;
        csb = csb ? csb + 1 : cs;
        const char *sh = getenv("SHELL"), *shb = sh ? strrchr(sh, '/') : NULL;   /* the user's shell, */
        shb = shb ? shb + 1 : sh;                                                  /* EmuCon, sh: shells (N6g) */
        int shell = !strcasecmp(base, "OPENCON.PRG") || !strcmp(base, "emucon") || !strcmp(base, "bash") ||
                    !strcmp(base, "sh") || (shb && *shb && !strcmp(base, shb)) || (csb && *csb && !strcasecmp(base, csb));
        /* an application bundle whose NAME.INF says kind = console (Midnight Commander.axf): its window closes
         * when it ends, as any application's does */
        char bdir[PBUF], bprg[PBUF];
        snprintf(bdir, sizeof(bdir), "%s", prog);
        char *cut = strrchr(bdir, '/');
        struct ai_inf binf;
        if (!shell && cut && (*cut = 0, ai_is_bundle(bdir, bprg, sizeof(bprg))) && ai_inf_read(bdir, NULL, &binf) >= 0 &&
            !strcasecmp(binf.kind, "console"))
            shell = 1;
        snprintf(line, sizeof(line), "%s%s", T ? " /T" : "", shell ? "" : " /W");
        add_arg(line, sizeof(line), run);
        if (args[0]) {
            size_t k = strlen(line);
            snprintf(line + k, sizeof(line) - k, " %s", args);
        }
        make_tail(tail, sizeof(tail), line);
        ok = console_app[0] && shel_exec(console_app, tail, dir);
    }
    if (!ok) {
        printf("DESKTOP: %s not started (%s, the console %s)\n", prog, gui ? "GEM" : "console",
               console_app[0] ? console_app : "none");
        fflush(stdout);
        form_alert(1, gui ? _("[1][The program could not|be started.][ OK ]")
                          : _("[1][The console window could|not be started.][ OK ]"));
        return -1;
    }
    if (T) {
        T->started++;
        printf("DESKTOP: started %s %s\n", prog, gui ? "under GEM" : "in the console window");
        fflush(stdout);
    }
    return 0;
}

/* the application that opens a document of type ext: an installed one whose document types name it, else
 * the default viewer (the Desktop's, DESKTOP.INF) -- its program */
static int app_for(const char *ext, char *prog, size_t n)
{
    char name[16];
    snprintf(name, sizeof(name), "X.%s", ext);
    for (int pass = 0; pass < 2; pass++)            /* C9b5d2: an installed one's types, then the default viewer */
        for (int k = 0; k < nnodes; k++) {
            const struct anode *a = &nodes[k];
            if (!is_app_node(a) || a->appl[0] == '*' || !a->data[0] || all_wild(a->data) != pass)
                continue;
            if (pass || wild_list(a->data, name)) {
                join(prog, n, a->appl, "", "");
                return 1;
            }
        }
    return 0;
}

/* bundle it is in Applications (/Applications), or GEM's own (/System/GEM/libexec) */
static int bundle_installed(const struct item *it)
{
    char dir[PBUF];
    bare(dir, sizeof(dir), it->path);
    size_t l = strlen(dir);
    while (l > 1 && dir[l - 1] == '/')
        dir[--l] = 0;
    char *sl = strrchr(dir, '/');
    if (sl)
        *(sl == dir ? sl + 1 : sl) = 0;
    return is_apps_dir(dir) || !strcmp(dir, "/System/GEM/libexec");
}

/* the user's choice for a bundle not installed (the user, 2026-11-13: no packages -- a bundle from a stick
 * or an archive is installed by a double click too): 1 Cancel, 2 Open where it is, 3 Install (done here) */
static int install_or_open(const struct item *it)
{
    char src[PBUF], a[300];
    bare(src, sizeof(src), it->path);
    size_t l = strlen(src);
    while (l > 1 && src[l - 1] == '/')
        src[--l] = 0;
    snprintf(a, sizeof(a), _("[2][%.30s is an application.|Install it in Applications,|or open it where it is?][Cancel|Open|Install]"),
             it->label[0] ? it->label : it->name);
    int b = form_alert(2, a);                       /* Open the default: Return installs nothing */
    printf("DESKTOP: bundle %s not installed: %s\n", src, b == 3 ? "install" : b == 2 ? "open" : "cancel");
    fflush(stdout);
    if (b == 3 && install_into_apps(src, it->name) > 0)
        refresh_all();
    return b;
}

/* ---- X15c (D32): Atari games -- a disk booted, or a program run, in Hatari full screen (ATARIRUN.PRG) ---- */

#define ATARIRUN "/System/GEM/libexec/ATARIRUN.PRG"

/* an Atari floppy's image (Hatari's: .ST, .MSA, .STX, .DIM) */
int atari_disk(const char *name)
{
    const char *e = ext_of(name);
    return !strcasecmp(e, "ST") || !strcasecmp(e, "MSA") || !strcasecmp(e, "STX") || !strcasecmp(e, "DIM");
}

/* an Atari program (GEM68's or Hatari's) */
int atari_prog(const char *name)
{
    const char *e = ext_of(name);
    return !strcasecmp(e, "PRG") || !strcasecmp(e, "TOS") || !strcasecmp(e, "TTP") || !strcasecmp(e, "APP") ||
           !strcasecmp(e, "GTP");
}

/* a disk's boot sector, its 512 bytes: an .ST's first, a .DIM's after its 32-byte header, an .MSA's first track
 * unpacked (its runs: E5, the byte, a count); 0 none (an .STX: not read here) */
static int boot_sector(const char *path, unsigned char *bs)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    const char *e = ext_of(path);
    int ok = 0;
    if (!strcasecmp(e, "ST")) {
        ok = fread(bs, 1, 512, f) == 512;
    } else if (!strcasecmp(e, "DIM")) {
        ok = !fseek(f, 32, SEEK_SET) && fread(bs, 1, 512, f) == 512;
    } else if (!strcasecmp(e, "MSA")) {
        unsigned char h[12], t[16384];
        if (fread(h, 1, 12, f) == 12 && h[0] == 0x0E && h[1] == 0x0F) {
            unsigned spt = (unsigned)(h[2] << 8 | h[3]), len = (unsigned)(h[10] << 8 | h[11]);
            if (spt * 512 > sizeof(t) || len > sizeof(t) || fread(t, 1, len, f) != len) {
                fclose(f);
                return 0;
            }
            if (len == spt * 512) {             /* a track kept as it is */
                memcpy(bs, t, 512);
                ok = 1;
            } else {
                unsigned i = 0, o = 0;
                while (i < len && o < 512) {
                    if (t[i] == 0xE5 && i + 3 < len) {
                        unsigned n = (unsigned)(t[i + 2] << 8 | t[i + 3]);
                        while (n-- && o < 512)
                            bs[o++] = t[i + 1];
                        i += 4;
                    } else
                        bs[o++] = t[i++];
                }
                ok = o == 512;
            }
        }
    }
    fclose(f);
    return ok;
}

/* the disk boots: its boot sector's 256 words add up to 1234h (the ST's executable boot sector) */
static int disk_boots(const char *path)
{
    unsigned char bs[512];
    if (!strcasecmp(ext_of(path), "STX"))
        return 1;                               /* a copy-protected disk's own format: a game's */
    if (!boot_sector(path, bs))
        return 0;
    unsigned sum = 0;
    for (int k = 0; k < 512; k += 2)
        sum += (unsigned)(bs[k] << 8 | bs[k + 1]);
    return (sum & 0xFFFF) == 0x1234;
}

/* the item -- an Atari disk, or a program in C: -- in Hatari, the whole screen its, back in GemX at its end */
void hatari_run(const struct item *it)
{
    if (!atari_disk(it->name) && !atari_prog(it->name)) {
        form_alert(1, _("[1][Hatari runs an Atari disk|(.ST .MSA .STX .DIM) or an|Atari program.][ OK ]"));
        return;
    }
    char p[PBUF], a[PBUF + 4] = "";
    bare(p, sizeof(p), it->path);
    add_arg(a, sizeof(a), p);
    if (T) {
        printf("DESKTOP: %s in Hatari\n", p);
        fflush(stdout);
    }
    start_prog(ATARIRUN, a + 1);
}

/* the disk in A: shown: its window */
static void floppy_show(const char *path)
{
    if (floppy_insert(path) == 0) {
        media_refresh();                            /* its icon, Atari A:, at once */
        fw_open("/Media/A/");
    }
}

/* an Atari disk opened (D32): into drive A:, its window opened -- one that boots (a game, a demo) offered to Hatari
 * instead; an .STX (a protected disk's own format) is Hatari's alone */
static void disk_open(const struct item *it)
{
    char p[PBUF], al[300];
    bare(p, sizeof(p), it->path);
    int stx = !strcasecmp(ext_of(it->name), "STX");
    if (disk_boots(p)) {
        if (stx)
            snprintf(al, sizeof(al), _("[2][%.30s|is an Atari game's disk.|Boot it in Hatari?][Cancel|Boot]"), it->name);
        else
            snprintf(al, sizeof(al), _("[2][%.30s|is an Atari disk that boots:|a game or a demo. Boot it|in Hatari, or open it as|drive A:?][Cancel|Drive A:|Boot]"),
                     it->name);
        int b = form_alert(stx ? 2 : 3, al), boot = stx ? b == 2 : b == 3;
        if (T) {
            printf("DESKTOP: disk %s boots: %s\n", it->name, boot ? "boot" : b == 2 ? "drive A:" : "cancel");
            fflush(stdout);
        }
        if (boot)
            hatari_run(it);
        else if (!stx && b == 2)
            floppy_show(p);
        return;
    }
    if (T) {
        printf("DESKTOP: disk %s into drive A:\n", it->name);
        fflush(stdout);
    }
    floppy_show(p);
}

static void start_program(const struct item *it)
{
    if (it->kind == ICON_PROGRAM) {
        start_prog(it->path, "");
        return;
    }
    const char *xt = ext_of(it->name);
    if (atari_disk(it->name)) {                 /* X15c: an Atari floppy (D32) */
        disk_open(it);
        return;
    }
    if (!strcasecmp(xt, "BAT") || !strcasecmp(xt, "SH")) {     /* a script: shown, edited or run (the user's) */
        script_open(it);
        return;
    }
    char prog[PBUF];                                 /* a document: the application whose note names its type */
    if (app_for(ext_of(it->name), prog, sizeof(prog))) {
        const struct anode *an = app_node(prog);
        char doc[PBUF], dir[PBUF];
        bare(doc, sizeof(doc), it->path);
        if (an && !an->isfull) {                    /* its name alone, the program started in its folder */
            join(dir, sizeof(dir), doc, "", "");
            char *s = strrchr(dir, '/');
            if (s)
                s[1] = 0;
            start_prog_in(prog, it->name, dir);
        } else {
            start_prog(prog, doc);
        }
    } else
        form_alert(1, _("[1][No application opens|this document.][ OK ]"));
}

/* an item opened: show, an application's bundle opened as a folder (Shift,
 * File/Show contents) rather than run (C12) */
void open_item(struct fwin *w, struct item *it, int show)
{
    if (it->kind == ICON_TRASH || it->kind == ICON_TRASHFUL) {
        char d[PBUF];
        bare(d, sizeof(d), trash_dir);
        mkdir(d, 0777);                             /* the user's Trash folder, made when it is first wanted */
    }
    if (it->node >= 0 && strchr("XV", nodes[it->node].type)) {
        char p[PBUF];
        bare(p, sizeof(p), it->path);
        if (access(p, F_OK)) {                      /* its file or folder gone: the Desktop's question (C9b5d3) */
            char a[200];
            snprintf(a, sizeof(a), _("[2][%.30s is not there any|more. Remove its icon?][Cancel|Remove]"), it->name);
            if (form_alert(2, a) == 2) {
                printf("DESKTOP: shortcut %s removed: its target is gone\n", it->name);
                fflush(stdout);
                node_free(it->node);
                refresh_all();
            }
            return;
        }
    }
    if (it->node >= 0 && nodes[it->node].type == 'O') {
        form_alert(1, _("[1][Printing comes in a later|version.][ OK ]"));
        return;
    }
    if (!it->folder) {
        start_program(it);
        return;
    }
    char prg[PBUF];
    if (!show && bundle_prog(it, prg, sizeof(prg))) {
        if (!bundle_installed(it))                  /* a stick's, a download's: installed, or opened where it is */
            switch (install_or_open(it)) {
            case 3:
                return;                             /* installed (or not: said) */
            case 2:
                break;
            default:
                return;
            }
        start_prog(prg, "");                        /* a bundle: its program (C12) */
        return;
    }
    if (w) {
        char p[PBUF];
        join(p, sizeof(p), it->path, "", "");
        fw_load(w, p);
        fw_redraw_all(w);
        note_win(w);
        log_items(w);
    } else {
        fw_open(it->path);
    }
}

int hit_cell(short x, short y, short cx, short cy)
{
    return in((GRECT){ (short)(cx + ICON_X), (short)(cy + ICON_Y), 32, 32 }, x, y) ||
           in((GRECT){ (short)(cx + 2), (short)(cy + TEXT_Y), TEXT_W, TEXT_H }, x, y);
}

/* where item k of w is on the screen: the icon's image; a text row, the whole row */
static GRECT item_box(const struct fwin *w, GRECT wk, int k)
{
    const struct item *it = &w->it[k];
    short x = (short)(wk.g_x + it->x), y = (short)(wk.g_y + it->y - w->top * wcell_h());
    if (view_text)
        return (GRECT){ x, y, (short)(wk.g_w - 8), ROW_H };
    return (GRECT){ (short)(x + ICON_X), (short)(y + ICON_Y), 32, 32 };
}

/* whether a click at mx, my is on item k of w (wk its work area): the icon or its name, or the row */
int win_hit(const struct fwin *w, GRECT wk, int k, short mx, short my)
{
    if (view_text)
        return in(item_box(w, wk, k), mx, my);
    return hit_cell(mx, my, (short)(wk.g_x + w->it[k].x), (short)(wk.g_y + w->it[k].y - w->top * CELL_H));
}
      /* lib/aes: the system font's, Noto Sans 10pt */

/* the dock's icon k's menu, a right click's: Remove from Dock for a kept application, Keep in Dock for one
 * running that is not; the π, the Assistant and the console have none */
void dock_menu(int k)
{
    if (k <= DOCK_CONSOLE || k >= ndock || !dock[k].prog[0])
        return;
    static OBJECT pop[2];
    static char line[64];
    int kept = dock[k].kept;
    snprintf(line, sizeof(line), "  %s  ", kept ? _("Remove from Dock") : _("Keep in Dock"));
    short w = (short)(aes_text_width(line) + 8), ih = 20;
    pop[0] = (OBJECT){ -1, 1, 1, G_BOX, 0, 0, { .index = 0xFF1100L }, 0, 0, w, ih };
    pop[1] = (OBJECT){ 0, -1, -1, G_STRING, OF_SELECTABLE | OF_LASTOB, 0, { .free_string = line }, 0, 0, w, ih };
    short x = (short)(dock[k].r.g_x + DOCK_ICON / 2 - w / 2), y = (short)(dockr.g_y - ih - 4);
    if (x + w > sw - 2)
        x = (short)(sw - 2 - w);
    if (x < 2)
        x = 2;
    show_label(-1);
    printf("DESKTOP: the dock's menu at %d,%d %dx%d: %s\n", x, y, w, ih, kept ? "Remove from Dock" : "Keep in Dock");
    fflush(stdout);
    if (form_popup(pop, x, y) != 1)
        return;
    char prog[PBUF];
    snprintf(prog, sizeof(prog), "%s", dock[k].prog);
    dock_keep(prog, !kept);
    dock_layout();
    desk_draw(dockr, 1);
}

/* the Desktop brought forward, as a Mac's Finder (the dock's π, a click on the desktop's background): its
 * windows above the others', Settings too, its bar and the keys its */
static void desk_forward(void)
{
    for (int j = norder - 1; j >= 0; j--)
        wind_set(order[j], WF_TOP, 0, 0, 0, 0);
    settings_top();                                 /* Settings too, if it is open: over another program's */
    appl_control(ap, APC_TOP, NULL);                /* GEM.PRG: the bar and the keys the Desktop's */
    if (T) {                                        /* (gem0o's: its bar back, then its menus clicked) */
        printf("DESKTOP: forward\n");
        fflush(stdout);
    }
}

void desk_click(short mx, short my, short clicks, short ks)
{
    for (int k = 0; k < ndock; k++)
        if (in(dock[k].slot, mx, my)) {
            show_label(-1);                             /* its name gone first: a window may open over it, */
            no_label = hover = k;                       /* and not back until the mouse has left the icon */
            if (k == 0) {                               /* the Desktop: its windows above the others, its bar */
                desk_forward();
                if (T) {
                    T->dock_clicks++;
                    short top = 0, owner = -1, d;
                    wind_get(0, WF_TOP, &top, &owner, &d, &d);
                    T->top_mine = norder && owner == ap;
                }
            } else {                                    /* an application: forward if it runs, else started */
                short id = dock[k].aes[0] ? appl_find(dock[k].aes) : -1;
                if (id >= 0)
                    appl_control(id, APC_TOP, NULL);    /* its windows, its bar, its keys (GEM.PRG) */
                else if (k == DOCK_CONSOLE)
                    open_console();                     /* the console: the GemX console in a window */
                else if (dock[k].prog[0])
                    start_prog(dock[k].prog, "");
                else if (k == DOCK_ASSISTANT) {         /* Mentor not here yet (X21 planned) */
                    printf("DESKTOP: the Assistant: not here yet\n");
                    fflush(stdout);
                    form_alert(1, _("[1][Mentor, GemX's assistant,|is not here yet.|It comes in a later GemX.][ OK ]"));
                }
                if (T && k > DOCK_CONSOLE)
                    T->dock_clicks++;
            }
            return;
        }
    int hit = -1;
    for (int k = 0; k < nd && hit < 0; k++)
        if (hit_cell(mx, my, dicons[k].x, dicons[k].y))
            hit = k;
    if (hit >= 0 && clicks >= 2) {
        open_item(NULL, &dicons[hit], ks & 3);
        return;
    }
    if (hit < 0 && !in(dockr, mx, my) && my >= work.g_y)
        desk_forward();                             /* the background: as the π */
    if (!(ks & 3) || hit < 0)
        select_none();
    if (hit >= 0) {
        dicons[hit].sel = (ks & 3) ? !dicons[hit].sel : 1;
        desk_icon_redraw(hit);
    }
    note_desk();
}

void win_click(struct fwin *w, short mx, short my, short clicks, short ks)
{
    GRECT wk;
    wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    int hit = -1;
    for (int k = 0; k < w->n && hit < 0; k++)
        if (win_hit(w, wk, k, mx, my))
            hit = k;
    if (hit >= 0 && clicks >= 2) {
        open_item(w, &w->it[hit], ks & 3);
        return;
    }
    if (!(ks & 3) || hit < 0)
        select_none();
    if (hit >= 0) {
        w->it[hit].sel = (ks & 3) ? !w->it[hit].sel : 1;
        fw_redraw_all(w);
    }
    note_win(w);
}

/* the desktop's icon under a point, -1 none */
static int desk_icon_at(short x, short y)
{
    for (int k = 0; k < nd; k++)
        if (hit_cell(x, y, dicons[k].x, dicons[k].y))
            return k;
    return -1;
}

/* the desktop's selected icons moved by dx, dy: each to the cell its middle comes to (the Desktop's grid) */
static void move_desk_icons(short dx, short dy)
{
    for (int k = 0; k < nd; k++) {
        if (!dicons[k].sel || dicons[k].node < 0)
            continue;
        short col, row;
        xy_cell((short)(dicons[k].x + dx + CELL_W / 2), (short)(dicons[k].y + dy + CELL_H / 2), &col, &row);
        if (cell_taken(col, row, dicons[k].node))
            free_cell(&col, &row);
        nodes[dicons[k].node].x = col, nodes[dicons[k].node].y = row;
        printf("DESKTOP: icon %s moved to cell %d,%d\n", dicons[k].name, col, row);
    }
    fflush(stdout);
    desk_icons();
    note_desk();
    desk_all();
}

/* a window's selected items onto the desktop's free space: a shortcut each, from the cell dropped on */
static void make_shortcuts(struct fwin *w, short x, short y)
{
    short col, row;
    xy_cell(x, y, &col, &row);
    for (int k = 0; k < w->n; k++) {
        const struct item *it = &w->it[k];
        if (!it->sel)
            continue;
        if (cell_taken(col, row, -1))
            free_cell(&col, &row);
        struct anode *a = node_new(it->folder ? 'V' : 'X');
        if (!a)
            break;
        bare(a->appl, sizeof(a->appl), it->path);
        snprintf(a->data, sizeof(a->data), "%s", it->name);
        a->x = col, a->y = row;
        a->aicon = it->img >= 0 ? it->img : it->bundle ? IG_APPL : it->folder ? IG_FOLDER
                 : it->kind == ICON_PROGRAM ? IG_APPL : IG_DOCU;
        printf("DESKTOP: shortcut %s at cell %d,%d\n", it->name, col, row);
    }
    fflush(stdout);
    desk_icons();
    note_desk();
    desk_all();
}

/* the desktop's selected shortcuts dropped on the trash: the icons gone, not the files (the Desktop's) */
int remove_shortcuts(void)
{
    int n = 0;
    for (int k = nd - 1; k >= 0; k--)
        if (dicons[k].sel && dicons[k].node >= 0 && strchr("XV", nodes[dicons[k].node].type)) {
            node_free(dicons[k].node);
            n++;
        }
    printf("DESKTOP: %d shortcuts removed\n", n);
    fflush(stdout);
    desk_icons();
    note_desk();
    desk_all();
    return n;
}

/* ---- dragging (G6b4) ------------------------------------------------------------------ */

/* the folder (ending with \) a drop at x, y puts things into: a folder's
 * or a drive's icon, the trash, a window's folder, the desktop's own; 0
 * when nothing takes them (the dock, the menu bar) */
static int drop_dir(short x, short y, char *dir, size_t n, int *into_trash)
{
    *into_trash = 0;
    short h = wind_find(x, y);
    struct fwin *w = fw_of(h);
    if (w) {
        GRECT wk;
        wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
        if (!in(wk, x, y))
            return 0;
        for (int k = 0; k < w->n; k++)
            if (w->it[k].folder &&
                win_hit(w, wk, k, x, y)) {
                if (w->it[k].bundle)
                    return 0;                       /* a bundle is sealed (C12): nothing dropped in it */
                join(dir, n, w->it[k].path, "", "");
                return 1;
            }
        join(dir, n, w->path, "", "");
        return 1;
    }
    if (h != 0 || in(dockr, x, y) || y < work.g_y)
        return 0;
    for (int k = 0; k < nd; k++)
        if (hit_cell(x, y, dicons[k].x, dicons[k].y)) {
            if (dicons[k].kind == ICON_TRASH || dicons[k].kind == ICON_TRASHFUL) {
                char d[PBUF];
                bare(d, sizeof(d), trash_dir);
                mkdir(d, 0777);
                *into_trash = 1;
                join(dir, n, trash_dir, "", "");
                return 1;
            }
            if (dicons[k].folder && !dicons[k].bundle) {
                join(dir, n, dicons[k].path, "", "");
                return 1;
            }
            return 0;                               /* onto a file or a bundle: nothing */
        }
    return 0;                                       /* the desktop's free space: drag()'s (C9b5d2) */
}

/* the selected items of w (NULL: the desktop's), their images' box */
static int selection_box(struct fwin *w, GRECT *box)
{
    int any = 0;
    short x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
    GRECT wk = { 0, 0, 0, 0 };
    if (w)
        wind_get(w->h, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    int n = w ? w->n : nd;
    for (int k = 0; k < n; k++) {
        struct item *it = w ? &w->it[k] : &dicons[k];
        if (!it->sel)
            continue;
        GRECT ib = w ? item_box(w, wk, k)
                     : (GRECT){ (short)(it->x + ICON_X), (short)(it->y + ICON_Y), 32, 32 };
        x0 = ib.g_x < x0 ? ib.g_x : x0, y0 = ib.g_y < y0 ? ib.g_y : y0;
        x1 = ib.g_x + ib.g_w > x1 ? (short)(ib.g_x + ib.g_w) : x1;
        y1 = ib.g_y + ib.g_h > y1 ? (short)(ib.g_y + ib.g_h) : y1;
        any = 1;
    }
    *box = (GRECT){ x0, y0, (short)(x1 - x0), (short)(y1 - y0) };
    return any;
}

/* the selection of w (NULL: the desktop's) dragged from mx, my: its box
 * followed until the button is let go, then what is selected put where it
 * was dropped -- 1 when it was dragged, 0 when the mouse did not move */
int drag(struct fwin *w, short mx, short my, short ks)
{
    GRECT box;
    if (!selection_box(w, &box))
        return 0;
    short fx, fy, ex, ey, b, k2;
    graf_dragbox(box.g_w, box.g_h, box.g_x, box.g_y, 0, work.g_y, sw, (short)(sh - work.g_y), &fx, &fy);
    graf_mkstate(&ex, &ey, &b, &k2);
    if (abs(fx - box.g_x) < 3 && abs(fy - box.g_y) < 3)
        return 0;                                   /* not moved: a click */
    ex = (short)(mx + fx - box.g_x), ey = (short)(my + fy - box.g_y);
    /* C9b5d2: onto the desktop -- its free space: the desktop's icons moved there, a window's made shortcuts
     * there; its own icons dropped on themselves: moved too; its shortcuts onto the trash: the icons gone */
    if (wind_find(ex, ey) == 0 && !in(dockr, ex, ey) && ey >= work.g_y) {
        int on = desk_icon_at(ex, ey);
        if (on < 0 || (!w && dicons[on].sel)) {
            if (w)
                make_shortcuts(w, ex, ey);
            else
                move_desk_icons((short)(fx - box.g_x), (short)(fy - box.g_y));
            return 1;
        }
        if (!w && (dicons[on].kind == ICON_TRASH || dicons[on].kind == ICON_TRASHFUL)) {
            for (int k = 0; k < nd; k++)        /* N10: a /media volume onto the trash: ejected, as a Mac's */
                if (dicons[k].sel && IS_VOL(&dicons[k]) && !strncmp(dicons[k].path, "/Media/", 7))
                    media_eject(dicons[k].path, dicons[k].name);
            remove_shortcuts();
            return 1;
        }
    }
    char dir[PBUF];
    int into_trash;
    if (!drop_dir(ex, ey, dir, sizeof(dir), &into_trash))
        return 1;
    int how = into_trash ? PUT_MOVE : (ks & 4) ? PUT_COPY : PUT_AS_DRIVES;     /* Control: a copy, always */
    int n = w ? w->n : nd, done = 0, copies = 0, moving = 0;
    int apps = !into_trash && is_apps_dir(dir);     /* onto /Applications: installed, not copied (2026-10-24) */
    for (int k = 0; k < n; k++) {                   /* the Desktop's confirmations, as the preferences say (C9b5d) */
        struct item *it = w ? &w->it[k] : &dicons[k];
        if (!it->sel || it->kind == ICON_TRASH || it->kind == ICON_TRASHFUL || !it->path[0] ||
            (!w && IS_VOL(it)) || (apps && installable(it)))
            continue;
        moving++;
        copies += how == PUT_COPY || (how == PUT_AS_DRIVES && !same_volume(it->path, dir));
    }
    if (moving && ((into_trash && prefs.confdel && !confirm_delete(moving)) ||
                               (!into_trash && copies && prefs.confcpy && !confirm_copy(copies))))
        return 1;
    for (int k = 0; k < n; k++) {
        struct item *it = w ? &w->it[k] : &dicons[k];
        if (!it->sel || it->kind == ICON_TRASH || it->kind == ICON_TRASHFUL || !it->path[0] ||
            (!w && IS_VOL(it)))
            continue;                               /* the trash, the drives and the printer stay where they are */
        int r;
        if (apps && installable(it)) {
            char src[PBUF];
            bare(src, sizeof(src), it->path);
            r = install_into_apps(src, it->name);
        } else
            r = put_item(it, dir, how);
        if (r < 0)
            break;
        done += r > 0;
    }
    if (T) {
        T->drops++;
        T->trashed += into_trash ? done : 0;
    }
    printf("DESKTOP: %d dropped into %s\n", done, dir);
    fflush(stdout);
    if (done)
        refresh_all();
    return 1;
}
