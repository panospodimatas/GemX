/*
 * NAppGUI's osgui on GemBSD's GTK backend: web views, by NetSurf's engine.
 * OpenTOS's (nappgui/src/osgui/opentos/osweb.c, MIT as NAppGUI's), GemBSD's (N8c):
 * built in place of upstream's src/osgui/gtk/osweb.c, which needs WebKitGTK.
 *
 * File: osweb.c
 *
 * A web view is a custom view (osview) that libnsembed.so.0 -- NetSurf's
 * engine, pkgsrc/netsurf/embed's <netsurf/nsembed.h> -- draws in: the
 * view's OnDraw gives the engine its cairo context (dctx_native), its
 * mouse, wheel and keys go to the page, and the engine asks back for its
 * size, scroll and drawing.  The library is loaded at the first web view
 * (dlopen), so that a program without one never loads it; its timers and
 * fetches run in GLib's loop, every 20 ms while a page is there.  Without
 * libnsembed a web view is a box saying so, and the address it was asked
 * for.  The clipboard is GTK's, GEM's scrap folder on GemBSD (gem/gtk).
 * With NAPPGUI_TRACE in the environment: "NAPPGUI: web
 * view shown <address> "<title>"" each time a page is there, for gate nap0.
 *
 * libnsembed is GPL-2.0 (NetSurf's own licence): a program that shows a
 * web view runs it, and is GPL-2.0 as a whole while it does.
 */

#include <osgui/osweb.h>
#include <osgui/osweb.inl>
#include <osgui/osview.h>
#include <osgui/osgui.inl>
#include <draw2d/dctxh.h>
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <gtk/gtk.h>
#include <cairo.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nsembed_nap.h"

typedef struct _osweb_page_t OSWebPage;

struct _osweb_page_t
{
    OSView *view;
    nsembed *ns;
    char *url;                          /* the address asked for (shown when there is no engine) */
    Listener *OnFocus;
    OSWebPage *next;
    bool_t due;                         /* to be drawn again */
    int width, height;                  /* the page's whole size */
};

static const struct nsembed_api *i_API;
static bool_t i_TRIED;
static bool_t i_TRACE;
static OSWebPage *i_PAGES;
static guint i_TIMER;
static const char_t *i_NO_WEB = "No web view: libnsembed.so.0 not loaded";

#define i_LINE 40

/*---------------------------------------------------------------------------*/

/* libnsembed, loaded and started once: its calls, or NULL */
static const struct nsembed_api *i_engine(void)
{
    if (i_TRIED == FALSE)
    {
        void *lib = dlopen("libnsembed.so.0", RTLD_NOW);
        i_TRIED = TRUE;
        i_TRACE = getenv("NAPPGUI_TRACE") != NULL;
        if (lib != NULL)
        {
            const struct nsembed_api *(*get)(void) = (const struct nsembed_api *(*)(void))dlsym(lib, "nsembed_api");
            const struct nsembed_api *api = get != NULL ? get() : NULL;
            if (api != NULL && api->version == NSEMBED_VERSION && api->init(NULL, NULL) == 0)
                i_API = api;
        }
        if (i_TRACE == TRUE)
        {
            printf("NAPPGUI: web views by %s\n", i_API != NULL ? "libnsembed" : "nothing (no libnsembed)");
            if (lib == NULL)
                printf("NAPPGUI: %s\n", dlerror());
            fflush(stdout);
        }
    }
    return i_API;
}

/*---------------------------------------------------------------------------*/

/* ---- what the engine asks of the view (struct nsembed_host) ---- */

static void i_redraw(void *data, int x0, int y0, int x1, int y1)
{
    unref(x0), unref(y0), unref(x1), unref(y1);
    ((OSWebPage *)data)->due = TRUE;    /* at the timer's next round: a view draws whole */
}

static void i_extent(void *data, int width, int height)
{
    OSWebPage *page = data;
    page->width = width;
    page->height = height;
    osview_content_size(page->view, (real32_t)width, (real32_t)height, i_LINE, i_LINE);
    page->due = TRUE;
}

static void i_get_scroll(void *data, int *x, int *y)
{
    real32_t sx = 0, sy = 0;
    osview_scroll_get(((OSWebPage *)data)->view, &sx, &sy);
    *x = (int)sx;
    *y = (int)sy;
}

static void i_set_scroll(void *data, int x, int y)
{
    OSWebPage *page = data;
    osview_scroll(page->view, (real32_t)x, (real32_t)y);
    page->due = TRUE;
}

static void i_get_size(void *data, int *width, int *height)
{
    OSWebPage *page = data;
    real32_t w = 0, h = 0, bw = 0, bh = 0;
    osview_size(page->view, &w, &h);
    osview_scroller_size(page->view, &bw, &bh);
    *width = (int)(w - bw - 2);
    *height = (int)(h - bh - 2);
    if (*width < 0)
        *width = 0;
    if (*height < 0)
        *height = 0;
}

static void i_busy(void *data, int busy)
{
    OSWebPage *page = data;
    if (busy == 0 && i_TRACE == TRUE && i_API != NULL)
    {
        printf("NAPPGUI: web view shown %s \"%s\"\n", i_API->get_url(page->ns), i_API->get_title(page->ns));
        fflush(stdout);
    }
}

/* the clipboard: GTK's, which on GemBSD is GEM's scrap folder (gem/gtk, N7f) */
static char *i_clip_get(void *data, size_t *len)
{
    gchar *text = gtk_clipboard_wait_for_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
    char *copy = NULL;
    unref(data);
    *len = 0;
    if (text != NULL)
    {
        *len = strlen(text);
        copy = malloc(*len + 1);
        if (copy != NULL)
            memcpy(copy, text, *len + 1);
        else
            *len = 0;
        g_free(text);
    }
    return copy;
}

static void i_clip_put(void *data, const char *text, size_t len)
{
    unref(data);
    gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), text, (gint)len);
}

/*---------------------------------------------------------------------------*/

/* ---- the view's events ---- */

static void i_OnDraw(OSWebPage *page, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    cairo_t *cr = (cairo_t *)dctx_native(p->ctx);
    if (cr == NULL)
        return;
    if (page->ns != NULL)
    {
        i_API->draw(page->ns, cr, (int)p->x, (int)p->y, (int)(p->x + p->width + 1), (int)(p->y + p->height + 1));
    }
    else
    {
        /* no engine: a word, and the address asked for */
        cairo_text_extents_t te;
        cairo_set_source_rgb(cr, 0.3, 0.3, 0.3);
        cairo_set_font_size(cr, 13);
        cairo_text_extents(cr, i_NO_WEB, &te);
        cairo_move_to(cr, p->x + (p->width - te.width) / 2, p->y + p->height / 2);
        cairo_show_text(cr, i_NO_WEB);
        if (page->url != NULL)
        {
            cairo_text_extents(cr, page->url, &te);
            cairo_move_to(cr, p->x + (p->width - te.width) / 2, p->y + p->height / 2 + 20);
            cairo_show_text(cr, page->url);
        }
    }
}

static void i_OnDown(OSWebPage *page, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    if (page->ns != NULL)
    {
        i_API->focus(page->ns, 1);
        i_API->mouse(page->ns, NSEMBED_MOUSE_DOWN, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
    }
}

static void i_OnUp(OSWebPage *page, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    if (page->ns != NULL)
        i_API->mouse(page->ns, NSEMBED_MOUSE_UP, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
}

static void i_OnMoved(OSWebPage *page, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    if (page->ns != NULL)
        i_API->mouse(page->ns, NSEMBED_MOUSE_MOVE, 0, (int)p->x, (int)p->y);
}

static void i_OnDrag(OSWebPage *page, Event *e)
{
    const EvMouse *p = event_params(e, EvMouse);
    if (page->ns != NULL)
        i_API->mouse(page->ns, NSEMBED_MOUSE_MOVE, nsembed_nap_buttons(p->button, p->modifiers), (int)p->x, (int)p->y);
}

static void i_scroll_by(OSWebPage *page, int dx, int dy)
{
    int x, y, w, h;
    i_get_scroll(page, &x, &y);
    i_get_size(page, &w, &h);
    x += dx;
    y += dy;
    if (x > page->width - w)
        x = page->width - w;
    if (y > page->height - h)
        y = page->height - h;
    i_set_scroll(page, x < 0 ? 0 : x, y < 0 ? 0 : y);
}

static void i_OnWheel(OSWebPage *page, Event *e)
{
    const EvWheel *p = event_params(e, EvWheel);
    i_scroll_by(page, 0, p->dy > 0 ? -3 * i_LINE : 3 * i_LINE);
}

static void i_OnKeyDown(OSWebPage *page, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    uint32_t k = nsembed_nap_key(p->key, p->modifiers, p->ch);
    int w, h;
    if (page->ns == NULL || (k != 0 && i_API->key(page->ns, k) != 0))
        return;
    i_get_size(page, &w, &h);
    switch (p->key)
    {
    case ekKEY_UP:
        i_scroll_by(page, 0, -i_LINE);
        break;
    case ekKEY_DOWN:
        i_scroll_by(page, 0, i_LINE);
        break;
    case ekKEY_PAGEUP:
        i_scroll_by(page, 0, -(h - i_LINE));
        break;
    case ekKEY_PAGEDOWN:
    case ekKEY_SPACE:
        i_scroll_by(page, 0, h - i_LINE);
        break;
    case ekKEY_HOME:
        i_set_scroll(page, 0, 0);
        break;
    case ekKEY_END:
        i_scroll_by(page, 0, page->height);
        break;
    default:
        break;
    }
}

static void i_OnFocus(OSWebPage *page, Event *e)
{
    bool_t focus = *event_params(e, bool_t);
    if (page->ns != NULL)
        i_API->focus(page->ns, focus == TRUE ? 1 : 0);
    if (page->OnFocus != NULL)
        listener_event(page->OnFocus, ekGUI_EVENT_FOCUS, (OSWeb *)page->view, &focus, NULL, OSWeb, bool_t, void);
}

/*---------------------------------------------------------------------------*/

/* NetSurf's timers and fetches, and the pages it asked to draw again: every 20 ms while there is a page */
static gboolean i_run(gpointer data)
{
    OSWebPage *page;
    unref(data);
    if (i_PAGES == NULL)
    {
        i_TIMER = 0;
        return G_SOURCE_REMOVE;
    }
    if (i_API != NULL)
        i_API->poll();
    for (page = i_PAGES; page != NULL; page = page->next)
    {
        if (page->due == TRUE)
        {
            page->due = FALSE;
            osview_set_need_display(page->view);
        }
    }
    return G_SOURCE_CONTINUE;
}

/*---------------------------------------------------------------------------*/

/* the view gone (osview_destroy, or its panel's end, which ends it as a custom view): its page's end -- OpenTOS
 * kept the page in its osview; GemBSD's ends with the view's widget (GTK's "destroy") */
static void i_destroyed(GtkWidget *widget, OSWebPage *page)
{
    OSWebPage **p;
    unref(widget);
    for (p = &i_PAGES; *p != NULL; p = &(*p)->next)
    {
        if (*p == page)
        {
            *p = page->next;
            break;
        }
    }
    if (page->ns != NULL)
        i_API->destroy(page->ns);
    listener_destroy(&page->OnFocus);
    free(page->url);
    heap_delete(&page, OSWebPage);
}

/*---------------------------------------------------------------------------*/

/* the page of a web view (GemBSD: found in the list) */
static OSWebPage *i_page(const OSWeb *web)
{
    OSWebPage *page;
    for (page = i_PAGES; page != NULL; page = page->next)
        if (page->view == (const OSView *)web)
            return page;
    cassert_msg(FALSE, "osweb: no page");
    return NULL;
}

/*---------------------------------------------------------------------------*/

OSWeb *osweb_create(const uint32_t flags)
{
    OSView *view = osview_create(ekVIEW_HSCROLL | ekVIEW_VSCROLL | ekVIEW_BORDER);
    OSWebPage *page = heap_new0(OSWebPage);
    const struct nsembed_api *api = i_engine();
    unref(flags);
    page->view = view;
    osview_OnDraw(view, listener(page, i_OnDraw, OSWebPage));
    osview_OnDown(view, listener(page, i_OnDown, OSWebPage));
    osview_OnUp(view, listener(page, i_OnUp, OSWebPage));
    osview_OnMoved(view, listener(page, i_OnMoved, OSWebPage));
    osview_OnDrag(view, listener(page, i_OnDrag, OSWebPage));
    osview_OnWheel(view, listener(page, i_OnWheel, OSWebPage));
    osview_OnKeyDown(view, listener(page, i_OnKeyDown, OSWebPage));
    osview_OnFocus(view, listener(page, i_OnFocus, OSWebPage));
    if (api != NULL)
    {
        struct nsembed_host host;
        memset(&host, 0, sizeof(host));
        host.data = page;
        host.redraw = i_redraw;
        host.extent = i_extent;
        host.get_scroll = i_get_scroll;
        host.set_scroll = i_set_scroll;
        host.get_size = i_get_size;
        host.busy = i_busy;
        host.clip_get = i_clip_get;
        host.clip_put = i_clip_put;
        page->ns = api->create(&host, NULL);
    }
    page->next = i_PAGES;
    i_PAGES = page;
    g_signal_connect(GTK_WIDGET(osview_get_native_view(view)), "destroy", G_CALLBACK(i_destroyed), page);
    if (i_TIMER == 0)
        i_TIMER = g_timeout_add(20, i_run, NULL);
    return (OSWeb *)view;
}

/*---------------------------------------------------------------------------*/

void osweb_destroy(OSWeb **view)
{
    cassert_no_null(view);
    cassert_no_null(*view);
    osview_destroy((OSView **)view);    /* its page with it (i_destroyed) */
}

/*---------------------------------------------------------------------------*/

void osweb_OnFocus(OSWeb *view, Listener *listener)
{
    OSWebPage *page = i_page(view);
    listener_update(&page->OnFocus, listener);
}

/*---------------------------------------------------------------------------*/

void osweb_command(OSWeb *view, const gui_web_t cmd, const void *param, void *result)
{
    OSWebPage *page = i_page(view);
    unref(result);
    switch (cmd)
    {
    case ekGUI_WEB_NAVIGATE:
        free(page->url);
        page->url = param != NULL ? strdup((const char *)param) : NULL;
        if (page->ns != NULL && param != NULL)
            i_API->navigate(page->ns, (const char *)param);
        page->due = TRUE;
        osview_set_need_display(page->view);
        break;

    case ekGUI_WEB_BACK:
        if (page->ns != NULL)
            i_API->back(page->ns);
        break;

    case ekGUI_WEB_FORWARD:
        if (page->ns != NULL)
            i_API->forward(page->ns);
        break;

    default:
        cassert_default(cmd);
    }
}

/*---------------------------------------------------------------------------*/

void osweb_scroller_visible(OSWeb *view, const bool_t horizontal, const bool_t vertical)
{
    osview_scroller_visible((OSView *)view, horizontal, vertical);
}

/*---------------------------------------------------------------------------*/

void osweb_set_need_display(OSWeb *view)
{
    osview_set_need_display((OSView *)view);
}

/*---------------------------------------------------------------------------*/

void osweb_clipboard(OSWeb *view, const clipboard_t clipboard)
{
    OSWebPage *page = i_page(view);
    if (page->ns == NULL)
        return;
    switch (clipboard)
    {
    case ekCLIPBOARD_COPY:
        i_API->key(page->ns, NSEMBED_KEY_COPY);
        break;
    case ekCLIPBOARD_CUT:
        i_API->key(page->ns, NSEMBED_KEY_CUT);
        break;
    case ekCLIPBOARD_PASTE:
        i_API->key(page->ns, NSEMBED_KEY_PASTE);
        break;
    default:
        break;
    }
}

/*---------------------------------------------------------------------------*/

void osweb_attach(OSWeb *view, OSPanel *panel)
{
    osview_attach((OSView *)view, panel);
}

/*---------------------------------------------------------------------------*/

void osweb_detach(OSWeb *view, OSPanel *panel)
{
    osview_detach((OSView *)view, panel);
}

/*---------------------------------------------------------------------------*/

void osweb_visible(OSWeb *view, const bool_t visible)
{
    osview_visible((OSView *)view, visible);
}

/*---------------------------------------------------------------------------*/

void osweb_enabled(OSWeb *view, const bool_t enabled)
{
    osview_enabled((OSView *)view, enabled);
}

/*---------------------------------------------------------------------------*/

void osweb_size(const OSWeb *view, real32_t *width, real32_t *height)
{
    osview_size((const OSView *)view, width, height);
}

/*---------------------------------------------------------------------------*/

void osweb_origin(const OSWeb *view, real32_t *x, real32_t *y)
{
    osview_origin((const OSView *)view, x, y);
}

/*---------------------------------------------------------------------------*/

void osweb_frame(OSWeb *view, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    OSWebPage *page = i_page(view);
    osview_frame((OSView *)view, x, y, width, height);
    if (page->ns != NULL)
        i_API->resized(page->ns);
}

/*---------------------------------------------------------------------------*/

/* upstream's GTK backend asks these of a web view (of a control whose type is a web view's; this one's is a
 * custom view's): its widget that takes the focus, a capture -- a view's own (osview) */
GtkWidget *_osweb_focus_widget(OSWeb *view)
{
    return GTK_WIDGET(osview_get_native_view((OSView *)view));
}

void _osweb_set_capture(OSWeb *view, OSControl *control)
{
    unref(view);
    unref(control);
}

void _osweb_release_capture(OSWeb *view)
{
    unref(view);
}
