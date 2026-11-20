/*
 * NAppGUI's osgui on GEM (G13, design.md D50, D53, D64): edit boxes.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osedit.c
 *
 * An edit box is the AES's editor object (G_EDIT, MagiC's, an XEDITINFO
 * of edit_create) in a box of the control's own: a frame, the padding in
 * the editor's background, the text's area -- one line, or several for
 * ekEDIT_MULTI, wrapped at words.  The AES editor draws the text, in its
 * font and pens, and the cursor; what NAppGUI needs beyond it is here, in
 * a text engine (OSEdBuf) that ostext.c shares:
 *
 *  - the text is the control's own buffer, UTF-8, of any length; the
 *    editor is handed, each time it is drawn, only the part that shows --
 *    the line from its first column shown (one line: scrolled sideways so
 *    the cursor shows), or the rows shown (several: the paragraphs broken
 *    into rows at words where they wrap, scrolled by whole rows) -- so its
 *    buffer is small, its first line and column always 0, and the cursor
 *    put where it is in that part (edit_set_cursor);
 *  - the keys are worked here, on that buffer: the editor's edit_evnt
 *    would edit the part it holds, and NAppGUI wants what it does not do
 *    yet -- a selection (Shift with the arrows, Home and End, the mouse,
 *    Ctrl+A, a double click; drawn over the editor's text in the
 *    theme's selection colours), words (Ctrl with the arrows, Backspace
 *    and Delete), the clipboard (GEM's scrap directory, SCRAP.TXT: Ctrl+C,
 *    Ctrl+X, Ctrl+V), characters past ASCII (a key's Latin-1 as UTF-8)
 *    and the text filtered before it is kept;
 *  - a click is placed with the editor's own measure (the AES's VDI, the
 *    editor's font), at the nearer edge of the character under it;
 *  - a password (passmode) is the real text kept here and bullets
 *    (U+2022), one per character, handed to the editor; it is not copied.
 *
 * Its events are Windows' and GTK's: OnFilter after each change the user
 * makes (the whole text, the cursor; the result may replace both), OnChange
 * when the focus would leave (it may keep it), OnFocus.  One font and one
 * pair of colours for the whole box: the editor's (edit_set_font, its
 * pens: NAppGUI's colours as the nearest of GEM's 16).
 */

#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "../osedit.h"
#include "../osedit.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <draw2d/font.h>
#include <core/event.h>
#include <core/heap.h>
#include <core/strings.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <stdio.h>
#include <string.h>

/* AES.SLB's editor maker under its own name (lib/aes/edit.c), the one
 * edit_create() calls: that name is NAppGUI's gui layer's too */
XEDITINFO *aes_edit_create(void);

/* ---- the text engine, ostext.c's too (its prototypes there as well) ---- */

typedef struct _osedbuf_t OSEdBuf;

/* the rows or the scroll changed: the control's scroll bars told */
typedef void (*FPtr_osedbuf)(OSControl *control);

OSEdBuf *_osedbuf_create(OSControl *control, const bool_t multi);

void _osedbuf_destroy(OSEdBuf **buf);

void _osedbuf_OnChange(OSEdBuf *buf, FPtr_osedbuf func);

void _osedbuf_area(OSEdBuf *buf, const int16_t x, const int16_t y, const int16_t width, const int16_t height);

void _osedbuf_font(OSEdBuf *buf, const char_t *family, const real32_t size, const uint32_t style);

void _osedbuf_colors(OSEdBuf *buf, const color_t text, const color_t back);

color_t _osedbuf_back_color(const OSEdBuf *buf);

void _osedbuf_passmode(OSEdBuf *buf, const bool_t passmode);

void _osedbuf_wrap(OSEdBuf *buf, const bool_t wrap);

void _osedbuf_align(OSEdBuf *buf, const align_t align);

int16_t _osedbuf_line_height(const OSEdBuf *buf);

void _osedbuf_set_text(OSEdBuf *buf, const char_t *text);

void _osedbuf_append(OSEdBuf *buf, const char_t *text);

void _osedbuf_insert(OSEdBuf *buf, const char_t *text, uint32_t *from, uint32_t *to);

void _osedbuf_replace(OSEdBuf *buf, const uint32_t from, const uint32_t to, const char_t *text);

const char_t *_osedbuf_text(const OSEdBuf *buf);

uint32_t _osedbuf_nchars(const OSEdBuf *buf);

uint32_t _osedbuf_char_pos(const OSEdBuf *buf, const uint32_t byte);

void _osedbuf_select(OSEdBuf *buf, const int32_t start, const int32_t end);

void _osedbuf_selection(const OSEdBuf *buf, uint32_t *start, uint32_t *end);

uint32_t _osedbuf_caret(const OSEdBuf *buf);

void _osedbuf_set_caret(OSEdBuf *buf, const uint32_t cpos);

uint32_t _osedbuf_rows(const OSEdBuf *buf);

uint32_t _osedbuf_visible_rows(const OSEdBuf *buf);

uint32_t _osedbuf_first(const OSEdBuf *buf);

void _osedbuf_set_first(OSEdBuf *buf, const uint32_t first);

bool_t _osedbuf_scroll(OSEdBuf *buf, const int32_t rows);

void _osedbuf_show_caret(OSEdBuf *buf);

bool_t _osedbuf_key(OSEdBuf *buf, const EVNT *ev, const bool_t editable, bool_t *changed, uint32_t *ins_from, uint32_t *ins_to);

bool_t _osedbuf_clipboard(OSEdBuf *buf, const clipboard_t clipboard, const bool_t editable, uint32_t *ins_from, uint32_t *ins_to);

void _osedbuf_press(OSEdBuf *buf, const EVNT *ev);

void _osedbuf_draw(OSEdBuf *buf, const GRECT *clip, const bool_t caret, const bool_t selection, const bool_t enabled);

/* ------------------------------------------------------------------------ */

/* ---- OSEdit -------------------------------------------------------------- */

/* the frame, the padding's sides */
#define i_BORDER 1
#define i_HPAD 3
#define i_VPAD 6

struct _osedit_t
{
    OSControl control;
    OSEdBuf *buf;
    uint32_t flags;
    bool_t launch_event;
    bool_t editable;
    bool_t autoselect;
    bool_t focused;
    bool_t click_focus;
    uint32_t vpadding;
    color_t color;
    color_t bgcolor;
    char_t *tooltip;
    Listener *OnFilter;
    Listener *OnChange;
    Listener *OnFocus;
};

/*---------------------------------------------------------------------------*/

static uint32_t i_vpad(const OSEdit *edit)
{
    return edit->vpadding == UINT32_MAX ? i_VPAD : edit->vpadding;
}

/*---------------------------------------------------------------------------*/

/* the text's area in the control: inside the frame and the padding */
static void i_area(OSEdit *edit)
{
    int16_t w = (int16_t)edit->control.width, h = (int16_t)edit->control.height;
    int16_t x = i_BORDER + i_HPAD, y = i_BORDER;
    int16_t aw = (int16_t)(w - 2 * x), ah = (int16_t)(h - 2 * i_BORDER);
    if (edit_get_type(edit->flags) == ekEDIT_MULTI)
    {
        int16_t vp = (int16_t)(i_vpad(edit) / 2);
        y = (int16_t)(i_BORDER + vp);
        ah = (int16_t)(h - 2 * y);
    }
    if (aw < 1)
        aw = 1;
    if (ah < 1)
        ah = 1;
    _osedbuf_area(edit->buf, x, y, aw, ah);
}

/*---------------------------------------------------------------------------*/

static bool_t i_enabled(const OSEdit *edit)
{
    return _oscontrol_widget_enable(cast_const(edit, OSWidget));
}

/*---------------------------------------------------------------------------*/

/* the user changed the text: OnFilter (Windows' EN_UPDATE: the whole text,
 * the cursor after the change), its result kept */
static void i_filter(OSEdit *edit)
{
    cassert_no_null(edit);
    if (edit->launch_event == TRUE && edit->OnFilter != NULL && i_enabled(edit) == TRUE)
    {
        EvText params;
        EvTextFilter result;
        params.text = _osedbuf_text(edit->buf);
        params.cpos = _osedbuf_caret(edit->buf);
        params.len = INT32_MAX;
        result.apply = FALSE;
        result.text[0] = '\0';
        result.cpos = UINT32_MAX;
        listener_event(edit->OnFilter, ekGUI_EVENT_TXTFILTER, edit, &params, &result, OSEdit, EvText, EvTextFilter);

        if (result.apply == TRUE)
        {
            bool_t prev = edit->launch_event;
            edit->launch_event = FALSE;
            _osedbuf_set_text(edit->buf, result.text);
            edit->launch_event = prev;
        }

        _osedbuf_set_caret(edit->buf, result.cpos != UINT32_MAX ? result.cpos : params.cpos);
    }
}

/*---------------------------------------------------------------------------*/

/* the field's frame: NappAES's, in the theme's look (D84) */
static void i_frame(const GRECT *r, const bool_t focused, const bool_t enabled, const GRECT *clip)
{
    short cl[4];
    cl[0] = clip->g_x;
    cl[1] = clip->g_y;
    cl[2] = (short)(clip->g_x + clip->g_w - 1);
    cl[3] = (short)(clip->g_y + clip->g_h - 1);
    nae_field_frame(r->g_x, r->g_y, r->g_w, r->g_h, focused == TRUE ? 1 : 0, enabled == TRUE ? 1 : 0, cl);
}

/*---------------------------------------------------------------------------*/

static void i_draw(OSControl *control, const GRECT *clip)
{
    OSEdit *edit = cast(control, OSEdit);
    GRECT r, inner;
    bool_t enabled;
    cassert_no_null(edit);
    enabled = i_enabled(edit);
    _oscontrol_screen_rect(control, &r);
    inner.g_x = (short)(r.g_x + i_BORDER);
    inner.g_y = (short)(r.g_y + i_BORDER);
    inner.g_w = (short)(r.g_w - 2 * i_BORDER);
    inner.g_h = (short)(r.g_h - 2 * i_BORDER);
    _osgui_fill(&inner, _osedbuf_back_color(edit->buf), clip);
    _osedbuf_draw(edit->buf, clip, (bool_t)(edit->focused == TRUE && edit->editable == TRUE && enabled == TRUE), edit->focused, enabled);
    i_frame(&r, edit->focused, enabled, clip);
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSEdit *edit = cast(control, OSEdit);
    cassert_no_null(edit);
    /* a click that brought the focus to an autoselect box keeps it all
     * selected (Windows', GTK's) */
    if (edit->click_focus == TRUE && edit->autoselect == TRUE)
    {
        edit->click_focus = FALSE;
        return TRUE;
    }

    edit->click_focus = FALSE;
    _osedbuf_press(edit->buf, ev);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    OSEdit *edit = cast(control, OSEdit);
    bool_t changed = FALSE, taken = FALSE;
    uint32_t from = 0, to = 0;
    cassert_no_null(edit);
    edit->click_focus = FALSE;
    if (i_enabled(edit) == FALSE)
        return FALSE;
    /* Bare-metal edition: Return in a one-line field is OnChange, as on Windows and GTK (NAppGUI's edit_OnChange: the
     * focus leaving, or Return) -- the window gives the field Return when it has no default button */
    if (edit_get_type(edit->flags) != ekEDIT_MULTI && ((ev->key & 0xFF) == 13 || (ev->key >> 8) == 0x1C ||
                                                       (ev->key >> 8) == 0x72))
    {
        _osedit_resign_focus(edit);
        return TRUE;
    }
    taken = _osedbuf_key(edit->buf, ev, edit->editable, &changed, &from, &to);
    if (changed == TRUE)
        i_filter(edit);
    if (taken == TRUE)
        _oscontrol_redraw(control);
    return taken;
}

/*---------------------------------------------------------------------------*/

static void i_focus(OSControl *control, const bool_t focused)
{
    OSEdit *edit = cast(control, OSEdit);
    cassert_no_null(edit);
    edit->focused = focused;
    edit->click_focus = FALSE;
    if (focused == TRUE)
    {
        short mx, my, mb, ks;
        graf_mkstate(&mx, &my, &mb, &ks);
        edit->click_focus = (bool_t)((mb & 1) != 0);
        _osedbuf_show_caret(edit->buf);
    }
    _oscontrol_redraw(control);
}

/*---------------------------------------------------------------------------*/

static void i_mouse(OSControl *control, const int16_t x, const int16_t y, const osmouse_t how)
{
    unref(control);
    unref(x);
    unref(y);
    if (how == ekOSMOUSE_ENTER)
        graf_mouse(TEXT_CRSR, NULL);
    else if (how == ekOSMOUSE_EXIT)
        graf_mouse(ARROW, NULL);
}

/*---------------------------------------------------------------------------*/

static bool_t i_wheel(OSControl *control, const int16_t x, const int16_t y, const int16_t delta)
{
    OSEdit *edit = cast(control, OSEdit);
    cassert_no_null(edit);
    unref(x);
    unref(y);
    if (_osedbuf_scroll(edit->buf, delta < 0 ? -3 : 3) == TRUE)
    {
        _oscontrol_redraw(control);
        return TRUE;
    }
    return FALSE;
}

/*---------------------------------------------------------------------------*/

static void i_placed(OSControl *control)
{
    i_area(cast(control, OSEdit));
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, i_press, i_key, i_focus, i_mouse, i_wheel, i_placed};

/*---------------------------------------------------------------------------*/

OSEdit *osedit_create(const uint32_t flags)
{
    OSEdit *edit = heap_new0(OSEdit);
    _oscontrol_init(&edit->control, ekGUI_TYPE_EDITBOX, &i_VT, 2);
    edit->buf = _osedbuf_create(&edit->control, (bool_t)(edit_get_type(flags) == ekEDIT_MULTI));
    edit->flags = flags;
    edit->launch_event = TRUE;
    edit->editable = TRUE;
    edit->autoselect = (bool_t)((flags & ekEDIT_AUTOSEL) != 0);
    edit->vpadding = UINT32_MAX;
    edit->color = kCOLOR_DEFAULT;
    edit->bgcolor = kCOLOR_DEFAULT;
    _oscontrol_set_can_focus(&edit->control, TRUE);
    return edit;
}

/*---------------------------------------------------------------------------*/

void osedit_destroy(OSEdit **edit)
{
    cassert_no_null(edit);
    cassert_no_null(*edit);
    listener_destroy(&(*edit)->OnFilter);
    listener_destroy(&(*edit)->OnChange);
    listener_destroy(&(*edit)->OnFocus);
    _oscontrol_free_str(&(*edit)->tooltip);
    _osedbuf_destroy(&(*edit)->buf);
    _oscontrol_destroy(&(*edit)->control);
    heap_delete(edit, OSEdit);
}

/*---------------------------------------------------------------------------*/

void osedit_OnFilter(OSEdit *edit, Listener *listener)
{
    cassert_no_null(edit);
    listener_update(&edit->OnFilter, listener);
}

/*---------------------------------------------------------------------------*/

void osedit_OnChange(OSEdit *edit, Listener *listener)
{
    cassert_no_null(edit);
    listener_update(&edit->OnChange, listener);
}

/*---------------------------------------------------------------------------*/

void osedit_OnFocus(OSEdit *edit, Listener *listener)
{
    cassert_no_null(edit);
    listener_update(&edit->OnFocus, listener);
}

/*---------------------------------------------------------------------------*/

void osedit_text(OSEdit *edit, const char_t *text)
{
    cassert_no_null(edit);
    edit->launch_event = FALSE;
    _osedbuf_set_text(edit->buf, text);
    if (edit->focused == TRUE)
        _osedbuf_show_caret(edit->buf);
    edit->launch_event = TRUE;
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_tooltip(OSEdit *edit, const char_t *text)
{
    /* kept: the AES has no tooltips yet */
    cassert_no_null(edit);
    _oscontrol_free_str(&edit->tooltip);
    if (text != NULL)
        edit->tooltip = _oscontrol_dup_str(text);
}

/*---------------------------------------------------------------------------*/

void osedit_font(OSEdit *edit, const Font *font)
{
    cassert_no_null(edit);
    cassert_no_null(font);
    _osedbuf_font(edit->buf, font_is_monospace(font) == TRUE ? "__MONOSPACE__" : font_family(font), font_size(font), font_style(font));
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_align(OSEdit *edit, const align_t align)
{
    cassert_no_null(edit);
    _osedbuf_align(edit->buf, align);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_passmode(OSEdit *edit, const bool_t passmode)
{
    cassert_no_null(edit);
    _osedbuf_passmode(edit->buf, passmode);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_editable(OSEdit *edit, const bool_t is_editable)
{
    cassert_no_null(edit);
    edit->editable = is_editable;
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_autoselect(OSEdit *edit, const bool_t autoselect)
{
    cassert_no_null(edit);
    edit->autoselect = autoselect;
    if (autoselect == TRUE)
        BIT_SET(edit->flags, ekEDIT_AUTOSEL);
    else
        BIT_CLEAR(edit->flags, ekEDIT_AUTOSEL);
}

/*---------------------------------------------------------------------------*/

void osedit_select(OSEdit *edit, const int32_t start, const int32_t end)
{
    cassert_no_null(edit);
    _osedbuf_select(edit->buf, start, end);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_color(OSEdit *edit, const color_t color)
{
    cassert_no_null(edit);
    edit->color = color;
    _osedbuf_colors(edit->buf, edit->color, edit->bgcolor);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_bgcolor(OSEdit *edit, const color_t color)
{
    cassert_no_null(edit);
    edit->bgcolor = color;
    _osedbuf_colors(edit->buf, edit->color, edit->bgcolor);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_vpadding(OSEdit *edit, const real32_t padding)
{
    cassert_no_null(edit);
    edit->vpadding = padding < 0 ? UINT32_MAX : (uint32_t)padding;
    i_area(edit);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_bounds(const OSEdit *edit, const real32_t refwidth, const uint32_t lines, real32_t *width, real32_t *height)
{
    uint32_t n = lines > 0 ? lines : 1;
    int16_t lh;
    cassert_no_null(edit);
    cassert_no_null(width);
    cassert_no_null(height);
    /* Windows': a multi-line box two lines high at least */
    if (edit_get_type(edit->flags) == ekEDIT_MULTI && n < 2)
        n = 2;
    lh = _osedbuf_line_height(edit->buf);
    *width = refwidth;
    *height = (real32_t)((uint32_t)lh * n + i_vpad(edit) + 2 * i_BORDER);
}

/*---------------------------------------------------------------------------*/

void osedit_clipboard(OSEdit *edit, const clipboard_t clipboard)
{
    cassert_no_null(edit);
    if (_osedbuf_clipboard(edit->buf, clipboard, edit->editable, NULL, NULL) == TRUE)
        i_filter(edit);
    _oscontrol_redraw(&edit->control);
}

/*---------------------------------------------------------------------------*/

void osedit_attach(OSEdit *edit, OSPanel *panel)
{
    _oscontrol_attach(cast(edit, OSControl), panel);
}

/*---------------------------------------------------------------------------*/

void osedit_detach(OSEdit *edit, OSPanel *panel)
{
    _oscontrol_detach(cast(edit, OSControl), panel);
}

/*---------------------------------------------------------------------------*/

void osedit_visible(OSEdit *edit, const bool_t visible)
{
    _oscontrol_set_visible(cast(edit, OSControl), visible);
}

/*---------------------------------------------------------------------------*/

void osedit_enabled(OSEdit *edit, const bool_t enabled)
{
    _oscontrol_set_enabled(cast(edit, OSControl), enabled);
}

/*---------------------------------------------------------------------------*/

void osedit_size(const OSEdit *edit, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(cast_const(edit, OSControl), width, height);
}

/*---------------------------------------------------------------------------*/

void osedit_origin(const OSEdit *edit, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(cast_const(edit, OSControl), x, y);
}

/*---------------------------------------------------------------------------*/

void osedit_frame(OSEdit *edit, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(edit);
    _oscontrol_set_frame(cast(edit, OSControl), x, y, width, height);
    i_area(edit);
}

/*---------------------------------------------------------------------------*/

bool_t _osedit_resign_focus(const OSEdit *edit)
{
    bool_t lost_focus = TRUE;
    cassert_no_null(edit);
    if (edit->launch_event == TRUE && edit->OnChange != NULL)
    {
        EvText params;
        params.text = _osedbuf_text(edit->buf);
        params.cpos = _osedbuf_caret(edit->buf);
        params.len = (int32_t)_osedbuf_nchars(edit->buf);
        listener_event(edit->OnChange, ekGUI_EVENT_TXTCHANGE, edit, &params, &lost_focus, OSEdit, EvText, bool_t);
    }

    return lost_focus;
}

/*---------------------------------------------------------------------------*/

void _osedit_focus(OSEdit *edit, const bool_t focus)
{
    cassert_no_null(edit);
    if (edit->OnFocus != NULL)
    {
        bool_t params = focus;
        listener_event(edit->OnFocus, ekGUI_EVENT_FOCUS, edit, &params, NULL, OSEdit, bool_t, void);
    }

    if (focus == TRUE && edit->autoselect == TRUE)
    {
        _osedbuf_select(edit->buf, 0, -1);
        _oscontrol_redraw(&edit->control);
    }
}
