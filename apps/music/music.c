/*
 * music.c - MUSIC.PRG, GemX's music player (owed from X11; D23; on AESXCL since X22): the person's songs in an
 * AESXCL form, libmpv's sound
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     MUSIC [file]
 *
 * One window: the songs of ~/Music (its folders too, four deep) in a list (TListView, report style) -- title,
 * artist, album, length, read from each file's tags by FFmpeg (libavformat), the file's name when it has none --
 * sorted by artist, album, track and title, or by the column clicked; under it the song playing, Previous,
 * Play/Pause, Next, where it is (a bar to move through it), its time and the volume.  A double click or Return
 * plays the song chosen; at its end the next one in the list plays, the list's end the end.  A file given (the
 * Desktop's double click) plays at once, the list's own song if it is one.  The sound is mpv's (libmpv: FFmpeg's
 * decoders, ALSA), with no picture.  mpv's thread only sets a flag; a timer (TTimer) reads its events.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Open... ^O, Reload the songs ^R, Quit ^Q
 *   Playback: Play / Pause (Space), Next ^Right, Previous ^Left, Forward 10 seconds (Right), Back 10 seconds
 *   (Left), Louder, Softer
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("MUSIC: ...").
 */
#include <aesxcl.h>
#include <dirent.h>
#include <limits.h>
#include <mpv/client.h>
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
#include <libavutil/log.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TICK_MS 20
#define EVENTS_MS 40                        /* (mpv's events: the longest at a time) */
#define POS_MAX 1000                        /* the position bar's steps */
#define NCOLS 4

typedef struct Song {
    char *path, *title, *artist, *album;
    int track;
    double length;
} Song;

static struct {
    AxControl *form, *list, *bottom, *now, *prev, *play, *next, *pos, *time, *volume, *timer;
    AxControl *m_file, *m_open, *m_reload, *m_quit, *m_playback, *m_play, *m_next, *m_prev, *m_forward, *m_back,
              *m_louder, *m_softer;
    mpv_handle *mpv;
    volatile int events_due;                /* (set by mpv's thread) */
    Song *songs;
    int nsongs, cap;
    int playing;                            /* the song's row, -1 none (a file not in the list: nsongs) */
    Song extra;                             /* a file given that is not one of the list's */
    int sort_col, sort_desc;
    double duration, at;
    int paused, loaded;
    int setting;                            /* (the bars moved by the program: no seek) */
    int busy;                               /* (the timer's work under way) */
    double clicked;                         /* (a row's click: its time, for the double click) */
    const char *arg;
    int trace, args_due;
    char music[1024];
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
    printf("MUSIC: ");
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

/* ---- the songs ---- */

static const char *const AUDIO[] = { "mp3", "flac", "ogg", "oga", "opus", "m4a", "aac", "wav", "wma", "aiff", "aif" };
#define NAUDIO (int)(sizeof(AUDIO) / sizeof(AUDIO[0]))

static int is_audio(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot)
        return 0;
    for (int k = 0; k < NAUDIO; k++)
        if (!strcasecmp(dot + 1, AUDIO[k]))
            return 1;
    return 0;
}

static char *tag(AVFormatContext *fc, const char *key)
{
    AVDictionaryEntry *e = av_dict_get(fc->metadata, key, NULL, 0);
    for (unsigned k = 0; !e && k < fc->nb_streams; k++)     /* Ogg's and Opus's: the stream's */
        e = av_dict_get(fc->streams[k]->metadata, key, NULL, 0);
    return e && e->value[0] ? strdup(e->value) : NULL;
}

/* a song's tags and length, its file's name for a title it has not */
static void song_read(Song *s, const char *path)
{
    AVFormatContext *fc = NULL;
    memset(s, 0, sizeof(*s));
    s->path = strdup(path);
    if (avformat_open_input(&fc, path, NULL, NULL) == 0) {
        if (avformat_find_stream_info(fc, NULL) >= 0 && fc->duration > 0)
            s->length = (double)fc->duration / AV_TIME_BASE;
        s->title = tag(fc, "title");
        s->artist = tag(fc, "artist");
        s->album = tag(fc, "album");
        char *t = tag(fc, "track");
        s->track = t ? atoi(t) : 0;
        free(t);
        avformat_close_input(&fc);
    }
    if (!s->title) {
        const char *b = strrchr(path, '/');
        s->title = strdup(b ? b + 1 : path);
        char *dot = strrchr(s->title, '.');
        if (dot)
            *dot = 0;
    }
    if (!s->artist)
        s->artist = strdup("");
    if (!s->album)
        s->album = strdup("");
}

static void song_free(Song *s)
{
    free(s->path);
    free(s->title);
    free(s->artist);
    free(s->album);
    memset(s, 0, sizeof(*s));
}

static void scan(const char *dir, int depth)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    if (!d)
        return;
    while ((e = readdir(d)) != NULL) {
        char p[2048];
        struct stat st;
        if (e->d_name[0] == '.')
            continue;
        snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        if (stat(p, &st) != 0)
            continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth < 4)
                scan(p, depth + 1);
        } else if (S_ISREG(st.st_mode) && is_audio(e->d_name)) {
            if (app.nsongs == app.cap) {
                int cap = app.cap ? app.cap * 2 : 64;
                Song *n = realloc(app.songs, (size_t)cap * sizeof(Song));
                if (!n)
                    break;
                app.songs = n;
                app.cap = cap;
            }
            song_read(&app.songs[app.nsongs++], p);
        }
    }
    closedir(d);
}

static int text_cmp(const char *a, const char *b)
{
    if (!*a != !*b)                         /* the ones without one last */
        return *a ? -1 : 1;
    return strcasecmp(a, b);
}

static int g_col, g_desc;

static int song_cmp(const void *pa, const void *pb)
{
    const Song *a = pa, *b = pb;
    int r = 0;
    switch (g_col) {
    case 0: r = text_cmp(a->title, b->title); break;
    case 2: r = text_cmp(a->album, b->album); break;
    case 3: r = a->length < b->length ? -1 : a->length > b->length; break;
    default: break;
    }
    if (!r) {                               /* artist, album, track, title */
        r = text_cmp(a->artist, b->artist);
        if (!r)
            r = text_cmp(a->album, b->album);
        if (!r)
            r = a->track - b->track;
        if (!r)
            r = text_cmp(a->title, b->title);
        if (!r)
            r = strcmp(a->path, b->path);
    }
    return g_desc ? -r : r;
}

static void sort_songs(void)
{
    char *cur = app.playing >= 0 && app.playing < app.nsongs ? app.songs[app.playing].path : NULL;
    g_col = app.sort_col;
    g_desc = app.sort_desc;
    qsort(app.songs, (size_t)app.nsongs, sizeof(Song), song_cmp);
    if (cur)                                /* the one playing followed to its new row */
        for (int k = 0; k < app.nsongs; k++)
            if (app.songs[k].path == cur)
                app.playing = k;
}

static Song *current(void)
{
    if (app.playing >= 0 && app.playing < app.nsongs)
        return &app.songs[app.playing];
    return app.playing == app.nsongs && app.extra.path ? &app.extra : NULL;
}

static void hms(double s, char *out, size_t n)
{
    int t = s > 0 ? (int)(s + 0.5) : 0;
    if (t >= 3600)
        snprintf(out, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else
        snprintf(out, n, "%d:%02d", t / 60, t % 60);
}

/* ---- the list ---- */

/* a row's first column: the one playing marked by a bullet (Noto Sans has no note) */
static void row_title(int k, char *out, size_t n)
{
    snprintf(out, n, "%s%s", k == app.playing ? "\xE2\x80\xA2 " : "", app.songs[k].title);
}

/* every row's words again (the songs read or sorted) */
static void fill_list(void)
{
    char t[600];
    ax_begin_update(app.list);
    ax_items_clear(app.list);
    for (int k = 0; k < app.nsongs; k++) {
        row_title(k, t, sizeof(t));
        int i = ax_items_add(app.list, t);
        ax_set_sub_item(app.list, i, 0, app.songs[k].artist);
        ax_set_sub_item(app.list, i, 1, app.songs[k].album);
        hms(app.songs[k].length, t, sizeof(t));
        ax_set_sub_item(app.list, i, 2, t);
    }
    ax_end_update(app.list);
}

/* the rows' bullets (the one playing changed) */
static void mark_rows(void)
{
    char t[600];
    ax_begin_update(app.list);
    for (int k = 0; k < app.nsongs && k < ax_items_count(app.list); k++) {
        row_title(k, t, sizeof(t));
        if (strcmp(ax_item(app.list, k), t))
            ax_set_item(app.list, k, t);
    }
    ax_end_update(app.list);
}

/* the columns' titles (made the first time: the time right-aligned), the sorted one's marked by its header's
 * arrow */
static void columns(void)
{
    static const char *const ids[NCOLS] = { "TXT_COL_TITLE", "TXT_COL_ARTIST", "TXT_COL_ALBUM", "TXT_COL_TIME" };
    static const int w0[NCOLS] = { 230, 150, 150, 60 };
    if (ax_sections_count(app.list) != NCOLS)
        for (int k = 0; k < NCOLS; k++) {
            ax_columns_add(app.list, T(ids[k]), w0[k]);
            ax_set_section_alignment(app.list, k, k == 3 ? AX_TARIGHTJUSTIFY : AX_TALEFTJUSTIFY);
        }
    for (int k = 0; k < NCOLS; k++) {
        ax_set_section_text(app.list, k, T(ids[k]));
        ax_set_section_sort(app.list, k, k != app.sort_col ? 0 : app.sort_desc ? -1 : 1);
    }
}

static int selected(void)
{
    int r = ax_item_index(app.list);
    return r >= 0 && r < app.nsongs ? r : -1;
}

/* the songs read again; the one playing kept playing: its new row, or the extra one when it is gone */
static void load_songs(void)
{
    Song *s = current();
    char *cur = s ? strdup(s->path) : NULL;
    int was_extra = s == &app.extra;
    for (int k = 0; k < app.nsongs; k++)
        song_free(&app.songs[k]);
    app.nsongs = 0;
    app.playing = -1;
    scan(app.music, 0);
    sort_songs();
    if (cur) {
        for (int k = 0; k < app.nsongs && app.playing < 0; k++)
            if (!strcmp(app.songs[k].path, cur))
                app.playing = k;
        if (app.playing < 0) {
            if (!was_extra) {
                song_free(&app.extra);
                song_read(&app.extra, cur);
            }
            app.playing = app.nsongs;
        }
        free(cur);
    }
    fill_list();
    if (app.nsongs)                         /* the first chosen: Return or Play plays it */
        ax_set_item_index(app.list, app.playing >= 0 && app.playing < app.nsongs ? app.playing : 0);
    trace("%d songs in %s", app.nsongs, app.music);
    for (int k = 0; k < app.nsongs; k++)
        trace("song %d: %s | %s | %s | %d | %.1f s", k, app.songs[k].title, app.songs[k].artist,
              app.songs[k].album, app.songs[k].track, app.songs[k].length);
}

/* ---- mpv ---- */

static void on_wakeup(void *data)
{
    (void)data;
    __atomic_store_n(&app.events_due, 1, __ATOMIC_RELEASE);
}

static void start_mpv(void)
{
    app.mpv = mpv_create();
    if (!app.mpv)
        return;
    mpv_set_option_string(app.mpv, "vid", "no");            /* sound alone: no cover art, no window of mpv's */
    mpv_set_option_string(app.mpv, "audio-display", "no");
    mpv_set_option_string(app.mpv, "ao", "alsa");
    mpv_set_option_string(app.mpv, "idle", "yes");
    mpv_set_option_string(app.mpv, "input-default-bindings", "no");
    mpv_set_option_string(app.mpv, "config", "no");
    mpv_set_option_string(app.mpv, "terminal", "no");
    if (mpv_initialize(app.mpv) < 0) {
        mpv_destroy(app.mpv);
        app.mpv = NULL;
        return;
    }
    mpv_observe_property(app.mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app.mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app.mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(app.mpv, 4, "volume", MPV_FORMAT_DOUBLE);
    mpv_set_wakeup_callback(app.mpv, on_wakeup, NULL);
}

static void cmd(const char *a, const char *b, const char *c)
{
    const char *v[] = { a, b, c, NULL };
    if (app.mpv)
        mpv_command(app.mpv, v);
}

static long long mono_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void time_line(void)
{
    char a[16], b[16], t[48];
    hms(app.at, a, sizeof(a));
    hms(app.duration, b, sizeof(b));
    snprintf(t, sizeof(t), "%s / %s", a, b);
    ax_set_caption(app.time, t);
    app.setting = 1;
    ax_set_position(app.pos, app.duration > 0 ? (int)(app.at / app.duration * POS_MAX + 0.5) : 0);
    app.setting = 0;
}

static void now_line(void)
{
    Song *s = current();
    char t[700];
    if (!s)
        snprintf(t, sizeof(t), "%s", T("TXT_NOTHING"));
    else if (s->artist[0])
        snprintf(t, sizeof(t), T("TXT_NOW_BY"), s->title, s->artist);
    else
        snprintf(t, sizeof(t), "%s", s->title);
    ax_set_caption(app.now, t);
}

static void title(void)
{
    Song *s = current();
    char t[700];
    if (s) {
        snprintf(t, sizeof(t), T("TXT_TITLE"), s->title);
        ax_set_caption(app.form, t);
    } else {
        ax_set_caption(app.form, T("TXT_MUSIC"));
    }
}

/* row's song played (nsongs: the extra one) */
static void play_row(int row)
{
    Song *s;
    app.playing = row;
    s = current();
    if (!s || !app.mpv)
        return;
    const char *v[] = { "loadfile", s->path, NULL };
    app.at = 0;
    app.duration = s->length;
    app.loaded = 0;
    mpv_command(app.mpv, v);
    mpv_set_property_string(app.mpv, "pause", "no");
    title();
    now_line();
    time_line();
    if (row < app.nsongs)
        ax_set_item_index(app.list, row);
    mark_rows();
    trace("play %d: %s", row, s->path);
}

static void stop(void)
{
    cmd("stop", NULL, NULL);
    app.playing = -1;
    app.at = app.duration = 0;
    title();
    now_line();
    time_line();
    mark_rows();
}

static void next(int step)
{
    int n = app.playing + step;
    if (app.playing == app.nsongs || app.playing < 0)      /* the extra one, or none: the list from its start */
        n = step > 0 ? 0 : app.nsongs - 1;
    if (n < 0 || n >= app.nsongs) {
        trace("the list's end");
        stop();
        return;
    }
    play_row(n);
}

/* mpv's events: the time line drawn once, after them, and EVENTS_MS at the most.  Drawn for each, a slow machine had
 * the next position there before the line was drawn: the loop never ended while a file played, the window's keys and
 * clicks waiting for its end. */
static void events(void)
{
    int line = 0, n = 0;
    long long from = mono_ms();
    for (;;) {
        if (n++ && mono_ms() - from >= EVENTS_MS) {   /* the rest at the next tick, the window's own events first */
            __atomic_store_n(&app.events_due, 1, __ATOMIC_RELEASE);
            break;
        }
        mpv_event *ev = mpv_wait_event(app.mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE)
            break;
        switch (ev->event_id) {
        case MPV_EVENT_FILE_LOADED: {
            char *codec = mpv_get_property_string(app.mpv, "audio-codec-name");
            Song *s = current();
            app.loaded = 1;
            mpv_get_property(app.mpv, "duration", MPV_FORMAT_DOUBLE, &app.duration);
            trace("playing %s: %s by %s, %.1f s, %s", s ? s->path : "?", s ? s->title : "?",
                  s && s->artist[0] ? s->artist : "-", app.duration, codec ? codec : "none");
            mpv_free(codec);
            break;
        }
        case MPV_EVENT_END_FILE: {
            mpv_event_end_file *ef = ev->data;
            if (ef->reason == MPV_END_FILE_REASON_ERROR) {
                Song *s = current();
                trace("not played %s: %s", s ? s->path : "?", mpv_error_string(ef->error));
                next(1);
            } else if (ef->reason == MPV_END_FILE_REASON_EOF) {
                trace("ended %d", app.playing);
                next(1);
            }
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE: {
            mpv_event_property *p = ev->data;
            if (!p->data)
                break;
            if (!strcmp(p->name, "time-pos")) {
                double was = app.at;
                app.at = *(double *)p->data;
                if ((int)was != (int)app.at)
                    trace("at %d s", (int)app.at);
                line = 1;
            } else if (!strcmp(p->name, "duration")) {
                app.duration = *(double *)p->data;
                line = 1;
            } else if (!strcmp(p->name, "pause")) {
                app.paused = *(int *)p->data;
                ax_set_caption(app.play, T(app.paused ? "TXT_PLAY" : "TXT_PAUSE"));
                if (app.loaded)
                    trace("%s", app.paused ? "paused" : "resumed");
            } else if (!strcmp(p->name, "volume")) {
                app.setting = 1;
                ax_set_position(app.volume, (int)(*(double *)p->data + 0.5));
                app.setting = 0;
            }
            break;
        }
        default:
            break;
        }
    }
    if (line)
        time_line();
}

/* ---- the window ---- */

/* a row clicked; a double click on a row (its click this moment): that song */
static void on_row_click(AxControl *s, void *d)
{
    app.clicked = now_s();
}

static void on_dbl_click(AxControl *s, void *d)
{
    int r = selected();
    if (r >= 0 && now_s() - app.clicked < 0.25) {
        app.clicked = 0;
        play_row(r);
    }
}

static void on_column(AxControl *s, void *d)
{
    int col = ax_clicked_section(s);
    if (col < 0 || col >= NCOLS)
        return;
    if (col == app.sort_col)
        app.sort_desc = !app.sort_desc;
    else {
        app.sort_col = col;
        app.sort_desc = 0;
    }
    int sel = selected();
    char *keep = sel >= 0 ? app.songs[sel].path : NULL;
    sort_songs();
    fill_list();
    columns();
    for (int k = 0; keep && k < app.nsongs; k++)     /* the one chosen stays chosen */
        if (app.songs[k].path == keep)
            ax_set_item_index(app.list, k);
    trace("sorted by column %d%s", col, app.sort_desc ? ", descending" : "");
}

static void on_play(AxControl *s, void *d)
{
    if (current())
        cmd("cycle", "pause", NULL);
    else {                                  /* none playing: the one chosen, else the first */
        int r = selected();
        if (r >= 0 || app.nsongs)
            play_row(r >= 0 ? r : 0);
    }
}

static void on_return(void)
{
    int r = selected();
    if (r >= 0)
        play_row(r);
}

static void on_next(AxControl *s, void *d)
{
    if (current())
        next(1);
}

static void on_prev(AxControl *s, void *d)
{
    if (!current())
        return;
    if (app.at > 3)                         /* the song's start first, as a player does */
        cmd("seek", "0", "absolute");
    else
        next(-1);
}

static void on_forward(AxControl *s, void *d) { cmd("seek", "10", "relative"); }
static void on_back(AxControl *s, void *d) { cmd("seek", "-10", "relative"); }
static void on_louder(AxControl *s, void *d) { cmd("add", "volume", "10"); }
static void on_softer(AxControl *s, void *d) { cmd("add", "volume", "-10"); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }
static void on_reload(AxControl *s, void *d) { load_songs(); }

/* a file played: the list's song if it is one, else the extra one (after the list) */
static void open_file(const char *path)
{
    char real[PATH_MAX];
    const char *p = realpath(path, real) ? real : path;
    for (int k = 0; k < app.nsongs; k++) {
        char r2[PATH_MAX];
        if (!strcmp(app.songs[k].path, p) || (realpath(app.songs[k].path, r2) && !strcmp(r2, p))) {
            play_row(k);
            return;
        }
    }
    song_free(&app.extra);
    song_read(&app.extra, p);
    play_row(app.nsongs);
}

static void on_open(AxControl *s, void *d)
{
    AxControl *dlg = ax_create(AX_OPENDIALOG, app.form, "OpenDialog");
    ax_set_title(dlg, T("TXT_OPEN"));
    ax_set_initial_dir(dlg, app.music);
    ax_set_options(dlg, AX_OFFILEMUSTEXIST);
    if (ax_execute(dlg) && ax_file_name(dlg)[0])
        open_file(ax_file_name(dlg));
    ax_free(dlg);
}

/* the window's keys (the form's first: KeyPreview): Space, Return, Ctrl+Right and Ctrl+Left, Right and Left
 * (Up and Down move through the list) */
static void on_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int scan = *key >> 8, ctrl = (shift & AX_SSCTRL) != 0;
    if (shift & AX_SSALT)
        return;
    if (scan == 0x74 || (scan == 0x4D && ctrl))             /* (GEM's Ctrl+Right is 74h, Ctrl+Left 73h) */
        on_next(NULL, NULL);
    else if (scan == 0x73 || (scan == 0x4B && ctrl))
        on_prev(NULL, NULL);
    else if (ctrl)
        return;
    else if (scan == 0x39)
        on_play(NULL, NULL);
    else if (scan == 0x1C || scan == 0x72)
        on_return();
    else if (scan == 0x4D)
        on_forward(NULL, NULL);
    else if (scan == 0x4B)
        on_back(NULL, NULL);
    else
        return;
    *key = 0;
}

static void on_pos(AxControl *s, void *d)
{
    char v[32];
    if (app.setting || app.duration <= 0)
        return;
    snprintf(v, sizeof(v), "%.2f", ax_position(s) * 100.0 / POS_MAX);
    cmd("seek", v, "absolute-percent");
}

static void on_volume(AxControl *s, void *d)
{
    double v = ax_position(s);
    if (app.setting || !app.mpv)
        return;
    mpv_set_property(app.mpv, "volume", MPV_FORMAT_DOUBLE, &v);
}

static void on_tick(AxControl *s, void *d)
{
    if (app.busy)
        return;
    app.busy = 1;
    if (app.args_due) {
        app.args_due = 0;
        if (app.arg && app.arg[0])
            open_file(app.arg);
    }
    if (app.mpv && __atomic_exchange_n(&app.events_due, 0, __ATOMIC_ACQ_REL))
        events();
    app.busy = 0;
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    title();
    now_line();
    columns();
    ax_set_caption(app.play, T(app.paused || !current() ? "TXT_PLAY" : "TXT_PAUSE"));
    ax_set_caption(app.prev, T("TXT_PREV_BTN"));
    ax_set_caption(app.next, T("TXT_NEXT_BTN"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_open, T("TXT_OPEN_DOTS"));
    ax_set_caption(app.m_reload, T("TXT_RELOAD"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_playback, T("TXT_PLAYBACK"));
    ax_set_caption(app.m_play, T("TXT_PLAY_PAUSE"));
    ax_set_caption(app.m_next, T("TXT_NEXT"));
    ax_set_caption(app.m_prev, T("TXT_PREVIOUS"));
    ax_set_caption(app.m_forward, T("TXT_FORWARD"));
    ax_set_caption(app.m_back, T("TXT_BACK"));
    ax_set_caption(app.m_louder, T("TXT_LOUDER"));
    ax_set_caption(app.m_softer, T("TXT_SOFTER"));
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
    const int W = 622, LIST = 320, BOTTOM = 6 + 20 + 6 + 34;
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "MusicForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, W, 6 + LIST + BOTTOM);
    ax_set_left(f, 120);
    ax_set_top(f, 70);
    ax_set_key_preview(f, 1);
    ax_on_key_down(f, on_key, NULL);

    /* under the list: the song playing; Previous, Play/Pause, Next, the position, the time, the volume */
    app.bottom = ax_create(AX_PANEL, f, "Bottom");
    ax_set_bevel_outer(app.bottom, AX_BVNONE);
    ax_set_caption(app.bottom, "");
    ax_set_bounds(app.bottom, 0, 6 + LIST, W, BOTTOM);
    ax_set_align(app.bottom, AX_ALBOTTOM);
    app.now = ax_create(AX_LABEL, app.bottom, "Now");
    ax_set_bounds(app.now, 6, 6, W - 12, 20);
    ax_set_anchors(app.now, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    app.prev = ax_create(AX_BUTTON, app.bottom, "Prev");
    ax_set_bounds(app.prev, 6, 32, 40, 28);
    ax_on_click(app.prev, on_prev, NULL);
    app.play = ax_create(AX_BUTTON, app.bottom, "Play");
    ax_set_bounds(app.play, 6 + 40 + 4, 32, 80, 28);
    ax_on_click(app.play, on_play, NULL);
    app.next = ax_create(AX_BUTTON, app.bottom, "Next");
    ax_set_bounds(app.next, 6 + 40 + 4 + 80 + 4, 32, 40, 28);
    ax_on_click(app.next, on_next, NULL);
    app.volume = ax_create(AX_TRACKBAR, app.bottom, "Volume");
    ax_set_bounds(app.volume, W - 6 - 80, 31, 80, 30);
    ax_set_anchors(app.volume, AX_AKTOP | AX_AKRIGHT);
    ax_set_max(app.volume, 100);
    ax_set_frequency(app.volume, 0);
    ax_set_position(app.volume, 100);
    ax_on_change(app.volume, on_volume, NULL);
    app.time = ax_create(AX_LABEL, app.bottom, "Time");
    ax_set_bounds(app.time, W - 6 - 80 - 8 - 140, 38, 140, 20);
    ax_set_anchors(app.time, AX_AKTOP | AX_AKRIGHT);
    ax_set_alignment(app.time, AX_TACENTER);
    int px = 6 + 40 + 4 + 80 + 4 + 40 + 8;
    app.pos = ax_create(AX_TRACKBAR, app.bottom, "Position");
    ax_set_bounds(app.pos, px, 31, W - px - (6 + 80 + 8 + 140 + 8), 30);
    ax_set_anchors(app.pos, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    ax_set_max(app.pos, POS_MAX);
    ax_set_frequency(app.pos, 0);
    ax_set_line_size(app.pos, POS_MAX / 50);
    ax_on_change(app.pos, on_pos, NULL);

    /* the songs */
    app.list = ax_create(AX_LISTVIEW, f, "Songs");
    ax_set_bounds(app.list, 6, 6, W - 12, LIST);
    ax_set_align(app.list, AX_ALCLIENT);
    ax_set_view_style(app.list, AX_VSREPORT);
    ax_set_row_select(app.list, 1);
    ax_set_grid_lines(app.list, 1);
    ax_on_click(app.list, on_row_click, NULL);
    ax_on_dbl_click(app.list, on_dbl_click, NULL);
    ax_on_column_click(app.list, on_column, NULL);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_open = item(app.m_file, "OpenItem", "Ctrl+O", on_open);
    app.m_reload = item(app.m_file, "ReloadItem", "Ctrl+R", on_reload);
    ax_set_caption(item(app.m_file, "Line1", NULL, NULL), "-");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_playback = item(menu, "PlaybackMenu", NULL, NULL);
    app.m_play = item(app.m_playback, "PlayItem", NULL, on_play);
    app.m_next = item(app.m_playback, "NextItem", NULL, on_next);
    app.m_prev = item(app.m_playback, "PrevItem", NULL, on_prev);
    app.m_forward = item(app.m_playback, "ForwardItem", NULL, on_forward);
    app.m_back = item(app.m_playback, "BackItem", NULL, on_back);
    app.m_louder = item(app.m_playback, "LouderItem", NULL, on_louder);
    app.m_softer = item(app.m_playback, "SofterItem", NULL, on_softer);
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
    app.trace = getenv("AXTRACE") != NULL;
    app.playing = -1;
    app.sort_col = -1;                      /* no column's: artist, album, track and title */
    snprintf(app.music, sizeof(app.music), "%s/Music", home && *home ? home : "/tmp");
    if (argc > 1)
        app.arg = argv[1];
    av_log_set_level(AV_LOG_QUIET);
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "MUSIC: no AES\n");
        return 1;
    }
    words();
    make_form();
    start_mpv();
    load_songs();
    time_line();
    ax_set_focus(app.list);
    trace("ready%s", app.mpv ? "" : ", no mpv");
    app.args_due = 1;
    ax_run();
    trace("ended");
    if (app.mpv)
        mpv_terminate_destroy(app.mpv);
    for (int k = 0; k < app.nsongs; k++)
        song_free(&app.songs[k]);
    free(app.songs);
    song_free(&app.extra);
    ax_done();
    return 0;
}
