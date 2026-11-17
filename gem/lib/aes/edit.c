/* OpenTOS -- AES.SLB's editor object: MagiC's G_EDIT and edit_* (G5g4,
 * design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A G_EDIT object's ob_spec is an XEDITINFO: the program's buffer of
 * text (lines ended by '\n', UTF-8 as it is), its length and room, the
 * cursor's and the selection's places, the first line and column shown,
 * its tab width, font and colours, whether it changed.  objc_draw draws
 * the lines that show, in the font (the system font, Unifont, at 16
 * pixels unless the program asks for another) -- the cursor a bar after its character.
 * edit_evnt takes the keys while it is open -- characters, Return,
 * Backspace, Delete, the arrows, Home and End -- and a click puts the
 * cursor where it is; it scrolls so the cursor shows, and draws what
 * changed through the window's rectangles.  A buffer full answers
 * EDIT_ERANGE (errcode).  Autowrap and a selection drawn wait.
 */
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"
#include "editint.h"

#define OWN_BUF         4096

XEDITINFO *aes_edit_create(void)
{
    XEDITINFO *e = calloc(1, sizeof(*e));
    if (!e)
        return NULL;
    e->own = calloc(1, OWN_BUF);
    if (!e->own) {
        free(e);
        return NULL;
    }
    e->buf = e->own, e->buflen = OWN_BUF;
    e->tabwidth = 4, e->tcolour = BLACK, e->bcolour = WHITE, e->font = 1, e->pixels = 16, e->mono = 1;
    return e;
}

void aes_edit_delete(XEDITINFO *e)
{
    if (!e)
        return;
    free(e->own);
    free(e);
}

/* the object drawn again where it is, through the window's rectangles */
static void redraw(OBJECT *t, short obj, short whdl)
{
    short x, y;
    GRECT r;
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    aes_objc_window(whdl);
    aes_objc_draw(t, obj, 0, x, y, r.g_w, r.g_h);
    aes_objc_window(0);
}

/* the first line and column shown moved so the cursor shows */
static void keep_in_view(OBJECT *t, short obj, XEDITINFO *e)
{
    GRECT r;
    ob_rect(t, obj, &r);
    long lines = r.g_h / cell_h(e), l = line_of(e, e->cursor);
    if (lines < 1)
        lines = 1;
    if (l < e->first)
        e->first = l;
    if (l >= e->first + lines)
        e->first = l - lines + 1;
}

/* ---- edit_open, edit_close, edit_cursor ---------------------------------------------- */

short aes_edit_open(OBJECT *t, short obj)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return 0;
    e->open = 1;
    e->shown = 1;
    return 1;
}

void aes_edit_close(OBJECT *t, short obj)
{
    XEDITINFO *e = info_of(t, obj);
    if (e)
        e->open = 0, e->shown = 0;
}

short aes_edit_cursor(OBJECT *t, short obj, short whdl, short show)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return 0;
    short was = e->shown;
    if (show >= 0 && show != e->shown) {
        e->shown = show;
        redraw(t, obj, whdl);
    }
    return was;
}

/* ---- the keys and the mouse ------------------------------------------------------------ */

static int insert(XEDITINFO *e, const char *s, long n)
{
    if (e->txtlen + n + 1 > e->buflen)
        return 0;
    memmove(e->buf + e->cursor + n, e->buf + e->cursor, (size_t)(e->txtlen - e->cursor + 1));
    memcpy(e->buf + e->cursor, s, (size_t)n);
    e->txtlen += n;
    e->cursor += n;
    e->dirty = 1;
    return 1;
}

static void erase(XEDITINFO *e, long at, long n)
{
    if (at < 0 || n <= 0 || at + n > e->txtlen)
        return;
    memmove(e->buf + at, e->buf + at + n, (size_t)(e->txtlen - at - n + 1));
    e->txtlen -= n;
    e->dirty = 1;
}

/* the bytes of the character before p (UTF-8's continuation bytes with it) */
static long back_one(const XEDITINFO *e, long p)
{
    long q = p - 1;
    while (q > 0 && ((unsigned char)e->buf[q] & 0xC0) == 0x80)
        q--;
    return q < 0 ? 0 : q;
}

static long forward_one(const XEDITINFO *e, long p)
{
    long q = p + 1;
    while (q < e->txtlen && ((unsigned char)e->buf[q] & 0xC0) == 0x80)
        q++;
    return q > e->txtlen ? e->txtlen : q;
}

/* the column a pixel is at in a line: the place in the buffer */
static long place_at(const XEDITINFO *e, short vh, long line, short dx)
{
    long s = line_start(e, line), end = line_end(e, s);
    for (long p = s; p < end; p = forward_one(e, p)) {
        char upto[512];
        line_text(e, s, forward_one(e, p), upto, sizeof(upto));
        if (text_width(vh, upto) > dx)
            return p;
    }
    return end;
}

/* a key: 1 taken (*err EDIT_ERANGE when the buffer is full) */
static int key(XEDITINFO *e, short k, long *err)
{
    int c = k & 0xFF, scan = (k >> 8) & 0xFF;
    long l = line_of(e, e->cursor), s = line_start(e, l);
    switch (scan) {
    case 0x4B:                              /* left */
        e->cursor = back_one(e, e->cursor);
        return 1;
    case 0x4D:                              /* right */
        e->cursor = forward_one(e, e->cursor);
        return 1;
    case 0x48:                              /* up: the same column, a line above */
    case 0x50: {                            /* down */
        long col = e->cursor - s, nl = scan == 0x48 ? l - 1 : l + 1;
        if (nl < 0 || nl >= count_lines(e))
            return 1;
        long ns = line_start(e, nl), ne = line_end(e, ns);
        e->cursor = ns + col < ne ? ns + col : ne;
        return 1;
    }
    case 0x47:                              /* Home */
        e->cursor = s;
        return 1;
    case 0x4F:                              /* End */
        e->cursor = line_end(e, s);
        return 1;
    case 0x53:                              /* Delete */
        if (e->cursor < e->txtlen)
            erase(e, e->cursor, forward_one(e, e->cursor) - e->cursor);
        return 1;
    case 0x0E:                              /* Backspace */
        if (e->cursor > 0) {
            long b = back_one(e, e->cursor);
            erase(e, b, e->cursor - b);
            e->cursor = b;
        }
        return 1;
    case 0x1C:                              /* Return */
    case 0x72:
        if (!insert(e, "\n", 1))
            *err = EDIT_ERANGE;
        return 1;
    }
    if (c == '\t' || c >= ' ') {
        char ch = (char)c;
        if (!insert(e, &ch, 1))
            *err = EDIT_ERANGE;
        return 1;
    }
    return 0;
}

/* edit_evnt: the object's keys and clicks taken from an evnt_multi's
 * answer (their bits cleared); 1 it took something */
short aes_edit_evnt(OBJECT *t, short obj, short whdl, EVNT *ev, long *errc)
{
    XEDITINFO *e = info_of(t, obj);
    if (errc)
        *errc = 0;
    if (!e || !e->open || !ev)
        return 0;
    int took = 0;
    long err = 0;
    if (ev->mwhich & MU_KEYBD) {
        if (key(e, ev->key, &err)) {
            ev->mwhich &= ~MU_KEYBD;
            took = 1;
        }
    }
    if (ev->mwhich & MU_BUTTON) {
        short x, y;
        GRECT r;
        aes_objc_offset(t, obj, &x, &y);
        ob_rect(t, obj, &r);
        if (ev->mx >= x && ev->my >= y && ev->mx < x + r.g_w && ev->my < y + r.g_h) {
            short vh = aes_screen_handle();
            set_font(e, vh);
            long l = e->first + (ev->my - y) / cell_h(e), n = count_lines(e);
            if (l >= n)
                l = n - 1;
            e->cursor = place_at(e, vh, l, (short)(ev->mx - x - 2));
            vst_font(vh, 1);
            ev->mwhich &= ~MU_BUTTON;
            took = 1;
        }
    }
    if (took) {
        keep_in_view(t, obj, e);
        e->shown = 1;
        redraw(t, obj, whdl);
    }
    if (errc)
        *errc = err;
    return (short)took;
}

/* ---- edit_get_*, edit_set_* -------------------------------------------------------------- */

short aes_edit_get(short what, OBJECT *t, short obj, void *p1, void *p2, void *p3, void *p4, void *p5, void *p6)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return 0;
    switch (what) {
    case 0:                                 /* edit_get_buf(buffer, buflen, txtlen) */
        if (p1)
            *(char **)p1 = e->buf;
        if (p2)
            *(long *)p2 = e->buflen;
        if (p3)
            *(long *)p3 = e->txtlen;
        return 1;
    case 1:                                 /* edit_get_format(tabwidth, autowrap) */
        if (p1)
            *(short *)p1 = e->tabwidth;
        if (p2)
            *(short *)p2 = e->autowrap;
        return 1;
    case 2:                                 /* edit_get_colour(text, ground) */
        if (p1)
            *(short *)p1 = e->tcolour;
        if (p2)
            *(short *)p2 = e->bcolour;
        return 1;
    case 3:                                 /* edit_get_font(id, height, pixels, mono) */
        if (p1)
            *(short *)p1 = e->font;
        if (p2)
            *(short *)p2 = e->points;
        if (p3)
            *(short *)p3 = e->pixels;
        if (p4)
            *(short *)p4 = e->mono;
        return 1;
    case 4:                                 /* edit_get_cursor(the place) */
        if (p1)
            *(char **)p1 = e->buf + e->cursor;
        return 1;
    case 5: {                               /* edit_get_pos(xscroll, yscroll, cyscroll, cursor, cx, cy) */
        long cl = line_of(e, e->cursor);
        if (p1)
            *(short *)p1 = e->xscroll;
        if (p2)
            *(long *)p2 = e->first;
        if (p3)
            *(char **)p3 = e->buf + line_start(e, e->first);
        if (p4)
            *(char **)p4 = e->buf + e->cursor;
        if (p5)
            *(short *)p5 = (short)((e->cursor - line_start(e, cl) - e->xscroll) * (cell_h(e) / 2));
        if (p6)
            *(short *)p6 = (short)((cl - e->first) * cell_h(e));
        return 1;
    }
    case 7:                                 /* edit_get_dirty */
        return e->dirty;
    case 8:                                 /* edit_get_sel(begin, end) */
        if (p1)
            *(char **)p1 = e->buf + e->bsel;
        if (p2)
            *(char **)p2 = e->buf + e->esel;
        return 1;
    case 9: {                               /* edit_get_scrollinfo(lines, first, shown) */
        GRECT r;
        ob_rect(t, obj, &r);
        if (p1)
            *(long *)p1 = count_lines(e);
        if (p2)
            *(long *)p2 = e->first;
        if (p3)
            *(short *)p3 = (short)(r.g_h / cell_h(e));
        return 1;
    }
    default:
        return 0;
    }
}

short aes_edit_set(short what, OBJECT *t, short obj, long v, void *p1, void *p2, short a, short b, short c)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return 0;
    switch (what) {
    case 0:                                 /* edit_set_buf(buffer, buflen) */
        if (!p1 || v <= 0)
            return 0;
        e->buf = p1, e->buflen = v;
        e->txtlen = (long)strnlen(e->buf, (size_t)v - 1);
        e->buf[e->txtlen] = 0;
        e->cursor = e->bsel = e->esel = 0, e->first = 0, e->xscroll = 0, e->dirty = 0;
        return 1;
    case 1:                                 /* edit_set_format(tabwidth, autowrap) */
        e->tabwidth = a, e->autowrap = b;
        return 1;
    case 2:                                 /* edit_set_colour(text, ground) */
        e->tcolour = a, e->bcolour = b;
        return 1;
    case 3:                                 /* edit_set_font(id, height (points), pixels, mono) */
        e->font = (short)v, e->points = a, e->pixels = b ? b : 16, e->mono = c;
        return 1;
    case 4:                                 /* edit_set_cursor(the place) */
        if (p1 && (char *)p1 >= e->buf && (char *)p1 <= e->buf + e->txtlen)
            e->cursor = (char *)p1 - e->buf;
        keep_in_view(t, obj, e);
        return 1;
    case 5: {                               /* edit_set_pos(xscroll a, yscroll v, cyscroll, cursor, cx b, cy c) */
        long room = e->txtlen;
        e->xscroll = a < 0 ? 0 : a;
        e->first = v < 0 ? 0 : v;
        if (p2 && (char *)p2 >= e->buf && (char *)p2 - e->buf <= room)
            e->cursor = e->bsel = e->esel = (char *)p2 - e->buf;
        (void)b, (void)c;
        return 1;
    }
    case 6: {                               /* edit_resized(old height, new height): the lines shown */
        GRECT r;
        ob_rect(t, obj, &r);
        if (p1)
            *(short *)p1 = (short)(r.g_h / cell_h(e));
        keep_in_view(t, obj, e);
        if (p2)
            *(short *)p2 = (short)(r.g_h / cell_h(e));
        return 1;
    }
    case 9: {                               /* edit_scroll(whdl a, yscroll v, xscroll b): by lines and columns */
        long lines = count_lines(e);
        e->first += v;
        if (e->first > lines - 1)
            e->first = lines - 1;
        if (e->first < 0)
            e->first = 0;
        e->xscroll = (short)(e->xscroll + b < 0 ? 0 : e->xscroll + b);
        if (a > 0)
            redraw(t, obj, a);
        return 1;
    }
    case 7:                                 /* edit_set_dirty */
        e->dirty = (short)v;
        return 1;
    default:
        return 0;
    }
}
