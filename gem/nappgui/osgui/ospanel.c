/*
 * NAppGUI's osgui on GEM (G13, design.md D64): panels.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ospanel.c
 *
 * A panel holds controls (and panels) in its own coordinates, which a
 * scrolled panel moves up and left by its scroll; its background is the
 * window's, or its areas' colours, with group boxes' frames and titles,
 * a border if asked; its scroll bars are osscroll.c's, worked through
 * NAppGUI's portable OSScrolls, as on Windows.  The last child attached
 * is on top: drawn last, found first.
 */

#include "ospanel_gemx.inl"
#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "osscroll_gemx.inl"
#include "oswindow_gemx.inl"
#include "../ospanel.h"
#include "../ospanel.inl"
#include "../osscrolls.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <core/arrpt.h>
#include <core/arrst.h>
#include <core/heap.h>
#include <core/strings.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>

typedef struct _area_t Area;

struct _area_t
{
    void *obj;
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;
    color_t bgcolor;
    color_t skcolor;
    String *text;
};

struct _ospanel_t
{
    OSControl control;
    OSScrolls *scroll;
    uint32_t flags;
    OSControl *capture;
    ArrSt(Area) *areas;
    ArrPt(OSControl) *children;
};

DeclSt(Area);

static int16_t i_GROUP_TITLE_OFFSET = 8;

/*---------------------------------------------------------------------------*/

static void i_remove_area(Area *area)
{
    cassert_no_null(area);
    str_destopt(&area->text);
}

/*---------------------------------------------------------------------------*/

/* the part of the panel its children show in: less its border and bars */
static void i_view_rect(const OSPanel *panel, GRECT *r)
{
    _oscontrol_screen_rect(&panel->control, r);
    if (panel->flags & ekVIEW_BORDER)
    {
        r->g_x += 1;
        r->g_y += 1;
        r->g_w -= 2;
        r->g_h -= 2;
    }
    if (panel->scroll != NULL)
    {
        r->g_w -= (short)_osscrolls_bar_width(panel->scroll, TRUE);
        r->g_h -= (short)_osscrolls_bar_height(panel->scroll, TRUE);
    }
}

/*---------------------------------------------------------------------------*/

static void i_draw_area(const OSPanel *panel, const Area *area, const GRECT *clip)
{
    int16_t px, py;
    int32_t sx = 0, sy = 0;
    GRECT r;
    _oscontrol_screen(&panel->control, &px, &py);
    _ospanel_scroll_pos(panel, &sx, &sy);
    r.g_x = (short)(px + area->x - sx);
    r.g_y = (short)(py + area->y - sy);
    r.g_w = (short)area->w;
    r.g_h = (short)area->h;
    if (area->bgcolor != kCOLOR_TRANSPARENT && area->bgcolor != 0)
        _osgui_fill(&r, area->bgcolor, clip);
    if (area->skcolor != kCOLOR_TRANSPARENT && area->skcolor != 0)
        _osgui_frame(&r, area->skcolor, clip);
    if (area->text != NULL)
    {
        /* a group box: its frame, its title on the frame's top line */
        int16_t lh = _osgui_line_height();
        short cl[4];
        cl[0] = clip->g_x;
        cl[1] = clip->g_y;
        cl[2] = (short)(clip->g_x + clip->g_w - 1);
        cl[3] = (short)(clip->g_y + clip->g_h - 1);
        nae_group_frame(r.g_x, r.g_y, r.g_w, r.g_h, cl);       /* NappAES's, in the theme's look (D84) */
        if (str_empty(area->text) == FALSE)
        {
            int16_t tw = 0, th = 0;
            GRECT e;
            _osgui_text_extents(tc(area->text), &tw, &th);
            if (tw > r.g_w - 2 * i_GROUP_TITLE_OFFSET)
                tw = (int16_t)(r.g_w - 2 * i_GROUP_TITLE_OFFSET);
            e.g_x = (short)(r.g_x + i_GROUP_TITLE_OFFSET - 3);
            e.g_y = (short)(r.g_y - lh / 2);
            e.g_w = (short)(tw + 6);
            e.g_h = lh;
            _osgui_fill(&e, area->bgcolor != kCOLOR_TRANSPARENT && area->bgcolor != 0 ? area->bgcolor : _osglobals_back_color(), clip);
            {
                GRECT tcl;
                if (_oscontrol_intersect(&e, clip, &tcl) == TRUE)
                    _osgui_text(tc(area->text), (int16_t)(r.g_x + i_GROUP_TITLE_OFFSET), (int16_t)(r.g_y - lh / 2), _osglobals_text_color(), &tcl);
            }
        }
    }
}

/*---------------------------------------------------------------------------*/

/* Bare-metal edition: the panel's paper in r, but under its visible views: a view paints all of its frame (osview.c: its
 * paper, its scroll bars, its border), offscreen first, so a slow one showed the paper meanwhile -- a
 * Scintilla editor drawn again, grey for a second (tests/qemu/note64.py) */
#define i_MAX_HOLES 32

static void i_fill(const OSPanel *panel, const GRECT *r)
{
    GRECT holes[i_MAX_HOLES];
    uint32_t n = 0;
    arrpt_foreach_const(child, panel->children, OSControl)
        if (child->visible == TRUE && child->type == ekGUI_TYPE_CUSTOMVIEW && n < i_MAX_HOLES)
            _oscontrol_screen_rect(child, &holes[n++]);
    arrpt_end()
    _osgui_fill_around(r, _osglobals_back_color(), holes, n);
}

/*---------------------------------------------------------------------------*/

void _ospanel_draw(OSPanel *panel, const GRECT *clip)
{
    GRECT r, c, v, vc;
    cassert_no_null(panel);
    if (panel->control.visible == FALSE)
        return;
    _oscontrol_screen_rect(&panel->control, &r);
    if (_oscontrol_intersect(&r, clip, &c) == FALSE)
        return;

    i_view_rect(panel, &v);
    if (_oscontrol_intersect(&v, &c, &vc) == TRUE)
    {
        if ((panel->control.parent != NULL && panel->control.parent->type == ekGUI_TYPE_WINDOW) ||
            (panel->areas == NULL && (panel->flags & (ekVIEW_BORDER | ekVIEW_HSCROLL | ekVIEW_VSCROLL)) != 0))
            i_fill(panel, &vc);

        if (panel->areas != NULL)
        {
            arrst_foreach(area, panel->areas, Area)
                i_draw_area(panel, area, &vc);
            arrst_end()
        }

        arrpt_foreach(child, panel->children, OSControl)
            if (child->visible == TRUE)
            {
                if (child->type == ekGUI_TYPE_PANEL)
                {
                    _ospanel_draw((OSPanel *)child, &vc);
                }
                else
                {
                    GRECT cr, cc;
                    _oscontrol_screen_rect(child, &cr);
                    if (child->vt != NULL && child->vt->draw != NULL && _oscontrol_intersect(&cr, &vc, &cc) == TRUE)
                        child->vt->draw(child, &cc);
                }
            }
        arrpt_end()
    }

    if (panel->flags & ekVIEW_BORDER)
        _osgui_frame(&r, _osglobals_border_color(), &c);

    if (panel->scroll != NULL)
    {
        OSScroll *h = _osscrolls_horizontal(panel->scroll);
        OSScroll *vs = _osscrolls_vertical(panel->scroll);
        if (h != NULL)
            _osscroll_draw(h, &c);
        if (vs != NULL)
            _osscroll_draw(vs, &c);
    }
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSPanel *panel = (OSPanel *)control;
    if (panel->scroll != NULL)
    {
        OSScroll *h = _osscrolls_horizontal(panel->scroll);
        OSScroll *v = _osscrolls_vertical(panel->scroll);
        if (h != NULL && _osscroll_hit(h, ev->mx, ev->my) == TRUE)
        {
            _osscroll_press(h, panel->scroll, ev);
            return TRUE;
        }
        if (v != NULL && _osscroll_hit(v, ev->mx, ev->my) == TRUE)
        {
            _osscroll_press(v, panel->scroll, ev);
            return TRUE;
        }
    }
    if (panel->capture != NULL && panel->capture->vt != NULL && panel->capture->vt->press != NULL)
        return panel->capture->vt->press(panel->capture, ev);
    return FALSE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_wheel(OSControl *control, const int16_t x, const int16_t y, const int16_t delta)
{
    OSPanel *panel = (OSPanel *)control;
    unref(x);
    unref(y);
    if (panel->scroll != NULL)
        return _osscrolls_event(panel->scroll, ekGUI_VERTICAL, delta < 0 ? ekGUI_SCROLL_STEP_LEFT : ekGUI_SCROLL_STEP_RIGHT, TRUE);
    return FALSE;
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_PANEL_VT = {NULL, i_press, NULL, NULL, NULL, i_wheel, NULL};

/*---------------------------------------------------------------------------*/

OSPanel *ospanel_create(const uint32_t flags)
{
    OSPanel *panel = heap_new0(OSPanel);
    _oscontrol_init(&panel->control, ekGUI_TYPE_PANEL, &i_PANEL_VT, 0);
    panel->flags = flags;
    panel->children = arrpt_create(OSControl);
    if ((flags & ekVIEW_HSCROLL) || (flags & ekVIEW_VSCROLL))
        panel->scroll = _osscrolls_create(&panel->control, (bool_t)((flags & ekVIEW_HSCROLL) != 0), (bool_t)((flags & ekVIEW_VSCROLL) != 0));
    return panel;
}

/*---------------------------------------------------------------------------*/

void ospanel_destroy(OSPanel **panel)
{
    cassert_no_null(panel);
    cassert_no_null(*panel);
    if ((*panel)->areas != NULL)
        arrst_destroy(&(*panel)->areas, i_remove_area, Area);
    if ((*panel)->scroll != NULL)
        _osscrolls_destroy(&(*panel)->scroll);
    arrpt_destroy(&(*panel)->children, NULL, OSControl);
    _oscontrol_destroy(&(*panel)->control);
    heap_delete(panel, OSPanel);
}

/*---------------------------------------------------------------------------*/

void ospanel_area(OSPanel *panel, void *obj, const char_t *group, const color_t bgcolor, const color_t skcolor, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(panel);
    if (obj != NULL)
    {
        Area *area = NULL;
        if (panel->areas == NULL)
            panel->areas = arrst_create(Area);

        arrst_foreach(larea, panel->areas, Area)
            if (larea->obj == obj)
            {
                area = larea;
                break;
            }
        arrst_end()

        if (area == NULL)
        {
            area = arrst_new0(panel->areas, Area);
            area->obj = obj;
        }

        area->x = (int32_t)x;
        area->y = (int32_t)y;
        area->w = (int32_t)width;
        area->h = (int32_t)height;
        area->bgcolor = bgcolor;
        area->skcolor = skcolor;
        str_upd(&area->text, group);
    }
    else
    {
        if (panel->areas != NULL)
            arrst_clear(panel->areas, i_remove_area, Area);
    }
}

/*---------------------------------------------------------------------------*/

void ospanel_scroll_get(const OSPanel *panel, real32_t *x, real32_t *y)
{
    int32_t sx = 0, sy = 0;
    _ospanel_scroll_pos(panel, &sx, &sy);
    ptr_assign(x, (real32_t)sx);
    ptr_assign(y, (real32_t)sy);
}

/*---------------------------------------------------------------------------*/

void ospanel_scroller_size(const OSPanel *panel, real32_t *width, real32_t *height)
{
    cassert_no_null(panel);
    if (width != NULL)
        *width = panel->scroll != NULL ? (real32_t)_osscrolls_bar_width(panel->scroll, FALSE) : 0;
    if (height != NULL)
        *height = panel->scroll != NULL ? (real32_t)_osscrolls_bar_height(panel->scroll, FALSE) : 0;
}

/*---------------------------------------------------------------------------*/

void ospanel_content_size(OSPanel *panel, const real32_t width, const real32_t height, const real32_t line_width, const real32_t line_height)
{
    cassert_no_null(panel);
    if (panel->scroll != NULL)
    {
        _osscrolls_content_size(panel->scroll, (uint32_t)width, (uint32_t)height, (uint32_t)line_width, (uint32_t)line_height);
        _oscontrol_redraw(&panel->control);
    }
}

/*---------------------------------------------------------------------------*/

void ospanel_display(OSPanel *panel)
{
    _oscontrol_redraw(&panel->control);
}

/*---------------------------------------------------------------------------*/

void ospanel_attach(OSPanel *panel, OSPanel *parent_panel)
{
    _ospanel_attach_control(parent_panel, &panel->control);
}

/*---------------------------------------------------------------------------*/

void ospanel_detach(OSPanel *panel, OSPanel *parent_panel)
{
    _ospanel_detach_control(parent_panel, &panel->control);
}

/*---------------------------------------------------------------------------*/

void ospanel_visible(OSPanel *panel, const bool_t visible)
{
    _oscontrol_set_visible(&panel->control, visible);
}

/*---------------------------------------------------------------------------*/

void ospanel_enabled(OSPanel *panel, const bool_t enabled)
{
    _oscontrol_set_enabled(&panel->control, enabled);
}

/*---------------------------------------------------------------------------*/

void ospanel_size(const OSPanel *panel, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&panel->control, width, height);
}

/*---------------------------------------------------------------------------*/

void ospanel_origin(const OSPanel *panel, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&panel->control, x, y);
}

/*---------------------------------------------------------------------------*/

void ospanel_frame(OSPanel *panel, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(panel);
    if (panel->scroll != NULL)
        _osscrolls_control_size(panel->scroll, (uint32_t)width, (uint32_t)height);
    _oscontrol_set_frame(&panel->control, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

void _ospanel_destroy(OSPanel **panel)
{
    cassert_no_null(panel);
    cassert_no_null(*panel);
    while (arrpt_size((*panel)->children, OSControl) > 0)
    {
        OSControl *control = arrpt_last((*panel)->children, OSControl);
        _oscontrol_detach_and_destroy(&control, *panel);
    }
    ospanel_destroy(panel);
}

/*---------------------------------------------------------------------------*/

void _ospanel_attach_control(OSPanel *panel, OSControl *control)
{
    cassert_no_null(panel);
    cassert_no_null(control);
    cassert(control->parent == NULL);
    arrpt_append(panel->children, control, OSControl);
    control->parent = &panel->control;
    if (control->type == ekGUI_TYPE_PANEL)
        _ospanel_placed((OSPanel *)control);
    else if (control->vt != NULL && control->vt->placed != NULL)
        control->vt->placed(control);
    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

void _ospanel_detach_control(OSPanel *panel, OSControl *control)
{
    uint32_t pos;
    OSWindow *window;
    cassert_no_null(panel);
    cassert_no_null(control);
    pos = arrpt_find(panel->children, control, OSControl);
    cassert(pos != UINT32_MAX);
    window = _oscontrol_window(control);
    if (window != NULL && _oscontrol_shown(control) == TRUE)
    {
        GRECT r;
        _oscontrol_screen_rect(control, &r);
        arrpt_delete(panel->children, pos, NULL, OSControl);
        control->parent = NULL;
        _oswindow_redraw_rect(window, &r);
    }
    else
    {
        arrpt_delete(panel->children, pos, NULL, OSControl);
        control->parent = NULL;
    }
    if (panel->capture == control)
        panel->capture = NULL;
}

/*---------------------------------------------------------------------------*/

void _ospanel_scroll_pos(const OSPanel *panel, int32_t *x, int32_t *y)
{
    cassert_no_null(panel);
    if (panel->scroll != NULL)
    {
        *x = (int32_t)_osscrolls_x_pos(panel->scroll);
        *y = (int32_t)_osscrolls_y_pos(panel->scroll);
    }
    else
    {
        *x = 0;
        *y = 0;
    }
}

/*---------------------------------------------------------------------------*/

OSControl *_ospanel_find(OSPanel *panel, const int16_t x, const int16_t y)
{
    GRECT r, v;
    uint32_t i, n;
    cassert_no_null(panel);
    if (panel->control.visible == FALSE)
        return NULL;
    _oscontrol_screen_rect(&panel->control, &r);
    if (_oscontrol_inside(&r, x, y) == FALSE)
        return NULL;
    i_view_rect(panel, &v);
    if (_oscontrol_inside(&v, x, y) == FALSE)
        return &panel->control;
    if (panel->capture != NULL)
        return &panel->control;
    n = arrpt_size(panel->children, OSControl);
    for (i = n; i > 0; --i)
    {
        OSControl *child = arrpt_get(panel->children, i - 1, OSControl);
        if (child->visible == FALSE)
            continue;
        if (child->type == ekGUI_TYPE_PANEL)
        {
            OSControl *found = _ospanel_find((OSPanel *)child, x, y);
            if (found != NULL)
                return found;
        }
        else
        {
            GRECT cr;
            _oscontrol_screen_rect(child, &cr);
            if (_oscontrol_inside(&cr, x, y) == TRUE)
                return child;
        }
    }
    return &panel->control;
}

/*---------------------------------------------------------------------------*/

/* a control into the list: a panel's children, a split view's two */
static void i_find_all(OSControl *control, ArrPt(OSControl) *controls)
{
    if (control == NULL)
        return;
    if (control->type == ekGUI_TYPE_PANEL)
    {
        _ospanel_find_all((OSPanel *)control, controls);
    }
    else if (control->type == ekGUI_TYPE_SPLITVIEW)
    {
        OSControl *c1 = NULL, *c2 = NULL;
        _ossplit_children((OSSplit *)control, &c1, &c2);
        i_find_all(c1, controls);
        i_find_all(c2, controls);
    }
    else
    {
        arrpt_append(controls, control, OSControl);
    }
}

/*---------------------------------------------------------------------------*/

void _ospanel_find_all(OSPanel *panel, ArrPt(OSControl) *controls)
{
    cassert_no_null(panel);
    arrpt_foreach(child, panel->children, OSControl)
        i_find_all(child, controls);
    arrpt_end()
}

/*---------------------------------------------------------------------------*/

void _ospanel_placed(OSPanel *panel)
{
    cassert_no_null(panel);
    arrpt_foreach(child, panel->children, OSControl)
        if (child->type == ekGUI_TYPE_PANEL)
            _ospanel_placed((OSPanel *)child);
        else if (child->vt != NULL && child->vt->placed != NULL)
            child->vt->placed(child);
    arrpt_end()
}

/*---------------------------------------------------------------------------*/

void _ospanel_set_capture(OSPanel *panel, OSControl *control)
{
    cassert_no_null(panel);
    panel->capture = control;
}

/*---------------------------------------------------------------------------*/

void _ospanel_release_capture(OSPanel *panel)
{
    cassert_no_null(panel);
    panel->capture = NULL;
}

/*---------------------------------------------------------------------------*/

bool_t _ospanel_with_scroll(const OSPanel *panel)
{
    cassert_no_null(panel);
    return (bool_t)(panel->scroll != NULL);
}

/*---------------------------------------------------------------------------*/

void _ospanel_scroll(OSPanel *panel, const int32_t x, const int32_t y)
{
    cassert_no_null(panel);
    if (panel->scroll != NULL)
    {
        _osscrolls_set(panel->scroll, x != INT32_MAX ? (uint32_t)x : UINT32_MAX, y != INT32_MAX ? (uint32_t)y : UINT32_MAX, TRUE);
        _ospanel_placed(panel);
        _oscontrol_redraw(&panel->control);
    }
}

/*---------------------------------------------------------------------------*/

void _ospanel_scroll_frame(const OSPanel *panel, OSFrame *rect)
{
    int32_t sx = 0, sy = 0;
    cassert_no_null(panel);
    cassert_no_null(rect);
    _ospanel_scroll_pos(panel, &sx, &sy);
    rect->left = sx;
    rect->top = sy;
    rect->right = sx + panel->control.width;
    rect->bottom = sy + panel->control.height;
}

/*---------------------------------------------------------------------------*/

/* defined in osview.c */
OSScrolls *_osview_scrolls(OSView *view);

/*---------------------------------------------------------------------------*/

OSControl *_ospanel_slider_candidate(OSPanel *panel)
{
    cassert_no_null(panel);
    if (panel->scroll != NULL)
        return &panel->control;
    {
        /* Bare-metal edition: the one control in it that scrolls, whatever else is around it (a tab bar, a
         * toolbar, a status line: NOTEPAD.PRG's editor, NETSURF.PRG's page) -- two that scroll
         * (COMMANDER.PRG's panels) keep their own bars, a GEM window having one pair of sliders */
        OSControl *found = NULL;
        arrpt_foreach(child, panel->children, OSControl)
            bool_t scrolls = (child->type == ekGUI_TYPE_PANEL && ((OSPanel *)child)->scroll != NULL) ||
                             (child->type == ekGUI_TYPE_CUSTOMVIEW && _osview_scrolls((OSView *)child) != NULL);
            if (scrolls == TRUE)
            {
                if (found != NULL)
                    return NULL;
                found = child;
            }
        arrpt_end()
        return found;
    }
}

/*---------------------------------------------------------------------------*/

OSScrolls *_ospanel_scrolls(OSPanel *panel)
{
    cassert_no_null(panel);
    return panel->scroll;
}
