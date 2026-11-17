/*
 * NAppGUI's osgui on OpenTOS (G13, design.md D53, D64, D84): buttons.
 * OpenTOS port, MIT (as NAppGUI's).
 *
 * File: osbutton.c
 *
 * NappAES's button (nae_button_*) on the only object of the control's
 * tree, made a G_BOX and then the widget: every kind NAppGUI has -- push,
 * check box, three-state check box, radio, the toolbar's flat and toggle
 * buttons, with an image and a label -- drawn by objc_draw in the theme's
 * look, where the control is.  A press over it is given to nae_evnt, which
 * follows it as GEM's form_button does and tells NAE_ONCLICK when it is let
 * go on the button (its index the state); that is OnClick here.  Space
 * clicks the button with the focus; Return the default one (the window,
 * through _osbutton_command).  NAppGUI turns a radio button's group's
 * others off itself.
 */

#include "osgui_opentos.inl"
#include "osglobals_opentos.inl"
#include "osbutton_opentos.inl"
#include "oscontrol_opentos.inl"
#include "ospanel_opentos.inl"
#include "oswindow_opentos.inl"
#include "../osbutton.h"
#include "../osbutton.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <draw2d/font.h>
#include <draw2d/image.h>
#include <core/event.h>
#include <core/heap.h>
#include <sewer/bmath.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <cairo.h>
#include <string.h>

struct _osbutton_t
{
    OSControl control;
    uint32_t flags;
    bool_t clicked;             /* NAE_ONCLICK came while a press was followed */
    align_t align;
    gui_pos_t imgpos;
    uint32_t hpadding;
    uint32_t vpadding;
    Font *font;
    Image *image;
    Listener *OnClick;
};

/*---------------------------------------------------------------------------*/

static int i_type(const uint32_t flags)
{
    switch (button_get_type(flags))
    {
    case ekBUTTON_PUSH:
        return NAE_BTN_PUSH;
    case ekBUTTON_CHECK2:
        return NAE_BTN_CHECK;
    case ekBUTTON_CHECK3:
        return NAE_BTN_CHECK3;
    case ekBUTTON_RADIO:
        return NAE_BTN_RADIO;
    case ekBUTTON_FLAT:
        return NAE_BTN_FLAT;
    case ekBUTTON_FLATGLE:
        return NAE_BTN_FLATGLE;
    default:
        cassert_default(button_get_type(flags));
    }
    return NAE_BTN_PUSH;
}

/*---------------------------------------------------------------------------*/

static int i_pos(const gui_pos_t pos)
{
    switch (pos)
    {
    case ekGUI_POS_LEFT:
        return NAE_POS_LEFT;
    case ekGUI_POS_RIGHT:
        return NAE_POS_RIGHT;
    case ekGUI_POS_TOP:
        return NAE_POS_TOP;
    case ekGUI_POS_BOTTOM:
        return NAE_POS_BOTTOM;
    case ekGUI_POS_NONE:
    default:
        return NAE_POS_NONE;
    }
}

/*---------------------------------------------------------------------------*/

static int i_nae_state(const gui_state_t state)
{
    return state == ekGUI_OFF ? 0 : (state == ekGUI_MIXED ? 2 : 1);
}

/*---------------------------------------------------------------------------*/

static gui_state_t i_gui_state(const int state)
{
    return state == 0 ? ekGUI_OFF : (state == 2 ? ekGUI_MIXED : ekGUI_ON);
}

/*---------------------------------------------------------------------------*/

static bool_t i_enabled(const OSButton *button)
{
    cassert_no_null(button);
    return _oscontrol_widget_enable((const OSWidget *)&button->control);
}

/*---------------------------------------------------------------------------*/

/* its image to NappAES: cairo's premultiplied ARGB32, copied there */
static void i_set_image(OSButton *button)
{
    OBJECT *tree = button->control.tree;
    if (button->image == NULL)
    {
        nae_button_image(tree, 0, NULL, 0, 0, 0, i_pos(button->imgpos));
    }
    else
    {
        cairo_surface_t *surface = (cairo_surface_t *)image_native(button->image);
        const unsigned char *data = NULL;
        cairo_surface_flush(surface);
        data = cairo_image_surface_get_data(surface);
        if (data != NULL)
            nae_button_image(tree, 0, (const uint32_t *)data, (short)cairo_image_surface_get_width(surface), (short)cairo_image_surface_get_height(surface), cairo_image_surface_get_stride(surface), i_pos(button->imgpos));
        else
            nae_button_image(tree, 0, NULL, 0, 0, 0, i_pos(button->imgpos));
    }
}

/*---------------------------------------------------------------------------*/

static int i_OnClick(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSButton *button = (OSButton *)data;
    cassert_no_null(button);
    cassert_no_null(e);
    cassert_unref(tree == button->control.tree, tree);
    button->clicked = TRUE;
    if (button->OnClick != NULL && i_enabled(button) == TRUE)
    {
        EvButton params;
        params.index = 0;
        params.state = i_gui_state(e->index);
        params.text = NULL;
        listener_event(button->OnClick, ekGUI_EVENT_BUTTON, button, &params, NULL, OSButton, EvButton, void);
    }
    _oswindow_release_transient_focus(&button->control);
    return 0;
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSButton *button = (OSButton *)control;
    EVNT e;
    cassert_no_null(button);
    cassert_no_null(ev);
    _oscontrol_place_tree(control);
    memcpy(&e, ev, sizeof(e));
    e.mwhich = MU_BUTTON;
    button->clicked = FALSE;
    wind_update(BEG_MCTRL);
    nae_evnt(control->tree, &e);
    wind_update(END_MCTRL);
    if (button->clicked == FALSE)
        _oswindow_release_transient_focus(control);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    cassert_no_null(control);
    cassert_no_null(ev);
    /* Space clicks it */
    if ((ev->key & 0xFF) == ' ' || (((uint16_t)ev->key >> 8) & 0xFF) == 0x39)
    {
        nae_button_click(control->tree, 0);
        return TRUE;
    }
    return FALSE;
}

/*---------------------------------------------------------------------------*/

static void i_focus(OSControl *control, const bool_t focused)
{
    cassert_no_null(control);
    nae_button_focus(control->tree, 0, focused == TRUE ? 1 : 0);
    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

static void i_mouse(OSControl *control, const int16_t x, const int16_t y, const osmouse_t how)
{
    OSButton *button = (OSButton *)control;
    cassert_no_null(button);
    unref(x);
    unref(y);
    nae_button_hover(control->tree, 0, how != ekOSMOUSE_EXIT ? 1 : 0);
    /* only the flat ones show it */
    if (button_is_flat(button->flags) == TRUE)
        _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {_oscontrol_draw_tree, i_press, i_key, i_focus, i_mouse, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSButton *osbutton_create(const uint32_t flags)
{
    OSButton *button = heap_new0(OSButton);
    _oscontrol_init(&button->control, ekGUI_TYPE_BUTTON, &i_VT, 1);
    _oscontrol_set_can_focus(&button->control, TRUE);
    button->flags = flags;
    button->align = ekCENTER;
    button->imgpos = ekGUI_POS_NONE;
    button->hpadding = UINT32_MAX;
    button->vpadding = UINT32_MAX;
    if (_osbutton_text_allowed(flags) == TRUE)
        button->font = _osgui_create_default_font();
    button->control.tree[0].ob_type = G_BOX;
    button->control.tree[0].ob_spec.index = 0x00001100L;
    nae_button_create(button->control.tree, 0, (uint32_t)i_type(flags));
    nae_on(button->control.tree, 0, NAE_ONCLICK, i_OnClick, button);
    return button;
}

/*---------------------------------------------------------------------------*/

void osbutton_destroy(OSButton **button)
{
    cassert_no_null(button);
    cassert_no_null(*button);
    listener_destroy(&(*button)->OnClick);
    ptr_destopt(font_destroy, &(*button)->font, Font);
    ptr_destopt(image_destroy, &(*button)->image, Image);
    nae_destroy((*button)->control.tree, 0);
    _oscontrol_destroy(&(*button)->control);
    heap_delete(button, OSButton);
}

/*---------------------------------------------------------------------------*/

void osbutton_OnClick(OSButton *button, Listener *listener)
{
    cassert_no_null(button);
    listener_update(&button->OnClick, listener);
}

/*---------------------------------------------------------------------------*/

void osbutton_text(OSButton *button, const char_t *text)
{
    cassert_no_null(button);
    cassert(_osbutton_text_allowed(button->flags) == TRUE);
    nae_button_text(button->control.tree, 0, text);
    _oscontrol_redraw(&button->control);
}

/*---------------------------------------------------------------------------*/

void osbutton_tooltip(OSButton *button, const char_t *text)
{
    cassert_no_null(button);
    nae_tooltip(button->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void osbutton_font(OSButton *button, const Font *font)
{
    /* kept, not drawn with: the AES draws its objects in its own font (D53) */
    cassert_no_null(button);
    if (button->font == NULL || font_equals(font, button->font) == FALSE)
    {
        ptr_destopt(font_destroy, &button->font, Font);
        button->font = font_copy(font);
    }
}

/*---------------------------------------------------------------------------*/

void osbutton_align(OSButton *button, const align_t align)
{
    /* GEM centres a button's text; a label beside its box is at its left */
    cassert_no_null(button);
    cassert(_osbutton_text_allowed(button->flags) == TRUE);
    button->align = align;
}

/*---------------------------------------------------------------------------*/

void osbutton_image(OSButton *button, const Image *image)
{
    cassert_no_null(button);
    cassert(_osbutton_image_allowed(button->flags) == TRUE);
    ptr_destopt(image_destroy, &button->image, Image);
    button->image = ptr_copyopt(image_copy, image, Image);
    i_set_image(button);
    _oscontrol_redraw(&button->control);
}

/*---------------------------------------------------------------------------*/

void osbutton_image_pos(OSButton *button, const gui_pos_t pos)
{
    cassert_no_null(button);
    cassert(button_is_flat(button->flags) == TRUE);
    button->imgpos = pos;
    nae_button_image_pos(button->control.tree, 0, i_pos(pos));
    _oscontrol_redraw(&button->control);
}

/*---------------------------------------------------------------------------*/

void osbutton_state(OSButton *button, const gui_state_t state)
{
    cassert_no_null(button);
    nae_button_state(button->control.tree, 0, i_nae_state(state));
    _oscontrol_redraw(&button->control);
}

/*---------------------------------------------------------------------------*/

gui_state_t osbutton_get_state(const OSButton *button)
{
    cassert_no_null(button);
    return i_gui_state(nae_button_get_state(button->control.tree, 0));
}

/*---------------------------------------------------------------------------*/

static void i_padding(OSButton *button)
{
    nae_button_padding(button->control.tree, 0, button->hpadding == UINT32_MAX ? (short)-1 : (short)button->hpadding, button->vpadding == UINT32_MAX ? (short)-1 : (short)button->vpadding);
}

/*---------------------------------------------------------------------------*/

void osbutton_hpadding(OSButton *button, const real32_t padding)
{
    cassert_no_null(button);
    button->hpadding = padding >= 0 ? (uint32_t)padding : UINT32_MAX;
    i_padding(button);
}

/*---------------------------------------------------------------------------*/

void osbutton_vpadding(OSButton *button, const real32_t padding)
{
    cassert_no_null(button);
    button->vpadding = padding >= 0 ? (uint32_t)padding : UINT32_MAX;
    i_padding(button);
}

/*---------------------------------------------------------------------------*/

void osbutton_bounds(const OSButton *button, const char_t *text, const real32_t refwidth, const real32_t refheight, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    cassert_no_null(button);
    cassert_no_null(width);
    cassert_no_null(height);
    nae_button_bounds(i_type(button->flags), text, (short)refwidth, (short)refheight, i_pos(button->imgpos), button->hpadding == UINT32_MAX ? (short)-1 : (short)button->hpadding, button->vpadding == UINT32_MAX ? (short)-1 : (short)button->vpadding, &w, &h);
    *width = (real32_t)w;
    *height = (real32_t)h;
}

/*---------------------------------------------------------------------------*/

void osbutton_attach(OSButton *button, OSPanel *panel)
{
    cassert_no_null(button);
    _oscontrol_attach(&button->control, panel);
}

/*---------------------------------------------------------------------------*/

void osbutton_detach(OSButton *button, OSPanel *panel)
{
    cassert_no_null(button);
    _oscontrol_detach(&button->control, panel);
}

/*---------------------------------------------------------------------------*/

void osbutton_visible(OSButton *button, const bool_t visible)
{
    cassert_no_null(button);
    _oscontrol_set_visible(&button->control, visible);
}

/*---------------------------------------------------------------------------*/

void osbutton_enabled(OSButton *button, const bool_t enabled)
{
    cassert_no_null(button);
    _oscontrol_set_enabled(&button->control, enabled);
}

/*---------------------------------------------------------------------------*/

void osbutton_size(const OSButton *button, real32_t *width, real32_t *height)
{
    cassert_no_null(button);
    _oscontrol_get_size(&button->control, width, height);
}

/*---------------------------------------------------------------------------*/

void osbutton_origin(const OSButton *button, real32_t *x, real32_t *y)
{
    cassert_no_null(button);
    _oscontrol_get_origin(&button->control, x, y);
}

/*---------------------------------------------------------------------------*/

void osbutton_frame(OSButton *button, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(button);
    _oscontrol_set_frame(&button->control, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

void _osbutton_command(OSButton *button)
{
    cassert_no_null(button);
    if (button->control.visible == TRUE && i_enabled(button) == TRUE)
        nae_button_click(button->control.tree, 0);
}

/*---------------------------------------------------------------------------*/

void _osbutton_set_default(OSButton *button, const bool_t is_default)
{
    cassert_no_null(button);
    if (button_get_type(button->flags) == ekBUTTON_PUSH)
        nae_button_default(button->control.tree, 0, is_default == TRUE ? 1 : 0);
    else
        nae_button_default(button->control.tree, 0, 0);
    _oscontrol_redraw(&button->control);
}
