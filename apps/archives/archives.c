/*
 * archives.c - ARCHIVES.PRG, Gem-X's archive utility (X11f4; D23): archives expanded, items compressed, by libarchive
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     ARCHIVES ARCHIVE ...          each expanded beside itself (the Desktop's way: an archive double-clicked)
 *     ARCHIVES -z ITEM ...          the items compressed into one .zip beside the first
 *
 * An archive (zip, tar and its compressed kinds, 7-Zip, RAR, cpio, ISO 9660, cab, LHA, ar -- what libarchive
 * reads) is expanded into a folder beside it named after it ("photos.tar.gz": "photos"); when everything in it is
 * under one folder already, that folder is put beside it as it is.  A name taken is followed by " 2", " 3" ...
 * A file compressed alone (notes.txt.gz) becomes the file (notes.txt).  Safe: an entry with "..", an absolute
 * path or a link that leads out is not taken (and said); no set-user-ID or set-group-ID bit, the person's umask on
 * every file, the dates kept.  A small window shows what is being done and goes when all is done; what could not
 * be done is said in a message.
 *
 * Its words are NAppGUI's resources (res/res_archives: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("ARCHIVES: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <archive.h>
#include <archive_entry.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "res_archives.h"

#define TAG0 1000

typedef struct _app_t {
    Window *window;
    Menu *menu;
    Label *what;
    Progress *bar;
    uint32_t next;                      /* the next argument to do */
    bool_t compress, started;
    char report[4096];                  /* the problems, said at the end */
    bool_t trace;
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
    printf("ARCHIVES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void i_report(App *app, const char *fmt, ...)
{
    va_list ap;
    size_t n = strlen(app->report);
    if (n + 8 >= sizeof(app->report))
        return;
    if (n)
        app->report[n++] = '\n', app->report[n] = 0;
    va_start(ap, fmt);
    vsnprintf(app->report + n, sizeof(app->report) - n, fmt, ap);
    va_end(ap);
}

/* ---- names ---- */

/* an archive's name without its kinds: "photos.tar.gz" -> "photos" */
static void i_stem(const char *name, char *out, size_t n)
{
    static const char *const ext[] = { ".tar.gz", ".tar.bz2", ".tar.xz", ".tar.lzma", ".tar.Z", ".tgz", ".tbz2", ".tbz",
                                       ".txz", ".tar", ".zip", ".7z", ".rar", ".cpio", ".iso", ".cab", ".lha", ".lzh",
                                       ".ar", ".deb", ".gz", ".bz2", ".xz", ".lzma", ".Z" };
    snprintf(out, n, "%s", name);
    size_t l = strlen(out);
    for (size_t k = 0; k < sizeof(ext) / sizeof(ext[0]); k++) {
        size_t e = strlen(ext[k]);
        if (l > e && !strcasecmp(out + l - e, ext[k])) {
            out[l - e] = 0;
            return;
        }
    }
}

/* DIR/NAME, or "NAME 2" ... when it is taken */
static void i_free_name(const char *dir, const char *name, char *out, size_t n)
{
    snprintf(out, n, "%s/%s", dir, name);
    for (int k = 2; access(out, F_OK) == 0 && k < 1000; k++) {
        const char *dot = strrchr(name, '.');
        if (dot && dot != name)         /* (a file: before its kind, "notes 2.txt") */
            snprintf(out, n, "%s/%.*s %d%s", dir, (int)(dot - name), name, k, dot);
        else
            snprintf(out, n, "%s/%s %d", dir, name, k);
    }
}

/* whether an entry's path may be taken: relative, no "..", nothing odd */
static bool_t i_safe(const char *p)
{
    if (!p || !*p || p[0] == '/')
        return FALSE;
    for (const char *s = p; *s;) {
        const char *e = strchr(s, '/');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        if (l == 2 && s[0] == '.' && s[1] == '.')
            return FALSE;
        s += l + (e ? 1 : 0);
    }
    return TRUE;
}

/* ---- expanding ---- */

static struct archive *i_reader(const char *path, bool_t raw)
{
    struct archive *a = archive_read_new();
    archive_read_support_filter_all(a);
    if (raw)
        archive_read_support_format_raw(a);
    else
        archive_read_support_format_all(a);
    if (archive_read_open_filename(a, path, 64 * 1024) != ARCHIVE_OK) {
        archive_read_free(a);
        return NULL;
    }
    return a;
}

/* its top: the one folder everything is under ("" when not one); its entries' count; RAW when not an archive */
static int i_survey(const char *path, char *top, size_t n, bool_t *raw, char *why, size_t whyn)
{
    struct archive_entry *en;
    int count = 0, one = 1;
    *raw = FALSE;
    top[0] = 0;
    struct archive *a = i_reader(path, FALSE);
    if (a && archive_read_next_header(a, &en) != ARCHIVE_OK) {
        archive_read_free(a);
        a = NULL;
    }
    if (!a) {                           /* not an archive: a file compressed alone? */
        a = i_reader(path, TRUE);
        if (!a || archive_read_next_header(a, &en) != ARCHIVE_OK || archive_filter_count(a) < 2) {
            snprintf(why, whyn, "%s", a ? archive_error_string(a) ? archive_error_string(a) : "not an archive"
                                        : "not an archive");
            if (a)
                archive_read_free(a);
            return -1;
        }
        *raw = TRUE;
        archive_read_free(a);
        return 1;
    }
    do {
        const char *p = archive_entry_pathname(en);
        while (p && p[0] == '.' && p[1] == '/')
            p += 2;
        if (!p || !*p)
            continue;
        size_t l = strcspn(p, "/");
        bool_t is_dir_only = p[l] == 0 && archive_entry_filetype(en) != AE_IFDIR;
        if (!top[0] && one) {
            snprintf(top, n, "%.*s", (int)l, p);
            if (is_dir_only)
                one = 0;                /* (a file at the top: not one folder) */
        } else if (strncmp(p, top, l) || strlen(top) != l || is_dir_only) {
            one = 0;
        }
        count++;
    } while (archive_read_next_header(a, &en) == ARCHIVE_OK);
    archive_read_free(a);
    if (!one || !i_safe(top))
        top[0] = 0;
    return count;
}

static int i_copy_data(struct archive *in, struct archive *out)
{
    const void *buf;
    size_t size;
    la_int64_t off;
    for (;;) {
        int r = archive_read_data_block(in, &buf, &size, &off);
        if (r == ARCHIVE_EOF)
            return ARCHIVE_OK;
        if (r < ARCHIVE_OK)
            return r;
        if (archive_write_data_block(out, buf, size, off) < ARCHIVE_OK)
            return ARCHIVE_FATAL;
    }
}

static void i_expand(App *app, const char *path)
{
    char dir[PATH_MAX], top[256], stem[256], dest[PATH_MAX], why[300] = "";
    const char *base = strrchr(path, '/');
    bool_t raw;
    int refused = 0, done = 0;
    snprintf(dir, sizeof(dir), "%.*s", base ? (int)(base - path) : 1, base ? path : ".");
    if (!dir[0])
        snprintf(dir, sizeof(dir), "/");
    base = base ? base + 1 : path;
    int count = i_survey(path, top, sizeof(top), &raw, why, sizeof(why));
    if (count < 0) {
        i_report(app, gui_text(TXT_NOT_EXPANDED), base, why);
        i_trace(app, "not expanded %s: %s", path, why);
        return;
    }
    i_stem(base, stem, sizeof(stem));
    struct archive *in = i_reader(path, raw);
    struct archive *out = archive_write_disk_new();
    struct archive_entry *en;
    archive_write_disk_set_options(out, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_SECURE_NODOTDOT |
                                        ARCHIVE_EXTRACT_SECURE_SYMLINKS | ARCHIVE_EXTRACT_SECURE_NOABSOLUTEPATHS |
                                        ARCHIVE_EXTRACT_NO_OVERWRITE);
    archive_write_disk_set_standard_lookup(out);
    /* where it goes: the one folder under its own name (or a free one), a file compressed alone as the file,
     * else a folder named after the archive */
    char prefix[PATH_MAX];
    if (raw)
        i_free_name(dir, stem, dest, sizeof(dest));
    else if (top[0]) {
        i_free_name(dir, top, dest, sizeof(dest));
    } else {
        i_free_name(dir, stem, dest, sizeof(dest));
        mkdir(dest, 0777);
    }
    /* written from the archive's folder, every path relative (libarchive's NOABSOLUTEPATHS refuses absolute
     * ones -- the entries' own and these alike): PREFIX the destination's name in it */
    int here = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (chdir(dir) != 0) {
        snprintf(why, sizeof(why), "%s: %s", dir, strerror(errno));
        if (here >= 0)
            close(here);
        archive_write_free(out);
        if (in)
            archive_read_free(in);
        i_report(app, gui_text(TXT_NOT_EXPANDED), base, why);
        return;
    }
    snprintf(prefix, sizeof(prefix), "%s", strrchr(dest, '/') + 1);
    while (in && archive_read_next_header(in, &en) == ARCHIVE_OK) {
        char to[PATH_MAX * 2];
        const char *p = archive_entry_pathname(en);
        while (p && p[0] == '.' && p[1] == '/')
            p += 2;
        if (raw) {
            snprintf(to, sizeof(to), "%s", prefix);
        } else {
            if (!p || !*p)
                continue;
            if (!i_safe(p)) {
                refused++;
                i_trace(app, "refused %s", p);
                continue;
            }
            if (top[0])                 /* (the top folder renamed: "photos" -> "photos 2") */
                snprintf(to, sizeof(to), "%s%s", prefix, p + strlen(top));
            else
                snprintf(to, sizeof(to), "%s/%s", prefix, p);
        }
        archive_entry_set_pathname(en, to);
        /* a hard link's target in the same place */
        const char *hl = archive_entry_hardlink(en);
        if (hl && !raw) {
            char t[PATH_MAX * 2];
            if (!i_safe(hl)) {
                refused++;
                continue;
            }
            if (top[0])
                snprintf(t, sizeof(t), "%s%s", prefix, hl + strlen(top));
            else
                snprintf(t, sizeof(t), "%s/%s", prefix, hl);
            archive_entry_set_hardlink(en, t);
        }
        archive_entry_set_perm(en, archive_entry_perm(en) & 0777);
        int r = archive_write_header(out, en);
        if (r < ARCHIVE_OK) {
            const char *err = archive_error_string(out);
            if (err && (strstr(err, "symlink") || strstr(err, "..") || strstr(err, "bsolute"))) {
                refused++;
                i_trace(app, "refused %s: %s", p ? p : "?", err);
                continue;
            }
            snprintf(why, sizeof(why), "%s", err ? err : "?");
            if (r == ARCHIVE_FATAL)
                break;
            continue;
        }
        if (archive_entry_size(en) > 0 || raw)
            if (i_copy_data(in, out) < ARCHIVE_OK) {
                snprintf(why, sizeof(why), "%s", archive_error_string(in) ? archive_error_string(in) : "?");
                break;
            }
        archive_write_finish_entry(out);
        done++;
        if (app->bar && count)
            progress_value(app->bar, (real32_t)done / (real32_t)count);
    }
    archive_write_close(out);
    archive_write_free(out);
    if (in)
        archive_read_free(in);
    if (here >= 0) {
        if (fchdir(here) != 0)
            i_trace(app, "the folder it was in gone");
        close(here);
    }
    if (why[0]) {
        i_report(app, gui_text(TXT_NOT_EXPANDED), base, why);
        i_trace(app, "not expanded %s: %s", path, why);
    } else {
        i_trace(app, "expanded %s into %s, %d entries", path, dest, done);
    }
    if (refused) {
        i_report(app, gui_text(TXT_REFUSED), refused);
        i_trace(app, "%d entries not taken (outside the folder)", refused);
    }
}

/* ---- compressing ---- */

static int i_add(struct archive *out, const char *path, const char *name)
{
    struct archive *disk = archive_read_disk_new();
    int r = ARCHIVE_OK;
    archive_read_disk_set_standard_lookup(disk);
    archive_read_disk_set_symlink_physical(disk);
    if (archive_read_disk_open(disk, path) != ARCHIVE_OK) {
        archive_read_free(disk);
        return ARCHIVE_FATAL;
    }
    size_t plen = strlen(path);
    for (;;) {
        struct archive_entry *en = archive_entry_new();
        r = archive_read_next_header2(disk, en);
        if (r != ARCHIVE_OK) {
            archive_entry_free(en);
            r = r == ARCHIVE_EOF ? ARCHIVE_OK : r;
            break;
        }
        archive_read_disk_descend(disk);
        const char *p = archive_entry_pathname(en);
        char inside[PATH_MAX * 2];
        snprintf(inside, sizeof(inside), "%s%s", name, p + (strlen(p) >= plen ? plen : strlen(p)));
        archive_entry_set_pathname(en, inside);
        archive_entry_set_uid(en, 0);
        archive_entry_set_gid(en, 0);
        archive_entry_set_uname(en, NULL);
        archive_entry_set_gname(en, NULL);
        if (archive_write_header(out, en) == ARCHIVE_OK && archive_entry_filetype(en) == AE_IFREG &&
            archive_entry_size(en) > 0) {
            int fd = open(archive_entry_sourcepath(en), O_RDONLY | O_CLOEXEC);
            char buf[65536];
            ssize_t n;
            while (fd >= 0 && (n = read(fd, buf, sizeof(buf))) > 0)
                archive_write_data(out, buf, (size_t)n);
            if (fd >= 0)
                close(fd);
        }
        archive_entry_free(en);
    }
    archive_read_close(disk);
    archive_read_free(disk);
    return r;
}

static void i_compress(App *app, uint32_t first, uint32_t argc)
{
    char p[PATH_MAX], dir[PATH_MAX], stem[256], dest[PATH_MAX], name[300];
    int n = 0;
    osapp_argv(first, p, sizeof(p));
    const char *b = strrchr(p, '/');
    snprintf(dir, sizeof(dir), "%.*s", b ? (int)(b - p) : 1, b ? p : ".");
    if (!dir[0])
        snprintf(dir, sizeof(dir), "/");
    snprintf(stem, sizeof(stem), "%s", b ? b + 1 : p);
    snprintf(name, sizeof(name), "%s.zip", argc - first > 1 ? "Archive" : stem);
    i_free_name(dir, name, dest, sizeof(dest));
    if (app->what) {
        char t[400];
        snprintf(t, sizeof(t), gui_text(TXT_COMPRESSING), strrchr(dest, '/') + 1);
        label_text(app->what, t);
    }
    struct archive *out = archive_write_new();
    archive_write_set_format_zip(out);
    if (archive_write_open_filename(out, dest) != ARCHIVE_OK) {
        i_report(app, gui_text(TXT_NOT_COMPRESSED), strrchr(dest, '/') + 1, archive_error_string(out));
        archive_write_free(out);
        return;
    }
    for (uint32_t k = first; k < argc; k++) {
        char item[PATH_MAX];
        osapp_argv(k, item, sizeof(item));
        const char *ib = strrchr(item, '/');
        if (i_add(out, item, ib ? ib + 1 : item) == ARCHIVE_OK)
            n++;
        if (app->bar)
            progress_value(app->bar, (real32_t)(k - first + 1) / (real32_t)(argc - first));
    }
    archive_write_close(out);
    archive_write_free(out);
    i_trace(app, "compressed %d items into %s", n, dest);
}

/* ---- the window ---- */

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static void i_message(App *app, const char *text)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *row = layout_create(2, 1);
    Label *l = label_create();
    Button *ok = button_push();
    button_text(ok, TXT_OK);
    button_tag(ok, TAG0);
    button_OnClick(ok, listener(w, i_OnButton, Window));
    layout_button(row, ok, 1, 0);
    layout_hexpand(row, 0);
    label_text(l, text);
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, row, 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 380);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, ok);
    window_title(w, gui_text(TXT_ARCHIVES));
    window_origin(w, v2df(320, 260));
    window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
}

static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 2);
    char first[16] = "";
    gui_respack(res_archives_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    if (osapp_argc() > 1)
        osapp_argv(1, first, sizeof(first));
    app->compress = !strcmp(first, "-z");
    app->next = app->compress ? 2 : 1;

    app->what = label_create();
    label_text(app->what, gui_text(TXT_NOTHING));
    label_multiline(app->what, TRUE);
    app->bar = progress_create();
    layout_label(main, app->what, 0, 0);
    layout_progress(main, app->bar, 0, 1);
    layout_hsize(main, 0, 380);
    layout_vmargin(main, 0, 10);
    layout_margin(main, 14);
    panel_layout(panel, main);
    app->window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_ARCHIVES));
    window_origin(app->window, v2df(320, 260));
    window_OnClose(app->window, listener(app, i_OnClose, App));
    {
        Menu *bar = menu_create(), *file = menu_create();
        MenuItem *q = menuitem_create(), *t = menuitem_create();
        menuitem_text(q, TXT_QUIT);
        menuitem_key(q, ekKEY_Q, ekMKEY_CONTROL);
        menuitem_OnClick(q, listener(app, i_mQuit, App));
        menu_add_item(file, q);
        menuitem_text(t, TXT_FILE);
        menuitem_submenu(t, &file);
        menu_add_item(bar, t);
        app->menu = bar;
    }
    osapp_menubar(app->menu, app->window);
    window_show(app->window);
    i_trace(app, "ready, %u arguments", (unsigned)osapp_argc() - 1);
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    uint32_t argc = osapp_argc();
    unref(prtime);
    unref(ctime);
    if (app->started)
        return;
    if (argc <= app->next) {            /* nothing given: the window says what it does, and stays */
        app->started = TRUE;
        return;
    }
    if (app->compress) {
        app->started = TRUE;
        i_compress(app, app->next, argc);
    } else {
        char path[PATH_MAX], t[PATH_MAX + 64];
        osapp_argv(app->next, path, sizeof(path));
        const char *b = strrchr(path, '/');
        snprintf(t, sizeof(t), gui_text(TXT_EXPANDING), b ? b + 1 : path);
        label_text(app->what, t);
        progress_value(app->bar, 0);
        i_expand(app, path);
        if (++app->next < argc)
            return;                     /* (the next at the next round: the window shows each) */
        app->started = TRUE;
    }
    if (app->report[0])
        i_message(app, app->report);
    osapp_finish();                     /* (all done: the window goes, as the Desktop's helper should) */
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
