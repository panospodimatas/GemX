/* GemX -- the Desktop: a script opened: shown, edited or run (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"

#define SHOW_COLS       76

static char show_rows[SHOW_ROWS][SHOW_COLS * 4 + 1];
static TEDINFO show_ted[SHOW_ROWS];

/* a character's columns: a tab to the next stop of 8, a CR none, the rest one (UTF-8: its first byte) */
static int show_width(char ch, int col)
{
    return ch == '\t' ? 8 - col % 8 : ch == '\r' ? 0 : 1;
}

/* where each of a text's lines starts, one longer than SHOW_COLS cut into more: their number */
static int show_lines(const char *s, size_t n, size_t *at, int max)
{
    int nl = 0;
    size_t k = 0;
    while (k < n && nl < max) {
        at[nl++] = k;
        int c = 0;
        while (k < n && s[k] != '\n' && c < SHOW_COLS) {
            c += show_width(s[k], c);
            k++;
            while (k < n && ((unsigned char)s[k] & 0xC0) == 0x80)
                k++;
        }
        if (k < n && s[k] == '\n')
            k++;
    }
    return nl;
}

/* a line of the text as shown: tabs as blanks, other control characters a blank, no more than SHOW_COLS */
static void show_row(char *d, const char *s, size_t n, size_t k)
{
    size_t o = 0;
    int c = 0;
    while (k < n && s[k] != '\n' && c < SHOW_COLS) {
        unsigned char ch = (unsigned char)s[k];
        int cw = show_width(s[k], c);
        k++;
        if (ch == '\t' || (ch < 0x20 && ch != '\r')) {
            for (int j = 0; j < cw && c < SHOW_COLS; j++, c++)
                d[o++] = ' ';
            continue;
        }
        if (ch == '\r')
            continue;
        d[o++] = (char)ch;
        while (k < n && ((unsigned char)s[k] & 0xC0) == 0x80)
            d[o++] = s[k++];
        c++;
    }
    d[o] = 0;
}

/* a text file shown a page at a time, as the Desktop's Show does: Previous, Next, Close */
void show_file(const char *path, const char *name)
{
    static char buf[256 * 1024], title[PBUF], where[64];
    static size_t at[8192];
    char p[PBUF];
    bare(p, sizeof(p), path);
    FILE *f = fopen(p, "rb");
    if (!f) {
        form_alert(1, _("[1][That file could not be read.][ OK ]"));
        return;
    }
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    int nl = show_lines(buf, n, at, (int)(sizeof(at) / sizeof(at[0])));
    if (!nl)
        at[0] = 0, nl = 1;
    int pages = (nl + SHOW_ROWS - 1) / SHOW_ROWS, page = 0;
    char *bs[3] = { _("Previous"), _("Next"), _("Close") };
    snprintf(title, sizeof(title), "%s", name);
    ndlg = 0;
    const short rh = 16, lw = SHOW_COLS * 8 + 4, lh = SHOW_ROWS * rh + 4;
    short w = (short)(lw + 32), h = (short)(36 + lh + 50), x, y, bw, bh;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, 16, 10, (short)(w - 32), 18);
    short list = dl_add(root, G_BOX, 0, 0, (OBSPEC){ .index = (1L << 16) | 0x1170 }, 16, 32, lw, lh);
    for (int k = 0; k < SHOW_ROWS; k++) {
        ted(&show_ted[k], show_rows[k], 0x1100, 0);
        show_ted[k].te_font = GDOS_MONO;            /* the monospace font, 8 pixels: the columns line up */
        dl_add(list, G_TEXT, 0, 0, (OBSPEC){ .tedinfo = &show_ted[k] }, 2, (short)(2 + k * rh), SHOW_COLS * 8, rh);
    }
    short by = (short)(h - 38);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = where }, 16, (short)(by + 3), 200, 18);
    short o[3], bx = (short)(w - 16);
    for (int k = 2; k >= 0; k--) {
        short ww = (short)(aes_text_width(bs[k]) + 24 > 88 ? aes_text_width(bs[k]) + 24 : 88);
        bx = (short)(bx - ww);
        o[k] = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | (k == 2 ? OF_DEFAULT : 0), 0,
                      (OBSPEC){ .free_string = bs[k] }, bx, by, ww, 24);
        bx = (short)(bx - 8);
    }
    dlg[ndlg - 1].ob_flags |= OF_LASTOB;
    form_center(dlg, &x, &y, &bw, &bh);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    for (;;) {
        for (int k = 0; k < SHOW_ROWS; k++) {
            int l = page * SHOW_ROWS + k;
            if (l < nl)
                show_row(show_rows[k], buf, n, at[l]);
            else
                show_rows[k][0] = 0;
            show_ted[k].te_txtlen = (short)(strlen(show_rows[k]) + 1);
        }
        snprintf(where, sizeof(where), _("Page %d of %d"), page + 1, pages);
        dlg[o[0]].ob_state = (unsigned short)(page > 0 ? 0 : OS_DISABLED);
        dlg[o[1]].ob_state = (unsigned short)(page + 1 < pages ? 0 : OS_DISABLED);
        dlg[o[2]].ob_state = 0;
        objc_draw(dlg, 0, 8, x, y, bw, bh);
        if (T) {
            printf("DESKTOP: shown %s, page %d of %d, Next at %d,%d, Close at %d,%d\n", name, page + 1, pages,
                   x + dlg[o[1]].ob_x + dlg[o[1]].ob_width / 2, y + dlg[o[1]].ob_y + 12,
                   x + dlg[o[2]].ob_x + dlg[o[2]].ob_width / 2, y + dlg[o[2]].ob_y + 12);
            fflush(stdout);
        }
        short ex = (short)(form_do(dlg, 0) & 0x7FFF);
        if (ex == o[1] && page + 1 < pages)
            page++;
        else if (ex == o[0] && page > 0)
            page--;
        else if (ex == o[2])
            break;
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    if (T) {
        printf("DESKTOP: shown %s, closed\n", name);
        fflush(stdout);
    }
}

/* a program found by its name: along PATH, then in /System/bin and /System/GEM/libexec; 1 found, its path in out */
static int find_prog(const char *name, char *out, size_t n)
{
    const char *path = getenv("PATH");
    char dirs[512];
    snprintf(dirs, sizeof(dirs), "%s:/System/bin:/System/GEM/bin:/System/GEM/libexec", path ? path : "");
    for (char *d = strtok(dirs, ":"); d; d = strtok(NULL, ":")) {
        size_t l = strlen(d);
        if (!l)
            continue;
        snprintf(out, n, "%s%s%s", d, d[l - 1] == '/' ? "" : "/", name);
        if (!access(out, X_OK))
            return 1;
    }
    return 0;
}

/* a script run by its shell -- COMMCON.PRG a .BAT, BBCON.PRG a .SH -- in a console window, kept for a key at
 * its end, in the script's folder */
static void run_script(const char *path, const char *shell)
{
    char prog[PBUF], doc[PBUF], dir[PBUF];
    if (!find_prog(shell, prog, sizeof(prog))) {
        char a[200];
        snprintf(a, sizeof(a), _("[1][%s is not installed:|it is what runs this script.][ OK ]"), shell);
        form_alert(1, a);
        return;
    }
    bare(doc, sizeof(doc), path);
    snprintf(dir, sizeof(dir), "%s", doc);
    char *sl = strrchr(dir, '/');
    if (sl)
        sl[1] = 0;
    static char line[2 * PBUF], tail[2 * PBUF + 4];
    snprintf(line, sizeof(line), "%s /W", T ? " /T" : "");
    add_arg(line, sizeof(line), prog);
    add_arg(line, sizeof(line), doc);
    make_tail(tail, sizeof(tail), line);
    if (!console_app[0] || !shel_exec(console_app, tail, dir)) {
        form_alert(1, _("[1][The console window could|not be started.][ OK ]"));
        return;
    }
    if (T) {
        T->started++;
        printf("DESKTOP: ran %s with %s in the console window\n", doc, prog);
        fflush(stdout);
    }
}

/* a script opened (double-clicked, File > Open): shown, edited in Notepad, run by its shell, or not */
void script_open(const struct item *it)
{
    static const char notepad[] = "/Applications/Notepad.gbx/Notepad.prg";
    static char l1[PBUF], l2[160];
    int sh = !strcasecmp(ext_of(it->name), "SH");
    snprintf(l1, sizeof(l1), "%.60s", it->name);
    snprintf(l2, sizeof(l2), "%s", sh ? _("A shell script: show it, edit it or run it?")
                                      : _("A batch file: show it, edit it or run it?"));
    char *bs[4] = { _("Show"), _("Edit"), _("Run"), _("Cancel") };
    short bwid[4], sum = 0;
    for (int k = 0; k < 4; k++)
        sum = (short)(sum + (bwid[k] = (short)(aes_text_width(bs[k]) + 24 > 80 ? aes_text_width(bs[k]) + 24 : 80)));
    short w = (short)(sum + 3 * 8 + 32), tw = (short)(aes_text_width(l2) + 32), x, y, bw, bh;
    if (tw > w)
        w = tw;
    if (aes_text_width(l1) + 32 > w)
        w = (short)(aes_text_width(l1) + 32);
    short h = 104;
    ndlg = 0;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l1 }, 16, 12, (short)(w - 32), 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = l2 }, 16, 36, (short)(w - 32), 18);
    short o[4], bx = (short)((w - sum - 3 * 8) / 2);
    for (int k = 0; k < 4; k++) {
        o[k] = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | (k == 0 ? OF_DEFAULT : 0) | (k == 3 ? OF_LASTOB : 0),
                      0, (OBSPEC){ .free_string = bs[k] }, bx, (short)(h - 38), bwid[k], 24);
        bx = (short)(bx + bwid[k] + 8);
    }
    form_center(dlg, &x, &y, &bw, &bh);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    if (T) {
        printf("DESKTOP: script %s: Show at %d,%d, Run at %d,%d, Cancel at %d,%d\n", it->name,
               x + dlg[o[0]].ob_x + bwid[0] / 2, y + dlg[o[0]].ob_y + 12, x + dlg[o[2]].ob_x + bwid[2] / 2,
               y + dlg[o[2]].ob_y + 12, x + dlg[o[3]].ob_x + bwid[3] / 2, y + dlg[o[3]].ob_y + 12);
        fflush(stdout);
    }
    short ex = (short)(form_do(dlg, 0) & 0x7FFF);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    int what = ex == o[0] ? 0 : ex == o[1] ? 1 : ex == o[2] ? 2 : 3;
    if (T) {
        static const char *const said[4] = { "show", "edit", "run", "cancel" };
        printf("DESKTOP: script %s: %s\n", it->name, said[what]);
        fflush(stdout);
    }
    if (what == 0) {
        show_file(it->path, it->name);
    } else if (what == 1) {
        char doc[PBUF], a[PBUF + 4] = "";
        if (access(notepad, F_OK)) {
            form_alert(1, _("[1][Notepad is not|installed.][ OK ]"));
            return;
        }
        bare(doc, sizeof(doc), it->path);
        add_arg(a, sizeof(a), doc);
        start_prog(notepad, a + 1);
    } else if (what == 2) {
        run_script(it->path, sh ? "BBCON.PRG" : "COMMCON.PRG");
    }
}

/* the item selected: on the desktop, else in the top window */
static struct item *selected_item(void)
{
    for (int k = 0; k < nd; k++)
        if (dicons[k].sel)
            return &dicons[k];
    struct fwin *w = top_fw();
    for (int k = 0; w && k < w->n; k++)
        if (w->it[k].sel)
            return &w->it[k];
    return NULL;
}

/* File > Info/Rename: what the item is, and its name to change */
void item_info(void)
{
    struct item *it = selected_item();
    if (!it) {
        form_alert(1, _("[1][Select a file or a folder|first.][ OK ]"));
        return;
    }
    if (it->kind == ICON_TRASH || it->kind == ICON_TRASHFUL || IS_VOL(it)) {
        form_alert(1, _("[0][A drive and the trash have|no name to change.][ OK ]"));
        return;
    }
    char path[PBUF], dir[PBUF], old[NAME_MAX_LEN_D], name[NAME_MAX_LEN_D];
    bare(path, sizeof(path), it->path);
    const char *slash = strrchr(path, '/');
    snprintf(old, sizeof(old), "%s", slash ? slash + 1 : path);
    snprintf(dir, sizeof(dir), "%.*s", slash ? (int)(slash - path + 1) : 0, path);
    char l1[PBUF], l2[PBUF], l3[PBUF], l4[PBUF], date[40] = "";
    snprintf(l1, sizeof(l1), "%s %s", _("Type:"), it->folder ? _("Folder")
             : it->kind == ICON_PROGRAM ? _("Program") : _("File"));
    snprintf(l2, sizeof(l2), "%s %s", _("In:"), dir);
    if (it->folder) {
        int n = 0;
        DIR *d = opendir(path);
        struct dirent *e;
        while (d && (e = readdir(d)))
            n += strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
        if (d)
            closedir(d);
        snprintf(l3, sizeof(l3), ngettext("Holds %d item", "Holds %d items", (unsigned long)n), n);
    } else {
        snprintf(l3, sizeof(l3), "%s %llu %s", _("Size:"), it->size, _("bytes"));
    }
    time_t t = (time_t)it->mtime;
    struct tm *tm = localtime(&t);
    if (tm && it->mtime)
        strftime(date, sizeof(date), "%Y-%m-%d %H:%M", tm);
    snprintf(l4, sizeof(l4), "%s %s", _("Changed:"), date);
    const char *lines[4] = { l1, l2, l3, l4 };
    snprintf(name, sizeof(name), "%s", old);
    if (!name_dialog(_("Info/Rename"), lines, 4, _("Name:"), name, sizeof(name), 1))
        return;
    if (!strcmp(name, old))
        return;
    char to[PBUF];
    join(to, sizeof(to), dir, name, "");
    if (!valid_name(name)) {
        form_alert(1, _("[1][That is not a name a file|can have.][ OK ]"));
    } else if (!access(to, F_OK)) {
        form_alert(1, _("[1][There is already an item|of that name there.][ OK ]"));
    } else if (is_volume_path(path)) {             /* a drive's folder, the Atari's C: (~/Atari): its name stays */
        form_alert(1, _("[1][That folder is a drive:|its name stays.][ OK ]"));
    } else if (rename(path, to)) {
        form_alert(1, _("[1][It could not be renamed.][ OK ]"));
    } else {
        printf("DESKTOP: renamed %s to %s\n", old, name);
        fflush(stdout);
        refresh_all();
    }
}

/* File > New Folder: in the top window's folder, else the desktop's */
void new_folder(void)
{
    struct fwin *w = top_fw();
    char dir[PBUF], name[NAME_MAX_LEN_D] = "";
    if (!w) {
        form_alert(1, _("[1][Open a folder's window|first.][ OK ]"));
        return;
    }
    join(dir, sizeof(dir), w->path, "", "");
    if (!name_dialog(_("New Folder"), NULL, 0, _("Name of the new folder:"), name, sizeof(name), 1) || !name[0])
        return;
    if (!valid_name(name)) {
        form_alert(1, _("[1][That is not a name a folder|can have.][ OK ]"));
        return;
    }
    char to[PBUF];
    join(to, sizeof(to), dir, name, "");
    if (!access(to, F_OK))
        form_alert(1, _("[1][There is already an item|of that name there.][ OK ]"));
    else if (mkdir(to, 0777))
        form_alert(1, _("[1][The folder could not be made.][ OK ]"));
    else {
        printf("DESKTOP: made folder %s\n", name);
        fflush(stdout);
        refresh_all();
    }
}

/* a menu item's words for a dialog's title: without its two blanks, its key and its ellipsis */
void title_of(short item, char *out, size_t n)
{
    const char *s = mtext[item];
    while (*s == ' ')
        s++;
    snprintf(out, n, "%s", s);
    char *k = strstr(out, "   ");
    if (k)
        *k = 0;
    size_t l = strlen(out);
    if (l >= 3 && !strcmp(out + l - 3, "\xE2\x80\xA6"))
        out[l - 3] = 0;
    else if (l >= 3 && !strcmp(out + l - 3, "..."))
        out[l - 3] = 0;
}

/* File > Search: files named so, with * and ?, under the top window's folder (else /); the first folder that
 * has one opened in a window, the ones that match selected in it (the Desktop's) */
static char search_mask[64] = "*";
static int search_in(const char *dir, const char *mask, char *found, size_t n, int depth)
{
    char d[PBUF];
    bare(d, sizeof(d), dir);
    DIR *dd = opendir(d);
    struct dirent *e;
    int hit = 0;
    char sub[16][NAME_MAX + 1];
    int nsub = 0;
    while (dd && (e = readdir(dd))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
            continue;
        if (wild(mask, e->d_name))
            hit = 1;
        if (e->d_type == DT_DIR && nsub < 16)
            snprintf(sub[nsub++], sizeof(sub[0]), "%s", e->d_name);
    }
    if (dd)
        closedir(dd);
    if (hit) {
        join(found, n, dir, "", "");
        return 1;
    }
    for (int k = 0; k < nsub && depth < 8; k++) {
        char p[PBUF];
        join(p, sizeof(p), dir, sub[k], "/");
        if (search_in(p, mask, found, n, depth + 1))
            return 1;
    }
    return 0;
}

void search_files(void)
{
    struct fwin *w = top_fw();
    char title[96], from[PBUF], found[PBUF];
    title_of(I_SEARCH, title, sizeof(title));
    join(from, sizeof(from), w ? w->path : "/", "", "");
    if (!name_dialog(title, NULL, 0, _("Find the files named (* and ? stand for any):"), search_mask,
                     sizeof(search_mask), 1) || !search_mask[0])
        return;
    graf_mouse(BUSYBEE, NULL);
    int any = search_in(from, search_mask, found, sizeof(found), 0);
    graf_mouse(ARROW, NULL);
    if (!any) {
        char a[200];
        snprintf(a, sizeof(a), _("[1][No file is named %.40s|in %.40s.][ OK ]"), search_mask, from);
        form_alert(1, a);
        printf("DESKTOP: search %s in %s: none\n", search_mask, from);
        fflush(stdout);
        return;
    }
    fw_open(found);
    struct fwin *f = top_fw();
    int n = 0;
    for (int k = 0; f && k < f->n; k++)
        if (wild(search_mask, f->it[k].name))
            f->it[k].sel = 1, n++;
    if (f) {
        fw_redraw_all(f);
        note_win(f);
    }
    printf("DESKTOP: search %s in %s: %d in %s\n", search_mask, from, n, found);
    fflush(stdout);
}

/* ---- Options: installing, the desktop's file (C9b5d2) ------------------------------------ */

/* a word of the Desktop's dialogs ("Arguments: ____", "Install as: F__") without its template's blanks */
void label_of(const char *words, char *out, size_t n)
{
    snprintf(out, n, "%s", words);
    char *u = strchr(out, '_');
    if (u)
        *u = 0;
    size_t l = strlen(out);
    while (l && out[l - 1] == ' ')
        out[--l] = 0;
}
