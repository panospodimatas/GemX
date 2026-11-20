/*
 * NAppGUI's osgui on GEM (G13, design.md D50, D53, D64, D84): the text engine.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osedbuf.c
 *
 * The text engine of the edit boxes (osedit.c) and the text views
 * (ostext.c) is NappAES's (nae_edit_*, lib/nappaes/edit.c): the text, its
 * rows, the selection, the keys, the clipboard and the drawing in the
 * theme's look.  What is here is the glue: the control's tree, its place
 * on the screen, its redraw and the mouse followed, and NAppGUI's types
 * (colours, alignment, the clipboard) turned into NappAES's.
 */

#include "oscontrol_gemx.inl"
#include "osgui_gemx.inl"
#include "../oscontrol.inl"
#include "../osgui.inl"
#include <draw2d/color.h>
#include <draw2d/font.h>
#include <gui/gui.h>
#include <core/heap.h>
#include <sewer/cassert.h>

typedef struct _osedbuf_t OSEdBuf;

/* the rows or the scroll changed: the control's scroll bars told */
typedef void (*FPtr_osedbuf)(OSControl *control);

struct _osedbuf_t
{
    NaeEdit *edit;
    OSControl *control;
    FPtr_osedbuf OnChange;
};

/* the drag being followed (the loop is modal: one at a time) */
static int (*i_DRAG)(void *data, short x, short y) = NULL;

/*---------------------------------------------------------------------------*/

static void i_screen(void *ctx, short *x, short *y)
{
    OSEdBuf *buf = (OSEdBuf *)ctx;
    _oscontrol_screen(buf->control, x, y);
}

/*---------------------------------------------------------------------------*/

static void i_place(void *ctx)
{
    OSEdBuf *buf = (OSEdBuf *)ctx;
    _oscontrol_place_tree(buf->control);
}

/*---------------------------------------------------------------------------*/

static void i_redraw(void *ctx)
{
    OSEdBuf *buf = (OSEdBuf *)ctx;
    _oscontrol_redraw(buf->control);
}

/*---------------------------------------------------------------------------*/

static void i_changed(void *ctx)
{
    OSEdBuf *buf = (OSEdBuf *)ctx;
    if (buf->OnChange != NULL)
        buf->OnChange(buf->control);
}

/*---------------------------------------------------------------------------*/

static bool_t i_follow(void *data, const int16_t x, const int16_t y)
{
    return (bool_t)(i_DRAG(data, x, y) != 0);
}

/*---------------------------------------------------------------------------*/

static void i_track(int (*drag)(void *data, short x, short y), void *data)
{
    i_DRAG = drag;
    _osgui_track(i_follow, data);
}

/*---------------------------------------------------------------------------*/

/* a colour as NappAES takes it: 0xAARRGGBB, the default colour and a clear one 0 */
static uint32_t i_argb(const color_t color)
{
    uint8_t r, g, b;
    if (color == kCOLOR_DEFAULT || (color >> 24) == 0)
        return 0;
    color_get_rgb(color, &r, &g, &b);
    return 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

/*---------------------------------------------------------------------------*/

OSEdBuf *_osedbuf_create(OSControl *control, const bool_t multi)
{
    static const NaeEditHost host = {i_screen, i_place, i_redraw, i_changed, i_track};
    OSEdBuf *buf = heap_new0(OSEdBuf);
    cassert_no_null(control);
    cassert_no_null(control->tree);
    buf->control = control;
    buf->edit = nae_edit_create(control->tree, multi == TRUE ? 1 : 0, &host, buf);
    return buf;
}

/*---------------------------------------------------------------------------*/

void _osedbuf_destroy(OSEdBuf **buf)
{
    cassert_no_null(buf);
    cassert_no_null(*buf);
    nae_edit_destroy(&(*buf)->edit);
    heap_delete(buf, OSEdBuf);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_OnChange(OSEdBuf *buf, FPtr_osedbuf func)
{
    cassert_no_null(buf);
    buf->OnChange = func;
}

/*---------------------------------------------------------------------------*/

void _osedbuf_area(OSEdBuf *buf, const int16_t x, const int16_t y, const int16_t width, const int16_t height)
{
    nae_edit_area(buf->edit, x, y, width, height);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_font(OSEdBuf *buf, const char_t *family, const real32_t size, const uint32_t style)
{
    nae_edit_font(buf->edit, family, size, (style & ekFBOLD) ? NAE_FBOLD : 0);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_colors(OSEdBuf *buf, const color_t text, const color_t back)
{
    nae_edit_colors(buf->edit, i_argb(text), i_argb(back));
}

/*---------------------------------------------------------------------------*/

color_t _osedbuf_back_color(const OSEdBuf *buf)
{
    uint32_t c = nae_edit_back_color(buf->edit);
    return color_rgb((uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_passmode(OSEdBuf *buf, const bool_t passmode)
{
    nae_edit_passmode(buf->edit, passmode == TRUE ? 1 : 0);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_wrap(OSEdBuf *buf, const bool_t wrap)
{
    nae_edit_wrap(buf->edit, wrap == TRUE ? 1 : 0);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_align(OSEdBuf *buf, const align_t align)
{
    nae_edit_align(buf->edit, align == ekRIGHT ? NAE_ALIGN_RIGHT : (align == ekCENTER ? NAE_ALIGN_CENTER : NAE_ALIGN_LEFT));
}

/*---------------------------------------------------------------------------*/

int16_t _osedbuf_line_height(const OSEdBuf *buf)
{
    return nae_edit_line_height(buf->edit);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_set_text(OSEdBuf *buf, const char_t *text)
{
    nae_edit_set_text(buf->edit, text);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_append(OSEdBuf *buf, const char_t *text)
{
    nae_edit_append(buf->edit, text);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_insert(OSEdBuf *buf, const char_t *text, uint32_t *from, uint32_t *to)
{
    nae_edit_insert(buf->edit, text, from, to);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_replace(OSEdBuf *buf, const uint32_t from, const uint32_t to, const char_t *text)
{
    nae_edit_replace(buf->edit, from, to, text);
}

/*---------------------------------------------------------------------------*/

const char_t *_osedbuf_text(const OSEdBuf *buf)
{
    return nae_edit_text(buf->edit);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_nchars(const OSEdBuf *buf)
{
    return nae_edit_nchars(buf->edit);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_char_pos(const OSEdBuf *buf, const uint32_t byte)
{
    return nae_edit_char_pos(buf->edit, byte);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_select(OSEdBuf *buf, const int32_t start, const int32_t end)
{
    nae_edit_select(buf->edit, start, end);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_selection(const OSEdBuf *buf, uint32_t *start, uint32_t *end)
{
    nae_edit_selection(buf->edit, start, end);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_caret(const OSEdBuf *buf)
{
    return nae_edit_caret(buf->edit);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_set_caret(OSEdBuf *buf, const uint32_t cpos)
{
    nae_edit_set_caret(buf->edit, cpos);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_rows(const OSEdBuf *buf)
{
    return nae_edit_rows(buf->edit);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_visible_rows(const OSEdBuf *buf)
{
    return nae_edit_visible_rows(buf->edit);
}

/*---------------------------------------------------------------------------*/

uint32_t _osedbuf_first(const OSEdBuf *buf)
{
    return nae_edit_first(buf->edit);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_set_first(OSEdBuf *buf, const uint32_t first)
{
    nae_edit_set_first(buf->edit, first);
}

/*---------------------------------------------------------------------------*/

bool_t _osedbuf_scroll(OSEdBuf *buf, const int32_t rows)
{
    return (bool_t)(nae_edit_scroll(buf->edit, rows) != 0);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_show_caret(OSEdBuf *buf)
{
    nae_edit_show_caret(buf->edit);
}

/*---------------------------------------------------------------------------*/

bool_t _osedbuf_key(OSEdBuf *buf, const EVNT *ev, const bool_t editable, bool_t *changed, uint32_t *ins_from, uint32_t *ins_to)
{
    int ch = 0;
    int taken = nae_edit_key(buf->edit, ev, editable == TRUE ? 1 : 0, &ch, ins_from, ins_to);
    if (changed != NULL)
        *changed = (bool_t)(ch != 0);
    return (bool_t)(taken != 0);
}

/*---------------------------------------------------------------------------*/

bool_t _osedbuf_clipboard(OSEdBuf *buf, const clipboard_t clipboard, const bool_t editable, uint32_t *ins_from, uint32_t *ins_to)
{
    int which = clipboard == ekCLIPBOARD_CUT ? NAE_CLIP_CUT : (clipboard == ekCLIPBOARD_PASTE ? NAE_CLIP_PASTE : NAE_CLIP_COPY);
    return (bool_t)(nae_edit_clipboard(buf->edit, which, editable == TRUE ? 1 : 0, ins_from, ins_to) != 0);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_press(OSEdBuf *buf, const EVNT *ev)
{
    nae_edit_press(buf->edit, ev);
}

/*---------------------------------------------------------------------------*/

void _osedbuf_draw(OSEdBuf *buf, const GRECT *clip, const bool_t caret, const bool_t selection, const bool_t enabled)
{
    nae_edit_draw(buf->edit, clip, caret == TRUE ? 1 : 0, selection == TRUE ? 1 : 0, enabled == TRUE ? 1 : 0);
}
