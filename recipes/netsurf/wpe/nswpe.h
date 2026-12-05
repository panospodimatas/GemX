/* nswpe.h - NetsurfWPE: NetSurf's GTK 3 front end with WPE WebKit as its engine (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NetSurf's front end talks to its engine through NetSurf's browser window interface
 * (netsurf/browser_window.h, desktop/browser_history.h, desktop/search.h, netsurf/keypress.h).  NetsurfWPE
 * keeps the front end and NetSurf's core (libnetsurf.so.0: the hotlist, global history, options, messages,
 * treeviews, about: pages, the same files as NetSurf) and gives that interface WebKit underneath: these
 * files define the browser_window_* calls (and the local history and download context ones), and the
 * program's definitions are the ones the front end and the core's hotlist, history and page info reach --
 * ELF's usual rule, the program's symbols before a library's (libnetsurf's own calls go through its PLT).
 *
 *   browser.c   a browser window: a WebKitWebView on the program's WPE display (gem/wpe/wpe-display-gtk.c),
 *               drawn into the front end's layout, WebKit's signals as the front end's window calls;
 *   dialogs.c   WebKit's requests as GTK dialogs: alert, confirm, prompt, files, logins, <select> menus;
 *   download.c  WebKit's downloads through the front end's downloads window;
 *   history.c   the local history window: the page's back and forward list;
 *   scheme.c    netsurf: pages -- NetSurf's own (welcome, credits, licence) for its about: ones.
 *
 * The front end's few calls that need the engine's contents (view source, save, print) are patched to
 * call these (recipes/netsurf's patches, under NETSURF_WPE).
 */
#ifndef NETSURF_WPE_NSWPE_H
#define NETSURF_WPE_NSWPE_H

#include <stdbool.h>
#include <gtk/gtk.h>
#include <wpe/webkit.h>
#include "utils/errors.h"

struct browser_window;
struct gui_window;

#define NSWPE_NAME "NetsurfWPE"

/* browser.c */
WebKitWebView *nswpe_view(struct browser_window *bw);
struct gui_window *nswpe_gui_window(struct browser_window *bw);
struct browser_window *nswpe_for_view(WebKitWebView *view);
GtkWindow *nswpe_gtk_window(struct browser_window *bw);
WebKitNetworkSession *nswpe_session(void);
const char *nswpe_internal_uri(const char *uri, char **mapped);

/* the front end's engine calls (toolbar.c, viewsource.c) */
nserror nswpe_viewsource(GtkWindow *parent, struct browser_window *bw);
nserror nswpe_save_complete(struct browser_window *bw, const char *path);
nserror nswpe_save_text(struct browser_window *bw, const char *path);
nserror nswpe_print(struct browser_window *bw, GtkWindow *parent);

/* dialogs.c */
void nswpe_dialogs_connect(WebKitWebView *view);

/* download.c */
void nswpe_downloads_init(WebKitNetworkSession *session);

/* scheme.c */
void nswpe_scheme_init(WebKitWebContext *context);

#endif
