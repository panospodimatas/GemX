/*
 * netsurf.c - NETSURF.PRG, the web browser: NetSurf's engine (libnsembed) in an AESXCL window
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The bare-metal edition's (apps/netsurf), GemX's NetSurf since 2026-11-17: /Applications/NetSurf.gbx/NetSurf.prg,
 * its engine libnsembed.so.0 (recipes/netsurf/embed), in place of NetSurf's GTK 3 front end; on AESXCL (AES-X's
 * components, aesxcl.h) since X22, on NAppGUI before.  Its first page may be a path from the root
 * ("/home/name/page.html"), as its file selector's choice.
 *
 * The window: a row of buttons (back, forward, reload, stop, home) and the address field, the page (webview.c:
 * a paint box NetSurf's engine draws in with cairo, its scroll bars beside it) and the status line.  Its menus
 * (GEM's bar, under the program's name):
 *   NetSurf: Open file... ^O, Open location ^L, Quit ^Q
 *   Navigate: Back Alt+Left, Forward Alt+Right, Reload ^R, Stop Esc, Home Alt+Home
 * The engine's timers and fetches run in a TTimer, every 20 ms.  The page it opens first is its argument -- an
 * address or a path (openurl's, the Desktop's WEB.INF browser) -- else about:welcome; "-v" first: NetSurf's
 * log on the standard error.  With AXTRACE (or NAPPGUI_TRACE) in the environment it says on its standard output
 * what it showed ("NETSURF: shown <address> \"<title>\""), for the gates (tests/qemu/app13.py, web1.py).  Its own
 * words -- the menus', the buttons' -- are its pack in the bundle (lang/strings.msg, the English, and lang/po/
 * LL.po), in the person's language, and again when it changes (AP_LANG).
 */
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "webview.h"

#define HOME "about:welcome"
#define TICK_MS 20

static struct {
    AxControl *form, *back, *forward, *reload, *stop, *home, *address, *status, *timer, *open;
    AxControl *m_netsurf, *m_open, *m_location, *m_sep, *m_quit;
    AxControl *m_nav, *m_back, *m_forward, *m_reload, *m_stop, *m_home;
    WebView *web;
    nsembed *ns;
    int busy, trace, focused;
    int shown[3];               /* the buttons' states as last set: back, forward, stop */
    char title[256];
    char status_text[1024];
} app;

static const char *T(const char *id)
{
    return ax_tr(id);
}

static void i_trace(const char *what)
{
    if (app.trace) {
        printf("NETSURF: %s\n", what);
        fflush(stdout);
    }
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

/* ---- what the page tells (webview.h) ------------------------------------------------------------------------ */

static void i_caption(void)
{
    char t[300];
    if (app.title[0]) {
        snprintf(t, sizeof(t), "%s - NetSurf", app.title);
        ax_set_caption(app.form, t);
    } else {
        ax_set_caption(app.form, T("TXT_NETSURF"));
    }
}

static void on_title(void *data, const char *title)
{
    (void)data;
    snprintf(app.title, sizeof(app.title), "%s", title ? title : "");
    i_caption();
}

static void on_url(void *data, const char *url)
{
    (void)data;
    if (url && strcmp(url, ax_text(app.address)) != 0)
        ax_set_text(app.address, url);
}

static void on_status(void *data, const char *text)
{
    (void)data;
    if (!text)
        text = "";
    if (strcmp(text, app.status_text) != 0) {
        snprintf(app.status_text, sizeof(app.status_text), "%s", text);
        ax_set_caption(app.status, app.status_text);
    }
}

static void i_buttons(void)
{
    AxControl *b[3] = { app.back, app.forward, app.stop };
    AxControl *m[3] = { app.m_back, app.m_forward, app.m_stop };
    int now[3];
    now[0] = nsembed_can_back(app.ns), now[1] = nsembed_can_forward(app.ns), now[2] = app.busy;
    for (int i = 0; i < 3; i++) {
        if (now[i] != app.shown[i]) {
            app.shown[i] = now[i];
            ax_set_enabled(b[i], now[i] != 0);
            ax_set_enabled(m[i], now[i] != 0);
        }
    }
}

static void on_busy(void *data, int busy)
{
    (void)data;
    app.busy = busy != 0;
    if (app.ns)
        i_buttons();
    if (!busy && app.ns && app.trace) {
        char t[2400];
        snprintf(t, sizeof(t), "shown %s \"%s\"", nsembed_get_url(app.ns), nsembed_get_title(app.ns));
        i_trace(t);
    }
}

/* ---- the buttons, the address and the menus ----------------------------------------------------------------- */

static void i_go(const char *url)
{
    if (app.ns && url && *url)
        nsembed_navigate(app.ns, url);
    webview_focus(app.web);
}

static void on_address_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int scan = *key >> 8;
    (void)shift, (void)d;
    if (scan != 0x1C && scan != 0x72)       /* Return, Enter: the address typed */
        return;
    *key = 0;
    char url[2048];
    snprintf(url, sizeof(url), "%s", ax_text(s));
    i_go(url);
}

static void on_back(AxControl *s, void *d) { if (app.ns) nsembed_back(app.ns); }
static void on_forward(AxControl *s, void *d) { if (app.ns) nsembed_forward(app.ns); }
static void on_reload(AxControl *s, void *d) { if (app.ns) nsembed_reload(app.ns); }
static void on_stop(AxControl *s, void *d) { if (app.ns) nsembed_stop(app.ns); }
static void on_home(AxControl *s, void *d) { i_go(HOME); }
static void on_quit(AxControl *s, void *d) { ax_close(app.form); }

static void on_open_file(AxControl *s, void *d)
{
    ax_set_title(app.open, T("TXT_OPEN_FILE"));
    if (ax_execute(app.open)) {
        char path[PATH_MAX];
        snprintf(path, sizeof(path), "%s", ax_file_name(app.open));
        i_go(path);
    }
}

static void on_location(AxControl *s, void *d)
{
    ax_set_focus(app.address);
    ax_select_all(app.address);             /* the whole address, to be typed over */
}

static void on_tick(AxControl *s, void *d)
{
    if (!app.focused && ax_window(app.form) > 0) {    /* the page has the keys first, once the window is open */
        app.focused = 1;
        webview_focus(app.web);
    }
    webview_tick(app.web);
    if (app.ns)
        i_buttons();
}

static void on_resize(AxControl *s, void *d)
{
    webview_resized(app.web);
}

/* the buttons in a row, each as wide as its word, the address field after them to the right edge */
static void i_row(void)
{
    AxControl *row[5] = { app.back, app.forward, app.reload, app.stop, app.home };
    int x = 4;
    for (int i = 0; i < 5; i++) {
        int w = ax_canvas_text_width(ax_caption(row[i])) + 20;
        if (w < 32)
            w = 32;
        ax_set_bounds(row[i], x, 4, w, 26);
        x += w + 3;
    }
    x += 3;
    ax_set_bounds(app.address, x, 5, ax_client_width(app.form) - x - 4, 24);
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    i_caption();
    ax_set_caption(app.back, "<");
    ax_set_caption(app.forward, ">");
    ax_set_caption(app.reload, T("TXT_RELOAD"));
    ax_set_caption(app.stop, T("TXT_STOP"));
    ax_set_caption(app.home, T("TXT_HOME"));
    ax_set_hint(app.back, T("TXT_BACK"));
    ax_set_hint(app.forward, T("TXT_FORWARD"));
    i_row();
    ax_set_caption(app.m_netsurf, T("TXT_NETSURF"));
    ax_set_caption(app.m_open, T("TXT_OPEN_FILE_DOTS"));
    ax_set_caption(app.m_location, T("TXT_OPEN_LOCATION"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_nav, T("TXT_NAVIGATE"));
    ax_set_caption(app.m_back, T("TXT_BACK"));
    ax_set_caption(app.m_forward, T("TXT_FORWARD"));
    ax_set_caption(app.m_reload, T("TXT_RELOAD"));
    ax_set_caption(app.m_stop, T("TXT_STOP"));
    ax_set_caption(app.m_home, T("TXT_HOME"));
}

static AxControl *i_item(AxControl *menu, const char *name, const char *keys, AxNotifyEvent fn)
{
    AxControl *it = ax_create(AX_MENUITEM, menu, name);
    if (keys)
        ax_set_short_cut(it, keys);
    if (fn)
        ax_on_click(it, fn, NULL);
    return it;
}

static AxControl *i_button(const char *name, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, app.form, name);
    ax_on_click(b, fn, NULL);
    ax_set_tab_stop(b, 0);                  /* (Tab: between the address and the page) */
    return b;
}

#define CLIENT_W 740
#define CLIENT_H 530

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "NetSurf");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, CLIENT_W, CLIENT_H);
    ax_set_left(f, 30);
    ax_set_top(f, 40);
    app.back = i_button("Back", on_back);
    app.forward = i_button("Forward", on_forward);
    app.reload = i_button("Reload", on_reload);
    app.stop = i_button("Stop", on_stop);
    app.home = i_button("Home", on_home);
    app.address = ax_create(AX_EDIT, f, "Address");
    ax_set_anchors(app.address, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT);
    ax_on_key_down(app.address, on_address_key, NULL);
    app.status = ax_create(AX_LABEL, f, "Status");
    ax_set_bounds(app.status, 4, CLIENT_H - 22, CLIENT_W - 8, 20);
    ax_set_anchors(app.status, AX_AKLEFT | AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_caption(app.status, "");

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_netsurf = ax_create(AX_MENUITEM, menu, "NetSurfMenu");
    app.m_open = i_item(app.m_netsurf, "OpenFileItem", "Ctrl+O", on_open_file);
    app.m_location = i_item(app.m_netsurf, "LocationItem", "Ctrl+L", on_location);
    app.m_sep = i_item(app.m_netsurf, "Sep1", NULL, NULL);
    ax_set_caption(app.m_sep, "-");
    app.m_quit = i_item(app.m_netsurf, "QuitItem", "Ctrl+Q", on_quit);
    app.m_nav = ax_create(AX_MENUITEM, menu, "NavigateMenu");
    app.m_back = i_item(app.m_nav, "BackItem", "Alt+Left", on_back);
    app.m_forward = i_item(app.m_nav, "ForwardItem", "Alt+Right", on_forward);
    app.m_reload = i_item(app.m_nav, "ReloadItem", "Ctrl+R", on_reload);
    app.m_stop = i_item(app.m_nav, "StopItem", "Esc", on_stop);
    app.m_home = i_item(app.m_nav, "HomeItem", "Alt+Home", on_home);
    ax_set_menu(f, menu);

    app.open = ax_create(AX_OPENDIALOG, f, "OpenDialog");
    ax_set_filter(app.open, "*.htm*|*.htm*|*|*");
    ax_set_options(app.open, AX_OFFILEMUSTEXIST);

    app.timer = ax_create(AX_TIMER, f, "Tick");
    ax_set_interval(app.timer, TICK_MS);
    ax_on_timer(app.timer, on_tick, NULL);

    relabel(NULL, NULL);
    ax_on_language_change(f, relabel, NULL);
    ax_on_resize(f, on_resize, NULL);
}

int main(int argc, char **argv)
{
    const char *first = NULL;
    int a = 1, e;

    app.trace = getenv("AXTRACE") != NULL || getenv("NAPPGUI_TRACE") != NULL;
    app.shown[0] = app.shown[1] = app.shown[2] = -1;
    /* -v first: NetSurf's log on the standard error (its fetches, curl's words) */
    if (argc > 1 && strcmp(argv[1], "-v") == 0) {
        setenv("NETSURF_LOG", "((level:INFO && cat:netsurf) || cat:fetch)", 1);
        a = 2;
    }
    if (argc > a && argv[a][0])
        first = argv[a];
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "NETSURF: no AES\n");
        return 1;
    }
    words();
    make_form();
    e = nsembed_init(NULL, NULL);
    if (e != 0) {
        char t[128];
        snprintf(t, sizeof(t), T("TXT_NOT_STARTED"), e);
        ax_set_caption(app.status, t);
        i_trace(t);
    }
    struct webview_host host = { NULL, on_title, on_url, on_status, on_busy };
    app.web = webview_create(app.form, 4, 34, CLIENT_W - 8, CLIENT_H - 34 - 26, &host);
    app.ns = webview_ns(app.web);
    i_trace(app.ns ? "ready" : "no browser");
    if (app.ns) {
        i_buttons();
        nsembed_navigate(app.ns, first ? first : HOME);
    }
    ax_set_enabled(app.timer, 1);
    ax_run();
    i_trace("ended");
    webview_destroy(app.web);
    app.ns = NULL;
    nsembed_fini();
    ax_done();
    return 0;
}
