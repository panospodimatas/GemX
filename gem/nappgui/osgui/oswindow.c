/*
 * NAppGUI's osgui on GEM (G13, design.md D41, D64): windows.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oswindow.c
 *
 * An NAppGUI window is an AES window (wind_create, its kind of the window's
 * flags), its main panel filling the work area.  The loop (osgui_gemx.c)
 * brings it the AES's messages -- redraws with the rectangle list, topped,
 * moved, sized and fulled (NAppGUI's OnMoved and OnResize, the latter
 * laying the panel out again), closed (OnClose) -- the presses of the left
 * button over it, which go to the control under the mouse (the focus
 * first, NAppGUI's portable tab stops deciding), and the keys while it is
 * on top: Tab and Shift+Tab, Return (the default button) and Escape as
 * NAppGUI's, its hotkeys, the rest to the control with the focus.  A modal
 * window's loop is the same loop, run until oswindow_stop_modal; the other
 * windows take no presses or keys meanwhile.
 */

#include <stdio.h>
#include <stdlib.h>
#include "oswindow_gemx.inl"
#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "osbutton_gemx.inl"
#include "osscroll_gemx.inl"
#include "osmenu_gemx.inl"
#include "../oswindow.h"
#include "../oswindow.inl"
#include "../ospanel.h"
#include "../ostabstop.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include "../osbutton.inl"
#include "../osscrolls.inl"
#include <core/arrpt.h>
#include <core/arrst.h>
#include <core/event.h>
#include <core/heap.h>
#include <core/strings.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <string.h>

struct _oswindow_t
{
    OSControl control;
    short handle;
    short kind;
    uint32_t flags;
    gui_role_t role;
    bool_t open;
    bool_t destroy_main_view;
    GRECT work;
    char_t title[256];
    OSPanel *main_panel;
    OSMenu *menu;
    Listener *OnMoved;
    Listener *OnResize;
    Listener *OnClose;
    OSTabStop tabstop;
    ArrSt(OSHotKey) *hotkeys;
    ArrPt(OSControl) *all_controls;
    OSControl *focus;
    OSControl *hover;
    Cursor *cursor;
    bool_t modal;
    uint32_t modal_return;
    OSControl *slider_control;      /* the content whose bars are the window's sliders (D84) */
    short slider_pos[2], slider_size[2];    /* horizontal, vertical: 0-1000, as the AES takes them */
};

DeclPt(OSWindow);

static ArrPt(OSWindow) *i_WINDOWS = NULL;
static ArrPt(OSWindow) *i_MODALS = NULL;
static bool_t i_APP_TERMINATE = FALSE;

/*---------------------------------------------------------------------------*/

static short i_kind(const uint32_t flags)
{
    short kind = 0;
    if (flags & ekWINDOW_TITLE)
        kind |= NAME | MOVER;
    if (flags & ekWINDOW_CLOSE)
        kind |= CLOSER;
    if (flags & ekWINDOW_RESIZE)
        kind |= SIZER;
    if (flags & ekWINDOW_MAX)
        kind |= FULLER;
    return kind;
}

/*---------------------------------------------------------------------------*/

/* defined in osview.c */
OSScrolls *_osview_scrolls(OSView *view);

/* the scrolls of the window's slider control */
static OSScrolls *i_slider_scrolls(const OSWindow *window)
{
    if (window->slider_control == NULL)
        return NULL;
    if (window->slider_control->type == ekGUI_TYPE_PANEL)
        return _ospanel_scrolls((OSPanel *)window->slider_control);
    return _osview_scrolls((OSView *)window->slider_control);
}

/*---------------------------------------------------------------------------*/

/* before its AES window is made (D84): content that scrolls and fills it shows its bars as the
 * window's own sliders, GEM's -- an arrow at each end and a knob in the track -- in the frame
 * and not in the work area */
static void i_sliders_decide(OSWindow *window)
{
    OSControl *control = NULL;
    OSScrolls *scrolls = NULL;
    if (window->slider_control != NULL || window->main_panel == NULL)
        return;
    control = _ospanel_slider_candidate(window->main_panel);
    if (control == NULL)
        return;
    window->slider_control = control;
    scrolls = i_slider_scrolls(window);
    if (scrolls != NULL && _osscrolls_horizontal(scrolls) != NULL)
    {
        window->kind |= LFARROW | RTARROW | HSLIDE;
        _osscroll_window(_osscrolls_horizontal(scrolls), window);
        window->slider_size[0] = 1000;
    }
    if (scrolls != NULL && _osscrolls_vertical(scrolls) != NULL)
    {
        window->kind |= UPARROW | DNARROW | VSLIDE;
        _osscroll_window(_osscrolls_vertical(scrolls), window);
        window->slider_size[1] = 1000;
    }
}

/*---------------------------------------------------------------------------*/

static void i_sliders_apply(const OSWindow *window)
{
    if (window->handle <= 0 || window->slider_control == NULL)
        return;
    if (window->kind & HSLIDE)
    {
        wind_set(window->handle, WF_HSLSIZE, window->slider_size[0], 0, 0, 0);
        wind_set(window->handle, WF_HSLIDE, window->slider_pos[0], 0, 0, 0);
    }
    if (window->kind & VSLIDE)
    {
        wind_set(window->handle, WF_VSLSIZE, window->slider_size[1], 0, 0, 0);
        wind_set(window->handle, WF_VSLIDE, window->slider_pos[1], 0, 0, 0);
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_slider_set(OSWindow *window, const gui_orient_t orient, const uint32_t pos, const uint32_t max, const uint32_t page, const bool_t needed)
{
    int k = orient == ekGUI_HORIZONTAL ? 0 : 1;
    cassert_no_null(window);
    if (needed == TRUE && max > page && page > 0)
    {
        uint32_t room = max - page;
        uint32_t size = (uint32_t)(((uint64_t)page * 1000) / max);
        window->slider_size[k] = (short)(size < 1 ? 1 : size);
        window->slider_pos[k] = (short)(((uint64_t)(pos > room ? room : pos) * 1000) / room);
    }
    else
    {
        window->slider_size[k] = 1000;             /* the content fits: the slider whole */
        window->slider_pos[k] = 0;
    }
    i_sliders_apply(window);
}

/*---------------------------------------------------------------------------*/

/* the window's slider moved, or an arrow or the track pressed: the content's scrolls told */
static void i_slider_message(OSWindow *window, const short *msg)
{
    OSScrolls *scrolls = i_slider_scrolls(window);
    gui_orient_t orient = ekGUI_VERTICAL;
    gui_scroll_t how = ekGUI_SCROLL_THUMB;
    OSScroll *bar = NULL;
    if (scrolls == NULL)
        return;
    switch (msg[0])
    {
    case WM_HSLID:
        orient = ekGUI_HORIZONTAL;
        /* fall through */
    case WM_VSLID:
    {
        uint32_t max, page, room;
        bar = orient == ekGUI_HORIZONTAL ? _osscrolls_horizontal(scrolls) : _osscrolls_vertical(scrolls);
        if (bar == NULL)
            return;
        max = _osscroll_max(bar);
        page = _osscroll_page(bar);
        room = max > page ? max - page : 0;
        _osscroll_track(bar, (uint32_t)(((uint64_t)(uint16_t)msg[4] * room) / 1000));
        how = ekGUI_SCROLL_THUMB;
        break;
    }
    case WM_ARROWED:
        switch (msg[4])
        {
        case WA_UPPAGE:
            how = ekGUI_SCROLL_PAGE_LEFT;
            break;
        case WA_DNPAGE:
            how = ekGUI_SCROLL_PAGE_RIGHT;
            break;
        case WA_UPLINE:
            how = ekGUI_SCROLL_STEP_LEFT;
            break;
        case WA_DNLINE:
            how = ekGUI_SCROLL_STEP_RIGHT;
            break;
        case WA_LFPAGE:
            orient = ekGUI_HORIZONTAL;
            how = ekGUI_SCROLL_PAGE_LEFT;
            break;
        case WA_RTPAGE:
            orient = ekGUI_HORIZONTAL;
            how = ekGUI_SCROLL_PAGE_RIGHT;
            break;
        case WA_LFLINE:
            orient = ekGUI_HORIZONTAL;
            how = ekGUI_SCROLL_STEP_LEFT;
            break;
        case WA_RTLINE:
            orient = ekGUI_HORIZONTAL;
            how = ekGUI_SCROLL_STEP_RIGHT;
            break;
        default:
            return;
        }
        break;
    default:
        return;
    }
    _osscrolls_event(scrolls, orient, how, TRUE);
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_WINDOW_VT = {NULL, NULL, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSWindow *oswindow_create(const uint32_t flags)
{
    OSWindow *window = heap_new0(OSWindow);
    short dx, dy, dw, dh;
    _oscontrol_init(&window->control, ekGUI_TYPE_WINDOW, &i_WINDOW_VT, 0);
    window->flags = flags;
    window->kind = i_kind(flags);
    window->role = ENUM_MAX(gui_role_t);
    window->destroy_main_view = TRUE;
    window->handle = -1;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    window->work.g_x = (short)(dx + 40);
    window->work.g_y = (short)(dy + 40);
    window->work.g_w = 200;
    window->work.g_h = 150;
    _ostabstop_init(&window->tabstop, window);
    if (i_WINDOWS == NULL)
        i_WINDOWS = arrpt_create(OSWindow);
    arrpt_append(i_WINDOWS, window, OSWindow);
    return window;
}

/*---------------------------------------------------------------------------*/

OSWindow *oswindow_managed(void *native_ptr)
{
    unref(native_ptr);
    cassert(FALSE);
    return NULL;
}

/*---------------------------------------------------------------------------*/

static void i_close_aes(OSWindow *window)
{
    if (window->open == TRUE)
    {
        wind_close(window->handle);
        window->open = FALSE;
    }
    if (window->handle > 0)
    {
        wind_delete(window->handle);
        window->handle = -1;
    }
}

/*---------------------------------------------------------------------------*/

void oswindow_destroy(OSWindow **window)
{
    uint32_t pos;
    cassert_no_null(window);
    cassert_no_null(*window);
    i_close_aes(*window);
    if ((*window)->slider_control != NULL)
    {
        OSScrolls *scrolls = i_slider_scrolls(*window);
        if (scrolls != NULL && _osscrolls_horizontal(scrolls) != NULL)
            _osscroll_window(_osscrolls_horizontal(scrolls), NULL);
        if (scrolls != NULL && _osscrolls_vertical(scrolls) != NULL)
            _osscroll_window(_osscrolls_vertical(scrolls), NULL);
    }
    if ((*window)->destroy_main_view == TRUE && (*window)->main_panel != NULL)
    {
        OSPanel *panel = (*window)->main_panel;
        oswindow_detach_panel(*window, panel);
        _ospanel_destroy(&panel);
    }
    listener_destroy(&(*window)->OnMoved);
    listener_destroy(&(*window)->OnResize);
    listener_destroy(&(*window)->OnClose);
    _oswindow_hotkey_destroy(&(*window)->hotkeys);
    _ostabstop_remove(&(*window)->tabstop);
    if ((*window)->all_controls != NULL)
        arrpt_destroy(&(*window)->all_controls, NULL, OSControl);
    pos = arrpt_find(i_WINDOWS, *window, OSWindow);
    if (pos != UINT32_MAX)
        arrpt_delete(i_WINDOWS, pos, NULL, OSWindow);
    /* the list gone with the last window: NAppGUI's heap counts it */
    if (arrpt_size(i_WINDOWS, OSWindow) == 0)
        arrpt_destroy(&i_WINDOWS, NULL, OSWindow);
    _oscontrol_destroy(&(*window)->control);
    heap_delete(window, OSWindow);
}

/*---------------------------------------------------------------------------*/

void oswindow_OnMoved(OSWindow *window, Listener *listener)
{
    cassert_no_null(window);
    listener_update(&window->OnMoved, listener);
}

/*---------------------------------------------------------------------------*/

void oswindow_OnResize(OSWindow *window, Listener *listener)
{
    cassert_no_null(window);
    listener_update(&window->OnResize, listener);
}

/*---------------------------------------------------------------------------*/

void oswindow_OnClose(OSWindow *window, Listener *listener)
{
    cassert_no_null(window);
    listener_update(&window->OnClose, listener);
}

/*---------------------------------------------------------------------------*/

static bool_t i_close(OSWindow *window, const gui_close_t close_origin);

/* the window asked to close, as its closer does (the name menu's Quit, D83) */
void _oswindow_quit_request(OSWindow *window)
{
    cassert_no_null(window);
    i_close(window, ekGUI_CLOSE_BUTTON);
}

/*---------------------------------------------------------------------------*/

const char_t *_oswindow_title(const OSWindow *window)
{
    cassert_no_null(window);
    return window->title;
}

/*---------------------------------------------------------------------------*/

void oswindow_title(OSWindow *window, const char_t *text)
{
    cassert_no_null(window);
    str_copy_c(window->title, sizeof(window->title), text);
    if (window->handle > 0 && (window->kind & NAME))
        wind_set_str(window->handle, WF_NAME, window->title);
}

/*---------------------------------------------------------------------------*/

void oswindow_edited(OSWindow *window, const bool_t is_edited)
{
    unref(window);
    unref(is_edited);
}

/*---------------------------------------------------------------------------*/

void oswindow_movable(OSWindow *window, const bool_t is_movable)
{
    unref(window);
    unref(is_movable);
}

/*---------------------------------------------------------------------------*/

void oswindow_z_order(OSWindow *window, OSWindow *below_window)
{
    unref(below_window);
    if (window->open == TRUE)
        wind_set(window->handle, WF_TOP, 0, 0, 0, 0);
}

/*---------------------------------------------------------------------------*/

void oswindow_alpha(OSWindow *window, const real32_t alpha)
{
    unref(window);
    unref(alpha);
}

/*---------------------------------------------------------------------------*/

void oswindow_enable_mouse_events(OSWindow *window, const bool_t enabled)
{
    unref(window);
    unref(enabled);
}

/*---------------------------------------------------------------------------*/

void oswindow_hotkey(OSWindow *window, const vkey_t key, const uint32_t modifiers, Listener *listener)
{
    cassert_no_null(window);
    _oswindow_hotkey_set(&window->hotkeys, key, modifiers, listener);
}

/*---------------------------------------------------------------------------*/

void oswindow_taborder(OSWindow *window, OSControl *control)
{
    cassert_no_null(window);
    _ostabstop_list_add(&window->tabstop, control);
}

/*---------------------------------------------------------------------------*/

void oswindow_tabcycle(OSWindow *window, const bool_t cycle)
{
    cassert_no_null(window);
    window->tabstop.cycle = cycle;
}

/*---------------------------------------------------------------------------*/

gui_focus_t oswindow_tabstop(OSWindow *window, const bool_t next)
{
    cassert_no_null(window);
    if (next == TRUE)
        return _ostabstop_next(&window->tabstop, FALSE);
    else
        return _ostabstop_prev(&window->tabstop, FALSE);
}

/*---------------------------------------------------------------------------*/

gui_focus_t oswindow_focus(OSWindow *window, OSControl *control)
{
    cassert_no_null(window);
    cassert_no_null(control);
    return _ostabstop_move(&window->tabstop, control);
}

/*---------------------------------------------------------------------------*/

OSControl *oswindow_get_focus(const OSWindow *window)
{
    cassert_no_null(window);
    return window->tabstop.current;
}

/*---------------------------------------------------------------------------*/

gui_tab_t oswindow_info_focus(const OSWindow *window, void **next_ctrl)
{
    cassert_no_null(window);
    return _ostabstop_info_focus(&window->tabstop, next_ctrl);
}

/*---------------------------------------------------------------------------*/

void oswindow_attach_panel(OSWindow *window, OSPanel *panel)
{
    OSControl *control = (OSControl *)panel;
    cassert_no_null(window);
    cassert(window->main_panel == NULL);
    window->main_panel = panel;
    control->parent = &window->control;
    _ospanel_placed(panel);
}

/*---------------------------------------------------------------------------*/

void oswindow_detach_panel(OSWindow *window, OSPanel *panel)
{
    OSControl *control = (OSControl *)panel;
    cassert_no_null(window);
    cassert(window->main_panel == panel);
    control->parent = NULL;
    window->main_panel = NULL;
}

/*---------------------------------------------------------------------------*/

void oswindow_attach_window(OSWindow *parent_window, OSWindow *child_window)
{
    unref(parent_window);
    unref(child_window);
}

/*---------------------------------------------------------------------------*/

void oswindow_detach_window(OSWindow *parent_window, OSWindow *child_window)
{
    unref(parent_window);
    unref(child_window);
}

/*---------------------------------------------------------------------------*/

/* the window's outer rectangle of its work area, kept on the desktop */
static void i_outer(const OSWindow *window, GRECT *outer)
{
    short dx, dy, dw, dh;
    wind_calc(WC_BORDER, window->kind, window->work.g_x, window->work.g_y, window->work.g_w, window->work.g_h, &outer->g_x, &outer->g_y, &outer->g_w, &outer->g_h);
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
    if (outer->g_x + outer->g_w > dx + dw)
        outer->g_x = (short)(dx + dw - outer->g_w);
    if (outer->g_y + outer->g_h > dy + dh)
        outer->g_y = (short)(dy + dh - outer->g_h);
    if (outer->g_x < dx)
        outer->g_x = dx;
    if (outer->g_y < dy)
        outer->g_y = dy;
}

/*---------------------------------------------------------------------------*/

static void i_open(OSWindow *window)
{
    GRECT o;
    cassert_no_null(window);
    if (window->open == TRUE)
    {
        wind_set(window->handle, WF_TOP, 0, 0, 0, 0);
        return;
    }
    if (window->handle <= 0)
        i_sliders_decide(window);
    i_outer(window, &o);
    if (window->handle <= 0)
    {
        short dx, dy, dw, dh;
        wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);
        window->handle = wind_create(window->kind, dx, dy, dw, dh);
        if (window->handle <= 0)
            return;
        if (window->kind & NAME)
            wind_set_str(window->handle, WF_NAME, window->title);
    }
    wind_open(window->handle, o.g_x, o.g_y, o.g_w, o.g_h);
    wind_get(window->handle, WF_WORKXYWH, &window->work.g_x, &window->work.g_y, &window->work.g_w, &window->work.g_h);
    if (getenv("NAPPGUI_TRACE") != NULL)    /* Bare-metal edition (C9b6b): where it is, for a gate (tests/qemu/nap64.py) */
    {
        /* GemX: where the AES put it (moved in to fit the desktop), and its work area, for the gates' clicks */
        GRECT c;
        wind_get(window->handle, WF_CURRXYWH, &c.g_x, &c.g_y, &c.g_w, &c.g_h);
        printf("NAPPGUI: window \"%s\" at %d,%d %dx%d, work %d,%d %dx%d\n", window->title, c.g_x, c.g_y, c.g_w, c.g_h,
               window->work.g_x, window->work.g_y, window->work.g_w, window->work.g_h);
        fflush(stdout);
    }
    i_sliders_apply(window);
    window->open = TRUE;
    if (window->main_panel != NULL)
        _ospanel_placed(window->main_panel);
    if (window->menu != NULL)
        _oswindow_set_menubar(window, window->menu);
}

/*---------------------------------------------------------------------------*/

void oswindow_launch(OSWindow *window, OSWindow *parent_window)
{
    unref(parent_window);
    window->role = ekGUI_ROLE_MAIN;
    i_open(window);
    _ostabstop_restore(&window->tabstop);
}

/*---------------------------------------------------------------------------*/

void oswindow_launch_overlay(OSWindow *window, OSWindow *parent_window, const real32_t x, const real32_t y, const align_t halign, const align_t valign)
{
    GRECT pw;
    int32_t lx = (int32_t)x, ly = (int32_t)y;
    cassert_no_null(window);
    cassert_no_null(parent_window);
    _oswindow_work(parent_window, &pw);
    if (halign == ekRIGHT)
        lx -= window->work.g_w;
    else if (halign == ekCENTER)
        lx -= window->work.g_w / 2;
    if (valign == ekBOTTOM)
        ly -= window->work.g_h;
    else if (valign == ekCENTER)
        ly -= window->work.g_h / 2;
    window->work.g_x = (short)(pw.g_x + lx);
    window->work.g_y = (short)(pw.g_y + ly);
    window->role = ekGUI_ROLE_OVERLAY;
    i_open(window);
    _ostabstop_restore(&window->tabstop);
}

/*---------------------------------------------------------------------------*/

void oswindow_hide(OSWindow *window, OSWindow *parent_window)
{
    unref(parent_window);
    window->role = ENUM_MAX(gui_role_t);
    if (window->open == TRUE)
    {
        wind_close(window->handle);
        window->open = FALSE;
    }
}

/*---------------------------------------------------------------------------*/

uint32_t oswindow_launch_modal(OSWindow *window, OSWindow *parent_window)
{
    cassert_no_null(window);
    window->role = ekGUI_ROLE_MODAL;
    window->modal = TRUE;
    if (parent_window != NULL && window->open == FALSE)
    {
        /* centred over its parent */
        GRECT pw;
        _oswindow_work(parent_window, &pw);
        window->work.g_x = (short)(pw.g_x + (pw.g_w - window->work.g_w) / 2);
        window->work.g_y = (short)(pw.g_y + (pw.g_h - window->work.g_h) / 2);
    }
    if (i_MODALS == NULL)
        i_MODALS = arrpt_create(OSWindow);
    arrpt_append(i_MODALS, window, OSWindow);
    i_open(window);
    _ostabstop_restore(&window->tabstop);
    while (window->modal == TRUE && i_APP_TERMINATE == FALSE)
        _osgui_dispatch(10);
    arrpt_delete(i_MODALS, arrpt_find(i_MODALS, window, OSWindow), NULL, OSWindow);
    if (arrpt_size(i_MODALS, OSWindow) == 0)
        arrpt_destroy(&i_MODALS, NULL, OSWindow);
    if (parent_window != NULL && parent_window->open == TRUE)
    {
        wind_set(parent_window->handle, WF_TOP, 0, 0, 0, 0);
        _ostabstop_restore(&parent_window->tabstop);
    }
    return window->modal_return;
}

/*---------------------------------------------------------------------------*/

void oswindow_stop_modal(OSWindow *window, const uint32_t return_value)
{
    cassert_no_null(window);
    window->modal_return = return_value;
    window->role = ENUM_MAX(gui_role_t);
    window->modal = FALSE;
    if (!(window->flags & ekWINDOW_MODAL_NOHIDE) && window->open == TRUE)
    {
        wind_close(window->handle);
        window->open = FALSE;
    }
}

/*---------------------------------------------------------------------------*/

bool_t oswindow_get_maximize(const OSWindow *window)
{
    short x, y, w, h, fx, fy, fw, fh;
    cassert_no_null(window);
    if (window->open == FALSE)
        return FALSE;
    wind_get(window->handle, WF_CURRXYWH, &x, &y, &w, &h);
    wind_get(window->handle, WF_FULLXYWH, &fx, &fy, &fw, &fh);
    return (bool_t)(x == fx && y == fy && w == fw && h == fh);
}

/*---------------------------------------------------------------------------*/

static void i_resized(OSWindow *window, const bool_t user);

void oswindow_maximize(OSWindow *window)
{
    short fx, fy, fw, fh;
    cassert_no_null(window);
    if (window->open == TRUE && (window->flags & ekWINDOW_RESIZE))
    {
        wind_get(window->handle, WF_FULLXYWH, &fx, &fy, &fw, &fh);
        wind_set(window->handle, WF_CURRXYWH, fx, fy, fw, fh);
        i_resized(window, TRUE);
    }
}

/*---------------------------------------------------------------------------*/

bool_t oswindow_get_minimize(const OSWindow *window)
{
    unref(window);
    return FALSE;
}

/*---------------------------------------------------------------------------*/

void oswindow_minimize(OSWindow *window)
{
    unref(window);
}

/*---------------------------------------------------------------------------*/

void oswindow_get_origin(const OSWindow *window, real32_t *x, real32_t *y)
{
    GRECT o;
    cassert_no_null(window);
    if (window->open == TRUE)
        wind_get(window->handle, WF_CURRXYWH, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    else
        i_outer(window, &o);
    *x = (real32_t)o.g_x;
    *y = (real32_t)o.g_y;
}

/*---------------------------------------------------------------------------*/

void oswindow_origin(OSWindow *window, const real32_t x, const real32_t y)
{
    GRECT o;
    cassert_no_null(window);
    wind_calc(WC_BORDER, window->kind, window->work.g_x, window->work.g_y, window->work.g_w, window->work.g_h, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    window->work.g_x = (short)(window->work.g_x + (short)x - o.g_x);
    window->work.g_y = (short)(window->work.g_y + (short)y - o.g_y);
    if (window->open == TRUE)
    {
        i_outer(window, &o);
        wind_set(window->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
        wind_get(window->handle, WF_WORKXYWH, &window->work.g_x, &window->work.g_y, &window->work.g_w, &window->work.g_h);
        if (window->main_panel != NULL)
            _ospanel_placed(window->main_panel);
    }
}

/*---------------------------------------------------------------------------*/

void oswindow_get_size(const OSWindow *window, real32_t *width, real32_t *height)
{
    GRECT o;
    cassert_no_null(window);
    if (window->open == TRUE)
        wind_get(window->handle, WF_CURRXYWH, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    else
        wind_calc(WC_BORDER, window->kind, window->work.g_x, window->work.g_y, window->work.g_w, window->work.g_h, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    *width = (real32_t)o.g_w;
    *height = (real32_t)o.g_h;
}

/*---------------------------------------------------------------------------*/

void oswindow_client_size(OSWindow *window, const real32_t width, const real32_t height)
{
    cassert_no_null(window);
    window->work.g_w = (short)width;
    window->work.g_h = (short)height;
    if (window->open == TRUE)
    {
        GRECT o;
        i_outer(window, &o);
        wind_set(window->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
        wind_get(window->handle, WF_WORKXYWH, &window->work.g_x, &window->work.g_y, &window->work.g_w, &window->work.g_h);
        if (window->main_panel != NULL)
            _ospanel_placed(window->main_panel);
        _oswindow_redraw_rect(window, &window->work);
    }
}

/*---------------------------------------------------------------------------*/

void oswindow_set_default_pushbutton(OSWindow *window, OSButton *button)
{
    cassert_no_null(window);
    window->tabstop.defbutton = _oswindow_apply_default_button(window, button);
}

/*---------------------------------------------------------------------------*/

void oswindow_set_cursor(OSWindow *window, Cursor *cursor)
{
    cassert_no_null(window);
    window->cursor = cursor;
    graf_mouse(_osglobals_cursor_form(cursor), NULL);
}

/*---------------------------------------------------------------------------*/

void oswindow_property(OSWindow *window, const gui_prop_t property, const void *value)
{
    cassert_no_null(window);
    unref(value);
    switch (property)
    {
    case ekGUI_PROP_CHILDREN:
        window->destroy_main_view = FALSE;
        break;
    default:
        break;
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_widget_set_focus(OSWindow *window, OSWidget *widget)
{
    OSControl *control = (OSControl *)widget;
    cassert_no_null(window);
    if (window->focus != control)
    {
        OSControl *before = window->focus;
        window->focus = control;
        if (before != NULL && before->vt != NULL && before->vt->focus != NULL)
            before->vt->focus(before, FALSE);
        if (control != NULL && control->vt != NULL && control->vt->focus != NULL)
            control->vt->focus(control, TRUE);
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_find_all_controls(OSWindow *window, ArrPt(OSControl) *controls)
{
    cassert_no_null(window);
    if (window->main_panel != NULL)
        _ospanel_find_all(window->main_panel, controls);
}

/*---------------------------------------------------------------------------*/

const ArrPt(OSControl) *_oswindow_get_all_controls(const OSWindow *window)
{
    OSWindow *w = (OSWindow *)window;
    cassert_no_null(window);
    if (w->all_controls == NULL)
        w->all_controls = arrpt_create(OSControl);
    arrpt_clear(w->all_controls, NULL, OSControl);
    _oswindow_find_all_controls(w, w->all_controls);
    return w->all_controls;
}

/*---------------------------------------------------------------------------*/

void _oswindow_set_app(void *app, void *icon)
{
    unref(app);
    unref(icon);
}

/*---------------------------------------------------------------------------*/

void _oswindow_set_app_terminate(void)
{
    i_APP_TERMINATE = TRUE;
    _osgui_quit_loop();
}

/*---------------------------------------------------------------------------*/

void _oswindow_work(const OSWindow *window, GRECT *work)
{
    cassert_no_null(window);
    *work = window->work;
}

/*---------------------------------------------------------------------------*/

short _oswindow_handle(const OSWindow *window)
{
    cassert_no_null(window);
    return window->handle;
}

/*---------------------------------------------------------------------------*/

bool_t _oswindow_is_open(const OSWindow *window)
{
    cassert_no_null(window);
    return window->open;
}

/*---------------------------------------------------------------------------*/

void _oswindow_redraw_rect(OSWindow *window, const GRECT *rect)
{
    GRECT area, v;
    cassert_no_null(window);
    if (window->open == FALSE)
        return;
    if (_oscontrol_intersect(rect, &window->work, &area) == FALSE)
        return;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(window->handle, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    while (v.g_w > 0 && v.g_h > 0)
    {
        GRECT c;
        if (_oscontrol_intersect(&v, &area, &c) == TRUE)
        {
            /* the paper where the main panel is not: it paints its own (bare-metal edition: no colour under it, shown while a
             * slow view in it is drawn) */
            OSControl *panel = (OSControl *)window->main_panel;
            if (panel != NULL && panel->visible == TRUE)
            {
                GRECT pr;
                _oscontrol_screen_rect(panel, &pr);
                _osgui_fill_around(&c, _osglobals_back_color(), &pr, 1);
                _ospanel_draw(window->main_panel, &c);
            }
            else
            {
                _osgui_fill(&c, _osglobals_back_color(), &c);
            }
        }
        wind_get(window->handle, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/*---------------------------------------------------------------------------*/

void _oswindow_redraw_all(void)
{
    if (i_WINDOWS != NULL)
    {
        arrpt_foreach(window, i_WINDOWS, OSWindow)
            _oswindow_redraw_rect(window, &window->work);
        arrpt_end()
    }
}

/*---------------------------------------------------------------------------*/

OSWindow *_oswindow_from_handle(const short handle)
{
    if (i_WINDOWS != NULL && handle > 0)
    {
        arrpt_foreach(window, i_WINDOWS, OSWindow)
            if (window->handle == handle)
                return window;
        arrpt_end()
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/

OSWindow *_oswindow_top(void)
{
    short top = 0, d;
    wind_get(0, WF_TOP, &top, &d, &d, &d);
    return _oswindow_from_handle(top);
}

/*---------------------------------------------------------------------------*/

OSWindow *_oswindow_modal(void)
{
    if (i_MODALS != NULL && arrpt_size(i_MODALS, OSWindow) > 0)
        return arrpt_last(i_MODALS, OSWindow);
    return NULL;
}

/*---------------------------------------------------------------------------*/

static bool_t i_close(OSWindow *window, const gui_close_t close_origin)
{
    bool_t closed = TRUE;
    cassert_no_null(window);
    if (close_origin == ekGUI_CLOSE_INTRO)
        closed = _ostabstop_can_close_window(&window->tabstop);
    if (closed == TRUE && window->OnClose != NULL)
    {
        EvWinClose params;
        params.origin = close_origin;
        listener_event(window->OnClose, ekGUI_EVENT_WND_CLOSE, window, &params, &closed, OSWindow, EvWinClose, bool_t);
    }
    if (closed == TRUE && window->open == TRUE && window->modal == FALSE)
    {
        wind_close(window->handle);
        window->open = FALSE;
    }
    return closed;
}

/*---------------------------------------------------------------------------*/

/* the work area as the AES has it now; the panel laid out again (OnResize) */
static void i_resized(OSWindow *window, const bool_t user)
{
    GRECT before = window->work;
    wind_get(window->handle, WF_WORKXYWH, &window->work.g_x, &window->work.g_y, &window->work.g_w, &window->work.g_h);
    if (user == TRUE && (window->work.g_w != before.g_w || window->work.g_h != before.g_h) && window->OnResize != NULL)
    {
        EvSize params, result;
        params.width = (real32_t)window->work.g_w;
        params.height = (real32_t)window->work.g_h;
        result = params;
        listener_event(window->OnResize, ekGUI_EVENT_WND_SIZING, window, &params, &result, OSWindow, EvSize, EvSize);
        listener_event(window->OnResize, ekGUI_EVENT_WND_SIZE, window, &result, NULL, OSWindow, EvSize, void);
    }
    if (window->main_panel != NULL)
        _ospanel_placed(window->main_panel);
    _oswindow_redraw_rect(window, &window->work);
}

/*---------------------------------------------------------------------------*/

void _oswindow_message(OSWindow *window, const short *msg)
{
    if (window == NULL)
        return;
    switch (msg[0])
    {
    case WM_REDRAW:
    {
        GRECT r = {msg[4], msg[5], msg[6], msg[7]};
        _oswindow_redraw_rect(window, &r);
        break;
    }
    case WM_TOPPED:
        if (_oswindow_modal() == NULL || _oswindow_modal() == window)
        {
            wind_set(window->handle, WF_TOP, 0, 0, 0, 0);
            _ostabstop_restore(&window->tabstop);
        }
        break;
    case WM_CLOSED:
        if (_oswindow_modal() == NULL || _oswindow_modal() == window)
            i_close(window, ekGUI_CLOSE_BUTTON);
        break;
    case WM_MOVED:
        wind_set(window->handle, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        wind_get(window->handle, WF_WORKXYWH, &window->work.g_x, &window->work.g_y, &window->work.g_w, &window->work.g_h);
        if (window->main_panel != NULL)
            _ospanel_placed(window->main_panel);
        if (window->OnMoved != NULL)
        {
            EvPos p;
            p.x = (real32_t)msg[4];
            p.y = (real32_t)msg[5];
            listener_event(window->OnMoved, ekGUI_EVENT_WND_MOVED, window, &p, NULL, OSWindow, EvPos, void);
        }
        break;
    case WM_SIZED:
        wind_set(window->handle, WF_CURRXYWH, msg[4], msg[5], msg[6], msg[7]);
        i_resized(window, TRUE);
        break;
    case WM_FULLED:
    {
        short fx, fy, fw, fh;
        wind_get(window->handle, WF_FULLXYWH, &fx, &fy, &fw, &fh);
        wind_set(window->handle, WF_CURRXYWH, fx, fy, fw, fh);
        i_resized(window, TRUE);
        break;
    }
    case WM_ARROWED:
    case WM_HSLID:
    case WM_VSLID:
        i_slider_message(window, msg);
        break;
    case MN_SELECTED:
        _osmenu_selected(window->menu, msg[3], msg[4]);
        break;
    default:
        break;
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_press(OSWindow *window, const EVNT *ev)
{
    OSControl *control;
    cassert_no_null(window);
    if (window->open == FALSE || window->main_panel == NULL)
        return;
    /* a press in a window not on top tops it first, as GEM's */
    if (_oswindow_top() != window)
    {
        wind_set(window->handle, WF_TOP, 0, 0, 0, 0);
        _ostabstop_restore(&window->tabstop);
    }
    control = _ospanel_find(window->main_panel, ev->mx, ev->my);
    if (control == NULL)
        return;
    if (control->type != ekGUI_TYPE_PANEL && _oscontrol_widget_enable((OSWidget *)control) == FALSE)
        return;
    if (control->type != ekGUI_TYPE_PANEL && control->can_focus == TRUE)
    {
        if (_ostabstop_mouse_down(&window->tabstop, control) == FALSE)
            return;
    }
    if (control->vt != NULL && control->vt->press != NULL)
        control->vt->press(control, ev);
}

/*---------------------------------------------------------------------------*/

void _oswindow_key(OSWindow *window, const EVNT *ev)
{
    uint8_t c = (uint8_t)ev->key;
    uint8_t scan = (uint8_t)((uint16_t)ev->key >> 8);
    OSControl *focus;
    cassert_no_null(window);
    if (c == 9 || scan == 0x0F)
    {
        if (_ostabstop_capture_tab(&window->tabstop) == FALSE)
        {
            if (ev->kstate & 3)
                _ostabstop_prev(&window->tabstop, TRUE);
            else
                _ostabstop_next(&window->tabstop, TRUE);
            return;
        }
    }
    else if (c == 27 || scan == 0x01)
    {
        if (window->flags & ekWINDOW_ESC)
        {
            i_close(window, ekGUI_CLOSE_ESC);
            return;
        }
    }
    else if (c == 13 || scan == 0x1C || scan == 0x72)
    {
        if (_ostabstop_capture_return(&window->tabstop) == FALSE)
        {
            if (window->tabstop.defbutton != NULL || (window->flags & ekWINDOW_RETURN))
            {
                if (window->tabstop.defbutton != NULL)
                    _osbutton_command(window->tabstop.defbutton);
                if (window->flags & ekWINDOW_RETURN)
                    i_close(window, ekGUI_CLOSE_INTRO);
                return;
            }
            /* no default button, no Return that closes: the control with the focus has it -- a view's
             * OnKeyDown (Commander's Enter, D127) */
        }
    }

    if (window->hotkeys != NULL)
    {
        vkey_t key = _osgui_vkey(ev->key);
        uint32_t modifiers = _osgui_modifiers(ev->kstate);
        if (key != ENUM_MAX(vkey_t) && _oswindow_hotkey_process(window, window->hotkeys, key, modifiers) == TRUE)
            return;
    }

    if (window->menu != NULL)
    {
        vkey_t key = _osgui_vkey(ev->key);
        if (key != ENUM_MAX(vkey_t) && _osmenu_shortcut(window->menu, key, _osgui_modifiers(ev->kstate)) == TRUE)
            return;
    }

    focus = window->focus;
    if (focus != NULL && focus->vt != NULL && focus->vt->key != NULL)
        focus->vt->key(focus, ev);
}

/*---------------------------------------------------------------------------*/

void _oswindow_mouse(OSWindow *window, const int16_t x, const int16_t y)
{
    OSControl *control = NULL;
    cassert_no_null(window);
    if (window->open == TRUE && window->main_panel != NULL && _oscontrol_inside(&window->work, x, y) == TRUE)
        control = _ospanel_find(window->main_panel, x, y);
    if (control != window->hover)
    {
        if (window->hover != NULL && window->hover->vt != NULL && window->hover->vt->mouse != NULL)
            window->hover->vt->mouse(window->hover, x, y, ekOSMOUSE_EXIT);
        window->hover = control;
        if (control != NULL && control->vt != NULL && control->vt->mouse != NULL)
            control->vt->mouse(control, x, y, ekOSMOUSE_ENTER);
    }
    else if (control != NULL && control->vt != NULL && control->vt->mouse != NULL)
    {
        control->vt->mouse(control, x, y, ekOSMOUSE_MOVE);
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_wheel(OSWindow *window, const int16_t x, const int16_t y, const int16_t delta)
{
    OSControl *control = NULL;
    cassert_no_null(window);
    if (window->open == TRUE && window->main_panel != NULL)
        control = _ospanel_find(window->main_panel, x, y);
    while (control != NULL && control->type != ekGUI_TYPE_WINDOW)
    {
        if (control->vt != NULL && control->vt->wheel != NULL && control->vt->wheel(control, x, y, delta) == TRUE)
            break;
        control = control->parent;
    }
}

/*---------------------------------------------------------------------------*/

void _oswindow_set_focus_control(OSWindow *window, OSControl *control)
{
    cassert_no_null(window);
    _ostabstop_move(&window->tabstop, control);
}

/*---------------------------------------------------------------------------*/

void _oswindow_unset_focus(OSWindow *window)
{
    cassert_no_null(window);
    _oswindow_widget_set_focus(window, NULL);
}

/*---------------------------------------------------------------------------*/

OSMenu *_oswindow_menu(const OSWindow *window)
{
    cassert_no_null(window);
    return window->menu;
}

/*---------------------------------------------------------------------------*/

void _oswindow_store_menu(OSWindow *window, OSMenu *menu)
{
    cassert_no_null(window);
    window->menu = menu;
}

/*---------------------------------------------------------------------------*/

bool_t _oswindow_mouse_down(OSControl *control)
{
    OSWindow *window = _oscontrol_window(control);
    if (window != NULL)
        return _ostabstop_mouse_down(&window->tabstop, control);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

void _oswindow_release_transient_focus(OSControl *control)
{
    OSWindow *window = _oscontrol_window(control);
    if (window != NULL)
        _ostabstop_release_transient(&window->tabstop, control);
}
