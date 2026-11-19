/*
 * movies.c - MOVIES.PRG, Gem-X's player of films and sound (X11g; D23): libmpv in a NAppGUI window
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     MOVIES [file]
 *
 * One window: the picture, under it Play/Pause, where it is (a bar to move through it), its time and its length,
 * and the volume.  The film is mpv's (libmpv: FFmpeg's decoders, libass's subtitles, ALSA's sound): its frames
 * drawn by libmpv's software render API (MPV_RENDER_API_TYPE_SW) at the picture's size, every frame mpv says is
 * new, into NAppGUI's view -- GEM's window.  The GPU decodes when it can (VA-API, its frames copied back:
 * vaapi-copy, for the codecs mpv's hwdec-codecs names), else FFmpeg does.
 * mpv's own keys and screen controls are off: the window's are these.  A sound file plays the same, its picture
 * the window's ground.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Open... ^O, Quit ^Q
 *   Playback: Play / Pause (Space), Forward 10 seconds (Right), Back 10 seconds (Left), Louder (Up), Softer (Down)
 *
 * Its words are NAppGUI's resources (res/res_movies: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("MOVIES: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <ctype.h>
#include <mpv/client.h>
#include <mpv/render.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res_movies.h"

#define TAG0 1000

typedef struct _app_t {
    Window *window;
    Menu *menu;
    View *view;
    Button *play;
    Slider *pos, *volume;
    Label *time;
    mpv_handle *mpv;
    mpv_render_context *rc;
    volatile int frame_due, events_due;     /* (set by mpv's threads) */
    Image *frame;
    unsigned char *buf;
    int bw, bh;
    double duration, at;
    int paused, playing, frames;
    bool_t dragging, open_due;              /* (its "opened" line waits for the video's size) */
    char path[1024];
    bool_t trace, args_due;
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
    printf("MOVIES: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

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
    V2Df o = window_get_origin(app->window);
    S2Df ps = window_get_size(app->window);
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
    layout_hsize(main, 0, 340);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, ok);
    window_title(w, gui_text(TXT_MOVIES));
    window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
}

/* ---- mpv ---- */

static void i_wakeup(void *data)
{
    App *app = data;
    __atomic_store_n(&app->events_due, 1, __ATOMIC_RELEASE);
}

static void i_update_cb(void *data)
{
    App *app = data;
    __atomic_store_n(&app->frame_due, 1, __ATOMIC_RELEASE);
}

static void i_mpv(App *app)
{
    app->mpv = mpv_create();
    if (!app->mpv)
        return;
    mpv_set_option_string(app->mpv, "vo", "libmpv");
    /* the GPU's decoder when it has one (VA-API: the Mac mini's i965), its frames copied back for the software
     * renderer; else FFmpeg's own -- MOVIES_HWDEC (a gate's "no") overrides */
    const char *hw = getenv("MOVIES_HWDEC");
    mpv_set_option_string(app->mpv, "hwdec", hw && *hw ? hw : "vaapi-copy");
    mpv_set_option_string(app->mpv, "ao", "alsa");
    mpv_set_option_string(app->mpv, "keep-open", "yes");
    mpv_set_option_string(app->mpv, "idle", "yes");
    mpv_set_option_string(app->mpv, "input-default-bindings", "no");
    mpv_set_option_string(app->mpv, "osc", "no");
    mpv_set_option_string(app->mpv, "config", "no");
    mpv_set_option_string(app->mpv, "terminal", "no");
    if (mpv_initialize(app->mpv) < 0) {
        mpv_destroy(app->mpv);
        app->mpv = NULL;
        return;
    }
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_API_TYPE, (void *)MPV_RENDER_API_TYPE_SW },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    if (mpv_render_context_create(&app->rc, app->mpv, params) < 0)
        app->rc = NULL;
    else
        mpv_render_context_set_update_callback(app->rc, i_update_cb, app);
    mpv_observe_property(app->mpv, 1, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app->mpv, 2, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(app->mpv, 3, "pause", MPV_FORMAT_FLAG);
    mpv_observe_property(app->mpv, 4, "volume", MPV_FORMAT_DOUBLE);
    mpv_set_wakeup_callback(app->mpv, i_wakeup, app);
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
    if (!app->dragging && app->duration > 0)
        slider_value(app->pos, (real32_t)(app->at / app->duration));
}

static void i_events(App *app)
{
    for (;;) {
        mpv_event *ev = mpv_wait_event(app->mpv, 0);
        if (ev->event_id == MPV_EVENT_NONE)
            break;
        switch (ev->event_id) {
        case MPV_EVENT_FILE_LOADED:
        case MPV_EVENT_VIDEO_RECONFIG: {
            /* the "opened" line once, with the video's size: on a slow machine (arm64 under TCG) that size
             * comes with the first decoded frame (VIDEO_RECONFIG), after FILE_LOADED */
            int64_t w = 0, h = 0;
            if (ev->event_id == MPV_EVENT_FILE_LOADED) {
                app->playing = 1;
                app->open_due = TRUE;
            } else if (!app->open_due)
                break;
            mpv_get_property(app->mpv, "duration", MPV_FORMAT_DOUBLE, &app->duration);
            mpv_get_property(app->mpv, "width", MPV_FORMAT_INT64, &w);
            mpv_get_property(app->mpv, "height", MPV_FORMAT_INT64, &h);
            char *codec = mpv_get_property_string(app->mpv, "video-codec");
            if (!codec || (w && h)) {       /* (an audio file has no size; a film's may not be known yet) */
                char *acodec = mpv_get_property_string(app->mpv, "audio-codec-name");
                char *hw = codec ? mpv_get_property_string(app->mpv, "hwdec-current") : NULL;
                app->open_due = FALSE;
                i_trace(app, "opened %s: %dx%d, %.1f s, video %s, audio %s", app->path, (int)w, (int)h,
                        app->duration, codec ? codec : "none", acodec ? acodec : "none");
                if (codec)                  /* the decoder: VA-API's (vaapi-copy) or FFmpeg's own ("no") */
                    i_trace(app, "decoding by %s", hw && *hw ? hw : "no");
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
                snprintf(text, sizeof(text), gui_text(TXT_NOT_PLAYED), app->path, mpv_error_string(ef->error));
                i_trace(app, "not played %s: %s", app->path, mpv_error_string(ef->error));
                i_message(app, text);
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
                    i_trace(app, "at %d s, %d frames", (int)app->at, app->frames);
                i_time_line(app);
            } else if (!strcmp(p->name, "duration")) {
                app->duration = *(double *)p->data;
                i_time_line(app);
            } else if (!strcmp(p->name, "pause")) {
                app->paused = *(int *)p->data;
                button_text(app->play, app->paused ? TXT_PLAY : TXT_PAUSE);
                i_trace(app, "%s", app->paused ? "paused" : "playing");
            } else if (!strcmp(p->name, "volume")) {
                slider_value(app->volume, (real32_t)(*(double *)p->data / 100.0));
            }
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART:
            i_trace(app, "playing from %.1f s", app->at);
            break;
        default:
            break;
        }
    }
}

/* mpv's frame drawn at the view's size: RGBA, its alpha made opaque (rgb0's fourth byte is 0) */
static void i_render(App *app)
{
    S2Df size;
    view_get_size(app->view, &size);
    int w = (int)size.width & ~1, h = (int)size.height & ~1;
    if (w < 16 || h < 16 || !app->rc)
        return;
    if (w != app->bw || h != app->bh) {
        free(app->buf);
        app->buf = malloc((size_t)w * (size_t)h * 4);
        app->bw = w;
        app->bh = h;
    }
    if (!app->buf)
        return;
    int sz[2] = { w, h };
    size_t stride = (size_t)w * 4;
    mpv_render_param params[] = {
        { MPV_RENDER_PARAM_SW_SIZE, sz },
        { MPV_RENDER_PARAM_SW_FORMAT, (void *)"rgb0" },
        { MPV_RENDER_PARAM_SW_STRIDE, &stride },
        { MPV_RENDER_PARAM_SW_POINTER, app->buf },
        { MPV_RENDER_PARAM_INVALID, NULL },
    };
    if (mpv_render_context_render(app->rc, params) < 0)
        return;
    for (size_t k = 3; k < (size_t)w * (size_t)h * 4; k += 4)
        app->buf[k] = 255;
    if (app->frame)
        image_destroy(&app->frame);
    app->frame = image_from_pixels((uint32_t)w, (uint32_t)h, ekRGBA32, app->buf, NULL, 0);
    app->frames++;
    view_update(app->view);
}

static void i_open(App *app, const char *path)
{
    const char *cmd[] = { "loadfile", path, NULL };
    char t[1100];
    const char *b = strrchr(path, '/');
    if (!app->mpv)
        return;
    snprintf(app->path, sizeof(app->path), "%s", path);
    snprintf(t, sizeof(t), gui_text(TXT_TITLE), b ? b + 1 : path);
    window_title(app->window, t);
    app->frames = 0;
    mpv_command(app->mpv, cmd);
    mpv_set_property_string(app->mpv, "pause", "no");
}

static void i_cmd(App *app, const char *a, const char *b, const char *c)
{
    const char *cmd[] = { a, b, c, NULL };
    if (app->mpv)
        mpv_command(app->mpv, cmd);
}

/* ---- the window ---- */

static void i_OnDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    draw_fill_color(p->ctx, color_rgb(0, 0, 0));
    draw_rect(p->ctx, ekFILL, 0, 0, p->width, p->height);
    if (app->frame)
        draw_image(p->ctx, app->frame, 0, 0);
    else if (!app->playing) {
        draw_text_color(p->ctx, color_rgb(200, 200, 200));
        draw_text_width(p->ctx, p->width - 40);
        draw_text(p->ctx, gui_text(TXT_NOTHING), 20, 20);
    }
}

static void i_OnSize(App *app, Event *e)
{
    unref(e);
    app->frame_due = 1;                 /* (drawn again at the new size) */
}

static void i_mPlay(App *app, Event *e) { unref(e); i_cmd(app, "cycle", "pause", NULL); }
static void i_mForward(App *app, Event *e) { unref(e); i_cmd(app, "seek", "10", "relative"); }
static void i_mBack(App *app, Event *e) { unref(e); i_cmd(app, "seek", "-10", "relative"); }
static void i_mLouder(App *app, Event *e) { unref(e); i_cmd(app, "add", "volume", "10"); }
static void i_mSofter(App *app, Event *e) { unref(e); i_cmd(app, "add", "volume", "-10"); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }

static void i_mOpen(App *app, Event *e)
{
    const char_t *types[] = { "mp4", "mkv", "webm", "mov", "avi", "mpg", "mpeg", "ogv", "mp3", "ogg", "opus", "flac",
                              "wav", "m4a" };
    unref(e);
    const char_t *path = comwin_open_file(app->window, gui_text(TXT_OPEN), types, 14, NULL, NULL);
    if (path)
        i_open(app, path);
}

static void i_OnKey(App *app, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    switch (p->key) {
    case ekKEY_SPACE: i_cmd(app, "cycle", "pause", NULL); break;
    case ekKEY_RIGHT: i_cmd(app, "seek", "10", "relative"); break;
    case ekKEY_LEFT: i_cmd(app, "seek", "-10", "relative"); break;
    case ekKEY_UP: i_cmd(app, "add", "volume", "10"); break;
    case ekKEY_DOWN: i_cmd(app, "add", "volume", "-10"); break;
    default: break;
    }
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
    Layout *main = layout_create(1, 2), *bar = layout_create(4, 1);
    Menu *mb = menu_create(), *file = menu_create(), *play = menu_create();
    gui_respack(res_movies_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;

    app->view = view_create();
    view_size(app->view, s2df(640, 360));
    view_OnDraw(app->view, L(i_OnDraw));
    view_OnSize(app->view, L(i_OnSize));
    view_OnKeyDown(app->view, L(i_OnKey));
    app->play = button_push();
    button_text(app->play, TXT_PAUSE);
    button_OnClick(app->play, L(i_mPlay));
    app->pos = slider_create();
    slider_OnMoved(app->pos, L(i_OnPos));
    app->time = label_create();
    label_text(app->time, "0:00:00 / 0:00:00");
    app->volume = slider_create();
    slider_value(app->volume, 1);
    slider_OnMoved(app->volume, L(i_OnVolume));
    layout_button(bar, app->play, 0, 0);
    layout_slider(bar, app->pos, 1, 0);
    layout_label(bar, app->time, 2, 0);
    layout_slider(bar, app->volume, 3, 0);
    layout_hsize(bar, 3, 80);
    layout_hmargin(bar, 0, 8);
    layout_hmargin(bar, 1, 8);
    layout_hmargin(bar, 2, 8);
    layout_hexpand(bar, 1);
    layout_view(main, app->view, 0, 0);
    layout_layout(main, bar, 0, 1);
    layout_vmargin(main, 0, 6);
    layout_vexpand(main, 0);
    layout_margin(main, 6);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_MOVIES));
    window_origin(app->window, v2df(140, 60));
    window_OnClose(app->window, L(i_OnClose));
    i_item(file, TXT_OPEN_DOTS, L(i_mOpen), ekKEY_O, CTRL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(play, TXT_PLAY_PAUSE, L(i_mPlay), ekKEY_UNDEF, 0);
    i_item(play, TXT_FORWARD, L(i_mForward), ekKEY_UNDEF, 0);
    i_item(play, TXT_BACK, L(i_mBack), ekKEY_UNDEF, 0);
    i_item(play, TXT_LOUDER, L(i_mLouder), ekKEY_UNDEF, 0);
    i_item(play, TXT_SOFTER, L(i_mSofter), ekKEY_UNDEF, 0);
    i_menu_title(mb, TXT_FILE, file);
    i_menu_title(mb, TXT_PLAYBACK, play);
    app->menu = mb;
    osapp_menubar(app->menu, app->window);
    i_mpv(app);
    i_time_line(app);
    app->lang_mark = gui_text(TXT_MOVIES);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->view));
    i_trace(app, "ready%s", app->mpv && app->rc ? ", mpv's software renderer" : ", no mpv");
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
    if (app->rc && __atomic_exchange_n(&app->frame_due, 0, __ATOMIC_ACQ_REL)) {
        if (mpv_render_context_update(app->rc) & MPV_RENDER_UPDATE_FRAME)
            i_render(app);
    }
    if (gui_text(TXT_MOVIES) != app->lang_mark)
        app->lang_mark = gui_text(TXT_MOVIES);
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    if (a->rc)
        mpv_render_context_free(a->rc);
    if (a->mpv)
        mpv_terminate_destroy(a->mpv);
    if (a->frame)
        image_destroy(&a->frame);
    free(a->buf);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.02, i_create, i_destroy, i_update, "", App)
