/*
 * NAppGUI's osgui on GEM (G13, design.md D64): lines.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osline.c
 *
 * A separator: no AES object, a line a pixel thick across the middle of
 * its frame (horizontal) or down it (vertical), in NAppGUI's line colour,
 * drawn with the VDI over the panel's background.  It takes no presses,
 * no keys, no focus.
 */

#include "osgui_gemx.inl"
#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "../osline.h"
#include "../osline.inl"
#include "../osglobals.h"
#include "../osgui.inl"
#include <core/heap.h>
#include <sewer/cassert.h>

struct _osline_t
{
    OSControl control;
    uint32_t flags;
};

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    OSLine *line = (OSLine *)control;
    GRECT r;
    short cl[4];
    cassert_no_null(line);
    _oscontrol_screen_rect(control, &r);
    cl[0] = clip->g_x;
    cl[1] = clip->g_y;
    cl[2] = (short)(clip->g_x + clip->g_w - 1);
    cl[3] = (short)(clip->g_y + clip->g_h - 1);
    /* NappAES draws it, in the theme's look (D84) */
    nae_line_draw(r.g_x, r.g_y, r.g_w, r.g_h, line_get_type(line->flags) == ekLINE_HORZ ? 0 : 1, cl);
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, NULL, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSLine *osline_create(const uint32_t flags)
{
    OSLine *line = heap_new0(OSLine);
    _oscontrol_init(&line->control, ekGUI_TYPE_LINE, &i_VT, 0);
    line->flags = flags;
    return line;
}

/*---------------------------------------------------------------------------*/

void osline_destroy(OSLine **line)
{
    cassert_no_null(line);
    cassert_no_null(*line);
    _oscontrol_destroy(&(*line)->control);
    heap_delete(line, OSLine);
}

/*---------------------------------------------------------------------------*/

void osline_bounds(const OSLine *line, const real32_t length, real32_t *width, real32_t *height)
{
    cassert_no_null(line);
    cassert_no_null(width);
    cassert_no_null(height);
    if (line_get_type(line->flags) == ekLINE_HORZ)
    {
        *width = length;
        *height = 1;
    }
    else
    {
        *width = 1;
        *height = length;
    }
}

/*---------------------------------------------------------------------------*/

void osline_attach(OSLine *line, OSPanel *panel)
{
    cassert_no_null(line);
    _oscontrol_attach(&line->control, panel);
}

/*---------------------------------------------------------------------------*/

void osline_detach(OSLine *line, OSPanel *panel)
{
    cassert_no_null(line);
    _oscontrol_detach(&line->control, panel);
}

/*---------------------------------------------------------------------------*/

void osline_visible(OSLine *line, const bool_t visible)
{
    cassert_no_null(line);
    _oscontrol_set_visible(&line->control, visible);
}

/*---------------------------------------------------------------------------*/

void osline_enabled(OSLine *line, const bool_t enabled)
{
    cassert_no_null(line);
    _oscontrol_set_enabled(&line->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osline_size(const OSLine *line, real32_t *width, real32_t *height)
{
    cassert_no_null(line);
    _oscontrol_get_size(&line->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osline_origin(const OSLine *line, real32_t *x, real32_t *y)
{
    cassert_no_null(line);
    _oscontrol_get_origin(&line->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osline_frame(OSLine *line, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(line);
    _oscontrol_set_frame(&line->control, x, y, width, height);
}
