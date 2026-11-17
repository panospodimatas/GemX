/*
 * screenshot.c - SCREENSHOT.PRG, Gem-X's screenshots (X11f3; D23): GEM's screen, or its front window, as a PNG
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     SCREENSHOT                    its window: the whole screen or the front window, now or in 5 seconds
 *     SCREENSHOT -now [-window] [-wait N]   one taken at once (after N seconds), no window; it ends after
 *
 * The picture is GEM's own screen as every GEM program draws it (gemsys_screen: GEM.PRG's shared screen, 32
 * bits a pixel, the same as Cairo's RGB24), the front window's part of it found by the AES (wind_get WF_TOP and
 * WF_CURRXYWH) -- Screenshot's own window hidden first, and the screen given a moment to be drawn without it.  It
 * is written by Cairo as ~/Pictures/Screenshot YYYY-MM-DD at HH.MM.SS.png (the folder made when it is not
 * there); Open in Preview shows the last one.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Take screenshot ^T, Quit ^Q
 *
 * Its words are NAppGUI's resources (res/res_screenshot: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("SCREENSHOT: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <cairo.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "gemsys.h"
#include "res_screenshot.h"

/* the AES's wind_get (aes.h itself names an edit_create of its own, NAppGUI's too) */
short wind_get(short handle, short field, short *w1, short *w2, short *w3, short *w4);
#define WF_CURRXYWH 5
#define WF_TOP 10

#define PREVIEW "/Applications/Preview.gbx/Preview.prg"
#define SETTLE 0.6                      /* seconds for the screen to be drawn without Screenshot's window */

extern char **environ;

typedef struct _app_t {
    Window *window;
    Menu *menu;
    PopUp *what;
    Button *wait, *show;
    Label *status;
    int state;                          /* 0 idle, 1 waiting to take */
    real64_t at;                        /* when to take (ctime) */
    bool_t window_mode, quiet;          /* (quiet: -now, no window, ending after) */
    real64_t now_wait;
    char last[PATH_MAX];
    bool_t trace;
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
    printf("SCREENSHOT: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void i_pictures(char *dir, size_t n)
{
    const char *home = getenv("HOME");
    snprintf(dir, n, "%s/Pictures", home && home[0] == '/' ? home : "/tmp");
    mkdir(dir, 0755);
}

/* the picture taken: 0, or -1 with WHY */
static int i_take(App *app, char *why, size_t whyn)
{
    void *fb = NULL;
    unsigned w = 0, h = 0, bits = 0;
    size_t pitch = 0;
    int x = 0, y = 0, cw, ch;
    char dir[PATH_MAX], name[128], stamp[64];
    time_t now = time(NULL);
    struct tm tm;

    if (gemsys_screen(&fb, &w, &h, &bits, &pitch) || !fb || bits != 32) {
        snprintf(why, whyn, "no screen of 32 bits a pixel");
        return -1;
    }
    cw = (int)w;
    ch = (int)h;
    if (app->window_mode) {
        short top = 0, d1, d2, d3, wx, wy, ww, wh;
        if (wind_get(0, WF_TOP, &top, &d1, &d2, &d3) && top > 0 &&
            wind_get(top, WF_CURRXYWH, &wx, &wy, &ww, &wh) && ww > 0 && wh > 0) {
            x = wx < 0 ? 0 : wx;
            y = wy < 0 ? 0 : wy;
            cw = (wx + ww > (int)w ? (int)w : wx + ww) - x;
            ch = (wy + wh > (int)h ? (int)h : wy + wh) - y;
        }
        if (cw <= 0 || ch <= 0) {
            x = y = 0;
            cw = (int)w;
            ch = (int)h;
        }
    }
    /* a copy of the part wanted (the shared screen goes on changing) */
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, cw, ch);
    unsigned char *dst = cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s);
    for (int r = 0; r < ch; r++)
        memcpy(dst + (size_t)r * stride, (const unsigned char *)fb + (size_t)(y + r) * pitch + (size_t)x * 4,
               (size_t)cw * 4);
    cairo_surface_mark_dirty(s);
    localtime_r(&now, &tm);
    strftime(stamp, sizeof(stamp), "%Y-%m-%d at %H.%M.%S", &tm);
    snprintf(name, sizeof(name), gui_text(TXT_NAME), stamp);
    i_pictures(dir, sizeof(dir));
    snprintf(app->last, sizeof(app->last), "%s/%s", dir, name);
    cairo_status_t st = cairo_surface_write_to_png(s, app->last);
    cairo_surface_destroy(s);
    if (st != CAIRO_STATUS_SUCCESS) {
        snprintf(why, whyn, "%s", cairo_status_to_string(st));
        app->last[0] = 0;
        return -1;
    }
    i_trace(app, "saved %s %dx%d%s", app->last, cw, ch, app->window_mode ? " (the front window)" : "");
    return 0;
}

static void i_done(App *app, int r, const char *why)
{
    char text[PATH_MAX + 128];
    if (r == 0) {                       /* (its size in the line: the PNG's own) */
        cairo_surface_t *s = cairo_image_surface_create_from_png(app->last);
        snprintf(text, sizeof(text), gui_text(TXT_SAVED), strrchr(app->last, '/') + 1,
                 cairo_image_surface_get_width(s), cairo_image_surface_get_height(s));
        cairo_surface_destroy(s);
    } else {
        snprintf(text, sizeof(text), gui_text(TXT_NOT_SAVED), why);
    }
    if (app->window) {
        label_text(app->status, text);
        window_show(app->window);
    }
}

static void i_start(App *app)
{
    if (app->state)
        return;
    app->window_mode = popup_get_selected(app->what) == 1;
    bool_t wait = button_get_state(app->wait) == ekGUI_ON;
    window_hide(app->window);           /* (not in the picture) */
    app->state = 1;
    app->at = -1;
    app->now_wait = wait ? 5 : 0;
    i_trace(app, "taking %s%s", app->window_mode ? "the front window" : "the whole screen", wait ? " in 5 seconds" : "");
}

static void i_show(App *app)
{
    char *argv[] = { PREVIEW, app->last, NULL };
    pid_t pid;
    if (app->last[0] && posix_spawn(&pid, PREVIEW, NULL, NULL, argv, environ) == 0)
        i_trace(app, "shown in Preview: %s", app->last);
}

static void i_OnTake(App *app, Event *e) { unref(e); i_start(app); }
static void i_OnShow(App *app, Event *e) { unref(e); i_show(app); }
static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }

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

#define L(fn) listener(app, fn, App)

static App *i_create(void)
{
    App *app = heap_new0(App);
    uint32_t argc = osapp_argc();
    char arg[64], dir[PATH_MAX], text[PATH_MAX + 64];
    gui_respack(res_screenshot_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    for (uint32_t k = 1; k < argc; k++) {
        osapp_argv(k, arg, sizeof(arg));
        if (!strcmp(arg, "-now"))
            app->quiet = TRUE;
        else if (!strcmp(arg, "-window"))
            app->window_mode = TRUE;
        else if (!strcmp(arg, "-wait") && k + 1 < argc) {
            osapp_argv(++k, arg, sizeof(arg));
            app->now_wait = atof(arg);
        }
    }
    if (app->quiet) {                   /* -now: no window; taken at the first rounds, then the end */
        app->state = 1;
        app->at = -1;
        i_trace(app, "taking %s at once", app->window_mode ? "the front window" : "the whole screen");
        return app;
    }

    Panel *panel = panel_create();
    Layout *main = layout_create(1, 5), *row = layout_create(2, 1), *btns = layout_create(3, 1);
    Label *wl = label_create(), *where = label_create();
    app->what = popup_create();
    popup_add_elem(app->what, TXT_WHOLE, NULL);
    popup_add_elem(app->what, TXT_WINDOW, NULL);
    label_text(wl, TXT_WHAT);
    layout_label(row, wl, 0, 0);
    layout_popup(row, app->what, 1, 0);
    layout_hmargin(row, 0, 8);
    app->wait = button_check();
    button_text(app->wait, TXT_WAIT);
    Button *take = button_push();
    button_text(take, TXT_TAKE);
    button_OnClick(take, L(i_OnTake));
    app->show = button_push();
    button_text(app->show, TXT_SHOW);
    button_OnClick(app->show, L(i_OnShow));
    layout_button(btns, app->show, 1, 0);
    layout_button(btns, take, 2, 0);
    layout_hmargin(btns, 1, 8);
    layout_hexpand(btns, 0);
    i_pictures(dir, sizeof(dir));
    snprintf(text, sizeof(text), gui_text(TXT_WHERE), dir);
    label_text(where, text);
    app->status = label_create();
    label_text(app->status, "Saved: Screenshot 2026-11-17 at 23.59.59.png (9999x9999)");
    label_text(app->status, "");
    layout_layout(main, row, 0, 0);
    layout_button(main, app->wait, 0, 1);
    layout_label(main, where, 0, 2);
    layout_label(main, app->status, 0, 3);
    layout_layout(main, btns, 0, 4);
    layout_halign(main, 0, 0, ekLEFT);
    layout_halign(main, 0, 3, ekJUSTIFY);
    layout_hsize(main, 0, 420);
    for (uint32_t k = 0; k < 4; k++)
        layout_vmargin(main, k, 10);
    layout_margin(main, 14);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_TITLE | ekWINDOW_CLOSE);
    window_panel(app->window, panel);
    window_title(app->window, gui_text(TXT_SCREENSHOT));
    window_origin(app->window, v2df(300, 220));
    window_OnClose(app->window, L(i_OnClose));
    window_defbutton(app->window, take);
    {
        Menu *bar = menu_create(), *file = menu_create();
        MenuItem *it = menuitem_create();
        i_item(file, TXT_TAKE_MENU, L(i_OnTake), ekKEY_T, ekMKEY_CONTROL);
        i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, ekMKEY_CONTROL);
        menuitem_text(it, TXT_FILE);
        menuitem_submenu(it, &file);
        menu_add_item(bar, it);
        app->menu = bar;
    }
    osapp_menubar(app->menu, app->window);
    app->lang_mark = gui_text(TXT_SCREENSHOT);
    window_show(app->window);
    i_trace(app, "ready, pictures in %s", dir);
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    if (app->state == 1) {
        if (app->at < 0)
            app->at = ctime + SETTLE + app->now_wait;   /* (the window gone from the screen first) */
        if (ctime >= app->at) {
            char why[200] = "";
            int r = i_take(app, why, sizeof(why));
            app->state = 0;
            if (app->quiet) {
                if (r)
                    i_trace(app, "not saved: %s", why);
                osapp_finish();
                return;
            }
            i_done(app, r, why);
        }
    }
    if (app->window && gui_text(TXT_SCREENSHOT) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_SCREENSHOT);
        window_title(app->window, gui_text(TXT_SCREENSHOT));
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    if (a->menu)
        menu_destroy(&a->menu);
    if (a->window)
        window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
