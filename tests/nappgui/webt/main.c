/* webt - gate nap0's NAppGUI web view (N8c): one window, a web view on the address its command line gives
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   webt URL
 *
 * NAppGUI's WebView over GTK, on the NetBSD edition's web view (pkgsrc/nappgui/osweb.c: NetSurf's engine, libnsembed).
 * With NAPPGUI_TRACE the web view says which engine it has and each page shown ("NAPPGUI: web view shown ...").
 */
#include <nappgui.h>

typedef struct _app_t App;

struct _app_t
{
    Window *window;
};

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
    Layout *layout = layout_create(1, 1);
    WebView *web = webview_create();
    char_t url[512] = "about:blank";
    if (osapp_argc() > 1)
        osapp_argv(1, url, sizeof(url));
    gui_language("");
    webview_size(web, s2df(640, 400));
    layout_webview(layout, web, 0, 0);
    panel_layout(panel, layout);
    app->window = window_create(ekWINDOW_STD);
    window_panel(app->window, panel);
    window_title(app->window, "webt");
    window_origin(app->window, v2df(60, 60));
    window_OnClose(app->window, listener(app, i_OnClose, App));
    webview_navigate(web, url);
    window_show(app->window);
    return app;
}

static void i_destroy(App **app)
{
    window_destroy(&(*app)->window);
    heap_delete(app, App);
}

#include <osapp/osmain.h>
osmain(i_create, i_destroy, "", App)
