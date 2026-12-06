/*
 * screenshot.c - SCREENSHOT.PRG, GemX's screenshots (X11f3; D23; on AESXCL since X22c): GEM's screen, or its
 * front window, as a PNG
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
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("SCREENSHOT: ...").
 */
#include <aesxcl.h>
#include <cairo.h>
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

/* the AES's wind_get */
short wind_get(short handle, short field, short *w1, short *w2, short *w3, short *w4);
#define WF_CURRXYWH 5
#define WF_TOP 10

#define PREVIEW "/Applications/Preview.gbx/Preview.prg"
#define SETTLE_MS 600                   /* for the screen to be drawn without Screenshot's window */
#define TICK_MS 50

extern char **environ;

static struct {
    AxControl *form, *what, *wait, *where, *status, *take, *show, *timer;
    AxControl *m_file, *m_take, *m_quit;
    int state;                          /* 0 idle, 1 waiting to take */
    int left_ms;                        /* until it is taken */
    int window_mode, quiet;             /* (quiet: -now, no window, ending after) */
    double now_wait;
    char last[PATH_MAX];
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
    printf("SCREENSHOT: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void pictures(char *dir, size_t n)
{
    const char *home = getenv("HOME");
    snprintf(dir, n, "%s/Pictures", home && home[0] == '/' ? home : "/tmp");
    mkdir(dir, 0755);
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

/* the picture taken: 0, or -1 with WHY */
static int take(char *why, size_t whyn)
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
    if (app.window_mode) {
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
    snprintf(name, sizeof(name), T("TXT_NAME"), stamp);
    pictures(dir, sizeof(dir));
    snprintf(app.last, sizeof(app.last), "%s/%s", dir, name);
    cairo_status_t st = cairo_surface_write_to_png(s, app.last);
    cairo_surface_destroy(s);
    if (st != CAIRO_STATUS_SUCCESS) {
        snprintf(why, whyn, "%s", cairo_status_to_string(st));
        app.last[0] = 0;
        return -1;
    }
    trace("saved %s %dx%d%s", app.last, cw, ch, app.window_mode ? " (the front window)" : "");
    return 0;
}

static void done(int r, const char *why)
{
    char text[PATH_MAX + 128];
    if (r == 0) {                       /* (its size in the line: the PNG's own) */
        cairo_surface_t *s = cairo_image_surface_create_from_png(app.last);
        snprintf(text, sizeof(text), T("TXT_SAVED"), strrchr(app.last, '/') + 1,
                 cairo_image_surface_get_width(s), cairo_image_surface_get_height(s));
        cairo_surface_destroy(s);
    } else {
        snprintf(text, sizeof(text), T("TXT_NOT_SAVED"), why);
    }
    ax_set_caption(app.status, text);
    ax_show(app.form);
}

static void start(void)
{
    if (app.state)
        return;
    app.window_mode = ax_item_index(app.what) == 1;
    int wait = ax_checked(app.wait);
    ax_hide(app.form);                  /* (not in the picture) */
    app.state = 1;
    app.left_ms = SETTLE_MS + (wait ? 5000 : 0);
    trace("taking %s%s", app.window_mode ? "the front window" : "the whole screen", wait ? " in 5 seconds" : "");
}

static void show_last(void)
{
    char *argv[] = { PREVIEW, app.last, NULL };
    pid_t pid;
    if (app.last[0] && posix_spawn(&pid, PREVIEW, NULL, NULL, argv, environ) == 0)
        trace("shown in Preview: %s", app.last);
}

static void on_take(AxControl *s, void *d) { start(); }
static void on_show(AxControl *s, void *d) { show_last(); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

static void on_tick(AxControl *s, void *d)
{
    if (app.state != 1)
        return;
    app.left_ms -= TICK_MS;
    if (app.left_ms > 0)
        return;
    char why[200] = "";
    int r = take(why, sizeof(why));
    app.state = 0;
    done(r, why);
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    char dir[PATH_MAX], text[PATH_MAX + 64];
    int i = ax_item_index(app.what);
    ax_set_caption(app.form, T("TXT_SCREENSHOT"));
    ax_items_clear(app.what);
    ax_items_add(app.what, T("TXT_WHOLE"));
    ax_items_add(app.what, T("TXT_WINDOW"));
    ax_set_item_index(app.what, i < 0 ? 0 : i);
    ax_set_caption(ax_find(app.form, "WhatLabel"), T("TXT_WHAT"));
    ax_set_caption(app.wait, T("TXT_WAIT"));
    ax_set_caption(app.take, T("TXT_TAKE"));
    ax_set_caption(app.show, T("TXT_SHOW"));
    pictures(dir, sizeof(dir));
    snprintf(text, sizeof(text), T("TXT_WHERE"), dir);
    ax_set_caption(app.where, text);
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_take, T("TXT_TAKE_MENU"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "ScreenshotForm");
    ax_set_border_style(f, AX_BSSINGLE);
    ax_set_client_size(f, 448, 196);
    ax_set_left(f, 300);
    ax_set_top(f, 220);
    AxControl *l = ax_create(AX_LABEL, f, "WhatLabel");
    ax_set_bounds(l, 14, 17, 90, 20);
    app.what = ax_create(AX_COMBOBOX, f, "What");
    ax_set_style(app.what, AX_CSDROPDOWNLIST);
    ax_set_bounds(app.what, 110, 14, 220, 24);
    ax_set_focus_control(l, app.what);
    app.wait = ax_create(AX_CHECKBOX, f, "Wait");
    ax_set_bounds(app.wait, 14, 48, 420, 22);
    app.where = ax_create(AX_LABEL, f, "Where");
    ax_set_bounds(app.where, 14, 80, 420, 20);
    app.status = ax_create(AX_LABEL, f, "Status");
    ax_set_bounds(app.status, 14, 110, 420, 20);
    app.show = ax_create(AX_BUTTON, f, "Show");
    ax_set_bounds(app.show, 184, 152, 150, 30);
    ax_on_click(app.show, on_show, NULL);
    app.take = ax_create(AX_BUTTON, f, "Take");
    ax_set_bounds(app.take, 344, 152, 90, 30);
    ax_set_default(app.take, 1);
    ax_on_click(app.take, on_take, NULL);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = ax_create(AX_MENUITEM, menu, "FileMenu");
    app.m_take = ax_create(AX_MENUITEM, app.m_file, "TakeItem");
    ax_set_short_cut(app.m_take, "Ctrl+T");
    ax_on_click(app.m_take, on_take, NULL);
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
    for (int k = 1; k < argc; k++) {
        if (!strcmp(argv[k], "-now"))
            app.quiet = 1;
        else if (!strcmp(argv[k], "-window"))
            app.window_mode = 1;
        else if (!strcmp(argv[k], "-wait") && k + 1 < argc)
            app.now_wait = atof(argv[++k]);
    }
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "SCREENSHOT: no AES\n");
        return 1;
    }
    words();
    if (app.quiet) {                    /* -now: no window; taken after a moment (and the wait), then the end */
        char why[200] = "";
        trace("taking %s at once", app.window_mode ? "the front window" : "the whole screen");
        usleep((useconds_t)(SETTLE_MS * 1000 + app.now_wait * 1e6));
        if (take(why, sizeof(why)))
            trace("not saved: %s", why);
        trace("ended");
        ax_done();
        return 0;
    }
    make_form();
    char dir[PATH_MAX];
    pictures(dir, sizeof(dir));
    trace("ready, pictures in %s", dir);
    ax_run();
    trace("ended");
    ax_done();
    return 0;
}
