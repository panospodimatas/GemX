/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): tabs.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ostabs.c
 *
 * NAppGUI's tabs are the strip only -- its pages are panels it shows and
 * hides itself -- so NAPPAES.SLB's NAE_TABS on the control's one object,
 * with no page objects (nae_tabs_page unused): the tabs' names in a row,
 * the chosen one marked.  A click on another tab is told as NAppGUI's
 * OnSelect, an EvButton with its index, as GTK's "switch-page" and
 * Windows' TCN_SELCHANGE are.  Tabs only on top (NappAES draws no other
 * side); it takes no focus.
 */

#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "osgui_gemx.inl"
#include "../ostabs.h"
#include "../ostabs.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>

struct _ostabs_t
{
    OSControl control;
    uint32_t flags;
    uint32_t nitems;
    bool_t launch_event;
    Listener *OnSelect;
};

/*---------------------------------------------------------------------------*/

static int i_OnSelect(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSTabs *tabs = (OSTabs *)data;
    cassert_no_null(tabs);
    cassert_no_null(e);
    unref(tree);
    if (tabs->launch_event == TRUE && tabs->OnSelect != NULL && e->index >= 0)
    {
        EvButton params;
        params.state = ekGUI_ON;
        params.index = (uint32_t)e->index;
        params.text = NULL;
        listener_event(tabs->OnSelect, ekGUI_EVENT_TABS, tabs, &params, NULL, OSTabs, EvButton, void);
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    _oscontrol_draw_tree(control, clip);
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    EVNT copy = *ev;
    cassert_no_null(control);
    _oscontrol_place_tree(control);
    copy.mwhich = MU_BUTTON;
    nae_evnt(control->tree, &copy);
    _oscontrol_redraw(control);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, i_press, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSTabs *ostabs_create(const uint32_t flags)
{
    OSTabs *tabs = heap_new0(OSTabs);
    OBJECT *tree = NULL;
    _oscontrol_init(&tabs->control, ekGUI_TYPE_TABLIST, &i_VT, 1);
    tree = tabs->control.tree;
    tree[0].ob_type = G_BOX;
    tree[0].ob_spec.index = 0x00001100L;
    nae_tabs_create(tree, 0, 0);
    nae_on(tree, 0, NAE_ONSELECT, i_OnSelect, tabs);
    tabs->flags = flags;
    tabs->nitems = 0;
    tabs->launch_event = TRUE;
    return tabs;
}

/*---------------------------------------------------------------------------*/

void ostabs_destroy(OSTabs **tabs)
{
    cassert_no_null(tabs);
    cassert_no_null(*tabs);
    listener_destroy(&(*tabs)->OnSelect);
    nae_destroy((*tabs)->control.tree, 0);
    _oscontrol_destroy(&(*tabs)->control);
    heap_delete(tabs, OSTabs);
}

/*---------------------------------------------------------------------------*/

void ostabs_OnSelect(OSTabs *tabs, Listener *listener)
{
    cassert_no_null(tabs);
    listener_update(&tabs->OnSelect, listener);
}

/*---------------------------------------------------------------------------*/

void ostabs_tooltip(OSTabs *tabs, const char_t *text)
{
    cassert_no_null(tabs);
    nae_tooltip(tabs->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void ostabs_font(OSTabs *tabs, const Font *font)
{
    /* the AES's font, as every control's (D53) */
    unref(tabs);
    unref(font);
}

/*---------------------------------------------------------------------------*/

void ostabs_elem(OSTabs *tabs, const ctrl_op_t op, const uint32_t index, const char_t *text, const Image *image)
{
    cassert_no_null(tabs);
    unref(image);
    tabs->launch_event = FALSE;
    switch (op)
    {
    case ekCTRL_OP_ADD:
        if (nae_tabs_elem(tabs->control.tree, 0, NAE_ADD, index, text) == 0)
            tabs->nitems += 1;
        break;
    case ekCTRL_OP_INS:
        if (nae_tabs_elem(tabs->control.tree, 0, NAE_INSERT, index, text) == 0)
            tabs->nitems += 1;
        break;
    case ekCTRL_OP_DEL:
        if (nae_tabs_elem(tabs->control.tree, 0, NAE_DELETE, index, NULL) == 0)
            tabs->nitems -= 1;
        break;
    case ekCTRL_OP_SET:
        nae_tabs_elem(tabs->control.tree, 0, NAE_SET, index, text);
        break;
    default:
        cassert_default(op);
    }

    tabs->launch_event = TRUE;
    _oscontrol_redraw(&tabs->control);
}

/*---------------------------------------------------------------------------*/

void ostabs_selected(OSTabs *tabs, const uint32_t index)
{
    cassert_no_null(tabs);
    tabs->launch_event = FALSE;
    if (index < tabs->nitems)
        nae_tabs_selected(tabs->control.tree, 0, index);
    tabs->launch_event = TRUE;
    _oscontrol_redraw(&tabs->control);
}

/*---------------------------------------------------------------------------*/

uint32_t ostabs_get_selected(const OSTabs *tabs)
{
    cassert_no_null(tabs);
    if (tabs->nitems == 0)
        return UINT32_MAX;
    return nae_tabs_get_selected(tabs->control.tree, 0);
}

/*---------------------------------------------------------------------------*/

void ostabs_bounds(const OSTabs *tabs, const real32_t length, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    cassert_no_null(tabs);
    cassert_no_null(width);
    cassert_no_null(height);
    nae_tabs_bounds(tabs->control.tree, 0, (short)length, &w, &h);
    *width = (real32_t)w;
    *height = (real32_t)h;
}

/*---------------------------------------------------------------------------*/

void ostabs_attach(OSTabs *tabs, OSPanel *panel)
{
    _oscontrol_attach(&tabs->control, panel);
}

/*---------------------------------------------------------------------------*/

void ostabs_detach(OSTabs *tabs, OSPanel *panel)
{
    _oscontrol_detach(&tabs->control, panel);
}

/*---------------------------------------------------------------------------*/

void ostabs_visible(OSTabs *tabs, const bool_t visible)
{
    _oscontrol_set_visible(&tabs->control, visible);
}

/*---------------------------------------------------------------------------*/

void ostabs_enabled(OSTabs *tabs, const bool_t enabled)
{
    _oscontrol_set_enabled(&tabs->control, enabled);
}

/*---------------------------------------------------------------------------*/

void ostabs_size(const OSTabs *tabs, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&tabs->control, width, height);
}

/*---------------------------------------------------------------------------*/

void ostabs_origin(const OSTabs *tabs, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&tabs->control, x, y);
}

/*---------------------------------------------------------------------------*/

void ostabs_frame(OSTabs *tabs, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    _oscontrol_set_frame(&tabs->control, x, y, width, height);
}
