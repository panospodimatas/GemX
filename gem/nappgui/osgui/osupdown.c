/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): up-down arrows.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osupdown.c
 *
 * NappAES's up-down (ot_updown_*) on the only object of the control's tree,
 * made a G_BOX and then the widget: two arrows, one over the other, drawn
 * by objc_draw where the control is.  A press over it is given to
 * nae_evnt, which tells which arrow (NAE_ONCLICK: +1 up, -1 down) and tells
 * it again while the button is held: OnClick, its index 0 up and 1 down,
 * as GTK's and Windows's.  It is as tall as an edit box next to it.
 */

#include "osgui_gemx.inl"
#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "../osupdown.h"
#include "../osupdown.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <string.h>

struct _osupdown_t
{
    OSControl control;
    Listener *OnClick;
};

/*---------------------------------------------------------------------------*/

static int i_OnClick(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSUpDown *updown = (OSUpDown *)data;
    cassert_no_null(updown);
    cassert_no_null(e);
    cassert_unref(tree == updown->control.tree, tree);
    if (updown->OnClick != NULL && _oscontrol_widget_enable((OSWidget *)&updown->control) == TRUE)
    {
        EvButton params;
        params.text = "";
        params.state = ekGUI_ON;
        params.index = e->delta > 0 ? 0 : 1;
        listener_event(updown->OnClick, ekGUI_EVENT_UPDOWN, updown, &params, NULL, OSUpDown, EvButton, void);
    }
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

static const OSCtrlVt i_VT = {_oscontrol_draw_tree, i_press, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSUpDown *osupdown_create(const uint32_t flags)
{
    OSUpDown *updown = heap_new0(OSUpDown);
    unref(flags);
    _oscontrol_init(&updown->control, ekGUI_TYPE_UPDOWN, &i_VT, 1);
    /* a press asks the focus first (_oswindow_mouse_down), as GTK's and Windows's */
    _oscontrol_set_can_focus(&updown->control, TRUE);
    updown->control.tree[0].ob_type = G_BOX;
    updown->control.tree[0].ob_spec.index = 0x00001100L;
    nae_updown_create(updown->control.tree, 0, 0);
    nae_on(updown->control.tree, 0, NAE_ONCLICK, i_OnClick, updown);
    return updown;
}

/*---------------------------------------------------------------------------*/

void osupdown_destroy(OSUpDown **updown)
{
    cassert_no_null(updown);
    cassert_no_null(*updown);
    listener_destroy(&(*updown)->OnClick);
    nae_destroy((*updown)->control.tree, 0);
    _oscontrol_destroy(&(*updown)->control);
    heap_delete(updown, OSUpDown);
}

/*---------------------------------------------------------------------------*/

void osupdown_OnClick(OSUpDown *updown, Listener *listener)
{
    cassert_no_null(updown);
    listener_update(&updown->OnClick, listener);
}

/*---------------------------------------------------------------------------*/

void osupdown_tooltip(OSUpDown *updown, const char_t *text)
{
    cassert_no_null(updown);
    nae_tooltip(updown->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void osupdown_bounds(const OSUpDown *updown, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    int16_t lh = _osgui_line_height();
    int16_t padding;
    cassert_no_null(updown);
    cassert_no_null(width);
    cassert_no_null(height);
    nae_updown_bounds(&w, &h);
    /* an edit box's height (Windows's osupdown_bounds' rule) */
    padding = (int16_t)((3 * lh + 5) / 10);
    if (padding % 2 == 1)
        padding += 1;
    if (padding < 5)
        padding = 5;
    *width = (real32_t)w;
    *height = (real32_t)(lh + padding);
}

/*---------------------------------------------------------------------------*/

void osupdown_attach(OSUpDown *updown, OSPanel *panel)
{
    cassert_no_null(updown);
    _oscontrol_attach(&updown->control, panel);
}

/*---------------------------------------------------------------------------*/

void osupdown_detach(OSUpDown *updown, OSPanel *panel)
{
    cassert_no_null(updown);
    _oscontrol_detach(&updown->control, panel);
}

/*---------------------------------------------------------------------------*/

void osupdown_visible(OSUpDown *updown, const bool_t visible)
{
    cassert_no_null(updown);
    _oscontrol_set_visible(&updown->control, visible);
}

/*---------------------------------------------------------------------------*/

void osupdown_enabled(OSUpDown *updown, const bool_t enabled)
{
    cassert_no_null(updown);
    _oscontrol_set_enabled(&updown->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osupdown_size(const OSUpDown *updown, real32_t *width, real32_t *height)
{
    cassert_no_null(updown);
    _oscontrol_get_size(&updown->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osupdown_origin(const OSUpDown *updown, real32_t *x, real32_t *y)
{
    cassert_no_null(updown);
    _oscontrol_get_origin(&updown->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osupdown_frame(OSUpDown *updown, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(updown);
    _oscontrol_set_frame(&updown->control, x, y, width, height);
}
