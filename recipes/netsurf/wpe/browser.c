/* browser.c - NetsurfWPE's browser windows: NetSurf's browser window interface on WPE WebKit (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * See nswpe.h.  Each browser window is a WebKitWebView on the program's WPE display (wpe-display-gtk.c),
 * drawn into the layout NetSurf's front end made for the tab, taking that layout's input.  What WebKit
 * says comes back as the core would say it, through the front end's window table (guit->window): the
 * throbber, the URL bar, the title, the status line.  A finished page goes into NetSurf's URL database
 * and global history, and the hotlist's visit data, as the core's own windows do.
 */
#include <stdlib.h>
#include <string.h>
#include <glib/gstdio.h>

#include "utils/errors.h"
#include "utils/nsurl.h"
#include "utils/messages.h"
#include "utils/nsoption.h"
#include "utils/log.h"
#include "netsurf/browser_window.h"
#include "netsurf/content_type.h"
#include "netsurf/keypress.h"
#include "netsurf/window.h"
#include "netsurf/search.h"
#include "netsurf/plotters.h"
#include "desktop/gui_internal.h"
#include "desktop/browser_history.h"
#include "desktop/search.h"
#include "desktop/global_history.h"
#include "desktop/hotlist.h"
#include "content/urldb.h"

#include "wpe-display-gtk.h"
#include "nswpe.h"
#include "gtk/toolbar_items.h"
#include "gtk/window.h"
#include "gtk/scaffolding.h"
#include "gtk/plotters.h"
#include "gtk/warn.h"
#include "gtk/viewdata.h"

struct browser_window {
    struct gui_window *window;          /* the front end's tab */
    WebKitWebView *view;
    nsurl *url;                         /* what the URL bar shows */
    char *title;
    nsurl *link;                        /* the link under the pointer (the context menu's) */
    bool editable;                      /* the pointer over a text field */
    bool loading;
    char *search;                       /* the find bar's last text */
    struct browser_window *next;
};

static struct browser_window *windows;
static WebKitNetworkSession *session;
static WebKitSettings *settings;
static nsurl *blank;

/* ---- the engine, once ---- */

static void engine_init(void)
{
    char *data, *cache, *cookies;

    if (session)
        return;
    data = g_build_filename(g_get_user_data_dir(), "netsurf-wpe", NULL);
    cache = g_build_filename(g_get_user_cache_dir(), "netsurf-wpe", NULL);
    g_mkdir_with_parents(data, 0700);
    g_mkdir_with_parents(cache, 0700);
    session = webkit_network_session_new(data, cache);
    /* WebKit's cookies, its own (NetSurf's stay NetSurf's), kept between runs */
    cookies = g_build_filename(data, "cookies.sqlite", NULL);
    webkit_cookie_manager_set_persistent_storage(webkit_network_session_get_cookie_manager(session), cookies,
                                                 WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
    g_free(cookies);
    g_free(data);
    g_free(cache);
    settings = webkit_settings_new();
    webkit_settings_set_user_agent_with_application_details(settings, NSWPE_NAME, "1.0");
    webkit_settings_set_enable_developer_extras(settings, FALSE);
    nswpe_scheme_init(webkit_web_context_get_default());
    nswpe_downloads_init(session);
    nsurl_create("about:blank", &blank);
}

WebKitNetworkSession *nswpe_session(void)
{
    engine_init();
    return session;
}

/* ---- lookups ---- */

WebKitWebView *nswpe_view(struct browser_window *bw)
{
    return bw ? bw->view : NULL;
}

struct gui_window *nswpe_gui_window(struct browser_window *bw)
{
    return bw ? bw->window : NULL;
}

struct browser_window *nswpe_for_view(WebKitWebView *view)
{
    for (struct browser_window *bw = windows; bw; bw = bw->next)
        if (bw->view == view)
            return bw;
    return NULL;
}

GtkWindow *nswpe_gtk_window(struct browser_window *bw)
{
    if (!bw || !bw->window || !nsgtk_get_scaffold(bw->window))
        return NULL;
    return nsgtk_scaffolding_window(nsgtk_get_scaffold(bw->window));
}

/* NetSurf's own pages (its about: and resource: URLs, the core's fetchers) as netsurf: ones (scheme.c);
 * *mapped the string to free, if one was made */
const char *nswpe_internal_uri(const char *uri, char **mapped)
{
    *mapped = NULL;
    if (!strncmp(uri, "about:", 6) && strcmp(uri, "about:blank") && strncmp(uri, "about:srcdoc", 12))
        return *mapped = g_strconcat("netsurf:", uri + 6, NULL);
    if (!strncmp(uri, "resource:", 9))
        return *mapped = g_strconcat("netsurf:", uri + 9, NULL);
    return uri;
}

/* ---- WebKit's signals as the front end's window calls ---- */

static void set_url(struct browser_window *bw, const char *uri)
{
    nsurl *u = NULL;
    if (!uri || !*uri || nsurl_create(uri, &u) != NSERROR_OK)
        return;
    if (bw->url)
        nsurl_unref(bw->url);
    bw->url = u;
    if (bw->window)
        guit->window->set_url(bw->window, u);
}

static void on_uri(WebKitWebView *view, GParamSpec *pspec, gpointer data)
{
    (void)pspec;
    set_url(data, webkit_web_view_get_uri(view));
}

static void on_title(WebKitWebView *view, GParamSpec *pspec, gpointer data)
{
    struct browser_window *bw = data;
    const char *t = webkit_web_view_get_title(view);

    (void)pspec;
    g_free(bw->title);
    bw->title = g_strdup(t && *t ? t : "");
    if (bw->window)
        guit->window->set_title(bw->window, *bw->title ? bw->title : (bw->url ? nsurl_access(bw->url) : ""));
    if (*bw->title && getenv("NSWPE_TRACE")) {  /* the web1 gate's: a title as it comes (after the load, often) */
        printf("NSWPE title %s\n", bw->title);
        fflush(stdout);
    }
    if (*bw->title && !bw->loading && bw->url)
        urldb_set_url_title(bw->url, bw->title);   /* the history's title, when the page set it late */
}

/* a finished page in NetSurf's URL database, global history and hotlist, as the core records its own */
static void record(struct browser_window *bw)
{
    const char *u = bw->url ? nsurl_access(bw->url) : NULL;

    if (!u || (strncmp(u, "http:", 5) && strncmp(u, "https:", 6) && strncmp(u, "file:", 5)))
        return;
    if (urldb_add_url(bw->url)) {
        if (bw->title && *bw->title)
            urldb_set_url_title(bw->url, bw->title);
        urldb_update_url_visit_data(bw->url);
        urldb_set_url_content_type(bw->url, CONTENT_HTML);
        global_history_add(urldb_get_url(bw->url));
    }
    hotlist_update_url(bw->url);
}

static void on_load(WebKitWebView *view, WebKitLoadEvent event, gpointer data)
{
    struct browser_window *bw = data;

    if (!bw->window)
        return;
    switch (event) {
    case WEBKIT_LOAD_STARTED:
        bw->loading = true;
        guit->window->event(bw->window, GW_EVENT_START_THROBBER);
        break;
    case WEBKIT_LOAD_COMMITTED:
        set_url(bw, webkit_web_view_get_uri(view));
        guit->window->event(bw->window, GW_EVENT_PAGE_INFO_CHANGE);
        break;
    case WEBKIT_LOAD_FINISHED:
        bw->loading = false;
        guit->window->event(bw->window, GW_EVENT_STOP_THROBBER);
        guit->window->event(bw->window, GW_EVENT_PAGE_INFO_CHANGE);
        record(bw);
        if (getenv("NSWPE_TRACE")) {    /* the web1 gate's: each page as it finishes, on standard output */
            printf("NSWPE loaded %s title %s\n", webkit_web_view_get_uri(view),
                   webkit_web_view_get_title(view) ? webkit_web_view_get_title(view) : "");
            fflush(stdout);
        }
        break;
    default:
        break;
    }
}

static gboolean on_load_failed(WebKitWebView *view, WebKitLoadEvent event, char *uri, GError *err, gpointer data)
{
    struct browser_window *bw = data;
    (void)view;
    (void)event;
    (void)uri;
    if (bw->window && err && !g_error_matches(err, WEBKIT_NETWORK_ERROR, WEBKIT_NETWORK_ERROR_CANCELLED))
        guit->window->set_status(bw->window, err->message);
    return FALSE;                       /* WebKit's own error page */
}

static void on_target(WebKitWebView *view, WebKitHitTestResult *hit, guint modifiers, gpointer data)
{
    struct browser_window *bw = data;
    const char *link = webkit_hit_test_result_context_is_link(hit) ? webkit_hit_test_result_get_link_uri(hit) : NULL;

    (void)view;
    (void)modifiers;
    if (bw->link)
        nsurl_unref(bw->link);
    bw->link = NULL;
    if (link)
        nsurl_create(link, &bw->link);
    bw->editable = webkit_hit_test_result_context_is_editable(hit);
    if (bw->window)
        guit->window->set_status(bw->window, link ? link : "");
}

static struct browser_window *make(enum browser_window_create_flags flags, struct browser_window *existing,
                                   WebKitWebView *related);

/* window.open and target="_blank": a new tab beside this one, the page WebKit opens in it */
static WebKitWebView *on_create(WebKitWebView *view, WebKitNavigationAction *action, gpointer data)
{
    struct browser_window *bw = make(BW_CREATE_TAB | BW_CREATE_FOREGROUND, data, view);
    (void)action;
    return bw ? bw->view : NULL;        /* WebKit keeps no reference of its own: the window holds it */
}

static void on_close(WebKitWebView *view, gpointer data)
{
    struct browser_window *bw = data;
    (void)view;
    if (bw->window)
        nsgtk_window_destroy_browser(bw->window);
}

/* a link opened with the middle button, or Control held: a new tab, as NetSurf does */
static gboolean on_policy(WebKitWebView *view, WebKitPolicyDecision *decision, WebKitPolicyDecisionType type,
                          gpointer data)
{
    struct browser_window *bw = data;

    (void)view;
    if (type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION) {
        WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(
            WEBKIT_NAVIGATION_POLICY_DECISION(decision));
        guint b = webkit_navigation_action_get_mouse_button(a);
        guint m = webkit_navigation_action_get_modifiers(a);
        if (webkit_navigation_action_get_navigation_type(a) == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED &&
            (b == 2 || (m & WPE_MODIFIER_KEYBOARD_CONTROL))) {
            nsurl *u = NULL;
            if (nsurl_create(webkit_uri_request_get_uri(webkit_navigation_action_get_request(a)), &u) == NSERROR_OK) {
                struct browser_window *nbw;
                browser_window_create(BW_CREATE_TAB | BW_CREATE_HISTORY, u, bw->url, bw, &nbw);
                nsurl_unref(u);
            }
            webkit_policy_decision_ignore(decision);
            return TRUE;
        }
    } else if (type == WEBKIT_POLICY_DECISION_TYPE_RESPONSE) {
        WebKitResponsePolicyDecision *r = WEBKIT_RESPONSE_POLICY_DECISION(decision);
        if (!webkit_response_policy_decision_is_mime_type_supported(r) &&
            webkit_response_policy_decision_is_main_frame_main_resource(r)) {
            webkit_policy_decision_download(decision);
            return TRUE;
        }
    }
    return FALSE;
}

static void on_crashed(WebKitWebView *view, WebKitWebProcessTerminationReason reason, gpointer data)
{
    struct browser_window *bw = data;
    (void)view;
    (void)reason;
    bw->loading = false;
    if (bw->window) {
        guit->window->event(bw->window, GW_EVENT_STOP_THROBBER);
        guit->window->set_status(bw->window, "The page's web process ended; Reload shows it again");
    }
}

/* the context menu: NetSurf's own (its link and page menus), from the pointer's hit test */
static void context_menu(WPEView *view, double x, double y, gpointer data)
{
    struct browser_window *bw = data;
    (void)view;
    if (bw->window)
        nsgtk_scaffolding_context_menu(nsgtk_get_scaffold(bw->window), x, y);
}

/* the mouse's back and forward buttons, as NetSurf's layout has them */
static gboolean on_button(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    struct browser_window *bw = data;
    (void)w;
    if (ev->type != GDK_BUTTON_RELEASE)
        return FALSE;
    if (ev->button == 8)
        webkit_web_view_go_back(bw->view);
    else if (ev->button == 9)
        webkit_web_view_go_forward(bw->view);
    else
        return FALSE;
    return TRUE;
}

/* ---- a browser window ---- */

static struct browser_window *make(enum browser_window_create_flags flags, struct browser_window *existing,
                                   WebKitWebView *related)
{
    struct browser_window *bw;
    gui_window_create_flags gw = GW_CREATE_NONE;
    GtkWidget *layout;
    WPEView *wv;

    engine_init();
    bw = calloc(1, sizeof(*bw));
    if (!bw)
        return NULL;
    if (related)
        bw->view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "related-view", related, "display", wpe_gtk_display(), NULL);
    else
        bw->view = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", wpe_gtk_display(), "network-session", session,
                                "settings", settings, NULL);
    if (!bw->view) {
        free(bw);
        return NULL;
    }
    bw->next = windows;
    windows = bw;

    if (flags & BW_CREATE_TAB)
        gw |= GW_CREATE_TAB;
    if (flags & BW_CREATE_CLONE)
        gw |= GW_CREATE_CLONE;
    if (flags & BW_CREATE_FOREGROUND)
        gw |= GW_CREATE_FOREGROUND;
    if (flags & BW_CREATE_FOCUS_LOCATION)
        gw |= GW_CREATE_FOCUS_LOCATION;
    bw->window = guit->window->create(bw, existing ? existing->window : NULL, gw);
    if (!bw->window) {
        browser_window_destroy(bw);
        return NULL;
    }
    layout = GTK_WIDGET(nsgtk_window_get_layout(bw->window));
    wv = webkit_web_view_get_wpe_view(bw->view);
    wpe_gtk_view_attach(wv, layout);
    wpe_gtk_view_set_context_menu(wv, context_menu, bw);
    g_signal_connect(layout, "button-release-event", G_CALLBACK(on_button), bw);

    g_signal_connect(bw->view, "notify::uri", G_CALLBACK(on_uri), bw);
    g_signal_connect(bw->view, "notify::title", G_CALLBACK(on_title), bw);
    g_signal_connect(bw->view, "load-changed", G_CALLBACK(on_load), bw);
    g_signal_connect(bw->view, "load-failed", G_CALLBACK(on_load_failed), bw);
    g_signal_connect(bw->view, "mouse-target-changed", G_CALLBACK(on_target), bw);
    g_signal_connect(bw->view, "create", G_CALLBACK(on_create), bw);
    g_signal_connect(bw->view, "close", G_CALLBACK(on_close), bw);
    g_signal_connect(bw->view, "decide-policy", G_CALLBACK(on_policy), bw);
    g_signal_connect(bw->view, "web-process-terminated", G_CALLBACK(on_crashed), bw);
    nswpe_dialogs_connect(bw->view);
    return bw;
}

nserror browser_window_create(enum browser_window_create_flags flags, struct nsurl *url, struct nsurl *referrer,
                              struct browser_window *existing, struct browser_window **bw_out)
{
    struct browser_window *bw;

    if (existing == NULL && (flags & BW_CREATE_TAB))
        existing = windows;             /* a tab in the current window */
    bw = make(flags, existing, NULL);
    if (bw_out)
        *bw_out = bw;
    if (!bw)
        return NSERROR_NOMEM;
    if (url)
        return browser_window_navigate(bw, url, referrer, BW_NAVIGATE_HISTORY, NULL, NULL, NULL);
    return NSERROR_OK;
}

void browser_window_destroy(struct browser_window *bw)
{
    struct browser_window **p;

    if (!bw)
        return;
    for (p = &windows; *p; p = &(*p)->next)
        if (*p == bw) {
            *p = bw->next;
            break;
        }
    bw->window = NULL;                  /* the front end is taking the tab away */
    if (bw->view) {
        g_signal_handlers_disconnect_by_data(bw->view, bw);
        g_object_unref(bw->view);
    }
    if (bw->url)
        nsurl_unref(bw->url);
    if (bw->link)
        nsurl_unref(bw->link);
    g_free(bw->title);
    g_free(bw->search);
    free(bw);
}

nserror browser_window_navigate(struct browser_window *bw, struct nsurl *url, struct nsurl *referrer,
                                enum browser_window_nav_flags flags, char *post_urlenc,
                                struct fetch_multipart_data *post_multipart, struct hlcache_handle *parent)
{
    char *mapped;
    const char *uri;

    (void)referrer;
    (void)post_urlenc;
    (void)post_multipart;
    (void)parent;
    if (!bw || !url)
        return NSERROR_BAD_PARAMETER;
    uri = nswpe_internal_uri(nsurl_access(url), &mapped);
    if (flags & BW_NAVIGATE_DOWNLOAD)
        webkit_web_view_download_uri(bw->view, uri);
    else {
        set_url(bw, nsurl_access(url));
        webkit_web_view_load_uri(bw->view, uri);
    }
    g_free(mapped);
    return NSERROR_OK;
}

struct nsurl *browser_window_access_url(const struct browser_window *bw)
{
    return bw && bw->url ? bw->url : blank;
}

nserror browser_window_get_url(struct browser_window *bw, bool fragment, struct nsurl **url_out)
{
    (void)fragment;
    *url_out = nsurl_ref(browser_window_access_url(bw));
    return NSERROR_OK;
}

const char *browser_window_get_title(struct browser_window *bw)
{
    if (bw && bw->title && *bw->title)
        return bw->title;
    return nsurl_access(browser_window_access_url(bw));
}

bool browser_window_has_content(struct browser_window *bw)
{
    return bw && bw->url != NULL;
}

struct hlcache_handle *browser_window_get_content(struct browser_window *bw)
{
    (void)bw;
    return NULL;                        /* WebKit's pages are not NetSurf contents */
}

nserror browser_window_get_extents(struct browser_window *bw, bool scaled, int *width, int *height)
{
    WPEView *v = bw ? webkit_web_view_get_wpe_view(bw->view) : NULL;
    (void)scaled;
    *width = v ? wpe_view_get_width(v) : 0;
    *height = v ? wpe_view_get_height(v) : 0;
    return NSERROR_OK;
}

void browser_window_stop(struct browser_window *bw)
{
    if (bw)
        webkit_web_view_stop_loading(bw->view);
}

nserror browser_window_reload(struct browser_window *bw, bool all)
{
    if (!bw)
        return NSERROR_BAD_PARAMETER;
    if (all)
        webkit_web_view_reload_bypass_cache(bw->view);
    else
        webkit_web_view_reload(bw->view);
    return NSERROR_OK;
}

nserror browser_window_set_scale(struct browser_window *bw, float scale, bool absolute)
{
    double z;
    if (!bw)
        return NSERROR_BAD_PARAMETER;
    z = absolute ? scale : webkit_web_view_get_zoom_level(bw->view) + scale;
    if (z < 0.2)
        z = 0.2;
    if (z > 10.0)
        z = 10.0;
    webkit_web_view_set_zoom_level(bw->view, z);
    return NSERROR_OK;
}

float browser_window_get_scale(struct browser_window *bw)
{
    return bw ? (float)webkit_web_view_get_zoom_level(bw->view) : 1.0f;
}

nserror browser_window_get_features(struct browser_window *bw, int x, int y, struct browser_window_features *data)
{
    (void)x;
    (void)y;
    data->link = bw ? bw->link : NULL;  /* from the pointer's last hit test (mouse-target-changed) */
    data->object = NULL;
    data->main = NULL;
    data->form_features = bw && bw->editable ? CTX_FORM_TEXT : CTX_FORM_NONE;
    return NSERROR_OK;
}

/* the page itself scrolls, takes the clicks and draws its caret: the layout's events go to WebKit
 * (wpe-display-gtk.c), not through these */
bool browser_window_scroll_at_point(struct browser_window *bw, int x, int y, int scrx, int scry)
{
    (void)bw, (void)x, (void)y, (void)scrx, (void)scry;
    return true;
}

void browser_window_mouse_click(struct browser_window *bw, browser_mouse_state mouse, int x, int y)
{
    (void)bw, (void)mouse, (void)x, (void)y;
}

void browser_window_mouse_track(struct browser_window *bw, browser_mouse_state mouse, int x, int y)
{
    (void)bw, (void)mouse, (void)x, (void)y;
}

void browser_window_remove_caret(struct browser_window *bw, bool only_hide)
{
    (void)bw, (void)only_hide;
}

nserror browser_window_schedule_reformat(struct browser_window *bw)
{
    (void)bw;
    return NSERROR_OK;
}

void browser_window_set_gadget_filename(struct browser_window *bw, struct form_control *gadget, const char *fn)
{
    (void)bw, (void)gadget, (void)fn;
}

bool browser_window_redraw(struct browser_window *bw, int x, int y, const struct rect *clip,
                           const struct redraw_context *ctx)
{
    (void)x, (void)y, (void)clip, (void)ctx;
    if (!bw || !current_cr)
        return false;
    if (!wpe_gtk_view_draw(webkit_web_view_get_wpe_view(bw->view), current_cr)) {
        cairo_set_source_rgb(current_cr, 1, 1, 1);   /* no frame yet: the page's white */
        cairo_paint(current_cr);
    }
    return true;
}

nserror browser_window_debug_dump(struct browser_window *bw, FILE *f, enum content_debug op)
{
    (void)bw, (void)f, (void)op;
    return NSERROR_NOT_IMPLEMENTED;
}

nserror browser_window_debug(struct browser_window *bw, enum content_debug op)
{
    (void)bw, (void)op;
    return NSERROR_NOT_IMPLEMENTED;
}

browser_editor_flags browser_window_get_editor_flags(struct browser_window *bw)
{
    (void)bw;                           /* WebKit does what it can: copy, cut, paste */
    return BW_EDITOR_CAN_COPY | BW_EDITOR_CAN_CUT | BW_EDITOR_CAN_PASTE;
}

/* the menus' and toolbar's editing keys as WebKit's editing commands; the rest go to the page as keys */
bool browser_window_key_press(struct browser_window *bw, uint32_t key)
{
    const char *cmd = NULL;
    if (!bw)
        return false;
    switch (key) {
    case NS_KEY_COPY_SELECTION:
        cmd = WEBKIT_EDITING_COMMAND_COPY;
        break;
    case NS_KEY_CUT_SELECTION:
        cmd = WEBKIT_EDITING_COMMAND_CUT;
        break;
    case NS_KEY_PASTE:
        wpe_gtk_clipboard_sync();       /* another program's copy since WebKit's own? (N12b6) */
        cmd = WEBKIT_EDITING_COMMAND_PASTE;
        break;
    case NS_KEY_SELECT_ALL:
        cmd = WEBKIT_EDITING_COMMAND_SELECT_ALL;
        break;
    case NS_KEY_UNDO:
        cmd = WEBKIT_EDITING_COMMAND_UNDO;
        break;
    case NS_KEY_REDO:
        cmd = WEBKIT_EDITING_COMMAND_REDO;
        break;
    default:
        return false;
    }
    webkit_web_view_execute_editing_command(bw->view, cmd);
    return true;
}

/* ---- history: WebKit's back and forward list ---- */

nserror browser_window_history_back(struct browser_window *bw, bool new_window)
{
    WebKitBackForwardListItem *it;
    if (!bw)
        return NSERROR_BAD_PARAMETER;
    if (!new_window) {
        webkit_web_view_go_back(bw->view);
        return NSERROR_OK;
    }
    it = webkit_back_forward_list_get_back_item(webkit_web_view_get_back_forward_list(bw->view));
    if (it) {
        nsurl *u = NULL;
        struct browser_window *nbw;
        if (nsurl_create(webkit_back_forward_list_item_get_uri(it), &u) == NSERROR_OK) {
            browser_window_create(BW_CREATE_TAB | BW_CREATE_HISTORY, u, NULL, bw, &nbw);
            nsurl_unref(u);
        }
    }
    return NSERROR_OK;
}

nserror browser_window_history_forward(struct browser_window *bw, bool new_window)
{
    WebKitBackForwardListItem *it;
    if (!bw)
        return NSERROR_BAD_PARAMETER;
    if (!new_window) {
        webkit_web_view_go_forward(bw->view);
        return NSERROR_OK;
    }
    it = webkit_back_forward_list_get_forward_item(webkit_web_view_get_back_forward_list(bw->view));
    if (it) {
        nsurl *u = NULL;
        struct browser_window *nbw;
        if (nsurl_create(webkit_back_forward_list_item_get_uri(it), &u) == NSERROR_OK) {
            browser_window_create(BW_CREATE_TAB | BW_CREATE_HISTORY, u, NULL, bw, &nbw);
            nsurl_unref(u);
        }
    }
    return NSERROR_OK;
}

bool browser_window_history_back_available(struct browser_window *bw)
{
    return bw && webkit_web_view_can_go_back(bw->view);
}

bool browser_window_history_forward_available(struct browser_window *bw)
{
    return bw && webkit_web_view_can_go_forward(bw->view);
}

bool browser_window_back_available(struct browser_window *bw)
{
    return browser_window_history_back_available(bw);
}

bool browser_window_forward_available(struct browser_window *bw)
{
    return browser_window_history_forward_available(bw);
}

bool browser_window_reload_available(struct browser_window *bw)
{
    return bw && bw->url;
}

bool browser_window_stop_available(struct browser_window *bw)
{
    return bw && bw->loading;
}

/* ---- the find bar: WebKit's find controller ---- */

static void *search_ctx;

static void found(WebKitFindController *fc, guint count, gpointer data)
{
    (void)fc, (void)count, (void)data;
    if (guit->search) {
        guit->search->status(true, search_ctx);
        guit->search->forward_state(true, search_ctx);
        guit->search->back_state(true, search_ctx);
    }
}

static void not_found(WebKitFindController *fc, gpointer data)
{
    (void)fc, (void)data;
    if (guit->search) {
        guit->search->status(false, search_ctx);
        guit->search->forward_state(false, search_ctx);
        guit->search->back_state(false, search_ctx);
    }
}

void browser_window_search(struct browser_window *bw, void *context, search_flags_t flags, const char *string)
{
    WebKitFindController *fc;
    guint32 opts = WEBKIT_FIND_OPTIONS_WRAP_AROUND;

    if (!bw || !string || !*string)
        return;
    search_ctx = context;
    fc = webkit_web_view_get_find_controller(bw->view);
    if (!g_object_get_data(G_OBJECT(fc), "nswpe")) {
        g_object_set_data(G_OBJECT(fc), "nswpe", bw);
        g_signal_connect(fc, "found-text", G_CALLBACK(found), NULL);
        g_signal_connect(fc, "failed-to-find-text", G_CALLBACK(not_found), NULL);
    }
    if (bw->search && !strcmp(bw->search, string)) {
        if (flags & SEARCH_FLAG_BACKWARDS)
            webkit_find_controller_search_previous(fc);
        else
            webkit_find_controller_search_next(fc);
        return;
    }
    g_free(bw->search);
    bw->search = g_strdup(string);
    if (!(flags & SEARCH_FLAG_CASE_SENSITIVE))
        opts |= WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE;
    if (flags & SEARCH_FLAG_BACKWARDS)
        opts |= WEBKIT_FIND_OPTIONS_BACKWARDS;
    webkit_find_controller_search(fc, string, opts, G_MAXUINT);
}

void browser_window_search_clear(struct browser_window *bw)
{
    if (!bw)
        return;
    webkit_find_controller_search_finish(webkit_web_view_get_find_controller(bw->view));
    g_free(bw->search);
    bw->search = NULL;
}

/* ---- page info (the core's page-info window asks these) ---- */

browser_window_page_info_state browser_window_get_page_info_state(const struct browser_window *bw)
{
    const char *u = bw && bw->url ? nsurl_access(bw->url) : "";
    GTlsCertificate *cert = NULL;
    GTlsCertificateFlags errors = 0;

    if (!strncmp(u, "https:", 6)) {
        if (!webkit_web_view_get_tls_info(bw->view, &cert, &errors))
            return PAGE_STATE_UNKNOWN;
        return errors ? PAGE_STATE_SECURE_OVERRIDE : PAGE_STATE_SECURE;
    }
    if (!strncmp(u, "http:", 5))
        return PAGE_STATE_INSECURE;
    if (!strncmp(u, "file:", 5))
        return PAGE_STATE_LOCAL;
    if (!strncmp(u, "about:", 6) || !strncmp(u, "netsurf:", 8) || !strncmp(u, "resource:", 9))
        return PAGE_STATE_INTERNAL;
    return PAGE_STATE_UNKNOWN;
}

nserror browser_window_get_ssl_chain(struct browser_window *bw, struct cert_chain **chain)
{
    (void)bw;
    *chain = NULL;
    return NSERROR_NOT_FOUND;
}

int browser_window_get_cookie_count(const struct browser_window *bw)
{
    (void)bw;
    return 0;                           /* WebKit's cookies are its own (the network session's) */
}

nserror browser_window_show_cookies(const struct browser_window *bw)
{
    (void)bw;
    return NSERROR_NOT_IMPLEMENTED;
}

nserror browser_window_show_certificates(struct browser_window *bw)
{
    (void)bw;
    return NSERROR_NOT_IMPLEMENTED;
}

/* ---- the front end's engine calls (toolbar.c, viewsource.c, under NETSURF_WPE) ---- */

typedef struct { GtkWindow *parent; char *title; char *name; } SourceJob;

static void source_done(GObject *object, GAsyncResult *result, gpointer data)
{
    SourceJob *j = data;
    gsize len = 0;
    guchar *bytes = webkit_web_resource_get_data_finish(WEBKIT_WEB_RESOURCE(object), result, &len, NULL);

    if (bytes) {
        char *text = g_utf8_make_valid((const char *)bytes, (gssize)len);   /* the viewer takes UTF-8 */
        g_free(bytes);
        size_t n = strlen(text);
        char *copy = malloc(n + 1);
        if (copy) {
            memcpy(copy, text, n + 1);
            nsgtk_viewdata(j->title, j->name, copy, n);
        }
        g_free(text);
    } else
        nsgtk_warning("Unable to read the page's source", NULL);
    g_free(j->title);
    g_free(j->name);
    g_free(j);
}

nserror nswpe_viewsource(GtkWindow *parent, struct browser_window *bw)
{
    WebKitWebResource *r = bw ? webkit_web_view_get_main_resource(bw->view) : NULL;
    SourceJob *j;
    const char *u;

    if (!r)
        return NSERROR_BAD_PARAMETER;
    u = nsurl_access(browser_window_access_url(bw));
    j = g_new0(SourceJob, 1);
    j->parent = parent;
    j->title = g_strdup_printf("Source of %s - " NSWPE_NAME, u);
    j->name = g_path_get_basename(u);
    webkit_web_resource_get_data(r, NULL, source_done, j);
    return NSERROR_OK;
}

static void saved(GObject *object, GAsyncResult *result, gpointer data)
{
    GError *err = NULL;
    (void)data;
    if (!webkit_web_view_save_to_file_finish(WEBKIT_WEB_VIEW(object), result, &err)) {
        nsgtk_warning("gtkFileError", err ? err->message : NULL);
        g_clear_error(&err);
    }
}

/* the page as one MHTML file (WebKit's whole-page save) in the folder NetSurf asked for */
nserror nswpe_save_complete(struct browser_window *bw, const char *path)
{
    char *name, *file;
    GFile *f;

    if (!bw)
        return NSERROR_BAD_PARAMETER;
    name = g_strdup_printf("%s.mht", bw->title && *bw->title ? bw->title : "page");
    for (char *p = name; *p; p++)
        if (*p == '/')
            *p = '_';
    file = g_build_filename(path, name, NULL);
    f = g_file_new_for_path(file);
    webkit_web_view_save_to_file(bw->view, f, WEBKIT_SAVE_MODE_MHTML, NULL, saved, NULL);
    g_object_unref(f);
    g_free(file);
    g_free(name);
    return NSERROR_OK;
}

static void text_done(GObject *object, GAsyncResult *result, gpointer data)
{
    char *path = data;
    JSCValue *v = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(object), result, NULL);
    if (v) {
        char *s = jsc_value_to_string(v);
        if (!g_file_set_contents(path, s, -1, NULL))
            nsgtk_warning("gtkFileError", path);
        g_free(s);
        g_object_unref(v);
    } else
        nsgtk_warning("gtkFileError", path);
    g_free(path);
}

/* the page's text, as the browser lays it out (innerText) */
nserror nswpe_save_text(struct browser_window *bw, const char *path)
{
    if (!bw)
        return NSERROR_BAD_PARAMETER;
    webkit_web_view_evaluate_javascript(bw->view, "document.body ? document.body.innerText : ''", -1, NULL, NULL, NULL,
                                        text_done, g_strdup(path));
    return NSERROR_OK;
}

/* ---- printing (N12b6) ----
 * GTK's print operation, which on Gem-X is GEM's (the AES's print dialog, the VDI's printers: gem/gtk/
 * gtkgemx-print.c), draws pages WebKit lays out for print (CSS's print media, its page breaks) on the
 * printable part of the paper -- one at a time, as an image at the printer's resolution up to 300 dpi
 * (webkit_web_view_get_print_page, Gem-X's: WPE has no print operation).  GTK's page signals are
 * synchronous; each answer from the web process is waited for in a loop of its own. */
struct print_job {
    WebKitWebView *view;
    int width, height;                  /* a page, CSS pixels */
    double scale;                       /* image pixels a CSS pixel */
    int pages;
    WebKitImage *image;
    GMainLoop *loop;
};

#define PRINT_CSS_PX_PER_PT (96.0 / 72.0)

static void print_count_done(GObject *view, GAsyncResult *res, gpointer data)
{
    struct print_job *j = data;
    GError *err = NULL;
    j->pages = webkit_web_view_get_print_page_count_finish(WEBKIT_WEB_VIEW(view), res, &err);
    if (err) {
        NSLOG(netsurf, INFO, "print: no page count: %s", err->message);
        g_error_free(err);
    }
    g_main_loop_quit(j->loop);
}

static void print_page_done(GObject *view, GAsyncResult *res, gpointer data)
{
    struct print_job *j = data;
    GError *err = NULL;
    j->image = webkit_web_view_get_print_page_finish(WEBKIT_WEB_VIEW(view), res, &err);
    if (err) {
        NSLOG(netsurf, INFO, "print: no page: %s", err->message);
        g_error_free(err);
    }
    g_main_loop_quit(j->loop);
}

static void print_begin(GtkPrintOperation *op, GtkPrintContext *ctx, gpointer data)
{
    struct print_job *j = data;
    double dpi = gtk_print_context_get_dpi_x(ctx);

    j->width = (int)(gtk_print_context_get_width(ctx) * PRINT_CSS_PX_PER_PT);
    j->height = (int)(gtk_print_context_get_height(ctx) * PRINT_CSS_PX_PER_PT);
    j->scale = (dpi > 300 ? 300 : dpi > 96 ? dpi : 96) / 96.0;
    j->pages = 0;
    if (j->width > 0 && j->height > 0) {
        webkit_web_view_get_print_page_count(j->view, j->width, j->height, NULL, print_count_done, j);
        g_main_loop_run(j->loop);
    }
    printf("NSWPE print %d pages of %dx%d at %.0f dpi\n", j->pages, j->width, j->height, j->scale * 96);
    fflush(stdout);
    gtk_print_operation_set_n_pages(op, j->pages > 0 ? j->pages : 1);
}

static void print_draw(GtkPrintOperation *op, GtkPrintContext *ctx, gint page, gpointer data)
{
    struct print_job *j = data;
    cairo_t *cr = gtk_print_context_get_cairo_context(ctx);
    cairo_surface_t *img;
    GBytes *bytes;
    gsize n;
    const guchar *px;

    (void)op;
    if (j->pages <= 0)
        return;
    j->image = NULL;
    webkit_web_view_get_print_page(j->view, page, j->width, j->height, j->scale, NULL, print_page_done, j);
    g_main_loop_run(j->loop);
    if (!j->image)
        return;
    bytes = webkit_image_as_bytes(j->image);
    px = g_bytes_get_data(bytes, &n);
    /* BGRA, premultiplied: cairo's ARGB32 on a little-endian machine */
    img = cairo_image_surface_create_for_data((unsigned char *)px, CAIRO_FORMAT_ARGB32,
                                              (int)webkit_image_get_width(j->image),
                                              (int)webkit_image_get_height(j->image),
                                              (int)webkit_image_get_stride(j->image));
    cairo_save(cr);
    cairo_scale(cr, 1.0 / (PRINT_CSS_PX_PER_PT * j->scale), 1.0 / (PRINT_CSS_PX_PER_PT * j->scale));
    cairo_set_source_surface(cr, img, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_restore(cr);
    cairo_surface_finish(img);          /* the page drawn before WebKit's image goes */
    cairo_surface_destroy(img);
    g_clear_object(&j->image);
}

nserror nswpe_print(struct browser_window *bw, GtkWindow *parent)
{
    struct print_job j = { 0 };
    GtkPrintOperation *op;
    GtkPrintOperationResult r;
    GError *err = NULL;

    if (!bw)
        return NSERROR_BAD_PARAMETER;
    j.view = g_object_ref(bw->view);
    j.loop = g_main_loop_new(NULL, FALSE);
    op = gtk_print_operation_new();
    gtk_print_operation_set_job_name(op, bw->title && *bw->title ? bw->title : webkit_web_view_get_uri(bw->view));
    gtk_print_operation_set_unit(op, GTK_UNIT_POINTS);
    g_signal_connect(op, "begin-print", G_CALLBACK(print_begin), &j);
    g_signal_connect(op, "draw-page", G_CALLBACK(print_draw), &j);
    r = gtk_print_operation_run(op, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG, parent, &err);
    if (r == GTK_PRINT_OPERATION_RESULT_ERROR) {
        nsgtk_warning("Printing failed", err ? err->message : NULL);
        g_clear_error(&err);
    }
    printf("NSWPE print %s\n", r == GTK_PRINT_OPERATION_RESULT_APPLY ? "done" :
           r == GTK_PRINT_OPERATION_RESULT_CANCEL ? "cancelled" : "failed");
    fflush(stdout);
    g_object_unref(op);
    g_main_loop_unref(j.loop);
    g_object_unref(j.view);
    return r == GTK_PRINT_OPERATION_RESULT_ERROR ? NSERROR_INIT_FAILED : NSERROR_OK;
}
