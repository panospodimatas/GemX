/*
 * NAppGUI's osgui on GEM (G13, design.md D53, D73): the system's
 * colours, the screen, the mouse and its forms.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osglobals.c
 *
 * GEM's theme (D73): black text on white, grey lines; the screen's size
 * the AES's, the desktop's work area what windows may take.  A cursor is
 * one of graf_mouse's forms (a program's own image: the arrow, for now).
 * An idle listener is called, once, after the loop's next round.
 */

#include "osglobals_gemx.inl"
#include "osgui_gemx.inl"
#include "../osglobals.h"
#include "look.h"
#include <draw2d/color.h>
#include <core/arrpt.h>
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>

struct _ccursor_t
{
    short form;
};


/* the theme's colour (D73, D84): what the AES and every GEM program draws with */
static color_t i_theme(const int token)
{
    struct theme_rgba c = look()->color[token];
    return color_rgb(c.r, c.g, c.b);
}

DeclPt(Listener);

static ArrPt(Listener) *i_IDLE = NULL;

/*---------------------------------------------------------------------------*/

void _osglobals_init(void)
{
}

/*---------------------------------------------------------------------------*/

void _osglobals_finish(void)
{
    if (i_IDLE != NULL)
        arrpt_destroy(&i_IDLE, listener_destroy, Listener);
}

/*---------------------------------------------------------------------------*/

device_t osglobals_device(const void *non_used)
{
    unref(non_used);
    return ekDESKTOP;
}

/*---------------------------------------------------------------------------*/

color_t osglobals_color(const syscolor_t *color)
{
    cassert_no_null(color);
    switch (*color)
    {
    case ekSYSCOLOR_DARKMODE:
        return 0;
    case ekSYSCOLOR_LABEL:
        return i_theme(TC_INK);
    case ekSYSCOLOR_VIEW:
        return i_theme(TC_WINDOW);
    case ekSYSCOLOR_LINE:
        return i_theme(TC_DARK);
    case ekSYSCOLOR_LINK:
        return color_rgb(0, 0, 204);
    case ekSYSCOLOR_BORDER:
        return i_theme(TC_DARK);
    default:
        cassert_default(*color);
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

/* a panel's, a window's, a dialog's ground: the theme's paper -- Classic's light grey */
color_t _osglobals_back_color(void)
{
    return i_theme(TC_PAPER);
}

/*---------------------------------------------------------------------------*/

/* a document's, a list's, a canvas's ground: the theme's window colour -- white */
color_t _osglobals_view_color(void)
{
    return i_theme(TC_WINDOW);
}

/*---------------------------------------------------------------------------*/

color_t _osglobals_text_color(void)
{
    return i_theme(TC_INK);
}

/*---------------------------------------------------------------------------*/

color_t _osglobals_border_color(void)
{
    return i_theme(TC_DARK);
}

/*---------------------------------------------------------------------------*/

color_t _osglobals_sel_color(void)
{
    return i_theme(TC_SELECTED);
}

/*---------------------------------------------------------------------------*/

color_t _osglobals_seltext_color(void)
{
    return i_theme(TC_SELECTED_TEXT);
}

/*---------------------------------------------------------------------------*/

void osglobals_dpi_aware(void *non_used, const bool_t aware)
{
    unref(non_used);
    unref(aware);
}

/*---------------------------------------------------------------------------*/

void osglobals_resolution(const void *non_used, real32_t *width, real32_t *height)
{
    short x, y, w, h;
    unref(non_used);
    wind_get(0, WF_CURRXYWH, &x, &y, &w, &h);
    *width = (real32_t)w;
    *height = (real32_t)h;
}

/*---------------------------------------------------------------------------*/

void osglobals_workarea(const void *non_used, real32_t *x, real32_t *y, real32_t *width, real32_t *height)
{
    short wx, wy, ww, wh;
    unref(non_used);
    wind_get(0, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    *x = (real32_t)wx;
    *y = (real32_t)wy;
    *width = (real32_t)ww;
    *height = (real32_t)wh;
}

/*---------------------------------------------------------------------------*/

void osglobals_mouse_position(const void *non_used, real32_t *x, real32_t *y)
{
    short mx, my, mb, ks;
    unref(non_used);
    graf_mkstate(&mx, &my, &mb, &ks);
    *x = (real32_t)mx;
    *y = (real32_t)my;
}

/*---------------------------------------------------------------------------*/

Cursor *osglobals_cursor(const gui_cursor_t cursor, const Image *image, const real32_t hot_x, const real32_t hot_y)
{
    Cursor *c = heap_new(Cursor);
    unref(image);
    unref(hot_x);
    unref(hot_y);
    switch (cursor)
    {
    case ekGUI_CURSOR_HAND:
        c->form = POINT_HAND;
        break;
    case ekGUI_CURSOR_IBEAM:
        c->form = TEXT_CRSR;
        break;
    case ekGUI_CURSOR_CROSS:
        c->form = THIN_CROSS;
        break;
    case ekGUI_CURSOR_SIZEWE:
    case ekGUI_CURSOR_SIZENS:
        c->form = FLAT_HAND;
        break;
    case ekGUI_CURSOR_ARROW:
    case ekGUI_CURSOR_USER:
    default:
        c->form = ARROW;
        break;
    }
    return c;
}

/*---------------------------------------------------------------------------*/

void osglobals_cursor_destroy(Cursor **cursor)
{
    cassert_no_null(cursor);
    cassert_no_null(*cursor);
    heap_delete(cursor, Cursor);
}

/*---------------------------------------------------------------------------*/

short _osglobals_cursor_form(const Cursor *cursor)
{
    return cursor != NULL ? cursor->form : ARROW;
}

/*---------------------------------------------------------------------------*/

void osglobals_value(const uint32_t index, void *value)
{
    cassert_no_null(value);
    switch (index)
    {
    case 0:
    case 1:
        *cast(value, uint32_t) = 0;
        break;
    default:
        cassert_default(index);
    }
}

/*---------------------------------------------------------------------------*/

void osglobals_transitions(void *nonused, const real64_t prtime, const real64_t crtime)
{
    unref(nonused);
    unref(prtime);
    unref(crtime);
}

/*---------------------------------------------------------------------------*/

void osglobals_OnIdle(void *nonused, Listener *listener)
{
    unref(nonused);
    if (i_IDLE == NULL)
        i_IDLE = arrpt_create(Listener);
    arrpt_append(i_IDLE, listener, Listener);
}

/*---------------------------------------------------------------------------*/

void _osglobals_run_idle(void)
{
    if (i_IDLE != NULL && arrpt_size(i_IDLE, Listener) > 0)
    {
        ArrPt(Listener) *now = i_IDLE;
        i_IDLE = NULL;
        arrpt_foreach(listener, now, Listener)
            listener_event(listener, ekGUI_EVENT_IDLE, NULL, NULL, NULL, void, void, void);
        arrpt_end()
        arrpt_destroy(&now, listener_destroy, Listener);
    }
}

/*---------------------------------------------------------------------------*/

void osglobals_theme_changed(void)
{
}
