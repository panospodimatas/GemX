/*
 * NAppGUI's osgui on GEM (G13, design.md D50, D53, D64): text views.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ostext.c
 *
 * A text view is the AES's editor object (G_EDIT) worked by osedit.c's
 * text engine (OSEdBuf): the text the view's own, UTF-8, broken into rows
 * at words (or at its lines alone, its wrap off), the rows that show
 * handed to the editor to draw with the cursor; the keys, the selection,
 * the clipboard and the mouse the engine's (osedit.c says how).  A frame
 * round it, a margin, and a vertical scroll bar (osscroll.c's, worked
 * through NAppGUI's portable OSScrolls, as panels' are) when the rows are
 * more than show: its position is the first row shown, a row a line.
 *
 * Its events are GTK's and Windows': OnFilter for the text the user puts
 * in (typed, pasted, Return) -- that text, the cursor after it; the result
 * replaces it -- not for what the program sets, adds or inserts, nor for
 * what is taken out; OnFocus.  The view is read-only until made editable;
 * Return is its own while it is editable (_ostext_capture_return).
 *
 * NAppGUI's text attributes are a run's on Windows and GTK; the AES
 * editor has one font and one pair of colours for the whole object, so
 * here the view takes the attributes last asked when text is put in or
 * the attributes applied (ekGUI_TEXT_APPLY_ALL, _SEL): the family (Noto
 * Sans, or Terminus for monospace), the size, bold; the text's colour and
 * the page's (ekGUI_TEXT_PGCOLOR) as the nearest of GEM's 16 pens.  Italic,
 * underline, strikeout, a run's background, the paragraphs' alignment and
 * spacing, and RTF are taken and not shown; there is no horizontal bar
 * (a line longer than the view, its wrap off, is cut).
 */

#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "osglobals_gemx.inl"
#include "osscroll_gemx.inl"
#include "../ostext.h"
#include "../ostext.inl"
#include "../osscrolls.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <core/event.h>
#include <core/heap.h>
#include <core/strings.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/ptr.h>
#include <sewer/unicode.h>
#include <string.h>

/* ---- the text engine: osedit.c's (its prototypes there as well) ---------- */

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

/* ---- OSText --------------------------------------------------------------- */

/* the frame; the margin left and right (GTK's 5 with the frame), top and
 * bottom */
#define i_BORDER 1
#define i_HMARGIN 4
#define i_VMARGIN 2

struct _ostext_t
{
    OSControl control;
    OSEdBuf *buf;
    OSScrolls *scroll;
    char_t ffamily[64];
    real32_t fsize;
    uint32_t fstyle;
    color_t color;
    color_t pgcolor;
    bool_t attrs;
    bool_t editable;
    bool_t focused;
    bool_t show_select;
    bool_t vbar;
    bool_t bar_room;
    bool_t in_change;
    Listener *OnFilter;
    Listener *OnFocus;
};

/*---------------------------------------------------------------------------*/

static bool_t i_enabled(const OSText *view)
{
    return _oscontrol_widget_enable(cast_const(view, OSWidget));
}

/*---------------------------------------------------------------------------*/

/* the text's area in the control: inside the frame, the margins and the
 * scroll bar if it has room */
static void i_area(OSText *view)
{
    int16_t w = (int16_t)view->control.width, h = (int16_t)view->control.height;
    int16_t bw = view->bar_room == TRUE ? (int16_t)_osscrolls_bar_width(view->scroll, FALSE) : 0;
    int16_t x = i_BORDER + i_HMARGIN, y = i_BORDER + i_VMARGIN;
    int16_t aw = (int16_t)(w - 2 * x - bw), ah = (int16_t)(h - 2 * y);
    if (aw < 1)
        aw = 1;
    if (ah < 1)
        ah = 1;
    _osscrolls_control_size(view->scroll, (uint32_t)(w > 0 ? w : 0), (uint32_t)(h > 0 ? h : 0));
    _osedbuf_area(view->buf, x, y, aw, ah);
}

/*---------------------------------------------------------------------------*/

/* the scroll bar as the engine's rows and first row are: room made for it
 * when the rows are more than show, its range a row a line */
static void i_OnEngine(OSControl *control)
{
    OSText *view = cast(control, OSText);
    cassert_no_null(view);
    if (view->in_change == FALSE)
    {
        uint32_t rows, nvis, lh, h, content;
        bool_t need;
        view->in_change = TRUE;
        rows = _osedbuf_rows(view->buf);
        nvis = _osedbuf_visible_rows(view->buf);
        need = (bool_t)(view->vbar == TRUE && rows > nvis);
        if (need != view->bar_room)
        {
            /* a narrower area wraps into more rows, a wider one into fewer:
             * the room once made or taken is right */
            view->bar_room = need;
            i_area(view);
            rows = _osedbuf_rows(view->buf);
            nvis = _osedbuf_visible_rows(view->buf);
        }

        lh = (uint32_t)_osedbuf_line_height(view->buf);
        h = view->control.height > 0 ? (uint32_t)view->control.height : 0;
        content = h + (rows > nvis ? (rows - nvis) * lh : 0);
        _osscrolls_content_size(view->scroll, view->control.width > 0 ? (uint32_t)view->control.width : 0, content, lh, lh);
        if (view->vbar == TRUE)
            _osscrolls_set(view->scroll, UINT32_MAX, _osedbuf_first(view->buf) * lh, FALSE);
        view->in_change = FALSE;
    }
}

/*---------------------------------------------------------------------------*/

/* the first row shown as the bar is (moved by the user) */
static void i_from_bar(OSText *view)
{
    cassert_no_null(view);
    if (view->vbar == TRUE)
    {
        uint32_t lh = (uint32_t)_osedbuf_line_height(view->buf);
        if (lh > 0)
            _osedbuf_set_first(view->buf, _osscrolls_y_pos(view->scroll) / lh);
    }
}

/*---------------------------------------------------------------------------*/

/* the attributes last asked: the view's font and colours */
static void i_apply_attrs(OSText *view)
{
    cassert_no_null(view);
    if (view->attrs == TRUE)
    {
        _osedbuf_font(view->buf, view->ffamily[0] != '\0' ? view->ffamily : NULL, view->fsize, view->fstyle);
        _osedbuf_colors(view->buf, view->color, view->pgcolor);
        view->attrs = FALSE;
    }
}

/*---------------------------------------------------------------------------*/

/* the user put text in [from, to): OnFilter (GTK's, Windows'), its result
 * in its place */
static void i_filter(OSText *view, const uint32_t from, const uint32_t to)
{
    cassert_no_null(view);
    if (to > from && view->OnFilter != NULL && i_enabled(view) == TRUE)
    {
        uint32_t n = to - from;
        char_t *ins = cast(bmem_malloc(n + 1), char_t);
        EvText params;
        EvTextFilter result;
        memcpy(ins, _osedbuf_text(view->buf) + from, n);
        ins[n] = '\0';
        params.text = ins;
        params.cpos = _osedbuf_char_pos(view->buf, to);
        params.len = (int32_t)unicode_nchars(ins, ekUTF8);
        result.apply = FALSE;
        result.text[0] = '\0';
        result.cpos = UINT32_MAX;
        listener_event(view->OnFilter, ekGUI_EVENT_TXTFILTER, view, &params, &result, OSText, EvText, EvTextFilter);
        bmem_free(cast(ins, byte_t));

        if (result.apply == TRUE)
            _osedbuf_replace(view->buf, from, to, result.text);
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
    OSText *view = cast(control, OSText);
    GRECT r, inner;
    bool_t enabled;
    OSScroll *vscroll = NULL;
    cassert_no_null(view);
    enabled = i_enabled(view);
    i_from_bar(view);
    _oscontrol_screen_rect(control, &r);
    inner.g_x = (short)(r.g_x + i_BORDER);
    inner.g_y = (short)(r.g_y + i_BORDER);
    inner.g_w = (short)(r.g_w - 2 * i_BORDER);
    inner.g_h = (short)(r.g_h - 2 * i_BORDER);
    _osgui_fill(&inner, _osedbuf_back_color(view->buf), clip);
    _osedbuf_draw(view->buf, clip, (bool_t)(view->focused == TRUE && view->editable == TRUE && enabled == TRUE), (bool_t)(view->focused == TRUE || view->show_select == TRUE), enabled);
    i_frame(&r, view->focused, enabled, clip);
    vscroll = _osscrolls_vertical(view->scroll);
    if (vscroll != NULL)
        _osscroll_draw(vscroll, clip);
}

/*---------------------------------------------------------------------------*/

static bool_t i_press(OSControl *control, const EVNT *ev)
{
    OSText *view = cast(control, OSText);
    OSScroll *vscroll = NULL;
    cassert_no_null(view);
    cassert_no_null(ev);
    i_from_bar(view);
    vscroll = _osscrolls_vertical(view->scroll);
    if (vscroll != NULL && _osscroll_hit(vscroll, ev->mx, ev->my) == TRUE)
    {
        _osscroll_press(vscroll, view->scroll, ev);
        i_from_bar(view);
        _oscontrol_redraw(control);
        return TRUE;
    }

    _osedbuf_press(view->buf, ev);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

static bool_t i_key(OSControl *control, const EVNT *ev)
{
    OSText *view = cast(control, OSText);
    bool_t changed = FALSE, taken = FALSE;
    uint32_t from = 0, to = 0;
    cassert_no_null(view);
    if (i_enabled(view) == FALSE)
        return FALSE;
    i_from_bar(view);
    taken = _osedbuf_key(view->buf, ev, view->editable, &changed, &from, &to);
    if (changed == TRUE)
        i_filter(view, from, to);
    if (taken == TRUE)
        _oscontrol_redraw(control);
    return taken;
}

/*---------------------------------------------------------------------------*/

static void i_focus(OSControl *control, const bool_t focused)
{
    OSText *view = cast(control, OSText);
    cassert_no_null(view);
    view->focused = focused;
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
    OSText *view = cast(control, OSText);
    bool_t moved = FALSE;
    cassert_no_null(view);
    unref(x);
    unref(y);
    i_from_bar(view);
    if (view->vbar == TRUE)
    {
        gui_scroll_t step = delta < 0 ? ekGUI_SCROLL_STEP_LEFT : ekGUI_SCROLL_STEP_RIGHT;
        uint32_t i;
        for (i = 0; i < 3; ++i)
        {
            if (_osscrolls_event(view->scroll, ekGUI_VERTICAL, step, FALSE) == TRUE)
                moved = TRUE;
        }
        i_from_bar(view);
    }
    else
    {
        moved = _osedbuf_scroll(view->buf, delta < 0 ? -3 : 3);
    }

    if (moved == TRUE)
        _oscontrol_redraw(control);
    return moved;
}

/*---------------------------------------------------------------------------*/

static void i_placed(OSControl *control)
{
    i_area(cast(control, OSText));
}

/*---------------------------------------------------------------------------*/

static const OSCtrlVt i_VT = {i_draw, i_press, i_key, i_focus, i_mouse, i_wheel, i_placed};

/*---------------------------------------------------------------------------*/

OSText *ostext_create(const uint32_t flags)
{
    OSText *view = heap_new0(OSText);
    unref(flags);
    _oscontrol_init(&view->control, ekGUI_TYPE_TEXTVIEW, &i_VT, 2);
    view->buf = _osedbuf_create(&view->control, TRUE);
    view->scroll = _osscrolls_create(&view->control, FALSE, TRUE);
    view->ffamily[0] = '\0';
    view->fsize = 13.f;
    view->fstyle = 0;
    view->color = kCOLOR_DEFAULT;
    view->pgcolor = kCOLOR_DEFAULT;
    view->attrs = FALSE;
    view->editable = FALSE;
    view->show_select = FALSE;
    view->vbar = TRUE;
    view->bar_room = FALSE;
    _osedbuf_OnChange(view->buf, i_OnEngine);
    _oscontrol_set_can_focus(&view->control, TRUE);
    return view;
}

/*---------------------------------------------------------------------------*/

void ostext_destroy(OSText **view)
{
    cassert_no_null(view);
    cassert_no_null(*view);
    listener_destroy(&(*view)->OnFilter);
    listener_destroy(&(*view)->OnFocus);
    _osedbuf_OnChange((*view)->buf, NULL);
    _osscrolls_destroy(&(*view)->scroll);
    _osedbuf_destroy(&(*view)->buf);
    _oscontrol_destroy(&(*view)->control);
    heap_delete(view, OSText);
}

/*---------------------------------------------------------------------------*/

void ostext_OnFilter(OSText *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnFilter, listener);
}

/*---------------------------------------------------------------------------*/

void ostext_OnFocus(OSText *view, Listener *listener)
{
    cassert_no_null(view);
    listener_update(&view->OnFocus, listener);
}

/*---------------------------------------------------------------------------*/

void ostext_set_text(OSText *view, const char_t *text)
{
    cassert_no_null(view);
    i_apply_attrs(view);
    _osedbuf_set_text(view->buf, text);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_add_text(OSText *view, const char_t *text)
{
    cassert_no_null(view);
    i_apply_attrs(view);
    _osedbuf_append(view->buf, text);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_ins_text(OSText *view, const char_t *text)
{
    cassert_no_null(view);
    i_apply_attrs(view);
    _osedbuf_insert(view->buf, text, NULL, NULL);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_set_rtf(OSText *view, Stream *rtf_in)
{
    /* as GTK's: not read */
    unref(view);
    unref(rtf_in);
}

/*---------------------------------------------------------------------------*/

void ostext_property(OSText *view, const gui_text_t prop, const void *value)
{
    cassert_no_null(view);
    switch (prop)
    {
    case ekGUI_TEXT_FAMILY:
        if (str_equ_c(view->ffamily, cast_const(value, char_t)) == FALSE)
        {
            str_copy_c(view->ffamily, sizeof(view->ffamily), cast_const(value, char_t));
            view->attrs = TRUE;
        }
        break;

    case ekGUI_TEXT_SIZE:
        if (view->fsize != *cast_const(value, real32_t))
        {
            view->fsize = *cast_const(value, real32_t);
            view->attrs = TRUE;
        }
        break;

    case ekGUI_TEXT_STYLE:
        if (view->fstyle != *cast_const(value, uint32_t))
        {
            view->fstyle = *cast_const(value, uint32_t);
            view->attrs = TRUE;
        }
        break;

    case ekGUI_TEXT_COLOR:
        if (view->color != *cast_const(value, color_t))
        {
            view->color = *cast_const(value, color_t);
            view->attrs = TRUE;
        }
        break;

    case ekGUI_TEXT_PGCOLOR:
        view->pgcolor = *cast_const(value, color_t);
        _osedbuf_colors(view->buf, view->color, view->pgcolor);
        _oscontrol_redraw(&view->control);
        break;

    case ekGUI_TEXT_BGCOLOR:
    case ekGUI_TEXT_PARALIGN:
    case ekGUI_TEXT_LSPACING:
    case ekGUI_TEXT_BFPARSPACE:
    case ekGUI_TEXT_AFPARSPACE:
        /* a run's, a paragraph's: the AES editor's text is one */
        break;

    case ekGUI_TEXT_APPLY_ALL:
    case ekGUI_TEXT_APPLY_SEL:
        view->attrs = TRUE;
        i_apply_attrs(view);
        _oscontrol_redraw(&view->control);
        break;

    case ekGUI_TEXT_SELECT:
    {
        const int32_t *range = cast_const(value, int32_t);
        _osedbuf_select(view->buf, range[0], range[1]);
        _oscontrol_redraw(&view->control);
        break;
    }

    case ekGUI_TEXT_SHOW_SELECT:
        view->show_select = *cast_const(value, bool_t);
        _oscontrol_redraw(&view->control);
        break;

    case ekGUI_TEXT_SCROLL:
        i_from_bar(view);
        _osedbuf_show_caret(view->buf);
        _oscontrol_redraw(&view->control);
        break;

    case ekGUI_TEXT_WRAP_MODE:
        _osedbuf_wrap(view->buf, *cast_const(value, bool_t));
        _oscontrol_redraw(&view->control);
        break;

    default:
        cassert_default(prop);
    }
}

/*---------------------------------------------------------------------------*/

void ostext_editable(OSText *view, const bool_t is_editable)
{
    cassert_no_null(view);
    view->editable = is_editable;
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

const char_t *ostext_get_text(const OSText *view)
{
    cassert_no_null(view);
    return _osedbuf_text(view->buf);
}

/*---------------------------------------------------------------------------*/

void ostext_scroller_visible(OSText *view, const bool_t horizontal, const bool_t vertical)
{
    cassert_no_null(view);
    /* no horizontal bar: the rows wrap, or are cut */
    unref(horizontal);
    view->vbar = vertical;
    _osscrolls_visible(view->scroll, FALSE, vertical);
    if (vertical == FALSE)
        view->bar_room = FALSE;
    i_area(view);
    i_OnEngine(&view->control);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_set_need_display(OSText *view)
{
    cassert_no_null(view);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_clipboard(OSText *view, const clipboard_t clipboard)
{
    uint32_t from = 0, to = 0;
    cassert_no_null(view);
    if (_osedbuf_clipboard(view->buf, clipboard, view->editable, &from, &to) == TRUE)
        i_filter(view, from, to);
    _oscontrol_redraw(&view->control);
}

/*---------------------------------------------------------------------------*/

void ostext_attach(OSText *view, OSPanel *panel)
{
    _oscontrol_attach(cast(view, OSControl), panel);
}

/*---------------------------------------------------------------------------*/

void ostext_detach(OSText *view, OSPanel *panel)
{
    _oscontrol_detach(cast(view, OSControl), panel);
}

/*---------------------------------------------------------------------------*/

void ostext_visible(OSText *view, const bool_t visible)
{
    _oscontrol_set_visible(cast(view, OSControl), visible);
}

/*---------------------------------------------------------------------------*/

void ostext_enabled(OSText *view, const bool_t enabled)
{
    _oscontrol_set_enabled(cast(view, OSControl), enabled);
}

/*---------------------------------------------------------------------------*/

void ostext_size(const OSText *view, real32_t *width, real32_t *height)
{
    _oscontrol_get_size(cast_const(view, OSControl), width, height);
}

/*---------------------------------------------------------------------------*/

void ostext_origin(const OSText *view, real32_t *x, real32_t *y)
{
    _oscontrol_get_origin(cast_const(view, OSControl), x, y);
}

/*---------------------------------------------------------------------------*/

void ostext_frame(OSText *view, const real32_t x, const real32_t y, const real32_t width, const real32_t height)
{
    cassert_no_null(view);
    _oscontrol_set_frame(cast(view, OSControl), x, y, width, height);
    i_area(view);
}

/*---------------------------------------------------------------------------*/

bool_t _ostext_resign_focus(OSText *view)
{
    unref(view);
    return TRUE;
}

/*---------------------------------------------------------------------------*/

void _ostext_focus(OSText *view, const bool_t focus)
{
    cassert_no_null(view);
    if (view->OnFocus != NULL)
    {
        bool_t params = focus;
        listener_event(view->OnFocus, ekGUI_EVENT_FOCUS, view, &params, NULL, OSText, bool_t, void);
    }
}

/*---------------------------------------------------------------------------*/

bool_t _ostext_capture_return(const OSText *view)
{
    cassert_no_null(view);
    return view->editable;
}
