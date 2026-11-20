/*
 * NAppGUI's osgui on GEM (G13, design.md D64): custom views.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osview.c
 *
 * A view is drawn by its program: each time the window draws it again,
 * the part of it to be drawn is painted with cairo, through NAppGUI's
 * draw2d (OnDraw, then OnOverlay), into a buffer of 32-bit pixels of the
 * view's own and copied to the screen (_osgui_blit), clipped.  Its content
 * is its frame less its border and its scroll bars (osscroll.c's, worked
 * through NAppGUI's portable OSScrolls, as panels' are); OnDraw sees the
 * part of the content the scroll shows.  The left button pressed on it
 * gives OnDown, OnDrag while it is held, OnUp and OnClick (GEM counts the
 * clicks); the mouse over it with no button OnEnter, OnMoved, OnExit; a
 * key while it has the focus OnKeyDown and, GEM having no key's release,
 * OnKeyUp at once.  Coordinates are the content's, the scroll added.
 */

#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "osscroll_gemx.inl"
#include "ospanel_gemx.inl"
#include "../osview.h"
#include "../osview.inl"
#include "../osscrolls.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <draw2d/dctxh.h>
#include <core/event.h>
#include <core/heap.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <cairo.h>

struct _osview_t
{
    OSControl control;
    OSScrolls *scroll;
    DCtx *ctx;
    uint32_t flags;
    bool_t focused;
    bool_t allow_tab;
    bool_t mouse_inside;
    gui_mouse_t button;
    int16_t down_x;
    int16_t down_y;
    uint32_t *pixels;
    uint32_t pixels_size;
    Listener *OnDraw;
    Listener *OnOverlay;
    Listener *OnEnter;
    Listener *OnExit;
    Listener *OnMoved;
    Listener *OnDown;
    Listener *OnUp;
    Listener *OnClick;
    Listener *OnDrag;
    Listener *OnWheel;
    Listener *OnKeyDown;
    Listener *OnKeyUp;
    Listener *OnFocus;
    Listener *OnResignFocus;
    Listener *OnAcceptFocus;
    void *web;                          /* Bare-metal edition: a web view's (osweb.c), NULL for the rest */
    void (*web_end)(void *web);
};

/*---------------------------------------------------------------------------*/

/* Bare-metal edition: a web view is a view (osweb.c) that keeps its page here, ended with it */
void _osview_set_web(OSView *view, void *web, void (*end)(void *web))
{
    cassert_no_null(view);
    view->web = web;
    view->web_end = end;
}

void *_osview_web(const OSView *view)
{
    cassert_no_null(view);
    return view->web;
}

/*---------------------------------------------------------------------------*/

/* its scrolls (NULL: none), for a window that shows them as its sliders (D84) */
OSScrolls *_osview_scrolls(OSView *view)
{
    cassert_no_null(view);
    return view->scroll;
}

/*---------------------------------------------------------------------------*/

static bool_t i_bar_shown(OSScrolls *scroll, const bool_t horizontal)
{
    OSScroll *bar = NULL;
    if (scroll == NULL)
        return FALSE;
    bar = horizontal == TRUE ? _osscrolls_horizontal(scroll) : _osscrolls_vertical(scroll);
    if (bar == NULL)
        return FALSE;
    return _osscroll_shown(bar);
}

/*---------------------------------------------------------------------------*/

/* the content on the screen: the frame less the border and the bars */
static void i_content(const OSView *view, GRECT *r)
{
    int16_t b = (view->flags & ekVIEW_BORDER) ? 1 : 0;
    int16_t right = b, bottom = b;
    _oscontrol_screen_rect(&view->control, r);
    if (i_bar_shown(view->scroll, FALSE) == TRUE)
        right = (int16_t)_osscrolls_bar_width(view->scroll, FALSE);
    if (i_bar_shown(view->scroll, TRUE) == TRUE)
        bottom = (int16_t)_osscrolls_bar_height(view->scroll, FALSE);
    r->g_x = (short)(r->g_x + b);
    r->g_y = (short)(r->g_y + b);
    r->g_w = (short)(r->g_w - b - right);
    r->g_h = (short)(r->g_h - b - bottom);
    if (r->g_w < 0)
        r->g_w = 0;
    if (r->g_h < 0)
        r->g_h = 0;
}

/*---------------------------------------------------------------------------*/

static void i_scroll_pos(const OSView *view, real32_t *x, real32_t *y)
{
    if (view->scroll != NULL)
    {
        *x = (real32_t)_osscrolls_x_pos(view->scroll);
        *y = (real32_t)_osscrolls_y_pos(view->scroll);
    }
    else
    {
        *x = 0;
        *y = 0;
    }
}

/*---------------------------------------------------------------------------*/

/* the buffer for w x h pixels, stride bytes a row (a multiple of 64) */
static uint32_t *i_buffer(OSView *view, const int32_t w, const int32_t h, int32_t *stride)
{
    uint32_t size;
    *stride = (w * 4 + 63) & ~63;
    size = (uint32_t)(*stride) * (uint32_t)h;
    if (view->pixels == NULL || view->pixels_size < size)
    {
        if (view->pixels != NULL)
            bmem_free(cast(view->pixels, byte_t));
        view->pixels = cast(bmem_malloc(size), uint32_t);
        view->pixels_size = size;
    }
    return view->pixels;
}

/*---------------------------------------------------------------------------*/

/* area (in the content c, the screen's) painted by the program and shown */
static void i_render(OSView *view, const GRECT *c, const GRECT *area)
{
    int32_t stride = 0;
    uint32_t *pixels = i_buffer(view, area->g_w, area->g_h, &stride);
    cairo_surface_t *surface = cairo_image_surface_create_for_data(cast(pixels, unsigned char), CAIRO_FORMAT_ARGB32, area->g_w, area->g_h, stride);
    cairo_t *cr = cairo_create(surface);
    bool_t reset = (view->flags & ekVIEW_CONTROL) ? FALSE : TRUE;
    real32_t sx = 0, sy = 0;
    EvDraw params;

    /* the background: the theme's window colour, a canvas's; a custom control (a label, ...) sits on its panel, so the
     * panel's paper, as the controls that clear themselves (a list box, ...) paint their own over it */
    {
        real32_t r, g, b, a;
        color_get_rgbaf((view->flags & ekVIEW_CONTROL) ? _osglobals_back_color() : _osglobals_view_color(), &r, &g, &b, &a);
        cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
        cairo_set_source_rgba(cr, (double)r, (double)g, (double)b, 1.);
        cairo_paint(cr);
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    }

    /* the buffer's top left is the area's, in the content */
    cairo_translate(cr, -(double)(area->g_x - c->g_x), -(double)(area->g_y - c->g_y));

    if (view->ctx == NULL)
        view->ctx = dctx_create();

    i_scroll_pos(view, &sx, &sy);
    params.ctx = view->ctx;
    params.x = sx;
    params.y = sy;
    params.width = (real32_t)c->g_w;
    params.height = (real32_t)c->g_h;

    if (view->OnDraw != NULL)
    {
        dctx_set_gcontext(view->ctx, cr, (real32_t)c->g_w, (real32_t)c->g_h, 96, 1.f, sx, sy, 0, reset);
        listener_event(view->OnDraw, ekGUI_EVENT_DRAW, view, &params, NULL, OSView, EvDraw, void);
        dctx_unset_gcontext(view->ctx);
    }

    if (view->OnOverlay != NULL)
    {
        params.x = 0;
        params.y = 0;
        dctx_set_gcontext(view->ctx, cr, (real32_t)c->g_w, (real32_t)c->g_h, 96, 1.f, 0, 0, 0, reset);
        listener_event(view->OnOverlay, ekGUI_EVENT_OVERLAY, view, &params, NULL, OSView, EvDraw, void);
        dctx_unset_gcontext(view->ctx);
    }

    cairo_destroy(cr);
    cairo_surface_flush(surface);
    cairo_surface_destroy(surface);
    _osgui_blit(pixels, stride, area->g_w, area->g_h, area->g_x, area->g_y, area);
}

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    OSView *view = (OSView *)control;
    GRECT r, c, area;
    cassert_no_null(view);
    cassert_no_null(clip);
    if (control->visible == FALSE)
        return;

    i_content(view, &c);
    if (c.g_w > 0 && c.g_h > 0 && _oscontrol_intersect(&c, clip, &area) == TRUE)
        i_render(view, &c, &area);

    _oscontrol_screen_rect(control, &r);
    if (view->flags & ekVIEW_BORDER)
        _osgui_frame(&r, view->focused == TRUE ? _osglobals_text_color() : _osglobals_border_color(), clip);

    if (view->scroll != NULL)
    {
        OSScroll *h = _osscrolls_horizontal(view->scroll);
        OSScroll *v = _osscrolls_vertical(view->scroll);
        if (h != NULL)
            _osscroll_draw(h, clip);
        if (v != NULL)
            _osscroll_draw(v, clip);

        /* the corner between both bars */
        if (i_bar_shown(view->scroll, TRUE) == TRUE && i_bar_shown(view->scroll, FALSE) == TRUE)
        {
            GRECT k;
            k.g_w = (short)_osscrolls_bar_width(view->scroll, FALSE);
            k.g_h = (short)_osscrolls_bar_height(view->scroll, FALSE);
            k.g_x = (short)(r.g_x + r.g_w - k.g_w);
            k.g_y = (short)(r.g_y + r.g_h - k.g_h);
            _osgui_fill(&k, color_rgb(192, 192, 192), clip);
            _osgui_frame(&k, color_rgb(0, 0, 0), clip);
        }
    }
}

/*---------------------------------------------------------------------------*/

static uint32_t i_modifiers(void)
{
    short mx, my, mb, ks;
    graf_mkstate(&mx, &my, &mb, &ks);
    return _osgui_modifiers(ks);
}

/*---------------------------------------------------------------------------*/

/* a mouse's event's coordinates: the content's, the scroll added */
static void i_mouse_params(const OSView *view, const int16_t x, const int16_t y, const gui_mouse_t button, const uint32_t count, EvMouse *params)
{
    GRECT c;
    real32_t sx = 0, sy = 0;
    i_content(view, &c);
    i_scroll_pos(view, &sx, &sy);
    params->lx = (real32_t)(x - c.g_x);
    params->ly = (real32_t)(y - c.g_y);
    params->x = params->lx + sx;
    params->y = params->ly + sy;
    params->button = button;
    params->count = count;
    params->modifiers = i_modifiers();
    params->tag = 0;
}

/*---------------------------------------------------------------------------*/

static bool_t i_drag(void *data, const int16_t x, const int16_t y)
{
    OSView *view = (OSView *)data;
    cassert_no_null(view);
    if (view->OnDrag != NULL)
    {
        EvMouse params;
        i_mouse_params(view, x, y, view->button, 0, &params);
        listener_event(view->OnDrag, ekGUI_EVENT_DRAG, view, &params, NULL, OSView, EvMouse, void);
    }
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSView *view = (OSView *)control;
    GRECT c;
    cassert_no_null(view);
    cassert_no_null(ev);

    /* the scroll bars' */
    if (view->scroll != NULL)
    {
        OSScroll *h = _osscrolls_horizontal(view->scroll);
        OSScroll *v = _osscrolls_vertical(view->scroll);
        if (h != NULL && _osscroll_hit(h, ev->mx, ev->my) == TRUE)
        {
            _osscroll_press(h, view->scroll, ev);
            return TRUE;
        }

        if (v != NULL && _osscroll_hit(v, ev->mx, ev->my) == TRUE)
        {
            _osscroll_press(v, view->scroll, ev);
            return TRUE;
        }
    }

    /* the border's: nothing */
    i_content(view, &c);
    if (_oscontrol_inside(&c, ev->mx, ev->my) == FALSE)
        return TRUE;

    view->button = ekGUI_MOUSE_LEFT;
    view->down_x = ev->mx;
    view->down_y = ev->my;

    if (view->OnDown != NULL)
    {
        EvMouse params;
        i_mouse_params(view, ev->mx, ev->my, ekGUI_MOUSE_LEFT, 0, &params);
        listener_event(view->OnDown, ekGUI_EVENT_DOWN, view, &params, NULL, OSView, EvMouse, void);
    }

    /* the button followed while held: OnDrag */
    _osgui_track(i_drag, view);

    {
        short mx, my, mb, ks;
        EvMouse params;
        int32_t dx, dy;
        graf_mkstate(&mx, &my, &mb, &ks);
        i_mouse_params(view, mx, my, ekGUI_MOUSE_LEFT, 0, &params);
        if (view->OnUp != NULL)
            listener_event(view->OnUp, ekGUI_EVENT_UP, view, &params, NULL, OSView, EvMouse, void);

        dx = mx - view->down_x;
        dy = my - view->down_y;
        if (view->OnClick != NULL && dx < 5 && dx > -5 && dy < 5 && dy > -5)
        {
            params.count = ev->mclicks > 0 ? (uint32_t)ev->mclicks : 1;
            listener_event(view->OnClick, ekGUI_EVENT_CLICK, view, &params, NULL, OSView, EvMouse, void);
        }
    }

    view->button = ENUM_MAX(gui_mouse_t);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    OSView *view = (OSView *)control;
    vkey_t key;
    cassert_no_null(view);
    cassert_no_null(ev);
    if (view->OnKeyDown == NULL && view->OnKeyUp == NULL)
        return FALSE;

    key = _osgui_vkey(ev->key);
    if (key == ENUM_MAX(vkey_t))
        return FALSE;

    {
        EvKey params;
        params.key = key;
        params.modifiers = _osgui_modifiers(ev->kstate);
        params.ch = _osgui_key_char(ev->key, ev->kstate);
        if (view->OnKeyDown != NULL)
            listener_event(view->OnKeyDown, ekGUI_EVENT_KEYDOWN, view, &params, NULL, OSView, EvKey, void);
        /* GEM has no key's release: at once */
        if (view->OnKeyUp != NULL)
            listener_event(view->OnKeyUp, ekGUI_EVENT_KEYUP, view, &params, NULL, OSView, EvKey, void);
    }

    return TRUE;
}

/*---------------------------------------------------------------------------*/

static void i_mouse_exit(OSView *view)
{
    if (view->mouse_inside == TRUE)
    {
        view->mouse_inside = FALSE;
        if (view->OnExit != NULL)
            listener_event(view->OnExit, ekGUI_EVENT_EXIT, view, NULL, NULL, OSView, void, void);
    }
}

/*---------------------------------------------------------------------------*/

static void i_mouse(OSControl *control, const int16_t x, const int16_t y, const osmouse_t how)
{
    OSView *view = (OSView *)control;
    GRECT c;
    cassert_no_null(view);
    if (_oscontrol_widget_enable((const OSWidget *)control) == FALSE)
    {
        i_mouse_exit(view);
        return;
    }

    i_content(view, &c);
    /* over the bars or the border: out of the content */
    if (how == ekOSMOUSE_EXIT || _oscontrol_inside(&c, x, y) == FALSE)
    {
        i_mouse_exit(view);
        return;
    }

    if (view->mouse_inside == FALSE)
    {
        view->mouse_inside = TRUE;
        if (view->OnEnter != NULL)
        {
            EvMouse params;
            i_mouse_params(view, x, y, ENUM_MAX(gui_mouse_t), 0, &params);
            listener_event(view->OnEnter, ekGUI_EVENT_ENTER, view, &params, NULL, OSView, EvMouse, void);
        }
    }
    else if (view->OnMoved != NULL)
    {
        EvMouse params;
        i_mouse_params(view, x, y, ENUM_MAX(gui_mouse_t), 0, &params);
        listener_event(view->OnMoved, ekGUI_EVENT_MOVED, view, &params, NULL, OSView, EvMouse, void);
    }
}

/*---------------------------------------------------------------------------*/

static bool_t i_wheel(OSControl *control, const int16_t x, const int16_t y, const int16_t delta)
{
    OSView *view = (OSView *)control;
    bool_t taken = FALSE;
    cassert_no_null(view);
    if (view->scroll != NULL)
    {
        _osscrolls_event(view->scroll, ekGUI_VERTICAL, delta < 0 ? ekGUI_SCROLL_STEP_LEFT : ekGUI_SCROLL_STEP_RIGHT, TRUE);
        taken = TRUE;
    }

    if (view->OnWheel != NULL)
    {
        GRECT c;
        real32_t sx = 0, sy = 0;
        EvWheel params;
        i_content(view, &c);
        i_scroll_pos(view, &sx, &sy);
        params.x = (real32_t)(x - c.g_x) + sx;
        params.y = (real32_t)(y - c.g_y) + sy;
        params.dx = 0;
        /* NAppGUI's: > 0 away from the user (GEM's delta < 0) */
        params.dy = (real32_t)(-delta);
        params.dz = 0;
        listener_event(view->OnWheel, ekGUI_EVENT_WHEEL, view, &params, NULL, OSView, EvWheel, void);
        taken = TRUE;
    }

    return taken;
}

/*---------------------------------------------------------------------------*/

/* the focus is told by ostabstop.c (_osview_focus), not by the window */
static const OSCtrlVt i_VIEW_VT = {i_draw, i_press, i_key, NULL, i_mouse, i_wheel, NULL};

/*---------------------------------------------------------------------------*/

OSView *osview_create(const uint32_t flags)
{
    OSView *view = heap_new0(OSView);
    _oscontrol_init(&view->control, ekGUI_TYPE_CUSTOMVIEW, &i_VIEW_VT, 0);
    view->flags = flags;
    view->focused = FALSE;
    view->allow_tab = FALSE;
    view->mouse_inside = FALSE;
    view->button = ENUM_MAX(gui_mouse_t);
    /* as GTK's: a view takes the focus (OnAcceptFocus may refuse it) */
    view->control.can_focus = TRUE;
    if ((flags & ekVIEW_HSCROLL) || (flags & ekVIEW_VSCROLL))
        view->scroll = _osscrolls_create(&view->control, (bool_t)((flags & ekVIEW_HSCROLL) != 0), (bool_t)((flags & ekVIEW_VSCROLL) != 0));
    return view;
}

/*---------------------------------------------------------------------------*/

void osview_destroy(OSView **view)
{
    cassert_no_null(view);
    cassert_no_null(*view);
    if ((*view)->web_end != NULL)
        (*view)->web_end((*view)->web);
    listener_destroy(&(*view)->OnDraw);
    listener_destroy(&(*view)->OnOverlay);
    listener_destroy(&(*view)->OnEnter);
    listener_destroy(&(*view)->OnExit);
    listener_destroy(&(*view)->OnMoved);
    listener_destroy(&(*view)->OnDown);
    listener_destroy(&(*view)->OnUp);
    listener_destroy(&(*view)->OnClick);
    listener_destroy(&(*view)->OnDrag);
    listener_destroy(&(*view)->OnWheel);
    listener_destroy(&(*view)->OnKeyDown);
    listener_destroy(&(*view)->OnKeyUp);
    listener_destroy(&(*view)->OnFocus);
    listener_destroy(&(*view)->OnResignFocus);
    listener_destroy(&(*view)->OnAcceptFocus);

    if ((*view)->ctx != NULL)
        dctx_destroy(&(*view)->ctx);

    if ((*view)->pixels != NULL)
    {
        bmem_free(cast((*view)->pixels, byte_t));
        (*view)->pixels = NULL;
    }

    if ((*view)->scroll != NULL)
        _osscrolls_destroy(&(*view)->scroll);

    _oscontrol_destroy(&(*view)->control);
    heap_delete(view, OSView);
}

/*---------------------------------------------------------------------------*/

void osview_OnDraw(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnDraw, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnOverlay(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnOverlay, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnEnter(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnEnter, listener);
    view->mouse_inside = FALSE;
}

/*---------------------------------------------------------------------------*/

void osview_OnExit(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnExit, listener);
    view->mouse_inside = FALSE;
}

/*---------------------------------------------------------------------------*/

void osview_OnMoved(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnMoved, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnDown(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnDown, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnUp(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnUp, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnClick(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnClick, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnDrag(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnDrag, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnWheel(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnWheel, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnKeyDown(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnKeyDown, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnKeyUp(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnKeyUp, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnFocus(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnFocus, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnResignFocus(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnResignFocus, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnAcceptFocus(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnAcceptFocus, listener);
}

/*---------------------------------------------------------------------------*/

void osview_OnScroll(OSView *view, Listener *listener)
{
    cassert_no_null(view);
    if (view->scroll != NULL)
        _osscrolls_OnScroll(view->scroll, listener);
    else
        listener_destroy(&listener);
}

/*---------------------------------------------------------------------------*/

void osview_tooltip(OSView *view, const char_t *text)
{
    /* GEM has no tooltips */
    unref(view);
    unref(text);
}

/*---------------------------------------------------------------------------*/

void osview_allow_key(OSView *view, const vkey_t key, const uint32_t value)
{
    cassert_no_null(view);
    cassert_unref(key == ekKEY_TAB, key);
    cassert(value == 0 || value == 1);
    view->allow_tab = (bool_t)value;
}

/*---------------------------------------------------------------------------*/

void osview_scroll(OSView *view, const real32_t x, const real32_t y)
{
    cassert_no_null(view);
    if (view->scroll != NULL)
        _osscrolls_set(view->scroll, x >= 0 ? (uint32_t)x : UINT32_MAX, y >= 0 ? (uint32_t)y : UINT32_MAX, TRUE);
}

/*---------------------------------------------------------------------------*/

void osview_scroll_get(const OSView *view, real32_t *x, real32_t *y)
{
    real32_t sx = 0, sy = 0;
    cassert_no_null(view);
    i_scroll_pos(view, &sx, &sy);
    ptr_assign(x, sx);
    ptr_assign(y, sy);
}

/*---------------------------------------------------------------------------*/

void osview_scroller_size(const OSView *view, real32_t *width, real32_t *height)
{
    cassert_no_null(view);
    if (width != NULL)
        *width = view->scroll != NULL ? (real32_t)_osscrolls_bar_width(view->scroll, TRUE) : 0;
    if (height != NULL)
        *height = view->scroll != NULL ? (real32_t)_osscrolls_bar_height(view->scroll, TRUE) : 0;
}

/*---------------------------------------------------------------------------*/

void osview_scroller_visible(OSView *view, const bool_t horizontal, const bool_t vertical)
{
    cassert_no_null(view);
    if (view->scroll != NULL)
    {
        _osscrolls_visible(view->scroll, horizontal, vertical);
        _oscontrol_redraw(&view->control);
    }
}

/*---------------------------------------------------------------------------*/

void osview_content_size(OSView *view, const real32_t width, const real32_t height, const real32_t line_width, const real32_t line_height)
{
    cassert_no_null(view);
    if (view->scroll != NULL)
    {
        _osscrolls_content_size(view->scroll, (uint32_t)width, (uint32_t)height, (uint32_t)line_width, (uint32_t)line_height);
        _oscontrol_redraw(&view->control);
    }
}

/*---------------------------------------------------------------------------*/

real32_t osview_scale_factor(const OSView *view)
{
    unref(view);
    return 1.f;
}

/*---------------------------------------------------------------------------*/

void osview_set_need_display(OSView *view)
{
    cassert_no_null(view);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void *osview_get_native_view(const OSView *view)
{
    /* no native view: the control itself */
    cassert_no_null(view);
    return cast(view, void);
}

/*---------------------------------------------------------------------------*/

void osview_attach(OSView *view, OSPanel *panel)
{
    _oscontrol_attach(&view->control, panel);
}

/*---------------------------------------------------------------------------*/

void osview_detach(OSView *view, OSPanel *panel)
{
    _oscontrol_detach(&view->control, panel);
}

/*---------------------------------------------------------------------------*/

void osview_visible(OSView *view, const bool_t visible)
{
    cassert_no_null(view);
    if (visible == FALSE)
        view->mouse_inside = FALSE;
    _oscontrol_set_visible(&view->control, visible);
}

/*---------------------------------------------------------------------------*/

void osview_enabled(OSView *view, const bool_t enabled)
{
    _oscontrol_set_enabled(&view->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osview_size(const OSView *view, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&view->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osview_origin(const OSView *view, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&view->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osview_frame(OSView *view, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(view);
    if (view->scroll != NULL)
        _osscrolls_control_size(view->scroll, (uint32_t)width, (uint32_t)height);
    _oscontrol_set_frame(&view->control, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

bool_t _osview_resign_focus(const OSView *view)
{
    bool_t resign = TRUE;
    cassert_no_null(view);
    if (view->OnResignFocus != NULL)
        listener_event(view->OnResignFocus, ekGUI_EVENT_FOCUS_RESIGN, view, NULL, &resign, OSView, void, bool_t);
    return resign;
}

/*---------------------------------------------------------------------------*/

bool_t _osview_accept_focus(const OSView *view)
{
    bool_t accept = TRUE;
    cassert_no_null(view);
    if (view->OnAcceptFocus != NULL)
        listener_event(view->OnAcceptFocus, ekGUI_EVENT_FOCUS_ACCEPT, view, NULL, &accept, OSView, void, bool_t);
    return accept;
}

/*---------------------------------------------------------------------------*/

void _osview_focus(OSView *view, const bool_t focus)
{
    cassert_no_null(view);
    view->focused = focus;
    if (view->OnFocus != NULL)
    {
        bool_t params = focus;
        listener_event(view->OnFocus, ekGUI_EVENT_FOCUS, view, &params, NULL, OSView, bool_t, void);
    }

    /* the border shows the focus */
    if (view->flags & ekVIEW_BORDER)
        _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

bool_t _osview_capture_tab(const OSView *view)
{
    cassert_no_null(view);
    if (view->OnKeyDown == NULL)
        return FALSE;
    return view->allow_tab;
}
