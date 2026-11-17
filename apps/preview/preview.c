/*
 * preview.c - PREVIEW.PRG, Gem-X's viewer of PDF documents and pictures (X11f1; D23)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *     PREVIEW [file ...]
 *
 * One window: the page or the picture in a view that scrolls, above it the page and its count, the zoom, and
 * the buttons to turn pages.  PDF documents through Poppler (poppler-glib: each page drawn by Cairo at the
 * zoom's size, its text crisp at any size); pictures through gdk-pixbuf (PNG, JPEG, GIF, BMP, ICO, TIFF, SVG by
 * librsvg's loader -- which reads nothing outside the file).  A document opens fitted to the window's width (a
 * picture fitted into it, never made bigger than it is).  The first file named on the command line (the
 * Desktop's document) is opened; File > Open opens another.
 *
 * The menus (GEM's bar, under the program's name):
 *   File: Open... ^O, Quit ^Q
 *   View: Zoom in ^+, Zoom out ^-, Actual size ^0, Fit ^9
 *   Go: Next page (Page Down), Previous page (Page Up), First page (Home), Last page (End)
 *
 * Its words are NAppGUI's resources (res/res_preview: English, the default, and el), in the person's language.
 * With NAPPGUI_TRACE in the environment (the gates') it says on its standard output what it did ("PREVIEW: ...").
 */
#include <nappgui.h>
#include <osapp/osmain.h>
#include <cairo.h>
#include <ctype.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <poppler.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res_preview.h"

#define TAG0 1000
#define MARGIN 12.f
#define ZOOM_MIN 0.1
#define ZOOM_MAX 8.0

typedef struct _app_t {
    Window *window;
    Menu *menu;
    View *view;
    Label *page_label, *zoom_label;
    PopplerDocument *doc;               /* a PDF's, or NULL */
    GdkPixbuf *pic;                     /* a picture's, or NULL */
    int page, pages;
    double zoom;                        /* 1: the page's points (a picture's pixels) one to one */
    bool_t fit;                         /* the zoom follows the window's size */
    Image *shown;                       /* the page or picture at the zoom, drawn */
    char path[1024];
    bool_t trace, args_due;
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
    printf("PREVIEW: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

static void i_OnButton(Window *window, Event *e)
{
    Button *b = event_sender(e, Button);
    window_stop_modal(window, button_get_tag(b));
}

static void i_message(App *app, const char *text)
{
    Window *w = window_create(ekWINDOW_TITLE | ekWINDOW_ESC);
    Panel *p = panel_create();
    Layout *main = layout_create(1, 2), *row = layout_create(2, 1);
    Label *l = label_create();
    Button *ok = button_push();
    V2Df o = window_get_origin(app->window);
    S2Df ps = window_get_size(app->window);
    button_text(ok, TXT_OK);
    button_tag(ok, TAG0);
    button_OnClick(ok, listener(w, i_OnButton, Window));
    layout_button(row, ok, 1, 0);
    layout_hexpand(row, 0);
    label_text(l, text);
    label_multiline(l, TRUE);
    layout_label(main, l, 0, 0);
    layout_layout(main, row, 0, 1);
    layout_vmargin(main, 0, 14);
    layout_hsize(main, 0, 340);
    layout_margin(main, 14);
    panel_layout(p, main);
    window_panel(w, p);
    window_defbutton(w, ok);
    window_title(w, gui_text(TXT_PREVIEW));
    window_origin(w, v2df(o.x + ps.width / 5, o.y + ps.height / 5));
    window_modal(w, app->window);
    window_hide(w);
    window_destroy(&w);
}

/* ---- the page or the picture at the zoom ---- */

/* the shown thing's size at zoom 1: a page's points, a picture's pixels */
static void i_natural(App *app, double *w, double *h)
{
    *w = *h = 0;
    if (app->doc) {
        PopplerPage *p = poppler_document_get_page(app->doc, app->page);
        if (p) {
            poppler_page_get_size(p, w, h);
            g_object_unref(p);
        }
    } else if (app->pic) {
        *w = gdk_pixbuf_get_width(app->pic);
        *h = gdk_pixbuf_get_height(app->pic);
    }
}

static void i_fit_zoom(App *app)
{
    double w, h;
    S2Df size;
    view_get_size(app->view, &size);
    i_natural(app, &w, &h);
    if (w <= 0 || h <= 0 || size.width < 40)
        return;
    double zw = (size.width - 2 * MARGIN - 16) / w, zh = (size.height - 2 * MARGIN) / h;
    /* a document to the window's width; a picture into the window, never bigger than it is */
    app->zoom = app->doc ? zw : (zw < zh ? zw : zh);
    if (app->pic && app->zoom > 1)
        app->zoom = 1;
    if (app->zoom < ZOOM_MIN)
        app->zoom = ZOOM_MIN;
}

/* Cairo's ARGB32 (premultiplied, B G R A in memory) as NAppGUI's RGBA32 */
static Image *i_from_cairo(cairo_surface_t *s)
{
    int w = cairo_image_surface_get_width(s), h = cairo_image_surface_get_height(s);
    int stride = cairo_image_surface_get_stride(s);
    const unsigned char *src = cairo_image_surface_get_data(s);
    unsigned char *px = malloc((size_t)w * (size_t)h * 4);
    if (!px)
        return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const unsigned char *p = src + y * stride + x * 4;
            unsigned char *q = px + ((size_t)y * w + x) * 4;
            unsigned a = p[3];
            q[0] = a ? (unsigned char)(p[2] * 255 / a) : 0;
            q[1] = a ? (unsigned char)(p[1] * 255 / a) : 0;
            q[2] = a ? (unsigned char)(p[0] * 255 / a) : 0;
            q[3] = (unsigned char)a;
        }
    Image *img = image_from_pixels((uint32_t)w, (uint32_t)h, ekRGBA32, px, NULL, 0);
    free(px);
    return img;
}

static void i_render(App *app)
{
    double w, h;
    char text[64];
    if (app->shown)
        image_destroy(&app->shown);
    if (app->fit)
        i_fit_zoom(app);
    i_natural(app, &w, &h);
    if (w > 0 && h > 0) {
        int pw = (int)(w * app->zoom + 0.5), ph = (int)(h * app->zoom + 0.5);
        if (pw < 1)
            pw = 1;
        if (ph < 1)
            ph = 1;
        if (app->doc) {
            PopplerPage *p = poppler_document_get_page(app->doc, app->page);
            cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
            cairo_t *cr = cairo_create(s);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_paint(cr);
            cairo_scale(cr, app->zoom, app->zoom);
            if (p) {
                poppler_page_render(p, cr);
                g_object_unref(p);
            }
            cairo_destroy(cr);
            cairo_surface_flush(s);
            app->shown = i_from_cairo(s);
            cairo_surface_destroy(s);
        } else {
            GdkPixbuf *sc = gdk_pixbuf_scale_simple(app->pic, pw, ph, GDK_INTERP_BILINEAR);
            GdkPixbuf *rgba = sc && !gdk_pixbuf_get_has_alpha(sc) ? gdk_pixbuf_add_alpha(sc, FALSE, 0, 0, 0) : NULL;
            GdkPixbuf *use = rgba ? rgba : sc;
            if (use) {
                int stride = gdk_pixbuf_get_rowstride(use);
                const guchar *src = gdk_pixbuf_get_pixels(use);
                unsigned char *px = malloc((size_t)pw * (size_t)ph * 4);
                if (px) {
                    for (int y = 0; y < ph; y++)
                        memcpy(px + (size_t)y * pw * 4, src + y * stride, (size_t)pw * 4);
                    app->shown = image_from_pixels((uint32_t)pw, (uint32_t)ph, ekRGBA32, px, NULL, 0);
                    free(px);
                }
            }
            if (rgba)
                g_object_unref(rgba);
            if (sc)
                g_object_unref(sc);
        }
        view_content_size(app->view, s2df((real32_t)pw + 2 * MARGIN, (real32_t)ph + 2 * MARGIN), s2df(20, 20));
    }
    if (app->doc)
        snprintf(text, sizeof(text), gui_text(TXT_PAGE_OF), app->page + 1, app->pages);
    else
        text[0] = 0;
    label_text(app->page_label, text);
    snprintf(text, sizeof(text), "%d%%", (int)(app->zoom * 100 + 0.5));     /* (no words: the same in every language) */
    label_text(app->zoom_label, text);
    view_update(app->view);
}

/* ---- opening ---- */

static void i_close(App *app)
{
    if (app->doc)
        g_object_unref(app->doc);
    if (app->pic)
        g_object_unref(app->pic);
    app->doc = NULL;
    app->pic = NULL;
    app->page = app->pages = 0;
}

static void i_title(App *app)
{
    char t[1100];
    const char *b = strrchr(app->path, '/');
    if (app->path[0])
        snprintf(t, sizeof(t), gui_text(TXT_TITLE), b ? b + 1 : app->path);
    else
        snprintf(t, sizeof(t), "%s", gui_text(TXT_PREVIEW));
    window_title(app->window, t);
}

static void i_open(App *app, const char *path)
{
    GError *err = NULL;
    char text[1400];
    const char *dot = strrchr(path, '.');
    i_close(app);
    snprintf(app->path, sizeof(app->path), "%s", path);
    if (dot && !strcasecmp(dot, ".pdf")) {
        char *uri = g_filename_to_uri(path, NULL, &err);
        app->doc = uri ? poppler_document_new_from_file(uri, NULL, &err) : NULL;
        g_free(uri);
        if (app->doc)
            app->pages = poppler_document_get_n_pages(app->doc);
    } else {
        app->pic = gdk_pixbuf_new_from_file(path, &err);
        if (app->pic) {                 /* (a camera's turn, EXIF's) */
            GdkPixbuf *o = gdk_pixbuf_apply_embedded_orientation(app->pic);
            if (o) {
                g_object_unref(app->pic);
                app->pic = o;
            }
        }
    }
    if (!app->doc && !app->pic) {
        if (err && err->domain == POPPLER_ERROR && err->code == POPPLER_ERROR_ENCRYPTED)
            snprintf(text, sizeof(text), gui_text(TXT_LOCKED), path);
        else
            snprintf(text, sizeof(text), gui_text(TXT_NOT_READ), path, err ? err->message : "?");
        i_trace(app, "not opened %s: %s", path, err ? err->message : "?");
        if (err)
            g_error_free(err);
        app->path[0] = 0;
        i_title(app);
        i_render(app);
        i_message(app, text);
        return;
    }
    if (err)
        g_error_free(err);
    app->fit = TRUE;
    i_title(app);
    i_render(app);
    if (app->doc) {
        double w, h;
        i_natural(app, &w, &h);
        i_trace(app, "opened %s: a PDF of %d pages, %.0fx%.0f points, zoom %d%%", path, app->pages, w, h,
                (int)(app->zoom * 100 + 0.5));
    } else {
        i_trace(app, "opened %s: a picture of %dx%d, zoom %d%%", path, gdk_pixbuf_get_width(app->pic),
                gdk_pixbuf_get_height(app->pic), (int)(app->zoom * 100 + 0.5));
    }
}

static void i_page(App *app, int page)
{
    if (!app->doc || page < 0 || page >= app->pages || page == app->page)
        return;
    app->page = page;
    view_scroll_y(app->view, 0);
    i_render(app);
    i_trace(app, "page %d of %d", page + 1, app->pages);
}

static void i_zoom(App *app, double z, bool_t fit)
{
    if (!app->doc && !app->pic)
        return;
    app->fit = fit;
    if (!fit)
        app->zoom = z < ZOOM_MIN ? ZOOM_MIN : z > ZOOM_MAX ? ZOOM_MAX : z;
    i_render(app);
    i_trace(app, "zoom %d%%%s", (int)(app->zoom * 100 + 0.5), fit ? " (fit)" : "");
}

/* ---- the view ---- */

static void i_OnDraw(App *app, Event *e)
{
    const EvDraw *p = event_params(e, EvDraw);
    draw_fill_color(p->ctx, color_rgb(128, 128, 128));
    draw_rect(p->ctx, ekFILL, p->x, p->y, p->width, p->height);
    if (app->shown) {
        real32_t w = (real32_t)image_width(app->shown), h = (real32_t)image_height(app->shown), x = MARGIN;
        S2Df size;
        view_get_size(app->view, &size);
        if (w + 2 * MARGIN < size.width)
            x = (size.width - w) / 2;   /* (narrower than the window: in its middle) */
        draw_fill_color(p->ctx, color_rgb(64, 64, 64));
        draw_rect(p->ctx, ekFILL, x + 3, MARGIN + 3, w, h);   /* (its shadow) */
        draw_image(p->ctx, app->shown, x, MARGIN);
    } else {
        draw_text_color(p->ctx, color_rgb(255, 255, 255));
        draw_text_width(p->ctx, p->width - 40);
        draw_text(p->ctx, gui_text(TXT_NOTHING), p->x + 20, p->y + 20);
    }
}

static void i_OnSize(App *app, Event *e)
{
    unref(e);
    if (app->fit && (app->doc || app->pic))
        i_render(app);
}

static void i_OnKey(App *app, Event *e)
{
    const EvKey *p = event_params(e, EvKey);
    switch (p->key) {
    case ekKEY_PAGEDOWN:
    case ekKEY_SPACE:
        i_page(app, app->page + 1);
        break;
    case ekKEY_PAGEUP:
        i_page(app, app->page - 1);
        break;
    case ekKEY_HOME:
        i_page(app, 0);
        break;
    case ekKEY_END:
        i_page(app, app->pages - 1);
        break;
    default:
        break;
    }
}

/* ---- menus, window ---- */

static void i_mOpen(App *app, Event *e)
{
    const char_t *types[] = { "pdf", "png", "jpg", "jpeg", "gif", "bmp", "ico", "tif", "tiff", "svg" };
    unref(e);
    const char_t *path = comwin_open_file(app->window, gui_text(TXT_OPEN), types, 10, NULL, NULL);
    if (path)
        i_open(app, path);
}

static void i_mQuit(App *app, Event *e) { unref(e); unref(app); osapp_finish(); }
static void i_mIn(App *app, Event *e) { unref(e); i_zoom(app, app->zoom * 1.25, FALSE); }
static void i_mOut(App *app, Event *e) { unref(e); i_zoom(app, app->zoom / 1.25, FALSE); }
static void i_mActual(App *app, Event *e) { unref(e); i_zoom(app, 1, FALSE); }
static void i_mFit(App *app, Event *e) { unref(e); i_zoom(app, 0, TRUE); }
static void i_mNext(App *app, Event *e) { unref(e); i_page(app, app->page + 1); }
static void i_mPrev(App *app, Event *e) { unref(e); i_page(app, app->page - 1); }
static void i_mFirst(App *app, Event *e) { unref(e); i_page(app, 0); }
static void i_mLast(App *app, Event *e) { unref(e); i_page(app, app->pages - 1); }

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

static void i_menu_title(Menu *bar, const char *text, Menu *sub)
{
    MenuItem *it = menuitem_create();
    menuitem_text(it, text);
    menuitem_submenu(it, &sub);
    menu_add_item(bar, it);
}

#define L(fn) listener(app, fn, App)
#define CTRL ekMKEY_CONTROL

static Menu *i_menubar(App *app)
{
    Menu *bar = menu_create(), *file = menu_create(), *view = menu_create(), *go = menu_create();
    i_item(file, TXT_OPEN_DOTS, L(i_mOpen), ekKEY_O, CTRL);
    menu_add_item(file, menuitem_separator());
    i_item(file, TXT_QUIT, L(i_mQuit), ekKEY_Q, CTRL);
    i_item(view, TXT_ZOOM_IN, L(i_mIn), ekKEY_PLUS, CTRL);
    i_item(view, TXT_ZOOM_OUT, L(i_mOut), ekKEY_MINUS, CTRL);
    i_item(view, TXT_ACTUAL, L(i_mActual), ekKEY_0, CTRL);
    i_item(view, TXT_FIT, L(i_mFit), ekKEY_9, CTRL);
    i_item(go, TXT_NEXT, L(i_mNext), ekKEY_UNDEF, 0);
    i_item(go, TXT_PREV, L(i_mPrev), ekKEY_UNDEF, 0);
    i_item(go, TXT_FIRST, L(i_mFirst), ekKEY_UNDEF, 0);
    i_item(go, TXT_LAST, L(i_mLast), ekKEY_UNDEF, 0);
    i_menu_title(bar, TXT_FILE, file);
    i_menu_title(bar, TXT_VIEW, view);
    i_menu_title(bar, TXT_GO, go);
    return bar;
}

static Button *i_push(const char *text, Listener *l)
{
    Button *b = button_push();
    button_text(b, text);
    button_OnClick(b, l);
    return b;
}

static App *i_create(void)
{
    App *app = heap_new0(App);
    Panel *panel = panel_create();
    Layout *main = layout_create(1, 2), *top = layout_create(8, 1);
    gui_respack(res_preview_respack);
    i_ui_language();
    app->trace = getenv("NAPPGUI_TRACE") != NULL;
    app->zoom = 1;
    app->fit = TRUE;

    app->page_label = label_create();
    app->zoom_label = label_create();
    label_text(app->page_label, "");
    label_text(app->zoom_label, "1000%");          /* (its widest: the cell measured on it) */
    layout_button(top, i_push("<", L(i_mPrev)), 0, 0);
    layout_button(top, i_push(">", L(i_mNext)), 1, 0);
    layout_label(top, app->page_label, 2, 0);
    layout_button(top, i_push("-", L(i_mOut)), 4, 0);
    layout_label(top, app->zoom_label, 5, 0);
    layout_button(top, i_push("+", L(i_mIn)), 6, 0);
    layout_button(top, i_push(TXT_FIT, L(i_mFit)), 7, 0);
    layout_hsize(top, 2, 140);
    layout_hsize(top, 5, 56);
    layout_halign(top, 2, 0, ekJUSTIFY);
    layout_halign(top, 5, 0, ekCENTER);
    layout_hmargin(top, 0, 4);
    layout_hmargin(top, 1, 10);
    layout_hmargin(top, 4, 4);
    layout_hmargin(top, 5, 4);
    layout_hmargin(top, 6, 8);
    layout_hexpand(top, 3);

    app->view = view_scroll();
    view_size(app->view, s2df(640, 520));
    view_OnDraw(app->view, L(i_OnDraw));
    view_OnSize(app->view, L(i_OnSize));
    view_OnKeyDown(app->view, L(i_OnKey));
    layout_layout(main, top, 0, 0);
    layout_view(main, app->view, 0, 1);
    layout_vmargin(main, 0, 6);
    layout_vexpand(main, 1);
    layout_margin(main, 6);
    panel_layout(panel, main);

    app->window = window_create(ekWINDOW_STDRES);
    window_panel(app->window, panel);
    window_origin(app->window, v2df(110, 40));
    window_OnClose(app->window, L(i_OnClose));
    app->menu = i_menubar(app);
    osapp_menubar(app->menu, app->window);
    i_title(app);
    i_render(app);
    app->lang_mark = gui_text(TXT_PREVIEW);
    window_show(app->window);
    window_focus(app->window, guicontrol(app->view));
    i_trace(app, "ready");
    app->args_due = TRUE;
    return app;
}

static void i_update(App *app, const real64_t prtime, const real64_t ctime)
{
    unref(prtime);
    unref(ctime);
    if (app->args_due) {                /* the document named: opened once the window runs (a message, maybe) */
        char arg[1024];
        app->args_due = FALSE;
        if (osapp_argc() > 1) {
            osapp_argv(1, arg, sizeof(arg));
            if (arg[0])
                i_open(app, arg);
        }
    }
    if (gui_text(TXT_PREVIEW) != app->lang_mark) {
        app->lang_mark = gui_text(TXT_PREVIEW);
        i_title(app);
        i_render(app);
    }
}

static void i_destroy(App **app)
{
    App *a = *app;
    i_trace(a, "ended");
    if (a->shown)
        image_destroy(&a->shown);
    i_close(a);
    menu_destroy(&a->menu);
    window_destroy(&a->window);
    heap_delete(app, App);
}

osmain_sync(0.05, i_create, i_destroy, i_update, "", App)
