/* webwin - Gem-X N12b: a page in WPE WebKit, shown in a GEM window by Gem-X's WPEPlatform
 * (gem/wpe/wpe-platform-gemx.c).  The web0 gate's program.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   webwin URL [SECONDS [W H]]
 *
 * WEBWIN_SANDBOX=DIR[:DIR...] adds each folder to WebKit's sandbox, read-only (X14): the web process sees no
 * folder of the person's but those -- a page's media, read by GStreamer in the web process, among them.
 *
 * Loads URL in a WebKitWebView on the default display (Gem-X's platform, "gemx"), rendered on the CPU
 * (Skia into shared memory: the display offers no EGL), and prints, each on a line of its own:
 *   WEBWIN loaded URL                      the load finished
 *   WEBWIN title TITLE                     the page's title (waited for up to 5 s: it may come after the load)
 *   WEBWIN js RESULT                       what the page's check() gives back, awaited (JavaScriptCore)
 * Media may play on their own, sound and all (the website policies' autoplay ALLOW: no one clicks in a gate).
 * Then keeps the window SECONDS (default 10) for the gate's screenshot and exits 0; 2 if the load failed,
 * 3 if JavaScript did, 4 if nothing came in 60 s.
 */
#include <stdio.h>
#include <stdlib.h>
#include <wpe/webkit.h>

static GMainLoop *loop;
static int status = 4, seconds = 10;

static gboolean quit(gpointer data)
{
    (void)data;
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static void js_done(GObject *object, GAsyncResult *result, gpointer data)
{
    GError *err = NULL;
    JSCValue *v = webkit_web_view_call_async_javascript_function_finish(WEBKIT_WEB_VIEW(object), result, &err);
    (void)data;
    if (v) {
        char *s = jsc_value_to_string(v);
        printf("WEBWIN js %s\n", s);
        g_free(s);
        g_object_unref(v);
        status = 0;
    } else {
        printf("WEBWIN js failed: %s\n", err ? err->message : "?");
        g_clear_error(&err);
        status = 3;
    }
    fflush(stdout);
    g_timeout_add_seconds(seconds, quit, NULL);
}

/* the title line, then the page's check(): once, when the title is in or after 5 s without one */
static gboolean title_then_js(gpointer data)
{
    WebKitWebView *view = WEBKIT_WEB_VIEW(data);
    const char *title = webkit_web_view_get_title(view);

    if (g_object_get_data(G_OBJECT(view), "webwin-js"))
        return G_SOURCE_REMOVE;
    g_object_set_data(G_OBJECT(view), "webwin-js", view);
    printf("WEBWIN title %s\n", title ? title : "");
    fflush(stdout);
    /* awaited: a page's check() may be async (media.html's plays its clip to the end first) */
    webkit_web_view_call_async_javascript_function(view,
        "return await (typeof check === 'function' ? check() : 'no check()');", -1, NULL, NULL, NULL, NULL,
        js_done, NULL);
    return G_SOURCE_REMOVE;
}

static void title_changed(WebKitWebView *view, GParamSpec *pspec, gpointer data)
{
    const char *title = webkit_web_view_get_title(view);

    (void)pspec;
    (void)data;
    if (title && *title)
        title_then_js(view);
}

static void load_changed(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
    const char *title;

    (void)data;
    if (event != WEBKIT_LOAD_FINISHED)
        return;
    printf("WEBWIN loaded %s\n", webkit_web_view_get_uri(view));
    fflush(stdout);
    /* the title comes from the web process on its own message: it may arrive after the load finished */
    title = webkit_web_view_get_title(view);
    if (title && *title) {
        title_then_js(view);
        return;
    }
    g_signal_connect(view, "notify::title", G_CALLBACK(title_changed), NULL);
    g_timeout_add_seconds(5, title_then_js, view);
}

static gboolean load_failed(WebKitWebView *view, WebKitLoadEvent event, char *uri, GError *err, gpointer data)
{
    (void)view;
    (void)event;
    (void)data;
    printf("WEBWIN load failed %s: %s\n", uri, err ? err->message : "?");
    fflush(stdout);
    status = 2;
    g_main_loop_quit(loop);
    return TRUE;
}

int main(int argc, char **argv)
{
    WebKitSettings *settings;
    WebKitWebsitePolicies *policies;
    WebKitWebView *view;
    WPEView *wv;

    if (argc < 2) {
        fprintf(stderr, "usage: webwin URL [SECONDS [W H]]\n");
        return 1;
    }
    if (argc > 2)
        seconds = atoi(argv[2]);
    loop = g_main_loop_new(NULL, FALSE);
    if (g_getenv("WEBWIN_SANDBOX")) {           /* before the first web process starts */
        char **dirs = g_strsplit(g_getenv("WEBWIN_SANDBOX"), ":", -1);
        for (char **d = dirs; *d; d++)
            if (**d)
                webkit_web_context_add_path_to_sandbox(webkit_web_context_get_default(), *d, TRUE);
        g_strfreev(dirs);
    }
    settings = webkit_settings_new();           /* the CPU's rendering: Gem-X's display offers no EGL (2.54 decides) */
    /* the gates' pages play media with nobody to click: autoplay with sound allowed (WPE's default lets
     * only muted media start on its own) */
    policies = webkit_website_policies_new_with_policies("autoplay", WEBKIT_AUTOPLAY_ALLOW, NULL);
    view = WEBKIT_WEB_VIEW(g_object_new(WEBKIT_TYPE_WEB_VIEW, "settings", settings, "website-policies", policies,
                                        NULL));
    g_object_unref(policies);
    g_object_unref(settings);
    wv = webkit_web_view_get_wpe_view(view);
    if (wv && wpe_view_get_toplevel(wv)) {
        WPEToplevel *t = wpe_view_get_toplevel(wv);
        if (argc > 4)
            wpe_toplevel_resize(t, atoi(argv[3]), atoi(argv[4]));
        wpe_toplevel_set_title(t, "WebKit on Gem-X");
    }
    if (wv)                                     /* the window's closer: the view closed, webwin ends */
        g_signal_connect_swapped(wv, "closed", G_CALLBACK(g_main_loop_quit), loop);
    printf("WEBWIN display %s\n", wv ? G_OBJECT_TYPE_NAME(wpe_view_get_display(wv)) : "none");
    fflush(stdout);
    g_signal_connect(view, "load-changed", G_CALLBACK(load_changed), NULL);
    g_signal_connect(view, "load-failed", G_CALLBACK(load_failed), NULL);
    webkit_web_view_load_uri(view, argv[1]);
    g_timeout_add_seconds(60 + seconds, quit, NULL);
    g_main_loop_run(loop);
    g_object_unref(view);
    return status;
}
