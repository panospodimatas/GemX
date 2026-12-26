/*
 * movies.c - MOVIES.PRG, GemX's player of films and sound (X11g; D23; on AESXCL since X22): libmpv in an AESXCL
 * form
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     MOVIES [file]
 *
 * One window: the picture, under it Play/Pause, where it is (a bar to move through it), its time and its length,
 * and the volume.  The film is mpv's (libmpv: FFmpeg's decoders, libass's subtitles, ALSA's sound): its frames
 * drawn by libmpv's software render API (MPV_RENDER_API_TYPE_SW) at the picture's size, every frame mpv says is
 * new, into a paint box's canvas -- GEM's window.  The GPU decodes when it can (VA-API, its frames copied back:
 * vaapi-copy, for the codecs mpv's hwdec-codecs names), else FFmpeg does.
 * mpv's own keys and screen controls are off: the window's are these.  A sound file plays the same, its picture
 * the window's ground.  mpv's threads only set flags; a timer (TTimer) reads its events and draws its frames.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Open... ^O, Quit ^Q
 *   Playback: Play / Pause (Space), Forward 10 seconds (Right), Back 10 seconds (Left), Louder (Up), Softer (Down)
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("MOVIES: ...").
 */
#include <aesxcl.h>
#include <limits.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define TICK_MS 20
#define EVENTS_MS 40                        /* (mpv's events: the longest at a time) */
#define POS_MAX 1000                        /* the position bar's steps */

static struct {
    AxControl *form, *paint, *bar, *play, *pos, *time, *volume, *timer;
    AxControl *m_file, *m_open, *m_quit, *m_playback, *m_play, *m_forward, *m_back, *m_louder, *m_softer;
    mpv_handle *mpv;
    mpv_render_context *rc;
    volatile int frame_due, events_due;     /* (set by mpv's threads) */
    uint32_t *buf;                          /* the last frame, 0xAARRGGBB */
    int bw, bh;
    double duration, at;
    int paused, playing, frames;
    int open_due;                           /* (its "opened" line waits for the video's size) */
    int setting;                            /* (the bars moved by the program: no seek) */
    int busy;                               /* (the timer's work under way: a message's modal loop) */
    char path[1024];
    const char *arg;
    int trace, args_due;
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
    printf("MOVIES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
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

/* a message with OK, over the window */
static void message(const char *text)
{
    AxControl *f = ax_create(AX_FORM, NULL, "MessageForm");
    ax_set_border_style(f, AX_BSDIALOG);
    ax_set_caption(f, T("TXT_MOVIES"));
    AxControl *l = ax_create(AX_LABEL, f, "Text");
    ax_set_bounds(l, 14, 14, 340, 20);
    ax_set_word_wrap(l, 1);
    ax_set_auto_size(l, 1);
    ax_set_caption(l, text);
    int h = ax_height(l) > 20 ? ax_height(l) : 20;
    AxControl *ok = ax_create(AX_BUTTON, f, "OK");
    ax_set_caption(ok, T("TXT_OK"));
    ax_set_bounds(ok, 14 + 340 - 90, 14 + h + 14, 90, 28);
    ax_set_default(ok, 1);
    ax_set_cancel(ok, 1);
    ax_set_modal_result(ok, AX_MROK);
    ax_set_client_size(f, 14 + 340 + 14, 14 + h + 14 + 28 + 14);
    ax_set_left(f, ax_left(app.form) + ax_width(app.form) / 5);
    ax_set_top(f, ax_top(app.form) + ax_height(app.form) / 5);
    ax_show_modal(f);
    ax_free(f);
}

/* ---- mpv ---- */

static void on_wakeup(void *data)
{
    (void)data;
    __atomic_store_n(&app.events_due, 1, __ATOMIC_RELEASE);
}

static void on_update(void *data)
{
    (void)data;
    __atomic_store_n(&app.frame_due, 1, __ATOMIC_RELEASE);
}

static void start_mpv(void)
{
    app.mpv = mpv_create();
    if (!app.mpv)
        return;
    mpv_set_option_string(app.mpv, "vo", "libmpv");
    /* the GPU's decoder when it has one (VA-API: the Mac mini's i965), its frames copied back for the software
     * renderer; else FFmpeg's own -- MOVIES_HWDEC (a gate's "no") overrides */
    const char *hw = getenv("MOVIES_HWDEC");
    mpv_set_option_string(app.mpv, "hwdec", hw && *hw ? hw : "vaapi-copy");
    mpv_set_option_string(app.mpv, "ao", "alsa");
    mpv_set_option_string(app.mpv, "keep-open", "yes");
    mpv_set_option_string(app.mpv, "idle", "yes");
    mpv_set_option_string(app.mpv, "input-default-bindings", "no");
    mpv_set_option_string(app.mpv, "osc", "no");
    mpv_set_option_string(app.mpv, "config", "no");
    mpv_set_option_string(app.mpv, "terminal", "no");
    if (mpv_initialize(app.mpv) < 0) {
        mpv_destroy(app.mpv);
        app.mpv = NULL;
        return;
    }
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_SW },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    if (mpv_render_context_create(&app.rc, app.mpv, params) < 0)
        app.rc = NULL;
    else
        mpv_render_context_set_update_callback(app.rc, on_update, NULL);
    mpv_observe_property(app.mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app.mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app.mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(app.mpv, 4, "volume", MPV_FORMAT_DOUBLE);
    mpv_set_wakeup_callback(app.mpv, on_wakeup, NULL);
}

static void hms(double s, char *out, size_t n)
{
    int t = s > 0 ? (int)(s + 0.5) : 0;
    if (t >= 3600)
        snprintf(out, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
    else
        snprintf(out, n, "%d:%02d", t / 60, t % 60);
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
    if (app.duration > 0) {
        app.setting = 1;
        ax_set_position(app.pos, (int)(app.at / app.duration * POS_MAX + 0.5));
        app.setting = 0;
    }
}

static void title(void)
{
    char t[1100];
    const char *b = strrchr(app.path, '/');
    if (app.path[0]) {
        snprintf(t, sizeof(t), T("TXT_TITLE"), b ? b + 1 : app.path);
        ax_set_caption(app.form, t);
    } else {
        ax_set_caption(app.form, T("TXT_MOVIES"));
    }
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
        case MPV_EVENT_FILE_LOADED:
        case MPV_EVENT_VIDEO_RECONFIG: {
            /* the "opened" line once, with the video's size: on a slow machine (arm64 under TCG) that size
             * comes with the first decoded frame (VIDEO_RECONFIG), after FILE_LOADED */
            int64_t w = 0, h = 0;
            if (ev->event_id == MPV_EVENT_FILE_LOADED) {
                app.playing = 1;
                app.open_due = 1;
            } else if (!app.open_due)
                break;
            mpv_get_property(app.mpv, "duration", MPV_FORMAT_DOUBLE, &app.duration);
            mpv_get_property(app.mpv, "width", MPV_FORMAT_INT64, &w);
            mpv_get_property(app.mpv, "height", MPV_FORMAT_INT64, &h);
            char *codec = mpv_get_property_string(app.mpv, "video-codec");
            if (!codec || (w && h)) {       /* (an audio file has no size; a film's may not be known yet) */
                char *acodec = mpv_get_property_string(app.mpv, "audio-codec-name");
                char *hw = codec ? mpv_get_property_string(app.mpv, "hwdec-current") : NULL;
                app.open_due = 0;
                trace("opened %s: %dx%d, %.1f s, video %s, audio %s", app.path, (int)w, (int)h,
                      app.duration, codec ? codec : "none", acodec ? acodec : "none");
                if (codec)                  /* the decoder: VA-API's (vaapi-copy) or FFmpeg's own ("no") */
                    trace("decoding by %s", hw && *hw ? hw : "no");
                mpv_free(hw);
                mpv_free(acodec);
            }
            mpv_free(codec);
            break;
        }
        case MPV_EVENT_END_FILE: {
            mpv_event_end_file *ef = ev->data;
            if (ef->reason == MPV_END_FILE_REASON_ERROR) {
                char text[1200];
                snprintf(text, sizeof(text), T("TXT_NOT_PLAYED"), app.path, mpv_error_string(ef->error));
                trace("not played %s: %s", app.path, mpv_error_string(ef->error));
                message(text);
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
                    trace("at %d s, %d frames", (int)app.at, app.frames);
                line = 1;
            } else if (!strcmp(p->name, "duration")) {
                app.duration = *(double *)p->data;
                line = 1;
            } else if (!strcmp(p->name, "pause")) {
                app.paused = *(int *)p->data;
                ax_set_caption(app.play, T(app.paused ? "TXT_PLAY" : "TXT_PAUSE"));
                trace("%s", app.paused ? "paused" : "playing");
            } else if (!strcmp(p->name, "volume")) {
                app.setting = 1;
                ax_set_position(app.volume, (int)(*(double *)p->data + 0.5));
                app.setting = 0;
            }
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART: {
            /* mpv's position now: its time-pos change can come after this event (a slow machine's seek) */
            double at;
            if (mpv_get_property(app.mpv, "time-pos", MPV_FORMAT_DOUBLE, &at) >= 0)
                app.at = at;
            trace("playing from %.1f s", app.at);
            line = 1;
            break;
        }
        default:
            break;
        }
    }
    if (line)
        time_line();
}

/* mpv's frame drawn at the picture's size: 0xAARRGGBB (bgr0's in memory), its alpha made opaque */
static void render(void)
{
    int w = ax_width(app.paint) & ~1, h = ax_height(app.paint) & ~1;
    if (w < 16 || h < 16 || !app.rc)
        return;
    if (w != app.bw || h != app.bh) {
        free(app.buf);
        app.buf = malloc((size_t)w * (size_t)h * 4);
        app.bw = app.buf ? w : 0;
        app.bh = app.buf ? h : 0;
    }
    if (!app.buf)
        return;
    int sz[2] = { w, h };
    size_t stride = (size_t)w * 4;
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_SW_SIZE, sz },
        { MPV_RENDER_PARAM_SW_FORMAT, (void *)"bgr0" },
        { MPV_RENDER_PARAM_SW_STRIDE, &stride },
        { MPV_RENDER_PARAM_SW_POINTER, app.buf },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    if (mpv_render_context_render(app.rc, params) < 0)
        return;
    for (size_t k = 0; k < (size_t)w * (size_t)h; k++)
        app.buf[k] |= 0xFF000000u;
    app.frames++;
    ax_repaint(app.paint);
}

static void open_file(const char *path)
{
    const char *cmd[] = { "loadfile", path, NULL };
    if (!app.mpv)
        return;
    snprintf(app.path, sizeof(app.path), "%s", path);
    title();
    app.frames = 0;
    mpv_command(app.mpv, cmd);
    mpv_set_property_string(app.mpv, "pause", "no");
}

static void cmd(const char *a, const char *b, const char *c)
{
    const char *v[] = { a, b, c, NULL };
    if (app.mpv)
        mpv_command(app.mpv, v);
}

/* ---- the window ---- */

static void on_paint(AxControl *s, void *d)
{
    AxCanvas *cv = ax_canvas(s);
    int w, h;
    uint32_t *px = ax_cv_pixels(cv, &w, &h);
    if (!px)
        return;
    int cw = app.buf ? (app.bw < w ? app.bw : w) : 0, ch = app.buf ? (app.bh < h ? app.bh : h) : 0;
    for (int y = 0; y < h; y++) {           /* the frame (mpv's, black around the picture), black beyond it */
        uint32_t *row = px + (size_t)y * w;
        int x = 0;
        if (y < ch) {
            memcpy(row, app.buf + (size_t)y * app.bw, (size_t)cw * 4);
            x = cw;
        }
        for (; x < w; x++)
            row[x] = 0xFF000000u;
    }
    if (!app.buf && !app.playing) {
        ax_cv_font(cv, "", 0, 0, 0xC8C8C8);
        ax_cv_brush(cv, 0x000000, AX_BSCLEAR);
        ax_cv_text_rect(cv, 20, 20, w - 20, h - 20, T("TXT_NOTHING"), AX_TFWORDBREAK);
    }
}

static void on_play(AxControl *s, void *d) { cmd("cycle", "pause", NULL); }
static void on_forward(AxControl *s, void *d) { cmd("seek", "10", "relative"); }
static void on_back(AxControl *s, void *d) { cmd("seek", "-10", "relative"); }
static void on_louder(AxControl *s, void *d) { cmd("add", "volume", "10"); }
static void on_softer(AxControl *s, void *d) { cmd("add", "volume", "-10"); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

static void on_open(AxControl *s, void *d)
{
    AxControl *dlg = ax_create(AX_OPENDIALOG, app.form, "OpenDialog");
    const char *home = getenv("HOME");
    ax_set_title(dlg, T("TXT_OPEN"));
    if (app.path[0]) {
        char dir[1024];
        snprintf(dir, sizeof(dir), "%s", app.path);
        char *sl = strrchr(dir, '/');
        if (sl)
            *sl = 0;
        ax_set_initial_dir(dlg, dir);
    } else if (home && *home) {
        ax_set_initial_dir(dlg, home);
    }
    ax_set_options(dlg, AX_OFFILEMUSTEXIST);
    if (ax_execute(dlg) && ax_file_name(dlg)[0])
        open_file(ax_file_name(dlg));
    ax_free(dlg);
}

/* the picture's keys (the form's first: KeyPreview) */
static void on_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    if (shift & (AX_SSCTRL | AX_SSALT))
        return;
    switch (*key >> 8) {
    case 0x39: cmd("cycle", "pause", NULL); break;          /* Space */
    case 0x4D: cmd("seek", "10", "relative"); break;        /* Right */
    case 0x4B: cmd("seek", "-10", "relative"); break;       /* Left */
    case 0x48: cmd("add", "volume", "10"); break;           /* Up */
    case 0x50: cmd("add", "volume", "-10"); break;          /* Down */
    default: return;
    }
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
    if (app.rc) {
        int due = __atomic_exchange_n(&app.frame_due, 0, __ATOMIC_ACQ_REL);
        if (due && (mpv_render_context_update(app.rc) & MPV_RENDER_UPDATE_FRAME))
            render();
        else if (app.buf && ((ax_width(app.paint) & ~1) != app.bw || (ax_height(app.paint) & ~1) != app.bh))
            render();                       /* (the window sized: drawn again at the new size) */
    }
    app.busy = 0;
    ax_set_interval(app.timer, TICK_MS);    /* (the next tick TICK_MS after this one's work: the system's time too) */
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    title();
    ax_set_caption(app.play, T(app.paused || !app.playing ? "TXT_PLAY" : "TXT_PAUSE"));
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_open, T("TXT_OPEN_DOTS"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_playback, T("TXT_PLAYBACK"));
    ax_set_caption(app.m_play, T("TXT_PLAY_PAUSE"));
    ax_set_caption(app.m_forward, T("TXT_FORWARD"));
    ax_set_caption(app.m_back, T("TXT_BACK"));
    ax_set_caption(app.m_louder, T("TXT_LOUDER"));
    ax_set_caption(app.m_softer, T("TXT_SOFTER"));
    ax_repaint(app.paint);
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
    const int W = 652, BAR = 40;
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "MoviesForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, W, 6 + 360 + BAR);
    ax_set_left(f, 140);
    ax_set_top(f, 60);
    ax_set_key_preview(f, 1);
    ax_on_key_down(f, on_key, NULL);

    /* under the picture: Play/Pause, the position, the time, the volume */
    app.bar = ax_create(AX_PANEL, f, "Bar");
    ax_set_bevel_outer(app.bar, AX_BVNONE);
    ax_set_caption(app.bar, "");
    ax_set_bounds(app.bar, 0, 6 + 360, W, BAR);
    ax_set_align(app.bar, AX_ALBOTTOM);
    app.play = ax_create(AX_BUTTON, app.bar, "Play");
    ax_set_bounds(app.play, 6, 6, 90, 28);
    ax_on_click(app.play, on_play, NULL);
    app.volume = ax_create(AX_TRACKBAR, app.bar, "Volume");
    ax_set_bounds(app.volume, W - 6 - 80, 5, 80, 30);
    ax_set_anchors(app.volume, AX_AKTOP | AX_AKRIGHT);
    ax_set_max(app.volume, 100);
    ax_set_frequency(app.volume, 0);
    ax_set_position(app.volume, 100);
    ax_on_change(app.volume, on_volume, NULL);
    app.time = ax_create(AX_LABEL, app.bar, "Time");
    ax_set_bounds(app.time, W - 6 - 80 - 8 - 140, 12, 140, 20);
    ax_set_anchors(app.time, AX_AKTOP | AX_AKRIGHT);
    ax_set_alignment(app.time, AX_TACENTER);
    app.pos = ax_create(AX_TRACKBAR, app.bar, "Position");
    ax_set_bounds(app.pos, 6 + 90 + 8, 5, W - (6 + 90 + 8) - (6 + 80 + 8 + 140 + 8), 30);
    ax_set_anchors(app.pos, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    ax_set_max(app.pos, POS_MAX);
    ax_set_frequency(app.pos, 0);
    ax_set_line_size(app.pos, POS_MAX / 50);
    ax_on_change(app.pos, on_pos, NULL);

    /* the picture */
    app.paint = ax_create(AX_PAINTBOX, f, "Picture");
    ax_set_bounds(app.paint, 0, 0, W, 6 + 360);
    ax_set_align(app.paint, AX_ALCLIENT);
    ax_on_paint(app.paint, on_paint, NULL);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_open = item(app.m_file, "OpenItem", "Ctrl+O", on_open);
    ax_set_caption(item(app.m_file, "Line1", NULL, NULL), "-");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_playback = item(menu, "PlaybackMenu", NULL, NULL);
    app.m_play = item(app.m_playback, "PlayItem", NULL, on_play);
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
    app.trace = getenv("AXTRACE") != NULL;
    if (argc > 1)
        app.arg = argv[1];
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "MOVIES: no AES\n");
        return 1;
    }
    words();
    make_form();
    start_mpv();
    time_line();
    trace("ready%s", app.mpv && app.rc ? ", mpv's software renderer" : ", no mpv");
    app.args_due = 1;
    ax_run();
    trace("ended");
    if (app.rc)
        mpv_render_context_free(app.rc);
    if (app.mpv)
        mpv_terminate_destroy(app.mpv);
    free(app.buf);
    ax_done();
    return 0;
}
