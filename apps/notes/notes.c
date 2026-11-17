/*
 * notes.c - NOTES.PRG, Gem-X's notes (X11e; D23): Markdown files in ~/Documents/Notes in a NAppGUI window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     NOTES [file.md ...]
 *
 * One window: on the left a search field and the notes, the latest changed first, each by its first line (a
 * Markdown heading's # taken off); on the right the one selected, to write in (Fira Code).  What is written is
 * saved by itself a moment after the typing stops, and when another note is chosen or the program ends.  A note
 * is a file NAME.md in ~/Documents/Notes, the person's like any document (the Desktop shows the folder); a new
 * one is named after its first line when it is first saved.  .md and .txt files named on the command line (the
 * Desktop's documents) are copied into the folder and shown.  The folder is read again when it changes.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New note ^N, Quit ^Q
 *   Edit: Save ^S, Find ^F, Delete note ^D
 *
 * Its words are NAppGUI's resources (res/res_notes: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("NOTES: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "res_notes.h"

#define TAG0 1000
#define NOTES_MAX 4096
#define IDLE 1.5                        /* seconds after the last change: saved */

typedef struct {
    char file[256];                     /* its name in the folder */
    char title[160];
    time_t mtime;
} Note;

typedef struct _app_t {
    Window *window;
    Menu *menu;
    Edit *search, *text;
    ListBox *list;
    Label *count;
    Note *notes;
    size_t nnotes;
    size_t shown[NOTES_MAX];
    uint32_t nshown;
    char dir[PATH_MAX];
    char current[256];                  /* the file in the editor, "" a new note */
    char *saved;                        /* its text as last read or saved */
    char last_seen[64];                 /* (a hash of the editor's text when last looked at) */
    real64_t changed_at, checked;
    bool_t trace, args_due, list_due, dirty;
    time_t dir_mtime;
    const char_t *lang_mark;
} App;

static void i_ui_language(void)
{
    const char *l = getenv("LC_ALL");
    char lang[8] = { 0 };
    if (!l || !*l)
        l = getenv("LANG");
    for (int k = 0; l && l[k] && l[k] != '.' && l[k] != '@' && l[k] != '_' && k < 7; k++)
        lang[k] = (char)tolower((unsigned char)l[k]);
    if (!strcmp(lang, "c") || !strcmp(lang, "posix") || !strncmp(lang, "en", 2))
        lang[0] = 0;
    gui_language(lang);
}

static void i_trace(App *app, const char *fmt, ...)
{
    va_list ap;
    if (!app->trace)
        return;
    va_start(ap, fmt);
    printf("NOTES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* ---- files ---- */

static char *i_read(const char *path)
{
    FILE *f = fopen(path, "rbe");
    char *buf = NULL;
    size_t n = 0, cap = 0, r;
    if (!f)
        return NULL;
    do {
        if (cap - n < 4096) {
            char *b = realloc(buf, cap = cap ? cap * 2 : 8192);
            if (!b) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = b;
        }
        r = fread(buf + n, 1, cap - n - 1, f);
        n += r;
    } while (r > 0 && n < (16u << 20));
    fclose(f);
    buf[n] = 0;
    return buf;
}

static int i_write(const char *path, const char *text)
{
    char tmp[PATH_MAX];
    size_t len = strlen(text), off = 0;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0)
        return -1;
    while (off < len) {
        ssize_t w = write(fd, text + off, len - off);
        if (w <= 0) {
            close(fd);
            unlink(tmp);
            return -1;
        }
        off += (size_t)w;
    }
    if (fsync(fd) != 0 || close(fd) != 0 || rename(tmp, path) != 0) {
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* S cut back to whole UTF-8 characters (a last one cut short taken off) */
static void i_utf8_trim(char *s)
{
    size_t k = strlen(s), j = k;
    while (j && ((unsigned char)s[j - 1] & 0xC0) == 0x80)
        j--;
    if (j && (unsigned char)s[j - 1] >= 0xC0) {
        unsigned char lead = (unsigned char)s[j - 1];
        size_t want = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
        if (k - (j - 1) < want)
            s[j - 1] = 0;
    }
}

/* TEXT's title: its first line with words, a heading's #s and spaces taken off */
static void i_title_of(const char *text, char *out, size_t n)
{
    const char *s = text;
    out[0] = 0;
    while (*s) {
        const char *e = strchr(s, '\n');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        const char *a = s;
        while (a < s + l && (*a == '#' || *a == ' ' || *a == '\t' || *a == '\r'))
            a++;
        size_t m = (size_t)(s + l - a);
        while (m && (a[m - 1] == ' ' || a[m - 1] == '\r'))
            m--;
        if (m) {
            snprintf(out, n, "%.*s", (int)(m < n - 1 ? m : n - 1), a);
            i_utf8_trim(out);
            return;
        }
        if (!e)
            break;
        s = e + 1;
    }
}

static time_t i_dir_mtime(App *app)
{
    struct stat st;
    return stat(app->dir, &st) == 0 ? st.st_mtime : 0;
}

static int i_cmp(const void *a, const void *b)
{
    const Note *x = a, *y = b;
    if (x->mtime != y->mtime)
        return x->mtime > y->mtime ? -1 : 1;
    return strcasecmp(x->title, y->title);
}

static void i_scan(App *app)
{
    DIR *d = opendir(app->dir);
    struct dirent *e;
    free(app->notes);
    app->notes = NULL;
    app->nnotes = 0;
    if (!d)
        return;
    size_t cap = 0;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        char path[PATH_MAX];
        struct stat st;
        if (e->d_name[0] == '.' || l < 4 || (strcmp(e->d_name + l - 3, ".md") && strcmp(e->d_name + l - 4, ".txt")))
            continue;
        snprintf(path, sizeof(path), "%s/%s", app->dir, e->d_name);
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        if (app->nnotes >= cap) {
            Note *nv = realloc(app->notes, (cap = cap ? cap * 2 : 64) * sizeof(Note));
            if (!nv)
                break;
            app->notes = nv;
        }
        Note *n = &app->notes[app->nnotes++];
        snprintf(n->file, sizeof(n->file), "%s", e->d_name);
        n->mtime = st.st_mtime;
        char *text = i_read(path);
        i_title_of(text ? text : "", n->title, sizeof(n->title));
        if (!n->title[0])
            snprintf(n->title, sizeof(n->title), "%.*s", (int)(l - (e->d_name[l - 1] == 'd' ? 3 : 4)), e->d_name);
        free(text);
    }
    closedir(d);
    qsort(app->notes, app->nnotes, sizeof(Note), i_cmp);
    app->dir_mtime = i_dir_mtime(app);
}

/* a new note's file name from its title: letters (any script), digits, spaces, - and _ kept, " 2" ... added
 * while the name is taken */
static void i_name_for(App *app, const char *title, char *out, size_t n)
{
    char base[120];
    size_t k = 0;
    for (const char *s = title; *s && k < sizeof(base) - 5; s++) {
        unsigned char c = (unsigned char)*s;
        base[k++] = (c >= 0x80 || isalnum(c) || c == ' ' || c == '-' || c == '_') ? (char)c : '-';
    }
    base[k] = 0;
    i_utf8_trim(base);
    if (!base[0])
        snprintf(base, sizeof(base), "%s", gui_text(TXT_UNTITLED));
    for (int i = 1; i < 1000; i++) {
        char path[PATH_MAX];
        if (i == 1)
            snprintf(out, n, "%s.md", base);
        else
            snprintf(out, n, "%s %d.md", base, i);
        snprintf(path, sizeof(path), "%s/%s", app->dir, out);
        if (access(path, F_OK) != 0)
            return;
    }
}

/* ---- the editor ---- */

static void i_hash(const char *text, char *out, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (const char *s = text; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    snprintf(out, n, "%016llx%zu", h, strlen(text));
}

/* the editor's text written, when it changed: 0, or -1 */
static int i_flush(App *app)
{
    const char *text = edit_get_text(app->text);
    char path[PATH_MAX];
    if (app->saved && !strcmp(app->saved, text))
        return 0;
    if (!app->current[0]) {
        char title[160];
        if (!text[0])
            return 0;                   /* (an empty new note is no note) */
        i_title_of(text, title, sizeof(title));
        i_name_for(app, title, app->current, sizeof(app->current));
    }
    snprintf(path, sizeof(path), "%s/%s", app->dir, app->current);
    if (i_write(path, text) != 0)
        return -1;
    free(app->saved);
    app->saved = strdup(text);
    app->dirty = FALSE;
    i_trace(app, "saved %s", app->current);
    return 0;
}

static void i_show(App *app, const Note *n)
{
    char path[PATH_MAX];
    char *text = NULL;
    if (n) {
        snprintf(path, sizeof(path), "%s/%s", app->dir, n->file);
        text = i_read(path);
    }
    snprintf(app->current, sizeof(app->current), "%s", n ? n->file : "");
    free(app->saved);
    app->saved = strdup(text ? text : "");
    edit_text(app->text, app->saved);
    i_hash(app->saved, app->last_seen, sizeof(app->last_seen));
    app->dirty = FALSE;
    free(text);
    if (n)
        i_trace(app, "showing \"%s\"", n->title);
}

static bool_t i_matches(App *app, const Note *n, const char *q)
{
    char path[PATH_MAX];
    if (!q[0] || strcasestr(n->title, q))
        return TRUE;
    snprintf(path, sizeof(path), "%s/%s", app->dir, n->file);
    char *text = i_read(path);
    bool_t r = text && strcasestr(text, q) != NULL;
    free(text);
    return r;
}

static void i_fill_list(App *app)
{
    const char *q = edit_get_text(app->search);
    char text[PATH_MAX + 64];
    uint32_t sel = UINT32_MAX;
    listbox_clear(app->list);
    app->nshown = 0;
    for (size_t k = 0; k < app->nnotes && app->nshown < NOTES_MAX; k++) {
        if (!i_matches(app, &app->notes[k], q))
            continue;
        listbox_add_elem(app->list, app->notes[k].title, NULL);
        if (app->current[0] && !strcmp(app->notes[k].file, app->current))
            sel = app->nshown;
        app->shown[app->nshown++] = k;
    }
    snprintf(text, sizeof(text), gui_text(TXT_COUNT), (int)app->nshown, app->dir);
    label_text(app->count, text);
    if (sel != UINT32_MAX)
        listbox_select(app->list, sel, TRUE);
}

static void i_reload(App *app)
{
    i_scan(app);
    i_fill_list(app);
}

/* ---- actions ---- */

static void i_choose(App *app, uint32_t row)
{
    if (row >= app->nshown)
        return;
    const Note *n = &app->notes[app->shown[row]];
    if (!strcmp(n->file, app->current))
        return;
    i_flush(app);
    i_show(app, n);
}

static void i_new(App *app)
{
    i_flush(app);
    i_show(app, NULL);
    listbox_select(app->list, listbox_get_selected(app->list), FALSE);
    window_focus(app->window, guicontrol(app->text));
    i_trace(app, "new note");
}

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static int i_ask(App *app, const char *text, int n, const char *const *names)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *row = layout_create((uint32_t)n + 1, 1);
    Label *l = label_create();
    Button *first = NULL;
    V2Df o = window_get_origin(app->window);
    S2Df ps = window_get_size(app->window);
    uint32_t r;
    for (int i = 0; i < n; i++) {
        Button *b = button_push();
        button_text(b, names[i]);
        button_tag(b, (uint32_t)(TAG0 + i));
        button_OnClick(b, listener(w, i_OnButton, Window));
        layout_button(row, b, (uint32_t)i + 1, 0);
        layout_hmargin(row, (uint32_t)i, 8);
        if (!first)
            first = b;
    }
    layout_hexpand(row, 0);
    label_text(l, text);
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, row, 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 320);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, first);
    window_title(w, gui_text(TXT_NOTES));
    window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    r = window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
    return r >= TAG0 ? (int)(r - TAG0) : -1;
}

static void i_delete(App *app)
{
    const char *const yn[] = { TXT_DELETE, TXT_CANCEL };
    char q[400], title[160], path[PATH_MAX];
    if (!app->current[0])
        return;
    i_title_of(edit_get_text(app->text), title, sizeof(title));
    snprintf(q, sizeof(q), gui_text(TXT_DELETE_ASK), title[0] ? title : app->current);
    if (i_ask(app, q, 2, yn) != 0)
        return;
    snprintf(path, sizeof(path), "%s/%s", app->dir, app->current);
    if (unlink(path) == 0)
        i_trace(app, "deleted %s", app->current);
    app->current[0] = 0;
    free(app->saved);
    app->saved = NULL;
    i_reload(app);
    if (app->nshown) {
        listbox_select(app->list, 0, TRUE);
        i_show(app, &app->notes[app->shown[0]]);
    } else {
        i_show(app, NULL);
    }
}

/* a document named: copied into the folder (unless it is there), shown */
static void i_open(App *app, const char *path)
{
    const char *b = strrchr(path, '/');
    char *text = i_read(path), name[256], title[160], dest[PATH_MAX];
    b = b ? b + 1 : path;
    if (!text)
        return;
    i_flush(app);
    size_t dl = strlen(app->dir);
    if (!strncmp(path, app->dir, dl) && path[dl] == '/' && !strchr(path + dl + 1, '/')) {
        snprintf(name, sizeof(name), "%s", b);          /* (one of the folder's own) */
    } else {
        i_title_of(text, title, sizeof(title));
        i_name_for(app, title[0] ? title : b, name, sizeof(name));
        snprintf(dest, sizeof(dest), "%s/%s", app->dir, name);
        if (i_write(dest, text) == 0)
            i_trace(app, "copied %s as %s", path, name);
    }
    free(text);
    i_reload(app);
    for (uint32_t k = 0; k < app->nshown; k++)
        if (!strcmp(app->notes[app->shown[k]].file, name)) {
            listbox_select(app->list, k, TRUE);
            i_show(app, &app->notes[app->shown[k]]);
        }
}

static void i_mNew(App *app, Event *e) { unref(e); i_new(app); }
static void i_mDelete(App *app, Event *e) { unref(e); i_delete(app); }

static void i_mSave(App *app, Event *e)
{
    unref(e);
    if (i_flush(app) != 0)
        i_ask(app, gui_text(TXT_NOT_SAVED), 1, (const char *const[]){ TXT_OK });
    app->list_due = TRUE;
}

static void i_mQuit(App *app, Event *e)
{
    unref(e);
    i_flush(app);
    osapp_finish();
}

static void i_mFind(App *app, Event *e)
{
    unref(e);
    window_focus(app->window, guicontrol(app->search));
}

static void i_OnSelect(App *app, Event *e)
{
    unref(e);
    i_choose(app, listbox_get_selected(app->list));
}

static void i_OnSearch(App *app, Event *e)
{
    unref(e);
    app->list_due = TRUE;
}

static void i_OnClose(App *app, Event *e)
{
    unref(e);
    i_flush(app);
    osapp_finish();
}

/* ---- the window ---- */

static MenuItem *i_item(Menu *menu, const char *text, Listener *l, vkey_t key, uint32_t mod)
{
    MenuItem *it = menuitem_create();
    menuitem_text(it, text);
    menuitem_OnClick(it, l);
    if (key != ekKEY_UNDEF)
        menuitem_key(it, key, mod);
    menu_add_item(menu, it);
    return it;
}

static void i_menu_title(Menu *bar, const char *text, Menu *sub)
{
    MenuItem *it = menuitem_create();
    menuitem_text(it, text);
    menuitem_submenu(it, &sub);
    menu_add_item(bar, it);
}

#define L(fn) listener(app, fn, App)
#define CTRL ekMKEY_CONTROL

static Menu *i_menubar(App *app)
{
    Menu *bar = menu_create(), *file = menu_create(), *edit = menu_create();
    i_item(file, TXT_NEW_NOTE, L(i_mNew), ekKEY_N, CTRL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(edit, TXT_SAVE, L(i_mSave), ekKEY_S, CTRL);
    i_item(edit, TXT_FIND, L(i_mFind), ekKEY_F, CTRL);
    i_item(edit, TXT_DELETE_NOTE, L(i_mDelete), ekKEY_D, CTRL);
    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_EDIT, edit);
    return bar;
}

static Button *i_push(const char *text, Listener *l)
{
    Button *b = button_push();
    button_text(b, text);
    button_OnClick(b, l);
    return b;
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(2, 1), *left = layout_create(1, 4), *srow = layout_create(2, 1),
           *lbtn = layout_create(2, 1);
    Label *sl = label_create();
    const char *home = getenv("HOME");
    gui_respack(res_notes_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    snprintf(app->dir, sizeof(app->dir), "%s/Documents/Notes", home && home[0] == '/' ? home : "/tmp");
    {
        char p[PATH_MAX];
        snprintf(p, sizeof(p), "%s/Documents", home && home[0] == '/' ? home : "/tmp");
        mkdir(p, 0755);
        mkdir(app->dir, 0755);
    }

    app->search = edit_create();
    edit_OnFilter(app->search, L(i_OnSearch));
    label_text(sl, TXT_SEARCH);
    layout_label(srow, sl, 0, 0);
    layout_edit(srow, app->search, 1, 0);
    layout_hmargin(srow, 0, 6);
    layout_hexpand(srow, 1);
    app->list = listbox_create();
    listbox_size(app->list, s2df(220, 400));
    listbox_OnSelect(app->list, L(i_OnSelect));
    app->count = label_create();
    label_text(app->count, "");
    layout_button(lbtn, i_push(TXT_NEW, L(i_mNew)), 0, 0);
    layout_button(lbtn, i_push(TXT_DELETE, L(i_mDelete)), 1, 0);
    layout_hmargin(lbtn, 0, 6);
    layout_layout(left, srow, 0, 0);
    layout_listbox(left, app->list, 0, 1);
    layout_label(left, app->count, 0, 2);
    layout_layout(left, lbtn, 0, 3);
    layout_halign(left, 0, 2, ekJUSTIFY);
    layout_halign(left, 0, 3, ekLEFT);
    layout_vmargin(left, 0, 6);
    layout_vmargin(left, 1, 4);
    layout_vmargin(left, 2, 6);
    layout_vexpand(left, 1);

    app->text = edit_multiline();
    {
        Font *f = font_create("Fira Code", font_regular_size(), 0);
        edit_font(app->text, f);
        font_destroy(&f);
    }
    layout_layout(main, left, 0, 0);
    layout_edit(main, app->text, 1, 0);
    layout_hsize(main, 1, 440);
    layout_hmargin(main, 0, 12);
    layout_valign(main, 1, 0, ekJUSTIFY);
    layout_hexpand(main, 1);
    layout_margin(main, 10);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_NOTES));
    window_origin(app->window, v2df(70, 46));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_reload(app);
    if (app->nshown) {
        listbox_select(app->list, 0, TRUE);
        i_show(app, &app->notes[app->shown[0]]);
    } else {
        i_show(app, NULL);
    }
    app->lang_mark = gui_text(TXT_NOTES);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->text));
    i_trace(app, "ready, %u notes in %s", (unsigned)app->nnotes, app->dir);
    app->args_due = TRUE;
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    char h[64];
    unref(prtime);
    if (app->args_due) {
        uint32_t argc = osapp_argc();
        app->args_due = FALSE;
        for (uint32_t k = 1; k < argc; k++) {
            char arg[PATH_MAX];
            osapp_argv(k, arg, sizeof(arg));
            if (arg[0])
                i_open(app, arg);
        }
    }
    /* the editor's text looked at: changed, saved once it rests */
    i_hash(edit_get_text(app->text), h, sizeof(h));
    if (strcmp(h, app->last_seen) != 0) {
        snprintf(app->last_seen, sizeof(app->last_seen), "%s", h);
        app->changed_at = ctime;
        app->dirty = TRUE;
    } else if (app->dirty && ctime - app->changed_at >= IDLE) {
        i_flush(app);
        app->dirty = FALSE;
        i_scan(app);                    /* (its title, its place: the list made again) */
        i_fill_list(app);
    }
    if (app->list_due) {
        app->list_due = FALSE;
        i_scan(app);
        i_fill_list(app);
        i_trace(app, "search \"%s\": %u shown", edit_get_text(app->search), (unsigned)app->nshown);
    }
    if (ctime - app->checked > 2) {
        app->checked = ctime;
        if (i_dir_mtime(app) != app->dir_mtime && !app->dirty) {
            i_trace(app, "the notes changed: read again");
            i_reload(app);
        }
    }
    if (gui_text(TXT_NOTES) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_NOTES);
        window_title(app->window, gui_text(TXT_NOTES));
        i_fill_list(app);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_flush(a);
    i_trace(a, "ended");
    free(a->notes);
    free(a->saved);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
