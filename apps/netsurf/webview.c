/*
 * webview.c - NETSURF.PRG's page: NetSurf's engine (libnsembed, nsembed.h) drawn in an AESXCL paint box
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * A web view on AESXCL (webview.h says what it is).  The page's own coordinates are the view's plus its scroll,
 * which is the scroll bars' positions -- the GEM window's own sliders (AESXCL's ax_form_scrollbar), two
 * TScrollBars beside the page where the AES's windows have none: (0, 0) the page's top left.  The engine asks for drawing (redraw: the
 * paint box painted again at the next tick, whole), for its size (the paint box's) and its scroll; it tells the
 * page's whole size (the scroll bars' range).  The paint box's OnPaint gives the engine a cairo context over the
 * paint's pixels (0xAARRGGBB, cairo's ARGB32), white under the page.  Its mouse (down, moved with the button
 * held, up; the left button or the right) goes to the page; the mouse moving over it with no button held
 * (OnMouseOver) goes to the page as a move, and the page's pointer shape is GEM's pointer while it is over the
 * page (the mouse gone from it: the arrow again).  The wheel scrolls it, 3 lines a notch, the horizontal wheel
 * sideways.  Its keys (it has the focus when clicked: TabStop) go to the page first -- a form's field, a
 * selection -- and what the page does not take scrolls: the arrows, Page Up and Down, Space, Home and End;
 * Backspace goes back.  The menus' shortcuts (Ctrl and Alt with keys, Escape) are left to them.
 */
#include <cairo.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "webview.h"

#define LINE 40                 /* an arrow key, in pixels */

struct WebView {
    AxControl *box, *vbar, *hbar;
    nsembed *ns;
    struct webview_host host;
    int due;                    /* to be drawn again */
    int width, height;          /* the page's whole size */
    int held;                   /* a button held on the page (its moves come from the paint box): 1 left, 2 right */
    int over;                   /* the mouse over the page (its pointer the page's) */
    enum nsembed_pointer shape; /* the pointer the page asked for */
    int shown_shape;            /* GEM's pointer as last set: -1 not ours */
};

/* ---- what the engine asks of the view (struct nsembed_host) ------------------------------------------------- */

static void i_scroll_get(WebView *wv, int *x, int *y)
{
    *x = ax_position(wv->hbar);
    *y = ax_position(wv->vbar);
}

static void i_size_get(WebView *wv, int *w, int *h)
{
    *w = ax_width(wv->box);
    *h = ax_height(wv->box);
    if (*w < 0)
        *w = 0;
    if (*h < 0)
        *h = 0;
}

/* the scroll bars' range: the page's size, a page the view's */
static void i_bars(WebView *wv)
{
    int w, h;
    i_size_get(wv, &w, &h);
    ax_set_max(wv->hbar, (wv->width > w ? wv->width : w) - 1);
    ax_set_page_size(wv->hbar, w > 0 ? w : 1);
    ax_set_large_change(wv->hbar, w > LINE ? w - LINE : LINE);
    ax_set_max(wv->vbar, (wv->height > h ? wv->height : h) - 1);
    ax_set_page_size(wv->vbar, h > 0 ? h : 1);
    ax_set_large_change(wv->vbar, h > LINE ? h - LINE : LINE);
}

static void h_redraw(void *data, int x0, int y0, int x1, int y1)
{
    (void)x0, (void)y0, (void)x1, (void)y1;
    ((WebView *)data)->due = 1;     /* once, at the next tick: the paint box is painted whole */
}

static void h_extent(void *data, int width, int height)
{
    WebView *wv = data;
    wv->width = width;
    wv->height = height;
    i_bars(wv);
    wv->due = 1;
}

static void h_get_scroll(void *data, int *x, int *y)
{
    i_scroll_get(data, x, y);
}

static void h_set_scroll(void *data, int x, int y)
{
    WebView *wv = data;
    ax_set_position(wv->hbar, x);
    ax_set_position(wv->vbar, y);
    wv->due = 1;
}

static void h_get_size(void *data, int *width, int *height)
{
    i_size_get(data, width, height);
}

static void h_title(void *data, const char *title)
{
    WebView *wv = data;
    if (wv->host.title)
        wv->host.title(wv->host.data, title);
}

static void h_url(void *data, const char *url)
{
    WebView *wv = data;
    if (wv->host.url)
        wv->host.url(wv->host.data, url);
}

static void h_status(void *data, const char *text)
{
    WebView *wv = data;
    if (wv->host.status)
        wv->host.status(wv->host.data, text);
}

static void h_busy(void *data, int busy)
{
    WebView *wv = data;
    if (wv->host.busy)
        wv->host.busy(wv->host.data, busy);
}

static void h_pointer(void *data, enum nsembed_pointer shape)
{
    WebView *wv = data;
    wv->shape = shape;
    if (wv->over && (int)shape != wv->shown_shape) {
        wv->shown_shape = (int)shape;
        ns_gem_pointer(shape);
    }
}

/* ---- the paint box's events --------------------------------------------------------------------------------- */

static void on_paint(AxControl *s, void *d)
{
    WebView *wv = d;
    int w, h, sx, sy;
    uint32_t *px = ax_cv_pixels(ax_canvas(s), &w, &h);
    if (!px || w <= 0 || h <= 0)
        return;
    cairo_surface_t *sf = cairo_image_surface_create_for_data((unsigned char *)px, CAIRO_FORMAT_ARGB32, w, h,
                                                              cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, w));
    cairo_t *cr = cairo_create(sf);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    if (wv->ns) {               /* the page's own coordinates: the view's, scrolled */
        i_scroll_get(wv, &sx, &sy);
        cairo_translate(cr, -sx, -sy);
        nsembed_draw(wv->ns, cr, sx, sy, sx + w, sy + h);
    }
    cairo_destroy(cr);
    cairo_surface_flush(sf);
    cairo_surface_destroy(sf);
}

/* AESXCL's button (AX_MBNONE: none) and Shift, Control, Alt as NetSurf's */
static int i_buttons(int button, unsigned shift)
{
    int b = button == AX_MBRIGHT ? NSEMBED_BUTTON2 : button == AX_MBNONE ? 0 : NSEMBED_BUTTON1;
    return b | (shift & AX_SSSHIFT ? NSEMBED_SHIFT : 0) | (shift & AX_SSCTRL ? NSEMBED_CTRL : 0) |
           (shift & AX_SSALT ? NSEMBED_ALT : 0);
}

static void on_down(AxControl *s, int button, unsigned shift, int x, int y, void *d)
{
    WebView *wv = d;
    int sx, sy;
    ax_set_focus(s);
    if (!wv->ns)
        return;
    wv->held = button == AX_MBRIGHT ? 2 : 1;
    i_scroll_get(wv, &sx, &sy);
    nsembed_focus(wv->ns, 1);
    nsembed_mouse(wv->ns, NSEMBED_MOUSE_DOWN, i_buttons(button, shift), x + sx, y + sy);
}

static void on_move(AxControl *s, int button, unsigned shift, int x, int y, void *d)
{
    WebView *wv = d;
    int sx, sy;
    (void)s;
    if (!wv->ns)
        return;
    i_scroll_get(wv, &sx, &sy);
    nsembed_mouse(wv->ns, NSEMBED_MOUSE_MOVE, i_buttons(button, shift), x + sx, y + sy);
}

static void on_up(AxControl *s, int button, unsigned shift, int x, int y, void *d)
{
    WebView *wv = d;
    int sx, sy;
    (void)s;
    wv->held = 0;
    if (!wv->ns)
        return;
    i_scroll_get(wv, &sx, &sy);
    nsembed_mouse(wv->ns, NSEMBED_MOUSE_UP, i_buttons(button, shift), x + sx, y + sy);
}

/* the mouse over the page, no button held: told to it as a move (a link's pointer, its address on the status
 * line), the pointer the page's while it is over it; x = y = -1: the mouse left it (to another control, another
 * window, or a button pressed) -- a move off the page told, GEM's arrow again */
static void on_over(AxControl *s, int button, unsigned shift, int x, int y, void *d)
{
    WebView *wv = d;
    int sx, sy;
    (void)s, (void)button;
    if (!wv->ns || wv->held)
        return;
    if (x == -1 && y == -1) {
        if (!wv->over)
            return;
        wv->over = 0;
        nsembed_mouse(wv->ns, NSEMBED_MOUSE_MOVE, i_buttons(AX_MBNONE, shift), -1, -1);
        if (wv->shown_shape != NSEMBED_POINTER_DEFAULT && wv->shown_shape != -1)
            ns_gem_pointer(NSEMBED_POINTER_DEFAULT);
        wv->shown_shape = -1;
        return;
    }
    wv->over = 1;
    i_scroll_get(wv, &sx, &sy);
    nsembed_mouse(wv->ns, NSEMBED_MOUSE_MOVE, i_buttons(AX_MBNONE, shift), x + sx, y + sy);
    if ((int)wv->shape != wv->shown_shape) {
        wv->shown_shape = (int)wv->shape;
        ns_gem_pointer(wv->shape);
    }
}

static void on_scrolled(AxControl *s, void *d)
{
    (void)s;
    ((WebView *)d)->due = 1;
}

static void i_scroll_by(WebView *wv, int dx, int dy)
{
    int x, y, w, h;
    i_scroll_get(wv, &x, &y);
    i_size_get(wv, &w, &h);
    x += dx;
    y += dy;
    if (x > wv->width - w)
        x = wv->width - w;
    if (y > wv->height - h)
        y = wv->height - h;
    h_set_scroll(wv, x < 0 ? 0 : x, y < 0 ? 0 : y);
}

/* the wheel: 3 lines a notch (the horizontal wheel sideways) */
static void on_wheel(AxControl *s, unsigned shift, int lines, int x, int y, int *handled, void *d)
{
    WebView *wv = d;
    (void)s, (void)x, (void)y, (void)handled;
    if (shift & AX_SSHWHEEL)
        i_scroll_by(wv, lines * 3 * LINE, 0);
    else
        i_scroll_by(wv, 0, lines * 3 * LINE);
}

/* GEM's keys (scan << 8 | ASCII, AESXCL's: a PC's End) as NetSurf's: 0 not one of the page's here */
static uint32_t i_key(uint16_t key, unsigned shift)
{
    int scan = key >> 8, ascii = key & 0xFF, ctrl = (shift & AX_SSCTRL) != 0;
    switch (scan) {
    case 0x48: return NSEMBED_KEY_UP;
    case 0x50: return NSEMBED_KEY_DOWN;
    case 0x4B: return ctrl ? NSEMBED_KEY_WORD_LEFT : NSEMBED_KEY_LEFT;
    case 0x4D: return ctrl ? NSEMBED_KEY_WORD_RIGHT : NSEMBED_KEY_RIGHT;
    case 0x73: return NSEMBED_KEY_WORD_LEFT;           /* (TOS's Ctrl+Left, Ctrl+Right) */
    case 0x74: return NSEMBED_KEY_WORD_RIGHT;
    case 0x47: return ctrl ? NSEMBED_KEY_TEXT_START : NSEMBED_KEY_LINE_START;
    case 0x77: return NSEMBED_KEY_TEXT_START;          /* (TOS's Ctrl+Home) */
    case 0x4F: return ctrl ? NSEMBED_KEY_TEXT_END : NSEMBED_KEY_LINE_END;
    case 0x75: return NSEMBED_KEY_TEXT_END;
    case 0x49: return NSEMBED_KEY_PAGE_UP;
    case 0x51: return NSEMBED_KEY_PAGE_DOWN;
    case 0x0E: return NSEMBED_KEY_DELETE_LEFT;
    case 0x53: return NSEMBED_KEY_DELETE_RIGHT;
    case 0x0F: return shift & AX_SSSHIFT ? NSEMBED_KEY_SHIFT_TAB : NSEMBED_KEY_TAB;
    case 0x1C:
    case 0x72: return NSEMBED_KEY_CR;
    default: break;
    }
    if (ctrl) {                 /* Ctrl's letters come as control characters (the rest: the menus') */
        int letter = ascii >= 1 && ascii <= 26 ? 'a' + ascii - 1 : tolower(ascii);
        switch (letter) {
        case 'a': return NSEMBED_KEY_SELECT_ALL;
        case 'c': return NSEMBED_KEY_COPY;
        case 'v': return NSEMBED_KEY_PASTE;
        case 'x': return NSEMBED_KEY_CUT;
        case 'z': return NSEMBED_KEY_UNDO;
        case 'y': return NSEMBED_KEY_REDO;
        default: break;
        }
    }
    return 0;                   /* (characters: OnKeyPress) */
}

static void on_key_down(AxControl *s, uint16_t *key, unsigned shift, void *d)
{
    WebView *wv = d;
    int w, h, scan = *key >> 8;
    (void)s;
    if (!wv->ns || (shift & AX_SSALT) || scan == 0x01)     /* (Alt's keys, Escape: the menus') */
        return;
    uint32_t k = i_key(*key, shift);
    if (!k)
        return;
    if (nsembed_key(wv->ns, k)) {
        *key = 0;
        return;
    }
    /* not the page's: the view scrolls */
    i_size_get(wv, &w, &h);
    switch (scan) {
    case 0x48: i_scroll_by(wv, 0, -LINE); break;
    case 0x50: i_scroll_by(wv, 0, LINE); break;
    case 0x4B: i_scroll_by(wv, -LINE, 0); break;
    case 0x4D: i_scroll_by(wv, LINE, 0); break;
    case 0x49: i_scroll_by(wv, 0, -(h - LINE)); break;
    case 0x51: i_scroll_by(wv, 0, h - LINE); break;
    case 0x47:
    case 0x77: h_set_scroll(wv, 0, 0); break;
    case 0x4F:
    case 0x75: i_scroll_by(wv, 0, wv->height); break;
    case 0x0E: nsembed_back(wv->ns); break;
    case 0x0F: return;          /* (Tab: the next control) */
    default: break;
    }
    *key = 0;
}

static void on_key_press(AxControl *s, uint32_t *ch, void *d)
{
    WebView *wv = d;
    int w, h;
    (void)s;
    if (!wv->ns || *ch < 32 || *ch == 127)
        return;
    if (nsembed_key(wv->ns, *ch)) {
        *ch = 0;
        return;
    }
    if (*ch == ' ') {           /* Space: a page down */
        i_size_get(wv, &w, &h);
        i_scroll_by(wv, 0, h - LINE);
    }
    *ch = 0;
}

/* ---- the view ----------------------------------------------------------------------------------------------- */

WebView *webview_create(AxControl *parent, int left, int top, int width, int height,
                        const struct webview_host *host)
{
    WebView *wv = calloc(1, sizeof(*wv));
    struct nsembed_host h;
    if (!wv)
        return NULL;
    if (host)
        wv->host = *host;
    wv->shown_shape = -1;
    /* the window's own sliders (AESXCL's ax_form_scrollbar: the GEM window's arrows and sliders); two TScrollBars
     * beside the page where the AES's windows have none (X11's, the web's) */
    AxControl *form = ax_form_of(parent);
    int sb = 0;
    wv->hbar = ax_form_scrollbar(form, AX_SBHORIZONTAL);
    wv->vbar = ax_form_scrollbar(form, AX_SBVERTICAL);
    if (!wv->hbar || !wv->vbar) {
        wv->hbar = ax_create(AX_SCROLLBAR, parent, "HScroll");
        ax_set_sb_kind(wv->hbar, AX_SBHORIZONTAL);
        sb = ax_height(wv->hbar);                   /* (a scroll bar's breadth: the system's) */
        if (sb <= 0 || sb > 40)
            sb = 16;
        wv->vbar = ax_create(AX_SCROLLBAR, parent, "VScroll");
        ax_set_sb_kind(wv->vbar, AX_SBVERTICAL);
        ax_set_bounds(wv->vbar, left + width - sb, top, sb, height - sb);
        ax_set_anchors(wv->vbar, AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
        ax_set_bounds(wv->hbar, left, top + height - sb, width - sb, sb);
        ax_set_anchors(wv->hbar, AX_AKLEFT | AX_AKRIGHT | AX_AKBOTTOM);
        ax_set_tab_stop(wv->vbar, 0);
        ax_set_tab_stop(wv->hbar, 0);
    }
    wv->box = ax_create(AX_PAINTBOX, parent, "Page");
    ax_set_bounds(wv->box, left, top, width - sb, height - sb);
    ax_set_anchors(wv->box, AX_AKLEFT | AX_AKTOP | AX_AKRIGHT | AX_AKBOTTOM);
    ax_set_small_change(wv->hbar, LINE);
    ax_set_small_change(wv->vbar, LINE);
    ax_set_tab_stop(wv->box, 1);
    ax_on_paint(wv->box, on_paint, wv);
    ax_on_mouse_down(wv->box, on_down, wv);
    ax_on_mouse_move(wv->box, on_move, wv);
    ax_on_mouse_up(wv->box, on_up, wv);
    ax_on_mouse_over(wv->box, on_over, wv);
    ax_on_mouse_wheel(wv->box, on_wheel, wv);
    ax_on_key_down(wv->box, on_key_down, wv);
    ax_on_key_press(wv->box, on_key_press, wv);
    ax_on_change(wv->hbar, on_scrolled, wv);
    ax_on_change(wv->vbar, on_scrolled, wv);
    i_bars(wv);

    memset(&h, 0, sizeof(h));
    h.data = wv;
    h.redraw = h_redraw;
    h.extent = h_extent;
    h.get_scroll = h_get_scroll;
    h.set_scroll = h_set_scroll;
    h.get_size = h_get_size;
    h.title = h_title;
    h.url = h_url;
    h.status = h_status;
    h.busy = h_busy;
    h.pointer = h_pointer;
    h.clip_get = ns_clip_get;
    h.clip_put = ns_clip_put;
    wv->ns = nsembed_create(&h, NULL);
    return wv;
}

void webview_destroy(WebView *wv)
{
    if (!wv)
        return;
    if (wv->ns)
        nsembed_destroy(wv->ns);
    free(wv);
}

nsembed *webview_ns(const WebView *wv)
{
    return wv ? wv->ns : NULL;
}

AxControl *webview_control(const WebView *wv)
{
    return wv ? wv->box : NULL;
}

void webview_focus(WebView *wv)
{
    if (wv)
        ax_set_focus(wv->box);
}

void webview_resized(WebView *wv)
{
    if (!wv)
        return;
    i_bars(wv);
    if (wv->ns)
        nsembed_resized(wv->ns);
    wv->due = 1;
}

void webview_tick(WebView *wv)
{
    nsembed_poll();
    if (!wv || !wv->ns)
        return;
    if (wv->due) {
        wv->due = 0;
        ax_repaint(wv->box);
    }
}
