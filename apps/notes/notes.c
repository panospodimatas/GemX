/*
 * notes.c - NOTES.PRG, GemX's notes (X11e; D23; on AESXCL since X22): Markdown files in ~/Documents/Notes in an
 * AESXCL form
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     NOTES [file.md ...] [--show NAME.md]
 *
 * One window: on the left a search field and the notes, the latest changed first, each by its first line (a
 * Markdown heading's # taken off); on the right the one selected, to write in (Fira Code).  What is written is
 * saved by itself a moment after the typing stops, and when another note is chosen or the program ends.  A note
 * is a file NAME.md in ~/Documents/Notes, the person's like any document (the Desktop shows the folder); a new
 * one is named after its first line when it is first saved.  .md and .txt files named on the command line (the
 * Desktop's documents) are copied into the folder and shown.  The folder is read again when it changes.
 * Edit > Find everywhere (X25b; Return in the search field, its words in it) is libpim's one search, pimui's
 * window: a note chosen there is shown here, anything else opened in its own program; --show NAME.md (the others'
 * and the Desktop's Find's way) shows that note.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: New note ^N, Quit ^Q
 *   Edit: Save ^S, Find ^F, Find everywhere... Shift+^F, Links... ^L, Delete note ^D
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("NOTES: ...").
 */
#include <aesxcl.h>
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
#include "pim.h"
#include "pimui.h"

#define MR0 100                         /* a question's buttons' ModalResults */
#define TICK_MS 50
#define NOTES_MAX 4096
#define IDLE 1.5                        /* seconds after the last change: saved */

typedef struct {
    char file[256];                     /* its name in the folder */
    char title[160];
    time_t mtime;
} Note;

static struct {
    AxControl *form, *search, *search_label, *text, *list, *count, *timer, *b_new, *b_delete;
    AxControl *m_file, *m_new, *m_quit, *m_edit, *m_save, *m_find, *m_delete, *m_everywhere, *m_links;
    const char *show_due;               /* --show's note: shown at the first round */
    Note *notes;
    size_t nnotes;
    size_t shown[NOTES_MAX];
    int nshown;
    char dir[PATH_MAX];
    char current[256];                  /* the file in the editor, "" a new note */
    char *saved;                        /* its text as last read or saved */
    char last_seen[64];                 /* (a hash of the editor's text when last looked at) */
    double changed_at, checked;
    int trace, args_due, list_due, dirty, busy, in_tick, argc;
    char **argv;
    time_t dir_mtime;
} app;

static const char *T(const char *id)
{
    return ax_tr(id);
}

static void trace(const char *fmt, ...)
{
    va_list ap;
    if (!app.trace)
        return;
    va_start(ap, fmt);
    printf("NOTES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* the bundle's word pack: lang beside the program */
static void words(void)
{
    char exe[PATH_MAX], dir[PATH_MAX + 8];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (n <= 0)
        return;
    exe[n] = 0;
    char *sl = strrchr(exe, '/');
    if (sl)
        *sl = 0;
    snprintf(dir, sizeof(dir), "%s/lang", exe);
    ax_lang_load(dir);
}

/* ---- files ---- */

static char *read_file(const char *path)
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

static int write_file(const char *path, const char *text)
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
static void utf8_trim(char *s)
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
static void title_of(const char *text, char *out, size_t n)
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
            utf8_trim(out);
            return;
        }
        if (!e)
            break;
        s = e + 1;
    }
}

static time_t dir_mtime(void)
{
    struct stat st;
    return stat(app.dir, &st) == 0 ? st.st_mtime : 0;
}

static int cmp(const void *a, const void *b)
{
    const Note *x = a, *y = b;
    if (x->mtime != y->mtime)
        return x->mtime > y->mtime ? -1 : 1;
    return strcasecmp(x->title, y->title);
}

static void scan(void)
{
    DIR *d = opendir(app.dir);
    struct dirent *e;
    free(app.notes);
    app.notes = NULL;
    app.nnotes = 0;
    if (!d)
        return;
    size_t cap = 0;
    while ((e = readdir(d))) {
        size_t l = strlen(e->d_name);
        char path[PATH_MAX];
        struct stat st;
        if (e->d_name[0] == '.' || l < 4 || (strcmp(e->d_name + l - 3, ".md") && strcmp(e->d_name + l - 4, ".txt")))
            continue;
        snprintf(path, sizeof(path), "%s/%s", app.dir, e->d_name);
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode))
            continue;
        if (app.nnotes >= cap) {
            Note *nv = realloc(app.notes, (cap = cap ? cap * 2 : 64) * sizeof(Note));
            if (!nv)
                break;
            app.notes = nv;
        }
        Note *n = &app.notes[app.nnotes++];
        snprintf(n->file, sizeof(n->file), "%s", e->d_name);
        n->mtime = st.st_mtime;
        char *text = read_file(path);
        title_of(text ? text : "", n->title, sizeof(n->title));
        if (!n->title[0])
            snprintf(n->title, sizeof(n->title), "%.*s", (int)(l - (e->d_name[l - 1] == 'd' ? 3 : 4)), e->d_name);
        free(text);
    }
    closedir(d);
    qsort(app.notes, app.nnotes, sizeof(Note), cmp);
    app.dir_mtime = dir_mtime();
}

/* a new note's file name from its title: letters (any script), digits, spaces, - and _ kept, " 2" ... added
 * while the name is taken */
static void name_for(const char *title, char *out, size_t n)
{
    char base[120];
    size_t k = 0;
    for (const char *s = title; *s && k < sizeof(base) - 5; s++) {
        unsigned char c = (unsigned char)*s;
        base[k++] = (c >= 0x80 || isalnum(c) || c == ' ' || c == '-' || c == '_') ? (char)c : '-';
    }
    base[k] = 0;
    utf8_trim(base);
    if (!base[0])
        snprintf(base, sizeof(base), "%s", T("TXT_UNTITLED"));
    for (int i = 1; i < 1000; i++) {
        char path[PATH_MAX];
        if (i == 1)
            snprintf(out, n, "%s.md", base);
        else
            snprintf(out, n, "%s %d.md", base, i);
        snprintf(path, sizeof(path), "%s/%s", app.dir, out);
        if (access(path, F_OK) != 0)
            return;
    }
}

/* ---- the editor ---- */

static void hash(const char *text, char *out, size_t n)
{
    unsigned long long h = 1469598103934665603ULL;
    for (const char *s = text; *s; s++) {
        h ^= (unsigned char)*s;
        h *= 1099511628211ULL;
    }
    snprintf(out, n, "%016llx%zu", h, strlen(text));
}

/* the editor's text written, when it changed: 0, or -1 */
static int flush(void)
{
    const char *text = ax_text(app.text);
    char path[PATH_MAX];
    if (app.saved && !strcmp(app.saved, text))
        return 0;
    if (!app.current[0]) {
        char title[160];
        if (!text[0])
            return 0;                   /* (an empty new note is no note) */
        title_of(text, title, sizeof(title));
        name_for(title, app.current, sizeof(app.current));
    }
    snprintf(path, sizeof(path), "%s/%s", app.dir, app.current);
    if (write_file(path, text) != 0)
        return -1;
    free(app.saved);
    app.saved = strdup(text);
    app.dirty = 0;
    trace("saved %s", app.current);
    return 0;
}

static void show(const Note *n)
{
    char path[PATH_MAX];
    char *text = NULL;
    if (n) {
        snprintf(path, sizeof(path), "%s/%s", app.dir, n->file);
        text = read_file(path);
    }
    snprintf(app.current, sizeof(app.current), "%s", n ? n->file : "");
    ax_set_text(app.text, text ? text : "");
    free(app.saved);
    app.saved = strdup(ax_text(app.text));      /* (as the memo has it: its lines' ends its own) */
    hash(app.saved, app.last_seen, sizeof(app.last_seen));
    app.dirty = 0;
    free(text);
    if (n)
        trace("showing \"%s\"", n->title);
}

static int matches(const Note *n, const char *q)
{
    char path[PATH_MAX];
    if (!q[0] || strcasestr(n->title, q))
        return 1;
    snprintf(path, sizeof(path), "%s/%s", app.dir, n->file);
    char *text = read_file(path);
    int r = text && strcasestr(text, q) != NULL;
    free(text);
    return r;
}

static void fill_list(void)
{
    const char *q = ax_text(app.search);
    char text[PATH_MAX + 64];
    int sel = -1;
    ax_begin_update(app.form);
    ax_items_clear(app.list);
    app.nshown = 0;
    for (size_t k = 0; k < app.nnotes && app.nshown < NOTES_MAX; k++) {
        if (!matches(&app.notes[k], q))
            continue;
        ax_items_add(app.list, app.notes[k].title);
        if (app.current[0] && !strcmp(app.notes[k].file, app.current))
            sel = app.nshown;
        app.shown[app.nshown++] = k;
    }
    snprintf(text, sizeof(text), T("TXT_COUNT"), app.nshown, app.dir);
    ax_set_caption(app.count, text);
    if (sel >= 0)
        ax_set_item_index(app.list, sel);
    ax_end_update(app.form);
}

static void reload(void)
{
    scan();
    fill_list();
}

/* ---- a question ---- */

static int ask(const char *text, int n, const char *const *names)
{
    AxControl *f = ax_create(AX_FORM, NULL, "AskForm"), *l;
    int h, x = 344, r;
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T("TXT_NOTES"));
    l = ax_create(AX_LABEL, f, "Text");
    ax_set_word_wrap(l, 1);                 /* (first: AutoSize then keeps its width, its height its lines') */
    ax_set_auto_size(l, 1);
    ax_set_bounds(l, 14, 14, 330, 20);
    ax_set_caption(l, text);
    h = ax_height(l) < 20 ? 20 : ax_height(l);
    int w[4];
    if (n > 4)
        n = 4;
    x += 8;
    for (int i = 0; i < n; i++) {           /* (their widths first: made left to right, the Tab's order) */
        w[i] = ax_canvas_text_width(names[i]) + 28;
        if (w[i] < 90)
            w[i] = 90;
        x -= w[i] + 8;
    }
    for (int i = 0; i < n; i++) {
        char name[16];
        snprintf(name, sizeof(name), "Button%d", i + 1);
        AxControl *b = ax_create(AX_BUTTON, f, name);
        ax_set_bounds(b, x, 14 + h + 16, w[i], 28);
        ax_set_caption(b, names[i]);
        ax_set_modal_result(b, MR0 + i);
        if (i == 0)
            ax_set_default(b, 1);
        if (i == n - 1)
            ax_set_cancel(b, 1);
        x += w[i] + 8;
    }
    ax_set_client_size(f, 358, 14 + h + 16 + 28 + 14);
    app.busy++;
    r = ax_show_modal(f);
    app.busy--;
    ax_free(f);
    return r >= MR0 && r < MR0 + n ? r - MR0 : -1;
}

/* ---- actions ---- */

static void choose(int row)
{
    if (row < 0 || row >= app.nshown)
        return;
    const Note *n = &app.notes[app.shown[row]];
    if (!strcmp(n->file, app.current))
        return;
    flush();
    show(n);
}

static void new_note(void)
{
    flush();
    show(NULL);
    ax_set_item_index(app.list, -1);
    ax_set_focus(app.text);
    trace("new note");
}

static void delete_note(void)
{
    const char *yn[] = { T("TXT_DELETE"), T("TXT_CANCEL") };
    char q[400], title[160], path[PATH_MAX], *amp;
    size_t k = 0;
    if (!app.current[0])
        return;
    title_of(ax_text(app.text), title, sizeof(title));
    snprintf(q, sizeof(q), T("TXT_DELETE_ASK"), title[0] ? title : app.current);
    amp = malloc(2 * strlen(q) + 1);    /* (the label's text plain: an '&' an '&') */
    if (!amp)
        return;
    for (const char *p = q; *p; p++) {
        if (*p == '&')
            amp[k++] = '&';
        amp[k++] = *p;
    }
    amp[k] = 0;
    int r = ask(amp, 2, yn);
    free(amp);
    if (r != 0)
        return;
    snprintf(path, sizeof(path), "%s/%s", app.dir, app.current);
    if (unlink(path) == 0)
        trace("deleted %s", app.current);
    app.current[0] = 0;
    free(app.saved);
    app.saved = NULL;
    reload();
    if (app.nshown) {
        ax_set_item_index(app.list, 0);
        show(&app.notes[app.shown[0]]);
    } else {
        show(NULL);
    }
}

/* a document named: copied into the folder (unless it is there), shown */
static void open_doc(const char *path)
{
    const char *b = strrchr(path, '/');
    char *text = read_file(path), name[256], title[160], dest[PATH_MAX];
    b = b ? b + 1 : path;
    if (!text)
        return;
    flush();
    size_t dl = strlen(app.dir);
    if (!strncmp(path, app.dir, dl) && path[dl] == '/' && !strchr(path + dl + 1, '/')) {
        snprintf(name, sizeof(name), "%s", b);          /* (one of the folder's own) */
    } else {
        title_of(text, title, sizeof(title));
        name_for(title[0] ? title : b, name, sizeof(name));
        snprintf(dest, sizeof(dest), "%s/%s", app.dir, name);
        if (write_file(dest, text) == 0)
            trace("copied %s as %s", path, name);
    }
    free(text);
    reload();
    for (int k = 0; k < app.nshown; k++)
        if (!strcmp(app.notes[app.shown[k]].file, name)) {
            ax_set_item_index(app.list, k);
            show(&app.notes[app.shown[k]]);
        }
}

static void on_new(AxControl *s, void *d) { new_note(); }
static void on_delete(AxControl *s, void *d) { delete_note(); }
static void on_find(AxControl *s, void *d) { ax_set_focus(app.search); }

/* the note NAME (a file of the folder) shown, the search emptied so that it is in the list */
static void show_note(const char *name)
{
    char path[PATH_MAX];
    if (strchr(name, '/'))
        return;
    snprintf(path, sizeof(path), "%s/%s", app.dir, name);
    if (access(path, R_OK) != 0) {
        trace("no note %s", name);
        return;
    }
    ax_set_text(app.search, "");
    app.list_due = 0;
    open_doc(path);
}

/* Find everywhere: libpim's one search (pimui's window); a note here, the rest in their programs */
static void find_everywhere(const char *text)
{
    char q[256];
    PimHit h;
    int r;
    flush();                            /* (the note being written as the search will see it) */
    snprintf(q, sizeof(q), "%s", text);
    app.busy++;
    r = pimui_find(app.trace ? "NOTES" : NULL, q, sizeof(q), &h);
    app.busy--;
    if (!r)
        return;
    if (!strcmp(h.kind, PIM_NOTES))
        show_note(h.uid);
    else
        pimui_open_hit(&h);
}

static void on_everywhere(AxControl *s, void *d) { find_everywhere(ax_text(app.search)); }

/* Links (X25c): what this note is linked with (pimui's window; a note by its file's name); one opened, here or
 * in its program */
static void on_links(AxControl *s, void *d)
{
    char name[256], title[256];
    PimHit h;
    int r;
    flush();                            /* (a new note written first: then it has its name) */
    if (!app.current[0])
        return;
    snprintf(name, sizeof(name), "%s", app.current);
    snprintf(title, sizeof(title), "%.*s", (int)(strlen(name) > 3 ? strlen(name) - 3 : strlen(name)), name);
    app.busy++;
    r = pimui_links(app.trace ? "NOTES" : NULL, PIM_NOTES, name, title, &h);
    app.busy--;
    if (r)
        pimui_go(&h, PIM_NOTES, show_note);
}

/* Return in the search field: its words searched everywhere */
static void on_search_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    if ((*key >> 8) == 0x1C || (*key >> 8) == 0x72) {
        *key = 0;
        app.list_due = 0;
        find_everywhere(ax_text(app.search));
    }
}

static void on_save(AxControl *s, void *d)
{
    if (flush() != 0) {
        const char *ok[] = { T("TXT_OK") };
        ask(T("TXT_NOT_SAVED"), 1, ok);
    }
    app.list_due = 1;
}

static void on_quit(AxControl *s, void *d)
{
    flush();
    ax_close(app.form);
}

static void on_select(AxControl *s, void *d)
{
    choose(ax_item_index(app.list));
}

static void on_search(AxControl *s, void *d)
{
    app.list_due = 1;
}

/* ---- the round ---- */

static void on_tick(AxControl *s, void *d)
{
    char h[64];
    double now = now_s();
    if (app.in_tick || app.busy)
        return;                         /* (a question is up: the work waits for it) */
    app.in_tick = 1;
    if (app.args_due) {
        app.args_due = 0;
        for (int k = 1; k < app.argc; k++)
            if (!strcmp(app.argv[k], "--show"))
                k++;                    /* (its note: shown below) */
            else if (app.argv[k][0])
                open_doc(app.argv[k]);
        if (app.show_due)
            show_note(app.show_due);
        app.show_due = NULL;
    }
    /* the editor's text looked at: changed, saved once it rests */
    hash(ax_text(app.text), h, sizeof(h));
    if (strcmp(h, app.last_seen) != 0) {
        snprintf(app.last_seen, sizeof(app.last_seen), "%s", h);
        app.changed_at = now;
        app.dirty = 1;
    } else if (app.dirty && now - app.changed_at >= IDLE) {
        flush();
        app.dirty = 0;
        scan();                         /* (its title, its place: the list made again) */
        fill_list();
    }
    if (app.list_due) {
        app.list_due = 0;
        scan();
        fill_list();
        trace("search \"%s\": %u shown", ax_text(app.search), (unsigned)app.nshown);
    }
    if (now - app.checked > 2) {
        app.checked = now;
        if (dir_mtime() != app.dir_mtime && !app.dirty) {
            trace("the notes changed: read again");
            reload();
        }
    }
    app.in_tick = 0;
}

/* ---- the form ---- */

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_NOTES"));
    ax_set_caption(app.search_label, T("TXT_SEARCH"));
    ax_set_caption(app.b_new, T("TXT_NEW"));
    ax_set_caption(app.b_delete, T("TXT_DELETE"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_new, T("TXT_NEW_NOTE"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_edit, T("TXT_EDIT"));
    ax_set_caption(app.m_save, T("TXT_SAVE"));
    ax_set_caption(app.m_find, T("TXT_FIND"));
    ax_set_caption(app.m_everywhere, T("TXT_PIM_FIND_DOTS"));
    ax_set_caption(app.m_links, T("TXT_PIM_LINKS_DOTS"));
    ax_set_caption(app.m_delete, T("TXT_DELETE_NOTE"));
    if (s)                              /* (a language changed: the count's words too) */
        fill_list();
}

static AxControl *button(const char *name, int x, int y, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, app.form, name);
    ax_set_bounds(b, x, y, 90, 28);
    ax_set_anchors(b, AX_AKLEFT | AX_AKBOTTOM);
    ax_on_click(b, fn, NULL);
    return b;
}

static AxControl *item(AxControl *menu, const char *name, const char *keys, AxNotifyEvent fn)
{
    AxControl *it = ax_create(AX_MENUITEM, menu, name);
    if (keys)
        ax_set_short_cut(it, keys);
    if (fn)
        ax_on_click(it, fn, NULL);
    return it;
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "NotesForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, 694, 508);
    ax_set_left(f, 70);
    ax_set_top(f, 46);

    app.search_label = ax_create(AX_LABEL, f, "SearchLabel");
    ax_set_bounds(app.search_label, 10, 13, 60, 20);
    app.search = ax_create(AX_EDIT, f, "Search");
    ax_set_bounds(app.search, 76, 10, 154, 24);
    ax_set_focus_control(app.search_label, app.search);
    ax_on_change(app.search, on_search, NULL);
    ax_on_key_down(app.search, on_search_key, NULL);
    app.list = ax_create(AX_LISTBOX, f, "Notes");
    ax_set_bounds(app.list, 10, 40, 220, 400);
    ax_set_anchors(app.list, AX_AKLEFT | AX_AKTOP | AX_AKBOTTOM);
    ax_on_click(app.list, on_select, NULL);
    app.count = ax_create(AX_LABEL, f, "Count");
    ax_set_bounds(app.count, 10, 446, 220, 18);
    ax_set_anchors(app.count, AX_AKLEFT | AX_AKBOTTOM);
    ax_set_font(app.count, NULL, 8, -1);
    app.b_new = button("New", 10, 470, on_new);
    app.b_delete = button("Delete", 106, 470, on_delete);

    app.text = ax_create(AX_MEMO, f, "Text");
    ax_set_bounds(app.text, 244, 10, 440, 488);
    ax_set_anchors(app.text, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_scroll_bars(app.text, AX_SSVERTICAL);
    ax_set_want_tabs(app.text, 0);
    ax_set_font(app.text, "Fira Code", 0, -1);
    ax_set_tab_order(app.text, -1);    /* (the first the focus visits: it has it as the form opens) */

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_new = item(app.m_file, "NewItem", "Ctrl+N", on_new);
    ax_set_caption(ax_create(AX_MENUITEM, app.m_file, "Line1"), "-");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_edit = item(menu, "EditMenu", NULL, NULL);
    app.m_save = item(app.m_edit, "SaveItem", "Ctrl+S", on_save);
    app.m_find = item(app.m_edit, "FindItem", "Ctrl+F", on_find);
    app.m_everywhere = item(app.m_edit, "EverywhereItem", "Ctrl+Shift+F", on_everywhere);
    app.m_links = item(app.m_edit, "LinksItem", "Ctrl+L", on_links);
    app.m_delete = item(app.m_edit, "DeleteItem", "Ctrl+D", on_delete);
    ax_set_menu(f, menu);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, on_tick, NULL);
    ax_set_enabled(app.timer, 1);

    relabel(NULL, NULL);
    ax_on_language_change(f, relabel, NULL);
}

int main(int argc, char **argv)
{
    const char *home = getenv("HOME");
    char p[PATH_MAX];
    app.trace = getenv("AXTRACE") != NULL;
    app.argc = argc;
    app.argv = argv;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "NOTES: no AES\n");
        return 1;
    }
    words();
    pimui_words();                      /* (Find everywhere's: pimui's pack) */
    snprintf(app.dir, sizeof(app.dir), "%s/Documents/Notes", home && home[0] == '/' ? home : "/tmp");
    snprintf(p, sizeof(p), "%s/Documents", home && home[0] == '/' ? home : "/tmp");
    mkdir(p, 0755);
    mkdir(app.dir, 0755);
    make_form();
    reload();
    if (app.nshown) {
        ax_set_item_index(app.list, 0);
        show(&app.notes[app.shown[0]]);
    } else {
        show(NULL);
    }
    app.checked = now_s();
    trace("ready, %u notes in %s", (unsigned)app.nnotes, app.dir);
    app.args_due = 1;
    app.show_due = pimui_show_arg(argc, argv);
    ax_run();
    flush();
    trace("ended");
    free(app.notes);
    free(app.saved);
    ax_done();
    return 0;
}
