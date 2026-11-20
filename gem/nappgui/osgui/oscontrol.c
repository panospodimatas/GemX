/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): what every control
 * shares.  A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oscontrol.c
 *
 * A control's place is its frame in its parent's coordinates, its parent
 * a panel (scrolled, maybe) or, for a window's panel, the window: its
 * place on the screen is found walking up to the window's work area.  Its
 * objects (a tree of its own) are placed there when it is drawn or worked,
 * and drawn by objc_draw clipped to the rectangle given (the window's
 * visible rectangles, its parents' frames).
 */

#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "osgui_gemx.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <core/heap.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <string.h>

/*---------------------------------------------------------------------------*/

void _oscontrol_init(OSControl *control, const gui_type_t type, const OSCtrlVt *vt, const uint32_t nobjs)
{
    cassert_no_null(control);
    control->type = type;
    control->vt = vt;
    control->parent = NULL;
    control->x = 0;
    control->y = 0;
    control->width = 0;
    control->height = 0;
    control->visible = TRUE;
    control->enabled = TRUE;
    control->can_focus = FALSE;
    control->tree = NULL;
    if (nobjs > 0)
    {
        uint32_t i;
        control->tree = cast(bmem_malloc(nobjs * sizeof(OBJECT)), OBJECT);
        bmem_zero_n(control->tree, nobjs, OBJECT);
        for (i = 0; i < nobjs; ++i)
        {
            control->tree[i].ob_next = -1;
            control->tree[i].ob_head = -1;
            control->tree[i].ob_tail = -1;
            control->tree[i].ob_type = G_IBOX;
        }
        control->tree[nobjs - 1].ob_flags |= OF_LASTOB;
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_destroy(OSControl *control)
{
    cassert_no_null(control);
    if (control->tree != NULL)
    {
        bmem_free(cast(control->tree, byte_t));
        control->tree = NULL;
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_attach(OSControl *control, OSPanel *panel)
{
    _ospanel_attach_control(panel, control);
}

/*---------------------------------------------------------------------------*/

void _oscontrol_detach(OSControl *control, OSPanel *panel)
{
    _ospanel_detach_control(panel, control);
}

/*---------------------------------------------------------------------------*/

void _oscontrol_set_visible(OSControl *control, const bool_t visible)
{
    cassert_no_null(control);
    if (control->visible != visible)
    {
        control->visible = visible;
        if (control->parent != NULL)
        {
            /* the parent's area there: shown or uncovered */
            OSWindow *window = _oscontrol_window(control);
            if (window != NULL && _oscontrol_shown(control->parent) == TRUE)
            {
                GRECT r;
                _oscontrol_screen_rect(control, &r);
                _oswindow_redraw_rect(window, &r);
            }
        }
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_set_enabled(OSControl *control, const bool_t enabled)
{
    cassert_no_null(control);
    if (control->enabled != enabled)
    {
        control->enabled = enabled;
        if (control->tree != NULL)
            _oscontrol_tree_state(control, 0, OS_DISABLED, !enabled);
        _oscontrol_redraw(control);
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_get_origin(const OSControl *control, real32_t *x, real32_t *y)
{
    cassert_no_null(control);
    ptr_assign(x, (real32_t)control->x);
    ptr_assign(y, (real32_t)control->y);
}

/*---------------------------------------------------------------------------*/

void _oscontrol_get_size(const OSControl *control, real32_t *width, real32_t *height)
{
    cassert_no_null(control);
    ptr_assign(width, (real32_t)control->width);
    ptr_assign(height, (real32_t)control->height);
}

/*---------------------------------------------------------------------------*/

void _oscontrol_set_frame(OSControl *control, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    int32_t nx = (int32_t)x, ny = (int32_t)y, nw = (int32_t)width, nh = (int32_t)height;
    cassert_no_null(control);
    if (nx != control->x || ny != control->y || nw != control->width || nh != control->height)
    {
        OSWindow *window = _oscontrol_window(control);
        bool_t shown = (bool_t)(window != NULL && _oscontrol_shown(control) == TRUE);
        GRECT before;
        if (shown == TRUE)
            _oscontrol_screen_rect(control, &before);
        control->x = nx;
        control->y = ny;
        control->width = nw;
        control->height = nh;
        if (control->type == ekGUI_TYPE_PANEL)
            _ospanel_placed((OSPanel *)control);
        else if (control->vt != NULL && control->vt->placed != NULL)
            control->vt->placed(control);
        if (shown == TRUE)
        {
            GRECT after;
            _oscontrol_screen_rect(control, &after);
            _oswindow_redraw_rect(window, &before);
            _oswindow_redraw_rect(window, &after);
        }
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_screen(const OSControl *control, int16_t *x, int16_t *y)
{
    int32_t sx = 0, sy = 0;
    const OSControl *c = control;
    cassert_no_null(control);
    while (c != NULL)
    {
        if (c->type == ekGUI_TYPE_WINDOW)
        {
            GRECT work;
            _oswindow_work((const OSWindow *)c, &work);
            sx += work.g_x;
            sy += work.g_y;
            break;
        }
        sx += c->x;
        sy += c->y;
        if (c->parent != NULL && c->parent->type == ekGUI_TYPE_PANEL)
        {
            int32_t scx = 0, scy = 0;
            _ospanel_scroll_pos((const OSPanel *)c->parent, &scx, &scy);
            sx -= scx;
            sy -= scy;
        }
        c = c->parent;
    }
    *x = (int16_t)sx;
    *y = (int16_t)sy;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_screen_rect(const OSControl *control, GRECT *rect)
{
    _oscontrol_screen(control, &rect->g_x, &rect->g_y);
    rect->g_w = (short)control->width;
    rect->g_h = (short)control->height;
}

/*---------------------------------------------------------------------------*/

OSWindow *_oscontrol_window(const OSControl *control)
{
    const OSControl *c = control;
    while (c != NULL)
    {
        if (c->type == ekGUI_TYPE_WINDOW)
            return (OSWindow *)c;
        c = c->parent;
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/

bool_t _oscontrol_shown(const OSControl *control)
{
    const OSControl *c = control;
    while (c != NULL)
    {
        if (c->type == ekGUI_TYPE_WINDOW)
            return _oswindow_is_open((const OSWindow *)c);
        if (c->visible == FALSE)
            return FALSE;
        c = c->parent;
    }
    return FALSE;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_redraw(OSControl *control)
{
    OSWindow *window = _oscontrol_window(control);
    if (window != NULL && _oscontrol_shown(control) == TRUE)
    {
        GRECT r;
        _oscontrol_screen_rect(control, &r);
        _oswindow_redraw_rect(window, &r);
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_place_tree(OSControl *control)
{
    cassert_no_null(control);
    if (control->tree != NULL)
    {
        int16_t x, y;
        _oscontrol_screen(control, &x, &y);
        control->tree[0].ob_x = x;
        control->tree[0].ob_y = y;
        control->tree[0].ob_width = (short)control->width;
        control->tree[0].ob_height = (short)control->height;
    }
}

/*---------------------------------------------------------------------------*/

void _oscontrol_tree_state(OSControl *control, const uint16_t obj, const uint16_t state, const bool_t on)
{
    cassert_no_null(control);
    cassert_no_null(control->tree);
    if (on == TRUE)
        control->tree[obj].ob_state |= state;
    else
        control->tree[obj].ob_state &= (uint16_t)~state;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_draw_tree(OSControl *control, const GRECT *clip)
{
    cassert_no_null(control);
    if (control->tree != NULL)
    {
        _oscontrol_place_tree(control);
        objc_draw(control->tree, 0, MAX_DEPTH, clip->g_x, clip->g_y, clip->g_w, clip->g_h);
    }
}

/*---------------------------------------------------------------------------*/

bool_t _oscontrol_intersect(const GRECT *a, const GRECT *b, GRECT *out)
{
    int16_t x1 = a->g_x > b->g_x ? a->g_x : b->g_x;
    int16_t y1 = a->g_y > b->g_y ? a->g_y : b->g_y;
    int16_t x2 = (int16_t)(a->g_x + a->g_w < b->g_x + b->g_w ? a->g_x + a->g_w : b->g_x + b->g_w);
    int16_t y2 = (int16_t)(a->g_y + a->g_h < b->g_y + b->g_h ? a->g_y + a->g_h : b->g_y + b->g_h);
    if (x2 <= x1 || y2 <= y1)
        return FALSE;
    out->g_x = x1;
    out->g_y = y1;
    out->g_w = (short)(x2 - x1);
    out->g_h = (short)(y2 - y1);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

bool_t _oscontrol_inside(const GRECT *rect, const int16_t x, const int16_t y)
{
    return (bool_t)(x >= rect->g_x && y >= rect->g_y && x < rect->g_x + rect->g_w && y < rect->g_y + rect->g_h);
}

/*---------------------------------------------------------------------------*/

char_t *_oscontrol_dup_str(const char_t *text)
{
    size_t n = strlen(text != NULL ? text : "");
    char_t *s = cast(bmem_malloc((uint32_t)n + 1), char_t);
    memcpy(s, text != NULL ? text : "", n + 1);
    return s;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_free_str(char_t **text)
{
    if (*text != NULL)
    {
        bmem_free(cast(*text, byte_t));
        *text = NULL;
    }
}

/*---------------------------------------------------------------------------*/

gui_type_t _oscontrol_type(const OSControl *control)
{
    cassert_no_null(control);
    return control->type;
}

/*---------------------------------------------------------------------------*/

OSControl *_oscontrol_parent(const OSControl *control)
{
    cassert_no_null(control);
    if (control->parent != NULL && control->parent->type == ekGUI_TYPE_WINDOW)
        return NULL;
    return control->parent;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_frame(const OSControl *control, OSFrame *rect)
{
    cassert_no_null(control);
    cassert_no_null(rect);
    rect->left = control->x;
    rect->top = control->y;
    rect->right = control->x + control->width;
    rect->bottom = control->y + control->height;
}

/*---------------------------------------------------------------------------*/

void _oscontrol_set_can_focus(OSControl *control, const bool_t can_focus)
{
    cassert_no_null(control);
    control->can_focus = can_focus;
}

/*---------------------------------------------------------------------------*/

OSWidget *_oscontrol_focus_widget(const OSControl *control)
{
    cassert_no_null(control);
    return (OSWidget *)control;
}

/*---------------------------------------------------------------------------*/

bool_t _oscontrol_widget_visible(const OSWidget *widget)
{
    const OSControl *control = (const OSControl *)widget;
    cassert_no_null(control);
    return _oscontrol_shown(control);
}

/*---------------------------------------------------------------------------*/

bool_t _oscontrol_widget_enable(const OSWidget *widget)
{
    const OSControl *control = (const OSControl *)widget;
    const OSControl *c = control;
    while (c != NULL && c->type != ekGUI_TYPE_WINDOW)
    {
        if (c->enabled == FALSE)
            return FALSE;
        c = c->parent;
    }
    return TRUE;
}
