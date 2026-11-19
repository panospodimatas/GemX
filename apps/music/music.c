/*
 * music.c - MUSIC.PRG, Gem-X's music player (owed from X11; D23): the person's songs in a NAppGUI window, libmpv's
 * sound
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     MUSIC [file]
 *
 * One window: the songs of ~/Music (its folders too, four deep) in a list -- title, artist, album, length, read
 * from each file's tags by FFmpeg (libavformat), the file's name when it has none -- sorted by artist, album, track
 * and title, or by the column clicked; under it the song playing, Previous, Play/Pause, Next, where it is (a bar to
 * move through it), its time and the volume.  A double click or Return plays the song chosen; at its end the next
 * one in the list plays, the list's end the end.  A file given (the Desktop's double click) plays at once, the
 * list's own song if it is one.  The sound is mpv's (libmpv: FFmpeg's decoders, ALSA), with no picture.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Open... ^O, Reload the songs ^R, Quit ^Q
 *   Playback: Play / Pause (Space), Next ^Right, Previous ^Left, Forward 10 seconds (Right), Back 10 seconds
 *   (Left), Louder (Up), Softer (Down)
 *
 * Its words are NAppGUI's resources (res/res_music: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("MUSIC: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <dirent.h>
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
#include "res_music.h"

#define TAG0 1000

typedef struct _song_t {
    char *path, *title, *artist, *album;
    int track;
    double length;
} Song;

typedef struct _app_t {
    Window *window;
    Menu *menu;
    TableView *table;
    Label *now, *time;
    Button *prev, *play, *next;
    Slider *pos, *volume;
    mpv_handle *mpv;
    volatile int events_due;                /* (set by mpv's thread) */
    Song *songs;
    int nsongs, cap;
    int playing;                            /* the song's row, -1 none (a file not in the list: nsongs) */
    Song extra;                             /* a file given that is not one of the list's */
    int sort_col, sort_desc;
    double duration, at;
    int paused, loaded;
    bool_t trace, args_due;
    uint32_t last_row;
    double last_click;
    char cell[512];
    char music[1024];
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
    printf("MUSIC: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static double i_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* ---- the songs ---- */

static const char *const AUDIO[] = { "mp3", "flac", "ogg", "oga", "opus", "m4a", "aac", "wav", "wma", "aiff", "aif" };
#define NAUDIO (int)(sizeof(AUDIO) / sizeof(AUDIO[0]))

static int i_is_audio(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot)
        return 0;
    for (int k = 0; k < NAUDIO; k++)
        if (!strcasecmp(dot + 1, AUDIO[k]))
            return 1;
    return 0;
}

static char *i_tag(AVFormatContext *fc, const char *key)
{
    AVDictionaryEntry *e = av_dict_get(fc->metadata, key, NULL, 0);
    for (unsigned k = 0; !e && k < fc->nb_streams; k++)     /* Ogg's and Opus's: the stream's */
        e = av_dict_get(fc->streams[k]->metadata, key, NULL, 0);
    return e && e->value[0] ? strdup(e->value) : NULL;
}

/* a song's tags and length, its file's name for a title it has not */
static void i_read(Song *s, const char *path)
{
    AVFormatContext *fc = NULL;
    memset(s, 0, sizeof(*s));
    s->path = strdup(path);
    if (avformat_open_input(&fc, path, NULL, NULL) == 0) {
        if (avformat_find_stream_info(fc, NULL) >= 0 && fc->duration > 0)
            s->length = (double)fc->duration / AV_TIME_BASE;
        s->title = i_tag(fc, "title");
        s->artist = i_tag(fc, "artist");
        s->album = i_tag(fc, "album");
        char *t = i_tag(fc, "track");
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

static void i_free(Song *s)
{
    free(s->path);
    free(s->title);
    free(s->artist);
    free(s->album);
    memset(s, 0, sizeof(*s));
}

static void i_scan(App *app, const char *dir, int depth)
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
                i_scan(app, p, depth + 1);
        } else if (S_ISREG(st.st_mode) && i_is_audio(e->d_name)) {
            if (app->nsongs == app->cap) {
                int cap = app->cap ? app->cap * 2 : 64;
                Song *n = realloc(app->songs, (size_t)cap * sizeof(Song));
                if (!n)
                    break;
                app->songs = n;
                app->cap = cap;
            }
            i_read(&app->songs[app->nsongs++], p);
        }
    }
    closedir(d);
}

static int i_text_cmp(const char *a, const char *b)
{
    if (!*a != !*b)                         /* the ones without one last */
        return *a ? -1 : 1;
    return strcasecmp(a, b);
}

static int g_col, g_desc;

static int i_song_cmp(const void *pa, const void *pb)
{
    const Song *a = pa, *b = pb;
    int r = 0;
    switch (g_col) {
    case 0: r = i_text_cmp(a->title, b->title); break;
    case 2: r = i_text_cmp(a->album, b->album); break;
    case 3: r = a->length < b->length ? -1 : a->length > b->length; break;
    default: break;
    }
    if (!r) {                               /* artist, album, track, title */
        r = i_text_cmp(a->artist, b->artist);
        if (!r)
            r = i_text_cmp(a->album, b->album);
        if (!r)
            r = a->track - b->track;
        if (!r)
            r = i_text_cmp(a->title, b->title);
        if (!r)
            r = strcmp(a->path, b->path);
    }
    return g_desc ? -r : r;
}

static void i_sort(App *app)
{
    char *cur = app->playing >= 0 && app->playing < app->nsongs ? app->songs[app->playing].path : NULL;
    g_col = app->sort_col;
    g_desc = app->sort_desc;
    qsort(app->songs, (size_t)app->nsongs, sizeof(Song), i_song_cmp);
    if (cur)                                /* the one playing followed to its new row */
        for (int k = 0; k < app->nsongs; k++)
            if (app->songs[k].path == cur)
                app->playing = k;
}

static Song *i_current(App *app);
static int i_selected(App *app);

/* the songs read again; the one playing kept playing: its new row, or the extra one when it is gone */
static void i_load_songs(App *app)
{
    Song *s = i_current(app);
    char *cur = s ? strdup(s->path) : NULL;
    int was_extra = s == &app->extra;
    for (int k = 0; k < app->nsongs; k++)
        i_free(&app->songs[k]);
    app->nsongs = 0;
    app->playing = -1;
    i_scan(app, app->music, 0);
    i_sort(app);
    if (cur) {
        for (int k = 0; k < app->nsongs && app->playing < 0; k++)
            if (!strcmp(app->songs[k].path, cur))
                app->playing = k;
        if (app->playing < 0) {
            if (!was_extra) {
                i_free(&app->extra);
                i_read(&app->extra, cur);
            }
            app->playing = app->nsongs;
        }
        free(cur);
    }
    tableview_update(app->table);
    if (app->nsongs && i_selected(app) < 0) {      /* the first chosen: Return or Play plays it */
        uint32_t r = app->playing >= 0 && app->playing < app->nsongs ? (uint32_t)app->playing : 0;
        tableview_select(app->table, &r, 1);
    }
    i_trace(app, "%d songs in %s", app->nsongs, app->music);
    for (int k = 0; k < app->nsongs; k++)
        i_trace(app, "song %d: %s | %s | %s | %d | %.1f s", k, app->songs[k].title, app->songs[k].artist,
                app->songs[k].album, app->songs[k].track, app->songs[k].length);
}

static Song *i_current(App *app)
{
    if (app->playing >= 0 && app->playing < app->nsongs)
        return &app->songs[app->playing];
    return app->playing == app->nsongs && app->extra.path ? &app->extra : NULL;
}

/* ---- mpv ---- */

static void i_wakeup(void *data)
{
    App *app = data;
    __atomic_store_n(&app->events_due, 1, __ATOMIC_RELEASE);
}

static void i_mpv(App *app)
{
    app->mpv = mpv_create();
    if (!app->mpv)
        return;
    mpv_set_option_string(app->mpv, "vid", "no");           /* sound alone: no cover art, no window of mpv's */
    mpv_set_option_string(app->mpv, "audio-display", "no");
    mpv_set_option_string(app->mpv, "ao", "alsa");
    mpv_set_option_string(app->mpv, "idle", "yes");
    mpv_set_option_string(app->mpv, "input-default-bindings", "no");
    mpv_set_option_string(app->mpv, "config", "no");
    mpv_set_option_string(app->mpv, "terminal", "no");
    if (mpv_initialize(app->mpv) < 0) {
        mpv_destroy(app->mpv);
        app->mpv = NULL;
        return;
    }
    mpv_observe_property(app->mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app->mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app->mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(app->mpv, 4, "volume", MPV_FORMAT_DOUBLE);
    mpv_set_wakeup_callback(app->mpv, i_wakeup, app);
}

static void i_cmd(App *app, const char *a, const char *b, const char *c)
{
    const char *cmd[] = { a, b, c, NULL };
    if (app->mpv)
        mpv_command(app->mpv, cmd);
}

static void i_hms(double s, char *out, size_t n)
{
    int t = s > 0 ? (int)(s + 0.5) : 0;
    if (t >= 3600)
        snprintf(out, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else
        snprintf(out, n, "%d:%02d", t / 60, t % 60);
}

static void i_time_line(App *app)
{
    char a[16], b[16], t[48];
    i_hms(app->at, a, sizeof(a));
    i_hms(app->duration, b, sizeof(b));
    snprintf(t, sizeof(t), "%s / %s", a, b);
    label_text(app->time, t);
    slider_value(app->pos, app->duration > 0 ? (real32_t)(app->at / app->duration) : 0);
}

static void i_now_line(App *app)
{
    Song *s = i_current(app);
    char t[700];
    if (!s)
        snprintf(t, sizeof(t), "%s", gui_text(TXT_NOTHING));
    else if (s->artist[0])
        snprintf(t, sizeof(t), gui_text(TXT_NOW_BY), s->title, s->artist);
    else
        snprintf(t, sizeof(t), "%s", s->title);
    label_text(app->now, t);
}

/* row's song played (nsongs: the extra one) */
static void i_play_row(App *app, int row)
{
    Song *s;
    char t[700];
    app->playing = row;
    s = i_current(app);
    if (!s || !app->mpv)
        return;
    const char *cmd[] = { "loadfile", s->path, NULL };
    app->at = 0;
    app->duration = s->length;
    app->loaded = 0;
    mpv_command(app->mpv, cmd);
    mpv_set_property_string(app->mpv, "pause", "no");
    snprintf(t, sizeof(t), gui_text(TXT_TITLE), s->title);
    window_title(app->window, t);
    i_now_line(app);
    i_time_line(app);
    if (row < app->nsongs) {
        uint32_t r = (uint32_t)row;
        tableview_select(app->table, &r, 1);
        tableview_focus_row(app->table, r, ekCENTER);
    }
    tableview_update(app->table);
    i_trace(app, "play %d: %s", row, s->path);
}

static void i_stop(App *app)
{
    i_cmd(app, "stop", NULL, NULL);
    app->playing = -1;
    app->at = app->duration = 0;
    window_title(app->window, gui_text(TXT_MUSIC));
    i_now_line(app);
    i_time_line(app);
    tableview_update(app->table);
}

static void i_next(App *app, int step)
{
    int n = app->playing + step;
    if (app->playing == app->nsongs || app->playing < 0)     /* the extra one, or none: the list from its start */
        n = step > 0 ? 0 : app->nsongs - 1;
    if (n < 0 || n >= app->nsongs) {
        i_trace(app, "the list's end");
        i_stop(app);
        return;
    }
    i_play_row(app, n);
}

static void i_events(App *app)
{
    for (;;) {
        mpv_event *ev = mpv_wait_event(app->mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE)
            break;
        switch (ev->event_id) {
        case MPV_EVENT_FILE_LOADED: {
            char *codec = mpv_get_property_string(app->mpv, "audio-codec-name");
            Song *s = i_current(app);
            app->loaded = 1;
            mpv_get_property(app->mpv, "duration", MPV_FORMAT_DOUBLE, &app->duration);
            i_trace(app, "playing %s: %s by %s, %.1f s, %s", s ? s->path : "?", s ? s->title : "?",
                    s && s->artist[0] ? s->artist : "-", app->duration, codec ? codec : "none");
            mpv_free(codec);
            break;
        }
        case MPV_EVENT_END_FILE: {
            mpv_event_end_file *ef = ev->data;
            if (ef->reason == MPV_END_FILE_REASON_ERROR) {
                Song *s = i_current(app);
                i_trace(app, "not played %s: %s", s ? s->path : "?", mpv_error_string(ef->error));
                i_next(app, 1);
            } else if (ef->reason == MPV_END_FILE_REASON_EOF) {
                i_trace(app, "ended %d", app->playing);
                i_next(app, 1);
            }
            break;
        }
        case MPV_EVENT_PROPERTY_CHANGE: {
            mpv_event_property *p = ev->data;
            if (!p->data)
                break;
            if (!strcmp(p->name, "time-pos")) {
                double was = app->at;
                app->at = *(double *)p->data;
                if ((int)was != (int)app->at)
                    i_trace(app, "at %d s", (int)app->at);
                i_time_line(app);
            } else if (!strcmp(p->name, "duration")) {
                app->duration = *(double *)p->data;
                i_time_line(app);
            } else if (!strcmp(p->name, "pause")) {
                app->paused = *(int *)p->data;
                button_text(app->play, app->paused ? TXT_PLAY : TXT_PAUSE);
                if (app->loaded)
                    i_trace(app, "%s", app->paused ? "paused" : "resumed");
            } else if (!strcmp(p->name, "volume")) {
                slider_value(app->volume, (real32_t)(*(double *)p->data / 100.0));
            }
            break;
        }
        default:
            break;
        }
    }
}

/* ---- the window ---- */

static void i_OnData(App *app, Event *e)
{
    switch (event_type(e)) {
    case ekGUI_EVENT_TBL_NROWS: {
        uint32_t *n = event_result(e, uint32_t);
        *n = (uint32_t)app->nsongs;
        break;
    }
    case ekGUI_EVENT_TBL_CELL: {
        const EvTbPos *pos = event_params(e, EvTbPos);
        EvTbCell *cell = event_result(e, EvTbCell);
        const Song *s = pos->row < (uint32_t)app->nsongs ? &app->songs[pos->row] : NULL;
        app->cell[0] = 0;
        cell->align = pos->col == 3 ? ekRIGHT : ekLEFT;
        if (s) {
            switch (pos->col) {
            case 0:                         /* the one playing marked: a bullet (Noto Sans has no note) */
                snprintf(app->cell, sizeof(app->cell), "%s%s", (int)pos->row == app->playing ? "\xE2\x80\xA2 " : "",
                         s->title);
                break;
            case 1: snprintf(app->cell, sizeof(app->cell), "%s", s->artist); break;
            case 2: snprintf(app->cell, sizeof(app->cell), "%s", s->album); break;
            default: i_hms(s->length, app->cell, sizeof(app->cell)); break;
            }
        }
        cell->text = app->cell;
        break;
    }
    default:
        break;
    }
}

static int i_selected(App *app)
{
    const ArrSt(uint32_t) *sel = tableview_selected(app->table);
    if (sel && arrst_size(sel, uint32_t)) {
        uint32_t r = *arrst_get_const(sel, 0, uint32_t);
        if (r < (uint32_t)app->nsongs)
            return (int)r;
    }
    return -1;
}

/* a double click (two presses on one row within half a second): that song */
static void i_OnRowClick(App *app, Event *e)
{
    const EvTbRow *p = event_params(e, EvTbRow);
    double t = i_now();
    if (p->row == app->last_row && t - app->last_click < 0.5 && p->row < (uint32_t)app->nsongs) {
        app->last_click = 0;
        i_play_row(app, (int)p->row);
        return;
    }
    app->last_row = p->row;
    app->last_click = t;
}

static void i_OnHeader(App *app, Event *e)
{
    const EvButton *p = event_params(e, EvButton);
    int col = (int)p->index;
    if (col == app->sort_col)
        app->sort_desc = !app->sort_desc;
    else {
        app->sort_col = col;
        app->sort_desc = 0;
    }
    for (uint32_t k = 0; k < 4; k++)
        tableview_header_indicator(app->table, k, k == (uint32_t)col ? (app->sort_desc ? ekINDDOWN_ARROW : ekINDUP_ARROW) : 0);
    i_sort(app);
    tableview_update(app->table);
    i_trace(app, "sorted by column %d%s", col, app->sort_desc ? ", descending" : "");
}

static void i_mPlay(App *app, Event *e)
{
    unref(e);
    if (i_current(app))
        i_cmd(app, "cycle", "pause", NULL);
    else {                                  /* none playing: the one chosen, else the first */
        int r = i_selected(app);
        if (r >= 0 || app->nsongs)
            i_play_row(app, r >= 0 ? r : 0);
    }
}

static void i_mReturn(App *app, Event *e)
{
    int r = i_selected(app);
    unref(e);
    if (r >= 0)
        i_play_row(app, r);
}

static void i_mNext(App *app, Event *e) { unref(e); if (i_current(app)) i_next(app, 1); }
static void i_mPrev(App *app, Event *e)
{
    unref(e);
    if (!i_current(app))
        return;
    if (app->at > 3)                        /* the song's start first, as a player does */
        i_cmd(app, "seek", "0", "absolute");
    else
        i_next(app, -1);
}
static void i_mForward(App *app, Event *e) { unref(e); i_cmd(app, "seek", "10", "relative"); }
static void i_mBack(App *app, Event *e) { unref(e); i_cmd(app, "seek", "-10", "relative"); }
static void i_mLouder(App *app, Event *e) { unref(e); i_cmd(app, "add", "volume", "10"); }
static void i_mSofter(App *app, Event *e) { unref(e); i_cmd(app, "add", "volume", "-10"); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }
static void i_mReload(App *app, Event *e) { unref(e); i_load_songs(app); }

/* a file played: the list's song if it is one, else the extra one (after the list) */
static void i_open(App *app, const char *path)
{
    char real[2048];
    const char *p = realpath(path, real) ? real : path;
    for (int k = 0; k < app->nsongs; k++) {
        char r2[2048];
        if (!strcmp(app->songs[k].path, p) || (realpath(app->songs[k].path, r2) && !strcmp(r2, p))) {
            i_play_row(app, k);
            return;
        }
    }
    i_free(&app->extra);
    i_read(&app->extra, p);
    i_play_row(app, app->nsongs);
}

static void i_mOpen(App *app, Event *e)
{
    unref(e);
    const char_t *path = comwin_open_file(app->window, gui_text(TXT_OPEN), (const char_t **)AUDIO, NAUDIO, NULL, NULL);
    if (path)
        i_open(app, path);
}

static void i_OnPos(App *app, Event *e)
{
    const EvSlider *p = event_params(e, EvSlider);
    char s[32];
    if (app->duration <= 0)
        return;
    snprintf(s, sizeof(s), "%.2f", p->pos * 100.0);
    i_cmd(app, "seek", s, "absolute-percent");
}

static void i_OnVolume(App *app, Event *e)
{
    const EvSlider *p = event_params(e, EvSlider);
    double v = p->pos * 100.0;
    if (app->mpv)
        mpv_set_property(app->mpv, "volume", MPV_FORMAT_DOUBLE, &v);
}

static void i_OnClose(App *app, Event *e)
{
    unref(app);
    unref(e);
    osapp_finish();
}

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

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 3), *bar = layout_create(6, 1);
    Menu *mb = menu_create(), *file = menu_create(), *play = menu_create();
    const char *home = getenv("HOME");
    gui_respack(res_music_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->playing = -1;
    app->last_row = UINT32_MAX;
    app->sort_col = -1;                     /* no column's: artist, album, track and title */
    snprintf(app->music, sizeof(app->music), "%s/Music", home && *home ? home : "/tmp");
    av_log_set_level(AV_LOG_QUIET);

    app->table = tableview_create();
    tableview_OnData(app->table, L(i_OnData));
    tableview_OnRowClick(app->table, L(i_OnRowClick));
    tableview_OnHeaderClick(app->table, L(i_OnHeader));
    {
        const char *heads[4] = { gui_text(TXT_COL_TITLE), gui_text(TXT_COL_ARTIST), gui_text(TXT_COL_ALBUM),
                                 gui_text(TXT_COL_TIME) };
        const real32_t widths[4] = { 230, 150, 150, 60 };
        for (int k = 0; k < 4; k++) {
            uint32_t c = tableview_add_column_text(app->table);
            tableview_header_title(app->table, c, heads[k]);
            tableview_column_width(app->table, c, widths[k]);
            tableview_header_align(app->table, c, k == 3 ? ekRIGHT : ekLEFT);
        }
    }
    tableview_header_clickable(app->table, TRUE);
    tableview_size(app->table, s2df(610, 320));
    tableview_grid(app->table, FALSE, TRUE);
    app->now = label_create();
    label_text(app->now, gui_text(TXT_NOTHING));
    app->prev = button_push();
    button_text(app->prev, TXT_PREV_BTN);
    button_OnClick(app->prev, L(i_mPrev));
    app->play = button_push();
    button_text(app->play, TXT_PLAY);
    button_OnClick(app->play, L(i_mPlay));
    app->next = button_push();
    button_text(app->next, TXT_NEXT_BTN);
    button_OnClick(app->next, L(i_mNext));
    app->pos = slider_create();
    slider_OnMoved(app->pos, L(i_OnPos));
    app->time = label_create();
    label_text(app->time, "0:00:00 / 0:00:00");
    app->volume = slider_create();
    slider_value(app->volume, 1);
    slider_OnMoved(app->volume, L(i_OnVolume));
    layout_button(bar, app->prev, 0, 0);
    layout_button(bar, app->play, 1, 0);
    layout_button(bar, app->next, 2, 0);
    layout_slider(bar, app->pos, 3, 0);
    layout_label(bar, app->time, 4, 0);
    layout_slider(bar, app->volume, 5, 0);
    layout_hsize(bar, 5, 80);
    for (uint32_t k = 0; k < 5; k++)
        layout_hmargin(bar, k, k < 2 ? 4 : 8);
    layout_hexpand(bar, 3);
    layout_tableview(main, app->table, 0, 0);
    layout_label(main, app->now, 0, 1);
    layout_layout(main, bar, 0, 2);
    layout_vmargin(main, 0, 6);
    layout_vmargin(main, 1, 6);
    layout_vexpand(main, 0);
    layout_margin(main, 6);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_MUSIC));
    window_origin(app->window, v2df(120, 70));
    window_OnClose(app->window, L(i_OnClose));
    window_hotkey(app->window, ekKEY_SPACE, 0, L(i_mPlay));
    window_hotkey(app->window, ekKEY_RETURN, 0, L(i_mReturn));
    window_hotkey(app->window, ekKEY_RIGHT, CTRL, L(i_mNext));
    window_hotkey(app->window, ekKEY_LEFT, CTRL, L(i_mPrev));
    window_hotkey(app->window, ekKEY_RIGHT, 0, L(i_mForward));
    window_hotkey(app->window, ekKEY_LEFT, 0, L(i_mBack));
    i_item(file, TXT_OPEN_DOTS, L(i_mOpen), ekKEY_O, CTRL);
    i_item(file, TXT_RELOAD, L(i_mReload), ekKEY_R, CTRL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(play, TXT_PLAY_PAUSE, L(i_mPlay), ekKEY_UNDEF, 0);
    i_item(play, TXT_NEXT, L(i_mNext), ekKEY_UNDEF, 0);
    i_item(play, TXT_PREVIOUS, L(i_mPrev), ekKEY_UNDEF, 0);
    i_item(play, TXT_FORWARD, L(i_mForward), ekKEY_UNDEF, 0);
    i_item(play, TXT_BACK, L(i_mBack), ekKEY_UNDEF, 0);
    i_item(play, TXT_LOUDER, L(i_mLouder), ekKEY_UNDEF, 0);
    i_item(play, TXT_SOFTER, L(i_mSofter), ekKEY_UNDEF, 0);
    i_menu_title(mb, TXT_FILE, file);
    i_menu_title(mb, TXT_PLAYBACK, play);
    app->menu = mb;
    osapp_menubar(app->menu, app->window);
    i_mpv(app);
    i_load_songs(app);
    i_time_line(app);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->table));
    i_trace(app, "ready%s", app->mpv ? "" : ", no mpv");
    app->args_due = TRUE;
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    unref(ctime);
    if (app->args_due) {
        char arg[1024];
        app->args_due = FALSE;
        if (osapp_argc() > 1) {
            osapp_argv(1, arg, sizeof(arg));
            if (arg[0])
                i_open(app, arg);
        }
    }
    if (app->mpv && __atomic_exchange_n(&app->events_due, 0, __ATOMIC_ACQ_REL))
        i_events(app);
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    if (a->mpv)
        mpv_terminate_destroy(a->mpv);
    for (int k = 0; k < a->nsongs; k++)
        i_free(&a->songs[k]);
    free(a->songs);
    i_free(&a->extra);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.02, i_create, i_destroy, i_update, "", App)
