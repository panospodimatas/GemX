/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): popup buttons.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ospopup.c
 *
 * A popup is NAPPAES.SLB's NAE_POPUP on the control's one object: a button
 * showing its chosen item, which a click opens into a list below it (the
 * screen under the list kept and given back by NappAES, form_dial).  A new
 * choice is told as NAppGUI's OnSelect, an EvButton with its index, as
 * GTK's "changed" and Windows' CBN_SELCHANGE are.  It takes no focus.
 */

#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "osgui_gemx.inl"
#include "../ospopup.h"
#include "../ospopup.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>

struct _ospopup_t
{
    OSControl control;
    uint32_t nitems;
    bool_t launch_event;
    Listener *OnSelect;
};

/*---------------------------------------------------------------------------*/

static int i_OnSelect(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSPopUp *popup = (OSPopUp *)data;
    cassert_no_null(popup);
    cassert_no_null(e);
    unref(tree);
    if (popup->launch_event == TRUE && popup->OnSelect != NULL && e->index >= 0)
    {
        EvButton params;
        params.state = ekGUI_ON;
        params.index = (uint32_t)e->index;
        params.text = NULL;
        listener_event(popup->OnSelect, ekGUI_EVENT_POPUP, popup, &params, NULL, OSPopUp, EvButton, void);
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
    /* NappAES drew the new choice where the tree is: drawn again clipped to
     * the window's visible rectangles (OnSelect may have changed more) */
    _oscontrol_redraw(control);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, i_press, NULL, NULL, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSPopUp *ospopup_create(const uint32_t flags)
{
    OSPopUp *popup = heap_new0(OSPopUp);
    OBJECT *tree = NULL;
    unref(flags);
    _oscontrol_init(&popup->control, ekGUI_TYPE_POPUP, &i_VT, 1);
    tree = popup->control.tree;
    tree[0].ob_type = G_BOX;
    tree[0].ob_spec.index = 0x00001100L;
    nae_popup_create(tree, 0, 0);
    nae_on(tree, 0, NAE_ONSELECT, i_OnSelect, popup);
    popup->nitems = 0;
    popup->launch_event = TRUE;
    return popup;
}

/*---------------------------------------------------------------------------*/

void ospopup_destroy(OSPopUp **popup)
{
    cassert_no_null(popup);
    cassert_no_null(*popup);
    listener_destroy(&(*popup)->OnSelect);
    nae_destroy((*popup)->control.tree, 0);
    _oscontrol_destroy(&(*popup)->control);
    heap_delete(popup, OSPopUp);
}

/*---------------------------------------------------------------------------*/

void ospopup_OnSelect(OSPopUp *popup, Listener *listener)
{
    cassert_no_null(popup);
    listener_update(&popup->OnSelect, listener);
}

/*---------------------------------------------------------------------------*/

void ospopup_tooltip(OSPopUp *popup, const char_t *text)
{
    cassert_no_null(popup);
    nae_tooltip(popup->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void ospopup_font(OSPopUp *popup, const Font *font)
{
    /* the AES's font, as every control's (D53) */
    unref(popup);
    unref(font);
}

/*---------------------------------------------------------------------------*/

void ospopup_elem(OSPopUp *popup, const ctrl_op_t op, const uint32_t index, const char_t *text, const Image *image)
{
    cassert_no_null(popup);
    unref(image);
    switch (op)
    {
    case ekCTRL_OP_ADD:
        if (nae_popup_elem(popup->control.tree, 0, NAE_ADD, index, text) == 0)
            popup->nitems += 1;
        break;
    case ekCTRL_OP_INS:
        if (nae_popup_elem(popup->control.tree, 0, NAE_INSERT, index, text) == 0)
            popup->nitems += 1;
        break;
    case ekCTRL_OP_DEL:
        if (nae_popup_elem(popup->control.tree, 0, NAE_DELETE, index, NULL) == 0)
            popup->nitems -= 1;
        break;
    case ekCTRL_OP_SET:
        nae_popup_elem(popup->control.tree, 0, NAE_SET, index, text);
        break;
    default:
        cassert_default(op);
    }

    _oscontrol_redraw(&popup->control);
}

/*---------------------------------------------------------------------------*/

void ospopup_list_height(OSPopUp *popup, const uint32_t num_elems)
{
    cassert_no_null(popup);
    nae_popup_list_height(popup->control.tree, 0, num_elems);
}

/*---------------------------------------------------------------------------*/

void ospopup_selected(OSPopUp *popup, const uint32_t index)
{
    cassert_no_null(popup);
    popup->launch_event = FALSE;
    if (index != UINT32_MAX && index < popup->nitems)
        nae_popup_selected(popup->control.tree, 0, index);
    popup->launch_event = TRUE;
    _oscontrol_redraw(&popup->control);
}

/*---------------------------------------------------------------------------*/

uint32_t ospopup_get_selected(const OSPopUp *popup)
{
    cassert_no_null(popup);
    if (popup->nitems == 0)
        return UINT32_MAX;
    return nae_popup_get_selected(popup->control.tree, 0);
}

/*---------------------------------------------------------------------------*/

void ospopup_bounds(const OSPopUp *popup, const char_t *text, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    cassert_no_null(popup);
    cassert_no_null(width);
    cassert_no_null(height);
    nae_popup_bounds(popup->control.tree, 0, text, &w, &h);
    *width = (real32_t)w;
    *height = (real32_t)h;
}

/*---------------------------------------------------------------------------*/

void ospopup_attach(OSPopUp *popup, OSPanel *panel)
{
    _oscontrol_attach(&popup->control, panel);
}

/*---------------------------------------------------------------------------*/

void ospopup_detach(OSPopUp *popup, OSPanel *panel)
{
    _oscontrol_detach(&popup->control, panel);
}

/*---------------------------------------------------------------------------*/

void ospopup_visible(OSPopUp *popup, const bool_t visible)
{
    _oscontrol_set_visible(&popup->control, visible);
}

/*---------------------------------------------------------------------------*/

void ospopup_enabled(OSPopUp *popup, const bool_t enabled)
{
    _oscontrol_set_enabled(&popup->control, enabled);
}

/*---------------------------------------------------------------------------*/

void ospopup_size(const OSPopUp *popup, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&popup->control, width, height);
}

/*---------------------------------------------------------------------------*/

void ospopup_origin(const OSPopUp *popup, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&popup->control, x, y);
}

/*---------------------------------------------------------------------------*/

void ospopup_frame(OSPopUp *popup, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    _oscontrol_set_frame(&popup->control, x, y, width, height);
}
