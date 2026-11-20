/*
 * NAppGUI's osgui on GEM (G13, design.md D64): split views.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ossplit.c
 *
 * A split view holds two controls (panels, views, any) side by side or
 * one over the other, in its own coordinates, and between them the
 * divider whose rectangle NAppGUI's SplitView gives (track_area).  The
 * left button pressed on the divider is followed until let go: OnDrag
 * each time the mouse moves (ekGUI_EVENT_DRAG), then once more as it is
 * let go (ekGUI_EVENT_UP), the split view's coordinates; SplitView lays
 * the two controls out again.  Elsewhere the split view passes what it
 * gets -- a press, the mouse, the wheel -- to the control under the
 * mouse, as the window does to the controls of its panels.
 */

#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "../ossplit.h"
#include "../ossplit.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>

struct _ossplit_t
{
    OSControl control;
    uint32_t flags;
    int32_t div_x;
    int32_t div_y;
    int32_t div_width;
    int32_t div_height;
    OSControl *child1;
    OSControl *child2;
    OSControl *hover;
    int16_t mouse_st_x;
    int16_t mouse_st_y;
    Listener *OnDrag;
};

/*---------------------------------------------------------------------------*/

/* the divider on the screen */
static void i_div_rect(const OSSplit *split, GRECT *r)
{
    int16_t x, y;
    _oscontrol_screen(&split->control, &x, &y);
    r->g_x = (short)(x + split->div_x);
    r->g_y = (short)(y + split->div_y);
    r->g_w = (short)split->div_width;
    r->g_h = (short)split->div_height;
}

/*---------------------------------------------------------------------------*/

static void i_draw_child(OSControl *child, const GRECT *clip)
{
    if (child == NULL || child->visible == FALSE)
        return;
    if (child->type == ekGUI_TYPE_PANEL)
    {
        _ospanel_draw((OSPanel *)child, clip);
    }
    else
    {
        GRECT cr, cc;
        _oscontrol_screen_rect(child, &cr);
        if (child->vt != NULL && child->vt->draw != NULL && _oscontrol_intersect(&cr, clip, &cc) == TRUE)
            child->vt->draw(child, &cc);
    }
}

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    OSSplit *split = (OSSplit *)control;
    cassert_no_null(split);
    if (control->visible == FALSE)
        return;

    /* the divider: the window's background */
    if (split->div_width > 0 && split->div_height > 0)
    {
        GRECT d;
        i_div_rect(split, &d);
        _osgui_fill(&d, _osglobals_back_color(), clip);
    }

    i_draw_child(split->child1, clip);
    i_draw_child(split->child2, clip);
}

/*---------------------------------------------------------------------------*/

/* the control at x, y (the screen's) in one of the children (NULL: none) */
static OSControl *i_find_in(OSControl *child, const int16_t x, const int16_t y)
{
    if (child == NULL || child->visible == FALSE)
        return NULL;
    if (child->type == ekGUI_TYPE_PANEL)
    {
        return _ospanel_find((OSPanel *)child, x, y);
    }
    else
    {
        GRECT r;
        _oscontrol_screen_rect(child, &r);
        if (_oscontrol_inside(&r, x, y) == TRUE)
            return child;
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/

static OSControl *i_find(OSSplit *split, const int16_t x, const int16_t y)
{
    OSControl *found = i_find_in(split->child2, x, y);
    if (found == NULL)
        found = i_find_in(split->child1, x, y);
    return found;
}

/*---------------------------------------------------------------------------*/

static void i_drag_event(OSSplit *split, const uint32_t type, const int16_t x, const int16_t y)
{
    if (split->OnDrag != NULL)
    {
        int16_t sx, sy;
        EvMouse params;
        _oscontrol_screen(&split->control, &sx, &sy);
        params.x = (real32_t)(x - sx);
        params.y = (real32_t)(y - sy);
        params.lx = (real32_t)split->mouse_st_x;
        params.ly = (real32_t)split->mouse_st_y;
        params.button = ekGUI_MOUSE_LEFT;
        params.count = 0;
        params.modifiers = 0;
        params.tag = 0;
        listener_event(split->OnDrag, type, split, &params, NULL, OSSplit, EvMouse, void);
    }
}

/*---------------------------------------------------------------------------*/

static bool_t i_drag(void *data, const int16_t x, const int16_t y)
{
    OSSplit *split = (OSSplit *)data;
    cassert_no_null(split);
    i_drag_event(split, ekGUI_EVENT_DRAG, x, y);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSSplit *split = (OSSplit *)control;
    GRECT d;
    cassert_no_null(split);
    cassert_no_null(ev);
    i_div_rect(split, &d);
    if (d.g_w > 0 && d.g_h > 0 && _oscontrol_inside(&d, ev->mx, ev->my) == TRUE)
    {
        /* the divider dragged */
        short mx, my, mb, ks;
        int16_t sx, sy;
        _oscontrol_screen(&split->control, &sx, &sy);
        split->mouse_st_x = (int16_t)(ev->mx - sx);
        split->mouse_st_y = (int16_t)(ev->my - sy);
        _osgui_track(i_drag, split);
        graf_mkstate(&mx, &my, &mb, &ks);
        i_drag_event(split, ekGUI_EVENT_UP, mx, my);
        return TRUE;
    }
    else
    {
        /* the control under the mouse's, as the window gives it */
        OSControl *target = i_find(split, ev->mx, ev->my);
        if (target == NULL)
            return FALSE;
        if (target->type != ekGUI_TYPE_PANEL && _oscontrol_widget_enable((const OSWidget *)target) == FALSE)
            return TRUE;
        if (target->type != ekGUI_TYPE_PANEL && target->can_focus == TRUE)
        {
            if (_oswindow_mouse_down(target) == FALSE)
                return TRUE;
        }
        if (target->vt != NULL && target->vt->press != NULL)
            return target->vt->press(target, ev);
        return FALSE;
    }
}

/*---------------------------------------------------------------------------*/

static void i_mouse(OSControl *control, const int16_t x, const int16_t y, const osmouse_t how)
{
    OSSplit *split = (OSSplit *)control;
    OSControl *target = NULL;
    cassert_no_null(split);
    if (how != ekOSMOUSE_EXIT)
        target = i_find(split, x, y);

    if (target != split->hover)
    {
        if (split->hover != NULL && split->hover->vt != NULL && split->hover->vt->mouse != NULL)
            split->hover->vt->mouse(split->hover, x, y, ekOSMOUSE_EXIT);
        split->hover = target;
        if (target != NULL && target->vt != NULL && target->vt->mouse != NULL)
            target->vt->mouse(target, x, y, ekOSMOUSE_ENTER);
    }
    else if (target != NULL && target->vt != NULL && target->vt->mouse != NULL)
    {
        target->vt->mouse(target, x, y, ekOSMOUSE_MOVE);
    }
}

/*---------------------------------------------------------------------------*/

static bool_t i_wheel(OSControl *control, const int16_t x, const int16_t y, const int16_t delta)
{
    OSSplit *split = (OSSplit *)control;
    OSControl *c;
    cassert_no_null(split);
    c = i_find(split, x, y);
    /* up from the control under the mouse to the split view */
    while (c != NULL && c != control)
    {
        if (c->vt != NULL && c->vt->wheel != NULL && c->vt->wheel(c, x, y, delta) == TRUE)
            return TRUE;
        c = c->parent;
    }
    return FALSE;
}

/*---------------------------------------------------------------------------*/

static void i_placed_child(OSControl *child)
{
    if (child == NULL)
        return;
    if (child->type == ekGUI_TYPE_PANEL)
        _ospanel_placed((OSPanel *)child);
    else if (child->vt != NULL && child->vt->placed != NULL)
        child->vt->placed(child);
}

/*---------------------------------------------------------------------------*/

static void i_placed(OSControl *control)
{
    OSSplit *split = (OSSplit *)control;
    cassert_no_null(split);
    i_placed_child(split->child1);
    i_placed_child(split->child2);
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_SPLIT_VT = {i_draw, i_press, NULL, NULL, i_mouse, i_wheel, i_placed};

/*---------------------------------------------------------------------------*/

OSSplit *ossplit_create(const uint32_t flags)
{
    OSSplit *split = heap_new0(OSSplit);
    _oscontrol_init(&split->control, ekGUI_TYPE_SPLITVIEW, &i_SPLIT_VT, 0);
    split->flags = flags;
    return split;
}

/*---------------------------------------------------------------------------*/

void ossplit_destroy(OSSplit **view)
{
    cassert_no_null(view);
    cassert_no_null(*view);
    cassert((*view)->child1 == NULL);
    cassert((*view)->child2 == NULL);
    listener_destroy(&(*view)->OnDrag);
    _oscontrol_destroy(&(*view)->control);
    heap_delete(view, OSSplit);
}

/*---------------------------------------------------------------------------*/

void ossplit_attach_control(OSSplit *view, OSControl *control)
{
    cassert_no_null(view);
    cassert_no_null(control);
    cassert(control->parent == NULL);
    if (view->child1 == NULL)
    {
        view->child1 = control;
    }
    else
    {
        cassert(view->child2 == NULL);
        view->child2 = control;
    }

    control->parent = &view->control;
    i_placed_child(control);
    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

void ossplit_detach_control(OSSplit *view, OSControl *control)
{
    OSWindow *window;
    cassert_no_null(view);
    cassert_no_null(control);
    cassert(control->parent == &view->control);
    window = _oscontrol_window(control);
    if (window != NULL && _oscontrol_shown(control) == TRUE)
    {
        GRECT r;
        _oscontrol_screen_rect(control, &r);
        control->parent = NULL;
        _oswindow_redraw_rect(window, &r);
    }
    else
    {
        control->parent = NULL;
    }

    if (view->child1 == control)
    {
        view->child1 = NULL;
    }
    else
    {
        cassert(view->child2 == control);
        view->child2 = NULL;
    }

    /* the mouse was over it, or over a control in it */
    view->hover = NULL;
}

/*---------------------------------------------------------------------------*/

void ossplit_OnDrag(OSSplit *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnDrag, listener);
}

/*---------------------------------------------------------------------------*/

void ossplit_track_area(OSSplit *view, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(view);
    view->div_x = (int32_t)x;
    view->div_y = (int32_t)y;
    view->div_width = (int32_t)width;
    view->div_height = (int32_t)height;
}

/*---------------------------------------------------------------------------*/

void ossplit_attach(OSSplit *view, OSPanel *panel)
{
    _oscontrol_attach(&view->control, panel);
}

/*---------------------------------------------------------------------------*/

void ossplit_detach(OSSplit *view, OSPanel *panel)
{
    _oscontrol_detach(&view->control, panel);
}

/*---------------------------------------------------------------------------*/

void ossplit_visible(OSSplit *view, const bool_t visible)
{
    _oscontrol_set_visible(&view->control, visible);
}

/*---------------------------------------------------------------------------*/

void ossplit_enabled(OSSplit *view, const bool_t enabled)
{
    _oscontrol_set_enabled(&view->control, enabled);
}

/*---------------------------------------------------------------------------*/

void ossplit_size(const OSSplit *view, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&view->control, width, height);
}

/*---------------------------------------------------------------------------*/

void ossplit_origin(const OSSplit *view, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&view->control, x, y);
}

/*---------------------------------------------------------------------------*/

void ossplit_frame(OSSplit *view, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    _oscontrol_set_frame(&view->control, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

/* its two controls (NULL: none), for the window's list of its controls
 * (_ospanel_find_all should go into a split view's, as into a panel's) */
void _ossplit_children(OSSplit *view, OSControl **child1, OSControl **child2)
{
    cassert_no_null(view);
    cassert_no_null(child1);
    cassert_no_null(child2);
    *child1 = view->child1;
    *child2 = view->child2;
}
