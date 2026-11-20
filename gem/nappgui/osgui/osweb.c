/*
 * NAppGUI's osgui on GEM: web views, by NetSurf's engine.
 * A port from the bare-metal edition, MIT (as NAppGUI's); its NetSurf backend.
 * GemX: the engine is libnsembed.so.0 (recipes/netsurf/embed), the scrap's
 * paths Linux's -- in place of the NetBSD edition's GTK web view (recipes/nappgui/osweb.c).
 *
 * File: osweb.c
 *
 * A web view is a custom view (osview.c) that NETSURF.SLB -- NetSurf's
 * engine, netsurf/netsurf/frontends/gemx/nsembed.h -- draws in: the
 * view's OnDraw gives the engine its cairo context, its mouse, wheel and
 * keys go to the page, and the engine asks back for its size, scroll
 * and drawing.  The library is loaded at the first web view (dlopen),
 * so that a program without one never loads it; its timers and fetches
 * run in osgui's loop (_osweb_run, each round of evnt_multi).  Without
 * NETSURF.SLB a web view is a framed box saying so, and the address it
 * was asked for, as before.  The view being a view, its focus, scroll
 * bars and tab stops are a view's; osview_destroy ends its page.  With
 * NAPPGUI_TRACE in the environment: "NAPPGUI: web view shown <address>
 * "<title>"" each time a page is there, for a gate (tests/qemu/ns64.py).
 *
 * NETSURF.SLB is GPL-2.0 (NetSurf's own licence): a program that shows a
 * web view runs it, and is GPL-2.0 as a whole while it does.
 */

#include "oscontrol_gemx.inl"
#include "osglobals_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "osgui_gemx.inl"
#include "../osweb.h"
#include "../osweb.inl"
#include "../osview.h"
#include "../osgui.inl"
#include <draw2d/dctxh.h>
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <cairo.h>
#include <aes.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nsembed_nap.h"

/* osview.c's: what a web view keeps in its view */
void _osview_set_web(OSView *view, void *web, void (*end)(void *web));
void *_osview_web(const OSView *view);

typedef struct _osweb_page_t OSWebPage;

struct _osweb_page_t
{
    OSView *view;
    nsembed *ns;
    char_t *url;                        /* the address asked for (shown when there is no engine) */
    Listener *OnFocus;
    OSWebPage *next;
    bool_t due;                         /* to be drawn again */
    int width, height;                  /* the page's whole size */
};

static const struct nsembed_api *i_API;
static bool_t i_TRIED;
static bool_t i_TRACE;
static OSWebPage *i_PAGES;
static const char_t *i_NO_WEB = "No web view: libnsembed.so.0 not loaded";

#define i_LINE 40

/*---------------------------------------------------------------------------*/

/* NETSURF.SLB, loaded and started once: its calls, or NULL */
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
    ((OSWebPage *)data)->due = TRUE;    /* at the loop's next round: a view draws whole */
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

/* the scrap: GEM's SCRAP.TXT, as NappAES's edit fields have it */
static int i_scrap(char *path, size_t size)
{
    char dir[128];
    size_t n;
    dir[0] = '\0';
    if (scrp_read(dir) == 0 || dir[0] == '\0')
        return 0;
    n = strlen(dir);
    if (n + 12 >= size)
        return 0;
    memcpy(path, dir, n);
    if (path[n - 1] != '\\' && path[n - 1] != '/')
        path[n++] = '/';                /* GemX: the scrap folder a Linux path */
    memcpy(path + n, "SCRAP.TXT", 10);
    return 1;
}

static char *i_clip_get(void *data, size_t *len)
{
    char path[160];
    char *text = NULL;
    FILE *f;
    long n;
    unref(data);
    *len = 0;
    if (!i_scrap(path, sizeof(path)) || (f = fopen(path, "rb")) == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0)
    {
        text = malloc((size_t)n + 1);
        if (text != NULL)
        {
            *len = fread(text, 1, (size_t)n, f);
            text[*len] = '\0';
        }
    }
    fclose(f);
    return text;
}

static void i_clip_put(void *data, const char *text, size_t len)
{
    char path[160];
    FILE *f;
    unref(data);
    if (i_scrap(path, sizeof(path)) && (f = fopen(path, "wb")) != NULL)
    {
        fwrite(text, 1, len, f);
        fclose(f);
    }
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

/* the view's end: its page's */
static void i_end(void *data)
{
    OSWebPage *page = data, **p;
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
    _oscontrol_free_str(&page->url);
    heap_delete(&page, OSWebPage);
}

/*---------------------------------------------------------------------------*/

void _osweb_run(void)
{
    OSWebPage *page;
    if (i_API == NULL)
        return;
    i_API->poll();
    for (page = i_PAGES; page != NULL; page = page->next)
    {
        if (page->due == TRUE)
        {
            page->due = FALSE;
            osview_set_need_display(page->view);
        }
    }
}

/*---------------------------------------------------------------------------*/

static OSWebPage *i_page(const OSWeb *web)
{
    return (OSWebPage *)_osview_web((const OSView *)web);
}

/*---------------------------------------------------------------------------*/

OSWeb *osweb_create(const uint32_t flags)
{
    OSView *view = osview_create(ekVIEW_HSCROLL | ekVIEW_VSCROLL | ekVIEW_BORDER);
    OSWebPage *page = heap_new0(OSWebPage);
    const struct nsembed_api *api = i_engine();
    unref(flags);
    page->view = view;
    _osview_set_web(view, page, i_end);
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
    return (OSWeb *)view;
}

/*---------------------------------------------------------------------------*/

void osweb_destroy(OSWeb **view)
{
    cassert_no_null(view);
    cassert_no_null(*view);
    osview_destroy((OSView **)view);    /* its page with it (i_end) */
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
        _oscontrol_free_str(&page->url);
        if (param != NULL)
            page->url = _oscontrol_dup_str((const char_t *)param);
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
