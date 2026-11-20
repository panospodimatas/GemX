/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): sliders.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osslider.c
 *
 * NappAES's slider (ot_slider_*) on the only object of the control's tree,
 * made a G_BOX and then the widget: drawn by objc_draw where the control
 * is; a press over it given to nae_evnt, which moves the knob to the mouse
 * and follows it while the button is held, telling each new position
 * (NAE_ONMOVED: OnMoved, as GTK's change-value).  Its marks, when NAppGUI
 * asks for steps, are NappAES's: the knob goes from one to the next.  The
 * arrow keys, Home and End move it while it has the focus.  NappAES's
 * vertical slider has 0 at the bottom, NAppGUI's (GTK's, Windows's) at
 * the top: turned over here.
 */

#include "osgui_gemx.inl"
#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "../osslider.h"
#include "../osslider.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <string.h>

struct _osslider_t
{
    OSControl control;
    uint32_t flags;
    uint32_t ticks;
    Listener *OnMoved;
};

/*---------------------------------------------------------------------------*/

/* NAppGUI's position <-> NappAES's (a vertical one turned over) */
static real32_t i_flip(const OSSlider *slider, const real32_t pos)
{
    cassert_no_null(slider);
    if (slider_get_type(slider->flags) == ekSLIDER_VERT)
        return 1.f - pos;
    return pos;
}

/*---------------------------------------------------------------------------*/

static void i_moved(OSSlider *slider, const real32_t adpos)
{
    cassert_no_null(slider);
    if (slider->OnMoved != NULL && _oscontrol_widget_enable((OSWidget *)&slider->control) == TRUE)
    {
        EvSlider params;
        params.pos = i_flip(slider, adpos);
        params.incr = 0.f;
        params.step = UINT32_MAX;
        if (params.pos < 0)
            params.pos = 0;
        else if (params.pos > 1)
            params.pos = 1;
        listener_event(slider->OnMoved, ekGUI_EVENT_SLIDER, slider, &params, NULL, OSSlider, EvSlider, void);
    }
}

/*---------------------------------------------------------------------------*/

static int i_OnMoved(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSSlider *slider = (OSSlider *)data;
    cassert_no_null(slider);
    cassert_no_null(e);
    cassert_unref(tree == slider->control.tree, tree);
    i_moved(slider, (real32_t)e->position);
    return 0;
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    EVNT e;
    cassert_no_null(control);
    cassert_no_null(ev);
    _oscontrol_place_tree(control);
    memcpy(&e, ev, sizeof(e));
    e.mwhich = MU_BUTTON;
    wind_update(BEG_MCTRL);
    nae_evnt(control->tree, &e);
    wind_update(END_MCTRL);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    OSSlider *slider = (OSSlider *)control;
    uint32_t scan;
    real32_t step, pos, npos;
    cassert_no_null(slider);
    cassert_no_null(ev);
    scan = ((uint16_t)ev->key >> 8) & 0xFF;
    step = slider->ticks > 1 && slider->ticks != UINT32_MAX ? 1.f / (real32_t)(slider->ticks - 1) : .05f;
    /* in NappAES's sense: up and right towards 1 */
    pos = (real32_t)nae_slider_get_position(control->tree, 0);
    npos = pos;
    if (scan == 0x4D || scan == 0x48)
        npos += step;
    else if (scan == 0x4B || scan == 0x50)
        npos -= step;
    else if (scan == 0x47)
        npos = 0;
    else if (scan == 0x4F)
        npos = 1;
    else
        return FALSE;

    if (npos < 0)
        npos = 0;
    else if (npos > 1)
        npos = 1;

    if (npos != pos)
    {
        nae_slider_position(control->tree, 0, (float)npos);
        _oscontrol_redraw(control);
        i_moved(slider, npos);
    }

    return TRUE;
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {_oscontrol_draw_tree, i_press, i_key, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSSlider *osslider_create(const uint32_t flags)
{
    OSSlider *slider = heap_new0(OSSlider);
    _oscontrol_init(&slider->control, ekGUI_TYPE_SLIDER, &i_VT, 1);
    _oscontrol_set_can_focus(&slider->control, TRUE);
    slider->flags = flags;
    slider->ticks = UINT32_MAX;
    slider->control.tree[0].ob_type = G_BOX;
    slider->control.tree[0].ob_spec.index = 0x00001100L;
    nae_slider_create(slider->control.tree, 0, slider_get_type(flags) == ekSLIDER_VERT ? NAE_VERTICAL : 0);
    nae_slider_position(slider->control.tree, 0, (float)i_flip(slider, 0.f));
    nae_on(slider->control.tree, 0, NAE_ONMOVED, i_OnMoved, slider);
    return slider;
}

/*---------------------------------------------------------------------------*/

void osslider_destroy(OSSlider **slider)
{
    cassert_no_null(slider);
    cassert_no_null(*slider);
    listener_destroy(&(*slider)->OnMoved);
    nae_destroy((*slider)->control.tree, 0);
    _oscontrol_destroy(&(*slider)->control);
    heap_delete(slider, OSSlider);
}

/*---------------------------------------------------------------------------*/

void osslider_OnMoved(OSSlider *slider, Listener *listener)
{
    cassert_no_null(slider);
    listener_update(&slider->OnMoved, listener);
}

/*---------------------------------------------------------------------------*/

void osslider_tooltip(OSSlider *slider, const char_t *text)
{
    cassert_no_null(slider);
    nae_tooltip(slider->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void osslider_tickmarks(OSSlider *slider, const uint32_t num_tickmarks, const bool_t tickmarks_at_left_top)
{
    cassert_no_null(slider);
    cassert(num_tickmarks > 1);
    slider->ticks = num_tickmarks;
    nae_slider_tickmarks(slider->control.tree, 0, num_tickmarks != UINT32_MAX ? num_tickmarks : 0, tickmarks_at_left_top == TRUE ? 1 : 0);
    _oscontrol_redraw(&slider->control);
}

/*---------------------------------------------------------------------------*/

void osslider_position(OSSlider *slider, const real32_t position)
{
    cassert_no_null(slider);
    nae_slider_position(slider->control.tree, 0, (float)i_flip(slider, position));
    _oscontrol_redraw(&slider->control);
}

/*---------------------------------------------------------------------------*/

real32_t osslider_get_position(const OSSlider *slider)
{
    cassert_no_null(slider);
    return i_flip(slider, (real32_t)nae_slider_get_position(slider->control.tree, 0));
}

/*---------------------------------------------------------------------------*/

void osslider_bounds(const OSSlider *slider, const real32_t length, const gui_size_t knob_size, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    cassert_no_null(slider);
    cassert_no_null(width);
    cassert_no_null(height);
    unref(knob_size);
    nae_slider_bounds((short)length, 0, &w, &h);
    switch (slider_get_type(slider->flags))
    {
    case ekSLIDER_HORZ:
        *width = length;
        *height = (real32_t)h;
        break;
    case ekSLIDER_VERT:
        *width = (real32_t)h;
        *height = length;
        break;
    default:
        cassert_default(slider_get_type(slider->flags));
    }
}

/*---------------------------------------------------------------------------*/

void osslider_attach(OSSlider *slider, OSPanel *panel)
{
    cassert_no_null(slider);
    _oscontrol_attach(&slider->control, panel);
}

/*---------------------------------------------------------------------------*/

void osslider_detach(OSSlider *slider, OSPanel *panel)
{
    cassert_no_null(slider);
    _oscontrol_detach(&slider->control, panel);
}

/*---------------------------------------------------------------------------*/

void osslider_visible(OSSlider *slider, const bool_t visible)
{
    cassert_no_null(slider);
    _oscontrol_set_visible(&slider->control, visible);
}

/*---------------------------------------------------------------------------*/

void osslider_enabled(OSSlider *slider, const bool_t enabled)
{
    cassert_no_null(slider);
    _oscontrol_set_enabled(&slider->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osslider_size(const OSSlider *slider, real32_t *width, real32_t *height)
{
    cassert_no_null(slider);
    _oscontrol_get_size(&slider->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osslider_origin(const OSSlider *slider, real32_t *x, real32_t *y)
{
    cassert_no_null(slider);
    _oscontrol_get_origin(&slider->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osslider_frame(OSSlider *slider, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(slider);
    _oscontrol_set_frame(&slider->control, x, y, width, height);
}
