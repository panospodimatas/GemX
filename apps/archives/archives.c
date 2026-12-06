/*
 * archives.c - ARCHIVES.PRG, GemX's archive utility (X11f4; D23; on AESXCL since X22): archives expanded, items
 * compressed, by libarchive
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
 * The menus (GEM's bar, under the program's name):
 *   File: Quit ^Q
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * (or NAPPGUI_TRACE) in the environment (the gates') it says on its standard output what it did ("ARCHIVES: ...").
 */
#include <aesxcl.h>
#include <archive.h>
#include <archive_entry.h>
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

#define TICK_MS 50

static struct {
    AxControl *form, *what, *bar, *timer;
    AxControl *m_file, *m_quit;
    int argc;
    char **argv;
    int next;                           /* the next argument to do */
    int compress, started;
    char what_text[PATH_MAX + 128];     /* what the window says (again in a new language) */
    char report[4096];                  /* the problems, said at the end */
    int trace;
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
    printf("ARCHIVES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void report(const char *fmt, ...)
{
    va_list ap;
    size_t n = strlen(app.report);
    if (n + 8 >= sizeof(app.report))
        return;
    if (n)
        app.report[n++] = '\n', app.report[n] = 0;
    va_start(ap, fmt);
    vsnprintf(app.report + n, sizeof(app.report) - n, fmt, ap);
    va_end(ap);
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

static void say(const char *text)
{
    snprintf(app.what_text, sizeof(app.what_text), "%s", text);
    if (app.what)
        ax_set_caption(app.what, text);
}

static void progress(double part)
{
    if (app.bar)
        ax_set_position(app.bar, (int)(part * 100 + 0.5));
}

/* ---- names ---- */

/* an archive's name without its kinds: "photos.tar.gz" -> "photos" */
static void stem_of(const char *name, char *out, size_t n)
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
static void free_name(const char *dir, const char *name, char *out, size_t n)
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
static int safe(const char *p)
{
    if (!p || !*p || p[0] == '/')
        return 0;
    for (const char *s = p; *s;) {
        const char *e = strchr(s, '/');
        size_t l = e ? (size_t)(e - s) : strlen(s);
        if (l == 2 && s[0] == '.' && s[1] == '.')
            return 0;
        s += l + (e ? 1 : 0);
    }
    return 1;
}

/* ---- expanding ---- */

static struct archive *reader(const char *path, int raw)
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
static int survey(const char *path, char *top, size_t n, int *raw, char *why, size_t whyn)
{
    struct archive_entry *en;
    int count = 0, one = 1;
    *raw = 0;
    top[0] = 0;
    struct archive *a = reader(path, 0);
    if (a && archive_read_next_header(a, &en) != ARCHIVE_OK) {
        archive_read_free(a);
        a = NULL;
    }
    if (!a) {                           /* not an archive: a file compressed alone? */
        a = reader(path, 1);
        if (!a || archive_read_next_header(a, &en) != ARCHIVE_OK || archive_filter_count(a) < 2) {
            snprintf(why, whyn, "%s", a ? archive_error_string(a) ? archive_error_string(a) : "not an archive"
                                        : "not an archive");
            if (a)
                archive_read_free(a);
            return -1;
        }
        *raw = 1;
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
        int is_dir_only = p[l] == 0 && archive_entry_filetype(en) != AE_IFDIR;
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
    if (!one || !safe(top))
        top[0] = 0;
    return count;
}

static int copy_data(struct archive *in, struct archive *out)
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

static void expand(const char *path)
{
    char dir[PATH_MAX], top[256], stem[256], dest[PATH_MAX], why[300] = "";
    const char *base = strrchr(path, '/');
    int raw;
    int refused = 0, done = 0;
    snprintf(dir, sizeof(dir), "%.*s", base ? (int)(base - path) : 1, base ? path : ".");
    if (!dir[0])
        snprintf(dir, sizeof(dir), "/");
    base = base ? base + 1 : path;
    int count = survey(path, top, sizeof(top), &raw, why, sizeof(why));
    if (count < 0) {
        report(T("TXT_NOT_EXPANDED"), base, why);
        trace("not expanded %s: %s", path, why);
        return;
    }
    stem_of(base, stem, sizeof(stem));
    struct archive *in = reader(path, raw);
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
        free_name(dir, stem, dest, sizeof(dest));
    else if (top[0]) {
        free_name(dir, top, dest, sizeof(dest));
    } else {
        free_name(dir, stem, dest, sizeof(dest));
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
        report(T("TXT_NOT_EXPANDED"), base, why);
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
            if (!safe(p)) {
                refused++;
                trace("refused %s", p);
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
            if (!safe(hl)) {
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
                trace("refused %s: %s", p ? p : "?", err);
                continue;
            }
            snprintf(why, sizeof(why), "%s", err ? err : "?");
            if (r == ARCHIVE_FATAL)
                break;
            continue;
        }
        if (archive_entry_size(en) > 0 || raw)
            if (copy_data(in, out) < ARCHIVE_OK) {
                snprintf(why, sizeof(why), "%s", archive_error_string(in) ? archive_error_string(in) : "?");
                break;
            }
        archive_write_finish_entry(out);
        done++;
        if (count)
            progress((double)done / count);
    }
    archive_write_close(out);
    archive_write_free(out);
    if (in)
        archive_read_free(in);
    if (here >= 0) {
        if (fchdir(here) != 0)
            trace("the folder it was in gone");
        close(here);
    }
    if (why[0]) {
        report(T("TXT_NOT_EXPANDED"), base, why);
        trace("not expanded %s: %s", path, why);
    } else {
        trace("expanded %s into %s, %d entries", path, dest, done);
    }
    if (refused) {
        report(T("TXT_REFUSED"), refused);
        trace("%d entries not taken (outside the folder)", refused);
    }
}

/* ---- compressing ---- */

static int add(struct archive *out, const char *path, const char *name)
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

static void compress(int first, int argc)
{
    char dir[PATH_MAX], stem[256], dest[PATH_MAX], name[300], t[400];
    const char *p = app.argv[first];
    int n = 0;
    const char *b = strrchr(p, '/');
    snprintf(dir, sizeof(dir), "%.*s", b ? (int)(b - p) : 1, b ? p : ".");
    if (!dir[0])
        snprintf(dir, sizeof(dir), "/");
    snprintf(stem, sizeof(stem), "%s", b ? b + 1 : p);
    snprintf(name, sizeof(name), "%s.zip", argc - first > 1 ? "Archive" : stem);
    free_name(dir, name, dest, sizeof(dest));
    snprintf(t, sizeof(t), T("TXT_COMPRESSING"), strrchr(dest, '/') + 1);
    say(t);
    struct archive *out = archive_write_new();
    archive_write_set_format_zip(out);
    if (archive_write_open_filename(out, dest) != ARCHIVE_OK) {
        report(T("TXT_NOT_COMPRESSED"), strrchr(dest, '/') + 1, archive_error_string(out));
        archive_write_free(out);
        return;
    }
    for (int k = first; k < argc; k++) {
        const char *item = app.argv[k];
        const char *ib = strrchr(item, '/');
        if (add(out, item, ib ? ib + 1 : item) == ARCHIVE_OK)
            n++;
        progress((double)(k - first + 1) / (argc - first));
    }
    archive_write_close(out);
    archive_write_free(out);
    trace("compressed %d items into %s", n, dest);
}

/* ---- the window ---- */

/* a message (the problems, all at once) in a window of its own, its OK the default button */
static void message(const char *text)
{
    AxControl *f = ax_create(AX_FORM, NULL, "MessageForm");
    ax_set_caption(f, T("TXT_ARCHIVES"));
    ax_set_border_style(f, AX_BSDIALOG);
    AxControl *l = ax_create(AX_LABEL, f, "Text");
    ax_set_word_wrap(l, 1);             /* (first: AutoSize then keeps the width, its height the lines') */
    ax_set_bounds(l, 14, 14, 380, 20);
    ax_set_caption(l, text);
    int h = ax_height(l) < 20 ? 20 : ax_height(l);
    AxControl *ok = ax_create(AX_BUTTON, f, "OK");
    ax_set_caption(ok, T("TXT_OK"));
    ax_set_bounds(ok, 314, 14 + h + 14, 80, 28);
    ax_set_default(ok, 1);
    ax_set_cancel(ok, 1);
    ax_set_modal_result(ok, AX_MROK);
    ax_set_client_size(f, 408, 14 + h + 14 + 28 + 14);
    ax_set_form_position(f, AX_PODESIGNED);
    ax_set_left(f, 320);
    ax_set_top(f, 260);
    ax_show_modal(f);
    ax_free(f);
}

static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

static void on_tick(AxControl *s, void *d)
{
    if (app.started)
        return;
    if (app.argc <= app.next) {         /* nothing given: the window says what it does, and stays */
        app.started = 1;
        ax_set_enabled(app.timer, 0);
        return;
    }
    if (app.compress) {
        app.started = 1;
        compress(app.next, app.argc);
    } else {
        char t[PATH_MAX + 64];
        const char *path = app.argv[app.next];
        const char *b = strrchr(path, '/');
        snprintf(t, sizeof(t), T("TXT_EXPANDING"), b ? b + 1 : path);
        say(t);
        progress(0);
        expand(path);
        if (++app.next < app.argc)
            return;                     /* (the next at the next tick: the window shows each) */
        app.started = 1;
    }
    ax_set_enabled(app.timer, 0);
    if (app.report[0])
        message(app.report);
    ax_close(app.form);                 /* (all done: the window goes, as the Desktop's helper should) */
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.form, T("TXT_ARCHIVES"));
    ax_set_caption(app.what, app.what_text[0] ? app.what_text : T("TXT_NOTHING"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "ArchivesForm");
    ax_set_border_style(f, AX_BSSINGLE);
    ax_set_client_size(f, 408, 106);
    ax_set_form_position(f, AX_PODESIGNED);
    ax_set_left(f, 320);
    ax_set_top(f, 260);
    app.what = ax_create(AX_LABEL, f, "What");
    ax_set_word_wrap(app.what, 1);      /* (first: AutoSize then keeps the width, its height the lines') */
    ax_set_bounds(app.what, 14, 14, 380, 54);
    app.bar = ax_create(AX_PROGRESSBAR, f, "Bar");
    ax_set_bounds(app.bar, 14, 74, 380, 18);
    ax_set_min(app.bar, 0);
    ax_set_max(app.bar, 100);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = ax_create(AX_MENUITEM, menu, "FileMenu");
    app.m_quit = ax_create(AX_MENUITEM, app.m_file, "QuitItem");
    ax_set_short_cut(app.m_quit, "Ctrl+Q");
    ax_on_click(app.m_quit, on_quit, NULL);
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
    app.trace = getenv("AXTRACE") != NULL || getenv("NAPPGUI_TRACE") != NULL;
    app.argc = argc;
    app.argv = argv;
    app.compress = argc > 1 && !strcmp(argv[1], "-z");
    app.next = app.compress ? 2 : 1;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "ARCHIVES: no AES\n");
        return 1;
    }
    words();
    make_form();
    trace("ready, %d arguments", argc - 1);
    ax_run();
    trace("ended");
    ax_done();
    return 0;
}
