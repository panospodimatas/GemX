/*
 * NAppGUI's osgui on GEM (G13, design.md D57, D64): combo boxes.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oscombo.c
 *
 * A combo box is NAPPAES.SLB's NAE_COMBO (NAE_EDITABLE) on the control's one
 * object: an editable field with an arrow that opens its list below it.
 * A pick from the list is told as NAppGUI's OnSelect (an EvButton with
 * its index, as Windows' CBN_SELCHANGE); each key that changes the text
 * as OnFilter (EvText, EvTextFilter: the text replaced if the listener
 * asks, as CBN_EDITCHANGE); the text as OnChange when the focus leaves
 * (_oscombo_resign_focus, as Windows and GTK do).
 *
 * NappAES keeps one widget with the keys for all trees (the last clicked):
 * the control's own focus, osgui's, is given to it and taken from it by
 * clicks and keys made here -- with the tree placed far off the screen,
 * so that what NappAES draws then is clipped away, and the control drawn
 * again by the window, clipped to its visible rectangles.  A combo made
 * not editable opens its list on a click on the field too, and takes no
 * keys but Up and Down.
 */

#include "oscontrol_gemx.inl"
#include "ospanel_gemx.inl"
#include "oswindow_gemx.inl"
#include "osgui_gemx.inl"
#include "../oscombo.h"
#include "../oscombo.inl"
#include "../osgui.inl"
#include <core/event.h>
#include <core/heap.h>
#include <sewer/cassert.h>
#include <string.h>

/* NappAES's combo arrow's width (lib/nappaes/choose.c's ARROW_W) */
#define i_ARROW_W 18

/* where the tree is put while NappAES is worked without being seen */
#define i_OFFSCREEN (-16000)

struct _oscombo_t
{
    OSControl control;
    uint32_t flags;
    uint32_t nitems;
    bool_t editable;
    bool_t launch_event;
    Listener *OnFilter;
    Listener *OnChange;
    Listener *OnFocus;
    Listener *OnSelect;
};

/* the hook GTK's oswindow asks (no caller on GEM yet) */
bool_t _oscombo_autosel(const OSCombo *combo);

/*---------------------------------------------------------------------------*/

static int i_OnSelect(OBJECT *tree, const NAE_EVENT *e, void *data)
{
    OSCombo *combo = (OSCombo *)data;
    cassert_no_null(combo);
    cassert_no_null(e);
    unref(tree);
    if (combo->launch_event == TRUE && combo->control.enabled == TRUE && combo->OnSelect != NULL && e->index >= 0)
    {
        EvButton params;
        params.state = ekGUI_ON;
        params.index = (uint32_t)e->index;
        params.text = NULL;
        listener_event(combo->OnSelect, ekGUI_EVENT_BUTTON, combo, &params, NULL, OSCombo, EvButton, void);
    }
    return 0;
}

/*---------------------------------------------------------------------------*/

/* the tree far off the screen, as large as the control */
static void i_place_offscreen(OSCombo *combo)
{
    OBJECT *tree = combo->control.tree;
    tree[0].ob_x = i_OFFSCREEN;
    tree[0].ob_y = i_OFFSCREEN;
    tree[0].ob_width = (short)combo->control.width;
    tree[0].ob_height = (short)combo->control.height;
}

/*---------------------------------------------------------------------------*/

/* NappAES's keys given to the combo: a click, unseen, at its field's end */
static void i_nappaes_focus(OSCombo *combo)
{
    if (combo->control.width > i_ARROW_W + 6 && combo->control.height > 0)
    {
        EVNT ev;
        i_place_offscreen(combo);
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = MU_BUTTON;
        ev.mx = (short)(i_OFFSCREEN + combo->control.width - i_ARROW_W - 2);
        ev.my = (short)(i_OFFSCREEN + combo->control.height / 2);
        ev.mbutton = 1;
        ev.mclicks = 1;
        nae_evnt(combo->control.tree, &ev);
    }
}

/*---------------------------------------------------------------------------*/

/* NappAES's keys taken from it: had (whichever tree had them), then Tab */
static void i_nappaes_blur(OSCombo *combo)
{
    EVNT ev;
    i_nappaes_focus(combo);
    i_place_offscreen(combo);
    memset(&ev, 0, sizeof(ev));
    ev.mwhich = MU_KEYBD;
    ev.key = 0x0F09;
    nae_evnt(combo->control.tree, &ev);
}

/*---------------------------------------------------------------------------*/

/* a key the field edits with (NappAES's choose_key) */
static bool_t i_edit_key(const int16_t key)
{
    uint8_t c = (uint8_t)key;
    uint8_t scan = (uint8_t)((uint16_t)key >> 8);
    if (c >= 0x20 || c == 8)
        return TRUE;
    if (c == 0 && (scan == 0x53 || scan == 0x4B || scan == 0x4D || scan == 0x47 || scan == 0x4F))
        return TRUE;
    return FALSE;
}

/*---------------------------------------------------------------------------*/

/* UTF-8 characters in the first nbytes of text */
static uint32_t i_nchars(const char_t *text, const uint32_t nbytes)
{
    uint32_t i, n = 0;
    for (i = 0; i < nbytes && text[i] != '\0'; ++i)
    {
        if (((uint8_t)text[i] & 0xC0) != 0x80)
            n += 1;
    }
    return n;
}

/*---------------------------------------------------------------------------*/

/* the text changed by a key, before -> after: OnFilter told */
static void i_filter(OSCombo *combo, const char_t *before, const char_t *after)
{
    if (combo->launch_event == TRUE && combo->control.enabled == TRUE && combo->OnFilter != NULL)
    {
        uint32_t lb = (uint32_t)strlen(before), la = (uint32_t)strlen(after), p = 0, cbytes;
        char_t *text = _oscontrol_dup_str(after);
        EvText params;
        EvTextFilter result;
        while (p < lb && p < la && before[p] == after[p])
            p += 1;
        cbytes = la > lb ? p + (la - lb) : p;
        params.text = text;
        params.cpos = i_nchars(after, cbytes);
        params.len = (int32_t)i_nchars(after, la) - (int32_t)i_nchars(before, lb);
        result.apply = FALSE;
        result.text[0] = '\0';
        result.cpos = UINT32_MAX;
        listener_event(combo->OnFilter, ekGUI_EVENT_TXTFILTER, combo, &params, &result, OSCombo, EvText, EvTextFilter);
        _oscontrol_free_str(&text);
        if (result.apply == TRUE)
        {
            /* the cursor at the end (NappAES sets no other place) */
            bool_t prev = combo->launch_event;
            combo->launch_event = FALSE;
            nae_combo_text(combo->control.tree, 0, result.text);
            combo->launch_event = prev;
        }
    }
}

/*---------------------------------------------------------------------------*/

/* Up and Down: the item before or after chosen */
static bool_t i_move_selection(OSCombo *combo, const int32_t step)
{
    uint32_t sel = nae_combo_get_selected(combo->control.tree, 0);
    uint32_t next = 0;
    if (combo->nitems == 0)
        return FALSE;
    if (sel == UINT32_MAX)
        next = 0;
    else if (step < 0)
        next = sel > 0 ? sel - 1 : 0;
    else
        next = sel + 1 < combo->nitems ? sel + 1 : sel;
    if (next != sel)
    {
        nae_combo_selected(combo->control.tree, 0, next);
        if (combo->launch_event == TRUE && combo->OnSelect != NULL)
        {
            EvButton params;
            params.state = ekGUI_ON;
            params.index = next;
            params.text = NULL;
            listener_event(combo->OnSelect, ekGUI_EVENT_BUTTON, combo, &params, NULL, OSCombo, EvButton, void);
        }
    }
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    _oscontrol_draw_tree(control, clip);
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSCombo *combo = (OSCombo *)control;
    EVNT copy = *ev;
    cassert_no_null(combo);
    _oscontrol_place_tree(control);
    copy.mwhich = MU_BUTTON;
    if (combo->editable == FALSE)
    {
        /* not editable: the field opens the list, as the arrow */
        int16_t x, y;
        _oscontrol_screen(control, &x, &y);
        copy.mx = (short)(x + control->width - i_ARROW_W / 2);
    }
    nae_evnt(control->tree, &copy);
    _oscontrol_redraw(control);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    OSCombo *combo = (OSCombo *)control;
    uint8_t c = (uint8_t)ev->key;
    uint8_t scan = (uint8_t)((uint16_t)ev->key >> 8);
    bool_t took = FALSE;
    cassert_no_null(combo);

    if (c == 0 && (scan == 0x48 || scan == 0x50))
    {
        took = i_move_selection(combo, scan == 0x48 ? -1 : 1);
    }
    else if (combo->editable == TRUE)
    {
        char_t *before = _oscontrol_dup_str(nae_combo_get_text(control->tree, 0));
        EVNT copy = *ev;
        i_place_offscreen(combo);
        copy.mwhich = MU_KEYBD;
        took = nae_evnt(control->tree, &copy) ? TRUE : FALSE;
        if (took == FALSE && i_edit_key(ev->key) == TRUE)
        {
            /* the keys had gone to another tree's widget: given back */
            i_nappaes_focus(combo);
            i_place_offscreen(combo);
            copy = *ev;
            copy.mwhich = MU_KEYBD;
            took = nae_evnt(control->tree, &copy) ? TRUE : FALSE;
        }

        if (strcmp(before, nae_combo_get_text(control->tree, 0)) != 0)
        {
            char_t *after = _oscontrol_dup_str(nae_combo_get_text(control->tree, 0));
            i_filter(combo, before, after);
            _oscontrol_free_str(&after);
        }

        _oscontrol_free_str(&before);
    }

    if (took == TRUE)
        _oscontrol_redraw(control);
    return took;
}

/*---------------------------------------------------------------------------*/

static void i_focus(OSControl *control, const bool_t focused)
{
    OSCombo *combo = (OSCombo *)control;
    cassert_no_null(combo);
    if (focused == TRUE)
    {
        if (combo->editable == TRUE)
            i_nappaes_focus(combo);
    }
    else
    {
        i_nappaes_blur(combo);
    }

    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, i_press, i_key, i_focus, NULL, NULL, NULL};

/*---------------------------------------------------------------------------*/

OSCombo *oscombo_create(const uint32_t flags)
{
    OSCombo *combo = heap_new0(OSCombo);
    OBJECT *tree = NULL;
    _oscontrol_init(&combo->control, ekGUI_TYPE_COMBOBOX, &i_VT, 1);
    tree = combo->control.tree;
    tree[0].ob_type = G_BOX;
    tree[0].ob_spec.index = 0x00001100L;
    nae_combo_create(tree, 0, NAE_EDITABLE);
    nae_on(tree, 0, NAE_ONSELECT, i_OnSelect, combo);
    combo->control.can_focus = TRUE;
    combo->flags = flags;
    combo->nitems = 0;
    combo->editable = TRUE;
    combo->launch_event = TRUE;
    return combo;
}

/*---------------------------------------------------------------------------*/

void oscombo_destroy(OSCombo **combo)
{
    cassert_no_null(combo);
    cassert_no_null(*combo);
    listener_destroy(&(*combo)->OnFilter);
    listener_destroy(&(*combo)->OnChange);
    listener_destroy(&(*combo)->OnFocus);
    listener_destroy(&(*combo)->OnSelect);
    nae_destroy((*combo)->control.tree, 0);
    _oscontrol_destroy(&(*combo)->control);
    heap_delete(combo, OSCombo);
}

/*---------------------------------------------------------------------------*/

void oscombo_OnFilter(OSCombo *combo, Listener *listener)
{
    cassert_no_null(combo);
    listener_update(&combo->OnFilter, listener);
}

/*---------------------------------------------------------------------------*/

void oscombo_OnChange(OSCombo *combo, Listener *listener)
{
    cassert_no_null(combo);
    listener_update(&combo->OnChange, listener);
}

/*---------------------------------------------------------------------------*/

void oscombo_OnFocus(OSCombo *combo, Listener *listener)
{
    cassert_no_null(combo);
    listener_update(&combo->OnFocus, listener);
}

/*---------------------------------------------------------------------------*/

void oscombo_OnSelect(OSCombo *combo, Listener *listener)
{
    cassert_no_null(combo);
    listener_update(&combo->OnSelect, listener);
}

/*---------------------------------------------------------------------------*/

void oscombo_text(OSCombo *combo, const char_t *text)
{
    cassert_no_null(combo);
    combo->launch_event = FALSE;
    nae_combo_text(combo->control.tree, 0, text);
    combo->launch_event = TRUE;
    _oscontrol_redraw(&combo->control);
}

/*---------------------------------------------------------------------------*/

void oscombo_tooltip(OSCombo *combo, const char_t *text)
{
    cassert_no_null(combo);
    nae_tooltip(combo->control.tree, 0, text);
}

/*---------------------------------------------------------------------------*/

void oscombo_font(OSCombo *combo, const Font *font)
{
    /* the AES's font, as every control's (D53) */
    unref(combo);
    unref(font);
}

/*---------------------------------------------------------------------------*/

void oscombo_align(OSCombo *combo, const align_t align)
{
    /* NappAES's field: its text on the left */
    unref(combo);
    unref(align);
}

/*---------------------------------------------------------------------------*/

void oscombo_passmode(OSCombo *combo, const bool_t passmode)
{
    /* NappAES's field shows its text */
    unref(combo);
    unref(passmode);
}

/*---------------------------------------------------------------------------*/

void oscombo_editable(OSCombo *combo, const bool_t is_editable)
{
    cassert_no_null(combo);
    combo->editable = is_editable;
}

/*---------------------------------------------------------------------------*/

void oscombo_autoselect(OSCombo *combo, const bool_t autoselect)
{
    cassert_no_null(combo);
    if (autoselect == TRUE)
        BIT_SET(combo->flags, ekCOMBO_AUTOSEL);
    else
        BIT_CLEAR(combo->flags, ekCOMBO_AUTOSEL);
}

/*---------------------------------------------------------------------------*/

void oscombo_select(OSCombo *combo, const int32_t start, const int32_t end)
{
    /* NappAES's field has a cursor, no selection */
    unref(combo);
    unref(start);
    unref(end);
}

/*---------------------------------------------------------------------------*/

void oscombo_color(OSCombo *combo, const color_t color)
{
    /* the theme's (D73) */
    unref(combo);
    unref(color);
}

/*---------------------------------------------------------------------------*/

void oscombo_bgcolor(OSCombo *combo, const color_t color)
{
    unref(combo);
    unref(color);
}

/*---------------------------------------------------------------------------*/

void oscombo_elem(OSCombo *combo, const ctrl_op_t op, const uint32_t index, const char_t *text, const Image *image)
{
    OBJECT *tree = NULL;
    cassert_no_null(combo);
    unref(image);
    tree = combo->control.tree;
    combo->launch_event = FALSE;
    switch (op)
    {
    case ekCTRL_OP_ADD:
        if (nae_combo_elem(tree, 0, NAE_ADD, index, text) == 0)
            combo->nitems += 1;
        break;
    case ekCTRL_OP_INS:
        if (nae_combo_elem(tree, 0, NAE_INSERT, index, text) == 0)
            combo->nitems += 1;
        break;
    case ekCTRL_OP_DEL:
        if (nae_combo_elem(tree, 0, NAE_DELETE, index, NULL) == 0)
            combo->nitems -= 1;
        break;
    case ekCTRL_OP_SET:
        nae_combo_elem(tree, 0, NAE_SET, index, text);
        break;
    default:
        cassert_default(op);
    }

    /* no text yet: the first item's, as Windows' */
    if (combo->nitems > 0 && nae_combo_get_text(tree, 0)[0] == '\0' && nae_combo_get_selected(tree, 0) == UINT32_MAX)
        nae_combo_selected(tree, 0, 0);

    combo->launch_event = TRUE;
    _oscontrol_redraw(&combo->control);
}

/*---------------------------------------------------------------------------*/

void oscombo_list_height(OSCombo *combo, const uint32_t num_elems)
{
    cassert_no_null(combo);
    nae_combo_list_height(combo->control.tree, 0, num_elems);
}

/*---------------------------------------------------------------------------*/

void oscombo_selected(OSCombo *combo, const uint32_t index)
{
    cassert_no_null(combo);
    combo->launch_event = FALSE;
    if (index != UINT32_MAX && index < combo->nitems)
        nae_combo_selected(combo->control.tree, 0, index);
    else if (index == UINT32_MAX)
        nae_combo_text(combo->control.tree, 0, "");
    combo->launch_event = TRUE;
    _oscontrol_redraw(&combo->control);
}

/*---------------------------------------------------------------------------*/

uint32_t oscombo_get_selected(const OSCombo *combo)
{
    cassert_no_null(combo);
    return nae_combo_get_selected(combo->control.tree, 0);
}

/*---------------------------------------------------------------------------*/

void oscombo_bounds(const OSCombo *combo, const real32_t refwidth, real32_t *width, real32_t *height)
{
    short w = 0, h = 0;
    cassert_no_null(combo);
    cassert_no_null(width);
    cassert_no_null(height);
    nae_combo_bounds(combo->control.tree, 0, (short)refwidth, &w, &h);
    *width = (real32_t)w;
    *height = (real32_t)h;
}

/*---------------------------------------------------------------------------*/

void oscombo_clipboard(OSCombo *combo, const clipboard_t clipboard)
{
    /* NappAES's field has no selection to copy or cut, nor a paste */
    unref(combo);
    unref(clipboard);
}

/*---------------------------------------------------------------------------*/

void oscombo_attach(OSCombo *combo, OSPanel *panel)
{
    _oscontrol_attach(&combo->control, panel);
}

/*---------------------------------------------------------------------------*/

void oscombo_detach(OSCombo *combo, OSPanel *panel)
{
    _oscontrol_detach(&combo->control, panel);
}

/*---------------------------------------------------------------------------*/

void oscombo_visible(OSCombo *combo, const bool_t visible)
{
    _oscontrol_set_visible(&combo->control, visible);
}

/*---------------------------------------------------------------------------*/

void oscombo_enabled(OSCombo *combo, const bool_t enabled)
{
    _oscontrol_set_enabled(&combo->control, enabled);
}

/*---------------------------------------------------------------------------*/

void oscombo_size(const OSCombo *combo, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(&combo->control, width, height);
}

/*---------------------------------------------------------------------------*/

void oscombo_origin(const OSCombo *combo, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(&combo->control, x, y);
}

/*---------------------------------------------------------------------------*/

void oscombo_frame(OSCombo *combo, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    _oscontrol_set_frame(&combo->control, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

bool_t _oscombo_autosel(const OSCombo *combo)
{
    cassert_no_null(combo);
    return BIT_TEST(combo->flags, ekCOMBO_AUTOSEL);
}

/*---------------------------------------------------------------------------*/

bool_t _oscombo_resign_focus(const OSCombo *combo)
{
    bool_t lost_focus = TRUE;
    cassert_no_null(combo);
    if (combo->launch_event == TRUE && combo->control.enabled == TRUE && combo->OnChange != NULL)
    {
        /* a copy: the listener may set the text again */
        char_t *text = _oscontrol_dup_str(nae_combo_get_text(combo->control.tree, 0));
        uint32_t nchars = i_nchars(text, (uint32_t)strlen(text));
        EvText params;
        params.text = text;
        params.cpos = nchars;
        params.len = (int32_t)nchars;
        listener_event(combo->OnChange, ekGUI_EVENT_TXTCHANGE, combo, &params, &lost_focus, OSCombo, EvText, bool_t);
        _oscontrol_free_str(&text);
    }

    return lost_focus;
}

/*---------------------------------------------------------------------------*/

void _oscombo_focus(OSCombo *combo, const bool_t focus)
{
    cassert_no_null(combo);
    if (combo->OnFocus != NULL)
    {
        bool_t params = focus;
        listener_event(combo->OnFocus, ekGUI_EVENT_FOCUS, combo, &params, NULL, OSCombo, bool_t, void);
    }
}
