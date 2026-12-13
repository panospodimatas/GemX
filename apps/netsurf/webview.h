/*
 * webview.h - NETSURF.PRG's page: NetSurf's engine (libnsembed, nsembed.h) drawn in an AESXCL paint box
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * A web view on AESXCL's components: a TPaintBox the engine draws
 * in with cairo (over the paint's own pixels), scrolled by its window's own sliders (two TScrollBars beside it
 * where the AES's windows have none), the paint box's
 * mouse and keys given to the page, and the engine's news (its title, address, status line, fetching) given to
 * the program's calls.  The program's TTimer calls webview_tick often (every 20 ms): the engine's timers and
 * fetches run there and the page is drawn again when the engine asked.  The mouse moving over the page with no
 * button held (AESXCL's OnMouseOver) is told to it (links' pointer and status line), and so is its leaving; the
 * wheel scrolls it.
 */
#ifndef NETSURF_WEBVIEW_H
#define NETSURF_WEBVIEW_H

#include <aesxcl.h>
#include <netsurf/nsembed.h>

typedef struct WebView WebView;

/* what the page tells the program; each may be NULL */
struct webview_host {
    void *data;
    void (*title)(void *data, const char *title);
    void (*url)(void *data, const char *url);
    void (*status)(void *data, const char *text);
    void (*busy)(void *data, int busy);
};

/* the page in parent at left, top, width x height (its scroll bars within, if it has its own; one page a window: the window's sliders are its), anchored on all four sides; its
 * engine started on it (nsembed_init done first; no engine: the box white, webview_ns NULL) */
WebView *webview_create(AxControl *parent, int left, int top, int width, int height,
                        const struct webview_host *host);
void webview_destroy(WebView *wv);
nsembed *webview_ns(const WebView *wv);
AxControl *webview_control(const WebView *wv);      /* the paint box (the focus's) */
void webview_tick(WebView *wv);                     /* the engine's turn: often, from a timer */
void webview_resized(WebView *wv);                  /* its form was sized again */
void webview_focus(WebView *wv);                    /* the keys to the page */

/* scrap.c: GEM's side -- the scrap (SCRAP.TXT) and the mouse's pointer */
char *ns_clip_get(void *data, size_t *len);
void ns_clip_put(void *data, const char *text, size_t len);
void ns_gem_pointer(enum nsembed_pointer shape);

#endif
