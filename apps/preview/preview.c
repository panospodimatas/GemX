/*
 * preview.c - PREVIEW.PRG, GemX's viewer of PDF documents and pictures (X11f1; D23; on AESXCL since X22)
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
 *   Go: Next page (Page Down, Space), Previous page (Page Up), First page (Home), Last page (End)
 * The arrow keys scroll the view, and so does the mouse's wheel (the horizontal one sideways).
 *
 * The view is an AESXCL paint box: the page (or the picture) drawn once at the zoom into a Cairo image, and that
 * put on the paint box's canvas by Cairo (an image surface over the canvas's pixels) where the scroll bars say:
 * the GEM window's own sliders (AESXCL's ax_form_scrollbar), two TScrollBars beside the view where the AES's
 * windows have none (X11's, the web's).
 *
 * Its form and menus are AESXCL's (AES-X's components: aesxcl.h), its words its pack in the bundle (lang/
 * strings.msg, the English, and lang/po/LL.po), in the person's language and again when it changes.  With AXTRACE
 * in the environment (the gates') it says on its standard output what it did ("PREVIEW: ...").
 */
#include <aesxcl.h>
#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <limits.h>
#include <poppler.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define MARGIN 12
#define ZOOM_MIN 0.1
#define ZOOM_MAX 8.0
#define GAP 6                               /* around the form's controls */
#define ROW 26                              /* the buttons' row */
#define STEP 40                             /* an arrow key's scroll */

static struct {
    AxControl *form, *view, *hbar, *vbar, *timer;
    AxControl *prev, *next, *page_label, *out, *zoom_label, *in, *fit_button;
    AxControl *m_file, *m_open, *m_quit, *m_view, *m_in, *m_out, *m_actual, *m_fit;
    AxControl *m_go, *m_next, *m_prev, *m_first, *m_last;
    PopplerDocument *doc;               /* a PDF's, or NULL */
    GdkPixbuf *pic;                     /* a picture's, or NULL */
    int page, pages;
    double zoom;                        /* 1: the page's points (a picture's pixels) one to one */
    int fit;                            /* the zoom follows the window's size */
    cairo_surface_t *shown;             /* the page or picture at the zoom, drawn (ARGB32) */
    int sx, sy;                         /* the view scrolled */
    int own_bars;                       /* hbar and vbar TScrollBars of its own (the window has no sliders) */
    char path[1024];
    int argc;
    char **argv;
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
    printf("PREVIEW: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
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

/* a message in a window of its own over Preview's, its OK the default button */
static void message(const char *text)
{
    AxControl *f = ax_create(AX_FORM, NULL, "MessageForm");
    ax_set_caption(f, T("TXT_PREVIEW"));
    ax_set_border_style(f, AX_BSDIALOG);
    AxControl *l = ax_create(AX_LABEL, f, "Text");
    ax_set_word_wrap(l, 1);             /* (first: AutoSize then keeps the width, its height the lines') */
    ax_set_bounds(l, 14, 14, 340, 20);
    ax_set_caption(l, text);
    int h = ax_height(l) < 20 ? 20 : ax_height(l);
    AxControl *ok = ax_create(AX_BUTTON, f, "OK");
    ax_set_caption(ok, T("TXT_OK"));
    ax_set_bounds(ok, 274, 14 + h + 14, 80, 28);
    ax_set_default(ok, 1);
    ax_set_cancel(ok, 1);
    ax_set_modal_result(ok, AX_MROK);
    ax_set_client_size(f, 368, 14 + h + 14 + 28 + 14);
    ax_set_form_position(f, AX_PODESIGNED);
    ax_set_left(f, ax_left(app.form) + ax_width(app.form) / 5);
    ax_set_top(f, ax_top(app.form) + ax_height(app.form) / 5);
    ax_show_modal(f);
    ax_free(f);
}

/* ---- the page or the picture at the zoom ---- */

/* the shown thing's size at zoom 1: a page's points, a picture's pixels */
static void natural(double *w, double *h)
{
    *w = *h = 0;
    if (app.doc) {
        PopplerPage *p = poppler_document_get_page(app.doc, app.page);
        if (p) {
            poppler_page_get_size(p, w, h);
            g_object_unref(p);
        }
    } else if (app.pic) {
        *w = gdk_pixbuf_get_width(app.pic);
        *h = gdk_pixbuf_get_height(app.pic);
    }
}

static void fit_zoom(void)
{
    double w, h;
    int vw = ax_width(app.view), vh = ax_height(app.view);
    natural(&w, &h);
    if (w <= 0 || h <= 0 || vw < 40)
        return;
    double zw = (vw - 2.0 * MARGIN) / w, zh = (vh - 2.0 * MARGIN) / h;
    /* a document to the window's width; a picture into the window, never bigger than it is */
    app.zoom = app.doc ? zw : (zw < zh ? zw : zh);
    if (app.pic && app.zoom > 1)
        app.zoom = 1;
    if (app.zoom < ZOOM_MIN)
        app.zoom = ZOOM_MIN;
}

static int shown_w(void) { return app.shown ? cairo_image_surface_get_width(app.shown) : 0; }
static int shown_h(void) { return app.shown ? cairo_image_surface_get_height(app.shown) : 0; }

/* the scroll bars by the view's size and the content's (the page and its margins) */
static void scroll_bars(void)
{
    int vw = ax_width(app.view), vh = ax_height(app.view);
    int cw = app.shown ? shown_w() + 2 * MARGIN : 0, ch = app.shown ? shown_h() + 2 * MARGIN : 0;
    int mx = cw > vw ? cw - vw : 0, my = ch > vh ? ch - vh : 0;
    app.sx = app.sx > mx ? mx : app.sx < 0 ? 0 : app.sx;
    app.sy = app.sy > my ? my : app.sy < 0 ? 0 : app.sy;
    /* (the VCL's: Position from Min to Max - PageSize + 1) */
    ax_set_page_size(app.hbar, vw > 0 ? vw : 1);
    ax_set_max(app.hbar, (cw > vw ? cw : vw) - 1);
    ax_set_large_change(app.hbar, vw > 2 * STEP ? vw - STEP : STEP);
    ax_set_small_change(app.hbar, STEP);
    ax_set_position(app.hbar, app.sx);
    ax_set_page_size(app.vbar, vh > 0 ? vh : 1);
    ax_set_max(app.vbar, (ch > vh ? ch : vh) - 1);
    ax_set_large_change(app.vbar, vh > 2 * STEP ? vh - STEP : STEP);
    ax_set_small_change(app.vbar, STEP);
    ax_set_position(app.vbar, app.sy);
}

/* a GdkPixbuf (R G B [A], not premultiplied) as Cairo's ARGB32 (premultiplied, native 0xAARRGGBB) */
static cairo_surface_t *from_pixbuf(GdkPixbuf *pb)
{
    int w = gdk_pixbuf_get_width(pb), h = gdk_pixbuf_get_height(pb);
    int n = gdk_pixbuf_get_n_channels(pb), stride = gdk_pixbuf_get_rowstride(pb);
    int alpha = gdk_pixbuf_get_has_alpha(pb) && n == 4;
    const guchar *src = gdk_pixbuf_read_pixels(pb);
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        return NULL;
    }
    cairo_surface_flush(s);
    unsigned char *dst = cairo_image_surface_get_data(s);
    int dstride = cairo_image_surface_get_stride(s);
    for (int y = 0; y < h; y++) {
        const guchar *p = src + (size_t)y * stride;
        uint32_t *q = (uint32_t *)(dst + (size_t)y * dstride);
        for (int x = 0; x < w; x++, p += n) {
            unsigned a = alpha ? p[3] : 255;
            unsigned r = p[0] * a / 255, g = p[1] * a / 255, b = p[2] * a / 255;
            q[x] = (uint32_t)a << 24 | r << 16 | g << 8 | b;
        }
    }
    cairo_surface_mark_dirty(s);
    return s;
}

static void render(void)
{
    double w, h;
    char text[64];
    if (app.shown)
        cairo_surface_destroy(app.shown);
    app.shown = NULL;
    if (app.fit)
        fit_zoom();
    natural(&w, &h);
    if (w > 0 && h > 0) {
        int pw = (int)(w * app.zoom + 0.5), ph = (int)(h * app.zoom + 0.5);
        if (pw < 1)
            pw = 1;
        if (ph < 1)
            ph = 1;
        if (app.doc) {
            PopplerPage *p = poppler_document_get_page(app.doc, app.page);
            cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pw, ph);
            cairo_t *cr = cairo_create(s);
            cairo_set_source_rgb(cr, 1, 1, 1);
            cairo_paint(cr);
            cairo_scale(cr, app.zoom, app.zoom);
            if (p) {
                poppler_page_render(p, cr);
                g_object_unref(p);
            }
            cairo_destroy(cr);
            cairo_surface_flush(s);
            if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS)
                app.shown = s;
            else
                cairo_surface_destroy(s);
        } else {
            GdkPixbuf *sc = gdk_pixbuf_scale_simple(app.pic, pw, ph, GDK_INTERP_BILINEAR);
            if (sc) {
                app.shown = from_pixbuf(sc);
                g_object_unref(sc);
            }
        }
    }
    if (app.doc)
        snprintf(text, sizeof(text), T("TXT_PAGE_OF"), app.page + 1, app.pages);
    else
        text[0] = 0;
    ax_set_caption(app.page_label, text);
    snprintf(text, sizeof(text), "%d%%", (int)(app.zoom * 100 + 0.5));     /* (no words: the same in every language) */
    ax_set_caption(app.zoom_label, text);
    scroll_bars();
    ax_repaint(app.view);
}

/* ---- opening ---- */

static void close_doc(void)
{
    if (app.doc)
        g_object_unref(app.doc);
    if (app.pic)
        g_object_unref(app.pic);
    app.doc = NULL;
    app.pic = NULL;
    app.page = app.pages = 0;
}

static void title(void)
{
    char t[1100];
    const char *b = strrchr(app.path, '/');
    if (app.path[0])
        snprintf(t, sizeof(t), T("TXT_TITLE"), b ? b + 1 : app.path);
    else
        snprintf(t, sizeof(t), "%s", T("TXT_PREVIEW"));
    ax_set_caption(app.form, t);
}

static void open_file(const char *path)
{
    GError *err = NULL;
    char text[1400];
    const char *dot = strrchr(path, '.');
    close_doc();
    snprintf(app.path, sizeof(app.path), "%s", path);
    if (dot && !strcasecmp(dot, ".pdf")) {
        char *uri = g_filename_to_uri(path, NULL, &err);
        app.doc = uri ? poppler_document_new_from_file(uri, NULL, &err) : NULL;
        g_free(uri);
        if (app.doc)
            app.pages = poppler_document_get_n_pages(app.doc);
    } else {
        app.pic = gdk_pixbuf_new_from_file(path, &err);
        if (app.pic) {                  /* (a camera's turn, EXIF's) */
            GdkPixbuf *o = gdk_pixbuf_apply_embedded_orientation(app.pic);
            if (o) {
                g_object_unref(app.pic);
                app.pic = o;
            }
        }
    }
    app.sx = app.sy = 0;
    if (!app.doc && !app.pic) {
        if (err && err->domain == POPPLER_ERROR && err->code == POPPLER_ERROR_ENCRYPTED)
            snprintf(text, sizeof(text), T("TXT_LOCKED"), path);
        else
            snprintf(text, sizeof(text), T("TXT_NOT_READ"), path, err ? err->message : "?");
        trace("not opened %s: %s", path, err ? err->message : "?");
        if (err)
            g_error_free(err);
        app.path[0] = 0;
        title();
        render();
        message(text);
        return;
    }
    if (err)
        g_error_free(err);
    app.fit = 1;
    title();
    render();
    if (app.doc) {
        double w, h;
        natural(&w, &h);
        trace("opened %s: a PDF of %d pages, %.0fx%.0f points, zoom %d%%", path, app.pages, w, h,
              (int)(app.zoom * 100 + 0.5));
    } else {
        trace("opened %s: a picture of %dx%d, zoom %d%%", path, gdk_pixbuf_get_width(app.pic),
              gdk_pixbuf_get_height(app.pic), (int)(app.zoom * 100 + 0.5));
    }
}

static void go_page(int page)
{
    if (!app.doc || page < 0 || page >= app.pages || page == app.page)
        return;
    app.page = page;
    app.sy = 0;
    render();
    trace("page %d of %d", page + 1, app.pages);
}

static void zoom_to(double z, int fit)
{
    if (!app.doc && !app.pic)
        return;
    app.fit = fit;
    if (!fit)
        app.zoom = z < ZOOM_MIN ? ZOOM_MIN : z > ZOOM_MAX ? ZOOM_MAX : z;
    render();
    trace("zoom %d%%%s", (int)(app.zoom * 100 + 0.5), fit ? " (fit)" : "");
}

static void scroll_by(int dx, int dy)
{
    app.sx += dx;
    app.sy += dy;
    scroll_bars();
    ax_repaint(app.view);
}

/* ---- the view ---- */

static void on_paint(AxControl *s, void *d)
{
    AxCanvas *cv = ax_canvas(s);
    int w, h;
    uint32_t *px = ax_cv_pixels(cv, &w, &h);
    if (!px || w <= 0 || h <= 0)
        return;
    cairo_surface_t *dst = cairo_image_surface_create_for_data((unsigned char *)px, CAIRO_FORMAT_ARGB32, w, h, w * 4);
    cairo_t *cr = cairo_create(dst);
    cairo_set_source_rgb(cr, 128 / 255.0, 128 / 255.0, 128 / 255.0);
    cairo_paint(cr);
    if (app.shown) {
        int iw = shown_w(), ih = shown_h(), x = MARGIN - app.sx, y = MARGIN - app.sy;
        if (iw + 2 * MARGIN < w)
            x = (w - iw) / 2;           /* (narrower than the window: in its middle) */
        cairo_set_source_rgb(cr, 64 / 255.0, 64 / 255.0, 64 / 255.0);
        cairo_rectangle(cr, x + 3, y + 3, iw, ih);     /* (its shadow) */
        cairo_fill(cr);
        cairo_set_source_surface(cr, app.shown, x, y);
        cairo_rectangle(cr, x, y, iw, ih);
        cairo_fill(cr);
    }
    cairo_destroy(cr);
    cairo_surface_flush(dst);
    cairo_surface_destroy(dst);
    if (!app.shown) {
        ax_cv_brush(cv, 0, AX_BSCLEAR);
        ax_cv_font(cv, "", 0, 0, 0xFFFFFF);
        ax_cv_text_rect(cv, 20, 20, w - 20, h - 20, T("TXT_NOTHING"), AX_TFWORDBREAK);
    }
}

static void on_scroll(AxControl *s, void *d)
{
    int x = ax_position(app.hbar), y = ax_position(app.vbar);
    if (x == app.sx && y == app.sy)
        return;
    app.sx = x;
    app.sy = y;
    ax_repaint(app.view);
}

/* the wheel: an arrow key's step a line, the horizontal wheel sideways */
static void on_wheel(AxControl *s, unsigned shift, int lines, int x, int y, int *handled, void *d)
{
    if (shift & AX_SSHWHEEL)
        scroll_by(lines * STEP, 0);
    else
        scroll_by(0, lines * STEP);
}

/* the form's keys first (KeyPreview): the pages, the zoom, the arrows -- by their scan codes (a PC's set 1, and
 * TOS's own with Control) */
static void on_key(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    int scan = *key >> 8;
    if (shift & AX_SSALT)
        return;
    if (shift & AX_SSCTRL) {
        switch (scan) {
        case 0x0D: case 0x4E: zoom_to(app.zoom * 1.25, 0); break;      /* + (=), the keypad's + */
        case 0x0C: case 0x4A: zoom_to(app.zoom / 1.25, 0); break;      /* -, the keypad's - */
        case 0x0B: zoom_to(1, 0); break;                                /* 0 */
        case 0x0A: zoom_to(0, 1); break;                                /* 9 */
        case 0x76: go_page(app.page + 1); break;                        /* PgDn */
        case 0x84: go_page(app.page - 1); break;                        /* PgUp */
        case 0x77: go_page(0); break;                                   /* Home */
        case 0x75: go_page(app.pages - 1); break;                       /* End */
        default: return;
        }
        *key = 0;
        return;
    }
    switch (scan) {
    case 0x51: case 0x39: go_page(app.page + 1); break;                /* Page Down, Space */
    case 0x49: go_page(app.page - 1); break;                            /* Page Up */
    case 0x47: go_page(0); break;                                       /* Home */
    case 0x4F: case 0x61: go_page(app.pages - 1); break;                /* End (GemX's Undo) */
    case 0x48: scroll_by(0, -STEP); break;                              /* Up */
    case 0x50: scroll_by(0, STEP); break;                               /* Down */
    case 0x4B: scroll_by(-STEP, 0); break;                              /* Left */
    case 0x4D: scroll_by(STEP, 0); break;                               /* Right */
    default: return;
    }
    *key = 0;
}

/* the controls where the form's size puts them */
static void place(void)
{
    int cw = ax_client_width(app.form), ch = ax_client_height(app.form);
    int sb = app.own_bars ? ax_width(app.vbar) : 0;    /* (the window's own sliders: outside the work area) */
    int x = cw - GAP - 70;
    ax_set_bounds(app.prev, GAP, GAP, 28, ROW);
    ax_set_bounds(app.next, GAP + 32, GAP, 28, ROW);
    ax_set_bounds(app.page_label, GAP + 70, GAP + 4, 140, 20);
    ax_set_bounds(app.fit_button, x, GAP, 70, ROW);
    x -= 8 + 28;
    ax_set_bounds(app.in, x, GAP, 28, ROW);
    x -= 4 + 56;
    ax_set_bounds(app.zoom_label, x, GAP + 4, 56, 20);
    x -= 4 + 28;
    ax_set_bounds(app.out, x, GAP, 28, ROW);
    int vy = GAP + ROW + GAP, vw = cw - 2 * GAP - sb, vh = ch - vy - GAP - sb;
    if (vw < 40)
        vw = 40;
    if (vh < 40)
        vh = 40;
    ax_set_bounds(app.view, GAP, vy, vw, vh);
    if (app.own_bars) {
        ax_set_bounds(app.vbar, GAP + vw, vy, sb, vh);
        ax_set_bounds(app.hbar, GAP, vy + vh, vw, sb);
    }
}

static void on_resize(AxControl *s, void *d)
{
    place();
    if (app.fit && (app.doc || app.pic))
        render();
    else {
        scroll_bars();
        ax_repaint(app.view);
    }
}

/* ---- menus, form ---- */

static void on_open(AxControl *s, void *d)
{
    AxControl *dlg = ax_create(AX_OPENDIALOG, app.form, "OpenDialog");
    ax_set_title(dlg, T("TXT_OPEN"));
    /* (the AES's file selector shows one pattern: every file, the types read by what they are) */
    ax_set_filter(dlg, "*.*|*.*|*.pdf|*.pdf|*.png|*.png|*.jpg;*.jpeg|*.jpg;*.jpeg|*.gif|*.gif|*.bmp|*.bmp|*.ico|*.ico|"
                       "*.tif;*.tiff|*.tif;*.tiff|*.svg|*.svg");
    ax_set_options(dlg, AX_OFFILEMUSTEXIST);
    if (app.path[0]) {
        char dir[1024];
        snprintf(dir, sizeof(dir), "%s", app.path);
        char *sl = strrchr(dir, '/');
        if (sl && sl != dir) {
            *sl = 0;
            ax_set_initial_dir(dlg, dir);
        }
    }
    char path[1024] = "";
    if (ax_execute(dlg))
        snprintf(path, sizeof(path), "%s", ax_file_name(dlg));
    ax_free(dlg);
    if (path[0])
        open_file(path);
}

static void on_quit(AxControl *s, void *d) { ax_close(app.form); }
static void on_in(AxControl *s, void *d) { zoom_to(app.zoom * 1.25, 0); }
static void on_out(AxControl *s, void *d) { zoom_to(app.zoom / 1.25, 0); }
static void on_actual(AxControl *s, void *d) { zoom_to(1, 0); }
static void on_fit(AxControl *s, void *d) { zoom_to(0, 1); }
static void on_next(AxControl *s, void *d) { go_page(app.page + 1); }
static void on_prev(AxControl *s, void *d) { go_page(app.page - 1); }
static void on_first(AxControl *s, void *d) { go_page(0); }
static void on_last(AxControl *s, void *d) { go_page(app.pages - 1); }

/* the document named: opened once the window runs (a message, maybe) */
static void on_tick(AxControl *s, void *d)
{
    ax_set_enabled(app.timer, 0);
    if (app.argc > 1 && app.argv[1][0])
        open_file(app.argv[1]);
}

/* the words of everything made here, in the language now (again when it changes) */
static void relabel(AxControl *s, void *d)
{
    ax_set_caption(app.m_file, T("TXT_FILE"));
    ax_set_caption(app.m_open, T("TXT_OPEN_DOTS"));
    ax_set_caption(app.m_quit, T("TXT_QUIT"));
    ax_set_caption(app.m_view, T("TXT_VIEW"));
    ax_set_caption(app.m_in, T("TXT_ZOOM_IN"));
    ax_set_caption(app.m_out, T("TXT_ZOOM_OUT"));
    ax_set_caption(app.m_actual, T("TXT_ACTUAL"));
    ax_set_caption(app.m_fit, T("TXT_FIT"));
    ax_set_caption(app.m_go, T("TXT_GO"));
    ax_set_caption(app.m_next, T("TXT_NEXT"));
    ax_set_caption(app.m_prev, T("TXT_PREV"));
    ax_set_caption(app.m_first, T("TXT_FIRST"));
    ax_set_caption(app.m_last, T("TXT_LAST"));
    ax_set_caption(app.fit_button, T("TXT_FIT"));
    if (s) {                            /* (a new language: the title and the page's words again) */
        title();
        render();
    }
}

static AxControl *item(AxControl *menu, const char *name, const char *keys, AxNotifyEvent fn)
{
    AxControl *it = ax_create(AX_MENUITEM, menu, name);
    if (keys)
        ax_set_short_cut(it, keys);
    if (fn)
        ax_on_click(it, fn, NULL);
    return it;
}

static AxControl *button(const char *name, const char *caption, AxNotifyEvent fn)
{
    AxControl *b = ax_create(AX_BUTTON, app.form, name);
    ax_set_caption(b, caption);
    ax_set_tab_stop(b, 0);              /* (the keys stay the view's) */
    ax_on_click(b, fn, NULL);
    return b;
}

static void make_form(void)
{
    AxControl *f = app.form = ax_create(AX_FORM, NULL, "PreviewForm");
    ax_set_border_style(f, AX_BSSIZEABLE);
    ax_set_client_size(f, 652, 566);
    ax_set_form_position(f, AX_PODESIGNED);
    ax_set_left(f, 110);
    ax_set_top(f, 40);
    ax_set_key_preview(f, 1);
    ax_on_key_down(f, on_key, NULL);

    app.prev = button("PrevButton", "<", on_prev);
    app.next = button("NextButton", ">", on_next);
    app.page_label = ax_create(AX_LABEL, f, "PageLabel");
    ax_set_auto_size(app.page_label, 0);
    app.out = button("OutButton", "-", on_out);
    app.zoom_label = ax_create(AX_LABEL, f, "ZoomLabel");
    ax_set_auto_size(app.zoom_label, 0);
    ax_set_alignment(app.zoom_label, AX_TACENTER);
    app.in = button("InButton", "+", on_in);
    app.fit_button = button("FitButton", "", on_fit);

    app.view = ax_create(AX_PAINTBOX, f, "View");
    ax_on_paint(app.view, on_paint, NULL);
    ax_on_mouse_wheel(app.view, on_wheel, NULL);
    app.vbar = ax_form_scrollbar(f, AX_SBVERTICAL);         /* the window's own sliders */
    app.hbar = ax_form_scrollbar(f, AX_SBHORIZONTAL);
    if (!app.vbar || !app.hbar) {                           /* none: two TScrollBars of its own */
        app.own_bars = 1;
        app.vbar = ax_create(AX_SCROLLBAR, f, "VScroll");
        ax_set_sb_kind(app.vbar, AX_SBVERTICAL);
        ax_set_tab_stop(app.vbar, 0);
        app.hbar = ax_create(AX_SCROLLBAR, f, "HScroll");
        ax_set_tab_stop(app.hbar, 0);
        ax_set_anchors(app.vbar, AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
        ax_set_anchors(app.hbar, AX_AKLEFT | AX_AKRIGHT | AX_AKBOTTOM);
    }
    ax_on_change(app.vbar, on_scroll, NULL);
    ax_on_change(app.hbar, on_scroll, NULL);

    AxControl *menu = ax_create(AX_MAINMENU, f, "MainMenu");
    app.m_file = item(menu, "FileMenu", NULL, NULL);
    app.m_open = item(app.m_file, "OpenItem", "Ctrl+O", on_open);
    ax_set_caption(item(app.m_file, "Line1", NULL, NULL), "-");
    app.m_quit = item(app.m_file, "QuitItem", "Ctrl+Q", on_quit);
    app.m_view = item(menu, "ViewMenu", NULL, NULL);
    app.m_in = item(app.m_view, "ZoomInItem", "Ctrl++", on_in);
    app.m_out = item(app.m_view, "ZoomOutItem", "Ctrl+-", on_out);
    app.m_actual = item(app.m_view, "ActualItem", "Ctrl+0", on_actual);
    app.m_fit = item(app.m_view, "FitItem", "Ctrl+9", on_fit);
    app.m_go = item(menu, "GoMenu", NULL, NULL);
    app.m_next = item(app.m_go, "NextItem", "PgDn", on_next);
    app.m_prev = item(app.m_go, "PrevItem", "PgUp", on_prev);
    app.m_first = item(app.m_go, "FirstItem", "Home", on_first);
    app.m_last = item(app.m_go, "LastItem", "End", on_last);
    ax_set_menu(f, menu);

    app.timer = ax_create(AX_TIMER, f, "Start");
    ax_set_interval(app.timer, 50);
    ax_on_timer(app.timer, on_tick, NULL);
    ax_set_enabled(app.timer, 1);

    /* (anchored as place puts them: a new size laid out before the form paints, place exact after) */
    ax_set_anchors(app.out, AX_AKTOP | AX_AKRIGHT);
    ax_set_anchors(app.zoom_label, AX_AKTOP | AX_AKRIGHT);
    ax_set_anchors(app.in, AX_AKTOP | AX_AKRIGHT);
    ax_set_anchors(app.fit_button, AX_AKTOP | AX_AKRIGHT);
    ax_set_anchors(app.view, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    place();
    relabel(NULL, NULL);
    title();
    render();
    ax_on_resize(f, on_resize, NULL);
    ax_on_language_change(f, relabel, NULL);
}

int main(int argc, char **argv)
{
    app.trace = getenv("AXTRACE") != NULL;
    app.argc = argc;
    app.argv = argv;
    app.zoom = 1;
    app.fit = 1;
    if (ax_init(argc, argv) != 0) {
        fprintf(stderr, "PREVIEW: no AES\n");
        return 1;
    }
    words();
    make_form();
    trace("ready");
    ax_run();
    trace("ended");
    if (app.shown)
        cairo_surface_destroy(app.shown);
    close_doc();
    ax_done();
    return 0;
}
