/* GemX -- AES.SLB's editor object: MagiC's G_EDIT and edit_* (G5g4,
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
 * EDIT_ERANGE (errcode).  Autowrap waits.
 *
 * AESXCL's additions (A2, aesx_edit.h): the selection (Shift with the
 * arrows, Home, End and the mouse; a double click's word; Ctrl+A), typed
 * text replacing it, the words (Ctrl with the arrows), the clipboard
 * (Ctrl+C, X, V and Ctrl/Shift+Insert, Shift+Delete: the scrap's
 * SCRAP.TXT), one line scrolled by pixels, read-only text, a password
 * character, characters at most, a count of the changes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"
#include "editint.h"

#define OWN_BUF         4096

long ot_key_char(short key);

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
    free(e->hint);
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

/* the first line and column (one line: pixel) shown moved so the cursor shows */
static void keep_in_view(OBJECT *t, short obj, XEDITINFO *e)
{
    GRECT r;
    ob_rect(t, obj, &r);
    if (e->mode & EDIT_X_SINGLE) {
        short in[4];
        text_area(e, 0, 0, r.g_w, r.g_h, in);
        short vh = aes_screen_handle(), room = (short)(in[2] - 3);
        set_font(e, vh);
        short at = width_to(e, vh, 0, e->cursor), all = width_to(e, vh, 0, e->txtlen);
        vst_font(vh, 1);
        if (at - e->xpix > room)
            e->xpix = (short)(at - room);
        if (at < e->xpix)
            e->xpix = (short)(at > room / 3 ? at - room / 3 : 0);
        if (all - e->xpix < room)           /* no room wasted at the end */
            e->xpix = (short)(all > room ? all - room : 0);
        if (e->xpix < 0)
            e->xpix = 0;
        e->first = 0;
        return;
    }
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

/* ---- the text ---------------------------------------------------------------------------- */

static long chars(const char *s, long n)
{
    long k = 0;
    for (long i = 0; i < n; i++)
        k += ((unsigned char)s[i] & 0xC0) != 0x80;
    return k;
}

static void erase(XEDITINFO *e, long at, long n)
{
    if (at < 0 || n <= 0 || at + n > e->txtlen)
        return;
    memmove(e->buf + at, e->buf + at + n, (size_t)(e->txtlen - at - n + 1));
    e->txtlen -= n;
    e->dirty = 1;
    e->changes++;
}

/* the selection's text gone, the cursor where it was: 1 there was one */
static int erase_sel(XEDITINFO *e)
{
    sel_of(e);
    if (e->esel <= e->bsel)
        return 0;
    erase(e, e->bsel, e->esel - e->bsel);
    e->cursor = e->anchor = e->bsel;
    sel_of(e);
    return 1;
}

static int insert(XEDITINFO *e, const char *s, long n)
{
    erase_sel(e);
    if (e->maxlen > 0 && chars(e->buf, e->txtlen) + chars(s, n) > e->maxlen)
        return 0;
    if (e->txtlen + n + 1 > e->buflen)
        return 0;
    memmove(e->buf + e->cursor + n, e->buf + e->cursor, (size_t)(e->txtlen - e->cursor + 1));
    memcpy(e->buf + e->cursor, s, (size_t)n);
    e->txtlen += n;
    e->cursor += n;
    e->anchor = e->cursor;
    e->dirty = 1;
    e->changes++;
    return 1;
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

static int wordch(const XEDITINFO *e, long p)
{
    unsigned char c = (unsigned char)e->buf[p];
    if (e->passchar)
        return 1;                           /* a password is one word */
    return c >= 0x80 || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* the start of the word before p, the end of the word after it (Ctrl with the arrows: Windows's) */
static long word_left(const XEDITINFO *e, long p)
{
    while (p > 0 && !wordch(e, back_one(e, p)))
        p = back_one(e, p);
    while (p > 0 && wordch(e, back_one(e, p)))
        p = back_one(e, p);
    return p;
}

static long word_right(const XEDITINFO *e, long p)
{
    while (p < e->txtlen && wordch(e, p))
        p = forward_one(e, p);
    while (p < e->txtlen && !wordch(e, p) && e->buf[p] != '\n')
        p = forward_one(e, p);
    return p;
}

/* the column a pixel is at in a line: the place in the buffer */
static long place_at(const XEDITINFO *e, short vh, long line, short dx)
{
    long s = line_start(e, line), end = line_end(e, s);
    for (long p = s; p < end; p = forward_one(e, p)) {
        long q = forward_one(e, p);
        short a = width_to(e, vh, s, p), b = width_to(e, vh, s, q);
        if (dx < (a + b) / 2)               /* the nearer side of the character */
            return p;
    }
    return end;
}

/* ---- the clipboard: the scrap's SCRAP.TXT ------------------------------------------------- */

static int scrap_path(char *path, size_t n)
{
    char dir[256] = "";
    if (!scrp_read(dir) || !dir[0])
        return 0;
    size_t l = strlen(dir);
    int sep = dir[l - 1] == '\\' || dir[l - 1] == '/';
    snprintf(path, n, "%s%sSCRAP.TXT", dir, sep ? "" : "\\");
    return 1;
}

static int copy_sel(XEDITINFO *e)
{
    sel_of(e);
    char path[300];
    if (e->esel <= e->bsel || e->passchar || !scrap_path(path, sizeof(path)))
        return 0;                           /* (a password is not copied, as Windows's) */
    FILE *f = fopen(path, "wb");
    if (!f)
        return 0;
    fwrite(e->buf + e->bsel, 1, (size_t)(e->esel - e->bsel), f);
    fclose(f);
    return 1;
}

static int paste(XEDITINFO *e)
{
    char path[300];
    if (!scrap_path(path, sizeof(path)))
        return 0;
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    char *s = malloc(65536);
    size_t n = s ? fread(s, 1, 65535, f) : 0;
    fclose(f);
    if (!s)
        return 0;
    s[n] = 0;
    size_t k = 0;
    for (size_t i = 0; i < n; i++) {        /* CR LF as LF; one line: up to its first line's end */
        if (s[i] == '\r')
            continue;
        if (s[i] == '\n' && (e->mode & EDIT_X_SINGLE))
            break;
        s[k++] = s[i];
    }
    int r = insert(e, s, (long)k);
    free(s);
    return r;
}

/* ---- the keys and the mouse ------------------------------------------------------------ */

/* the cursor moved to p: the selection from the anchor (extend), or none */
static void move(XEDITINFO *e, long p, int extend)
{
    e->cursor = p < 0 ? 0 : p > e->txtlen ? e->txtlen : p;
    if (!extend)
        e->anchor = e->cursor;
    sel_of(e);
}

/* a key: 1 taken (*err EDIT_ERANGE when the buffer is full) */
static int key(XEDITINFO *e, short k, short ks, long *err)
{
    int c = k & 0xFF, scan = (k >> 8) & 0xFF;
    int shift = (ks & 3) != 0, ctrl = (ks & 4) != 0, alt = (ks & 8) != 0;
    int single = (e->mode & EDIT_X_SINGLE) != 0, ro = (e->mode & EDIT_X_READONLY) != 0;
    long l = line_of(e, e->cursor), s = line_start(e, l);
    if (e->mode & EDIT_X_DISABLED)
        return 0;
    if (alt)
        return 0;                           /* Alt with a key: the form's shortcuts */
    sel_of(e);
    int sel = e->esel > e->bsel;
    switch (scan) {
    case 0x4B:                              /* left */
    case 0x73:                              /* (the Atari's Ctrl+left) */
        if (ctrl || scan == 0x73)
            move(e, word_left(e, e->cursor), shift);
        else if (sel && !shift)
            move(e, e->bsel, 0);
        else
            move(e, back_one(e, e->cursor), shift);
        return 1;
    case 0x4D:                              /* right */
    case 0x74:
        if (ctrl || scan == 0x74)
            move(e, word_right(e, e->cursor), shift);
        else if (sel && !shift)
            move(e, e->esel, 0);
        else
            move(e, forward_one(e, e->cursor), shift);
        return 1;
    case 0x48:                              /* up: the same column, a line above */
    case 0x50: {                            /* down */
        if (single)
            return 0;
        long col = e->cursor - s, nl = scan == 0x48 ? l - 1 : l + 1;
        if (nl < 0 || nl >= count_lines(e))
            return 1;
        long ns = line_start(e, nl), ne = line_end(e, ns);
        move(e, ns + col < ne ? ns + col : ne, shift);
        return 1;
    }
    case 0x47:                              /* Home (Ctrl: the text's) */
        move(e, ctrl ? 0 : s, shift);
        return 1;
    case 0x4F:                              /* End */
        move(e, ctrl ? e->txtlen : line_end(e, s), shift);
        return 1;
    case 0x52:                              /* Insert: Ctrl copies, Shift pastes */
        if (ctrl)
            copy_sel(e);
        else if (shift && !ro && !paste(e))
            *err = EDIT_ERANGE;
        return ctrl || shift;
    case 0x53:                              /* Delete (Shift: cut) */
        if (ro)
            return 1;
        if (shift && sel) {
            copy_sel(e);
            erase_sel(e);
        } else if (!erase_sel(e) && e->cursor < e->txtlen) {
            long to = ctrl ? word_right(e, e->cursor) : forward_one(e, e->cursor);
            erase(e, e->cursor, to - e->cursor);
        }
        e->anchor = e->cursor;
        return 1;
    case 0x0E:                              /* Backspace (Ctrl: the word before) */
        if (ro)
            return 1;
        if (!erase_sel(e) && e->cursor > 0) {
            long b = ctrl ? word_left(e, e->cursor) : back_one(e, e->cursor);
            erase(e, b, e->cursor - b);
            e->cursor = b;
        }
        e->anchor = e->cursor;
        sel_of(e);
        return 1;
    case 0x1C:                              /* Return */
    case 0x72:
        if (single)
            return 0;                       /* the form's: its default button */
        if (!ro && !insert(e, "\n", 1))
            *err = EDIT_ERANGE;
        return 1;
    case 0x01:                              /* Escape: the form's */
        return 0;
    }
    if (c == '\t')
        return single || ro ? 0 : (insert(e, "\t", 1) || (*err = EDIT_ERANGE), 1);
    if (ctrl || (c > 0 && c < ' ')) {       /* Ctrl's letters */
        switch (c) {
        case 1:                             /* A: all of it */
            e->anchor = 0;
            move(e, e->txtlen, 1);
            return 1;
        case 3:                             /* C */
            copy_sel(e);
            return 1;
        case 0x18:                          /* X */
            if (!ro && copy_sel(e))
                erase_sel(e);
            return 1;
        case 0x16:                          /* V */
            if (!ro && !paste(e))
                *err = EDIT_ERANGE;
            return 1;
        }
        return 0;
    }
    long u = ot_key_char(k);
    if (u >= ' ' && u != 0x7F) {
        if (ro)
            return 1;
        char b[4];
        int n = u < 0x80 ? (b[0] = (char)u, 1)
              : u < 0x800 ? (b[0] = (char)(0xC0 | u >> 6), b[1] = (char)(0x80 | (u & 0x3F)), 2)
              : (b[0] = (char)(0xE0 | u >> 12), b[1] = (char)(0x80 | (u >> 6 & 0x3F)), b[2] = (char)(0x80 | (u & 0x3F)), 3);
        if (!insert(e, b, n))
            *err = EDIT_ERANGE;
        return 1;
    }
    return 0;
}

/* the place in the buffer under the point (screen coordinates) */
static long place_point(OBJECT *t, short obj, XEDITINFO *e, short mx, short my)
{
    short x, y, in[4];
    GRECT r;
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    text_area(e, x, y, r.g_w, r.g_h, in);
    short vh = aes_screen_handle();
    set_font(e, vh);
    long p;
    if (e->mode & EDIT_X_SINGLE) {
        p = place_at(e, vh, 0, (short)(mx - in[0] - 1 + e->xpix - align_dx(e, vh, in[2])));
    } else {
        long l = e->first + (my - in[1]) / cell_h(e), n = count_lines(e);
        if (l >= n)
            l = n - 1;
        if (l < 0)
            l = 0;
        p = place_at(e, vh, l, (short)(mx - in[0] - 2));
    }
    vst_font(vh, 1);
    return p;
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
        if (key(e, ev->key, ev->kstate, &err)) {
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
            edit_x_point(t, obj, 0, ev->mx, ev->my, (short)((ev->kstate & 3) != 0), (short)(ev->mclicks >= 2));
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

/* ---- AESXCL's calls (aesx_edit.h) ------------------------------------------------------------ */

void edit_x_hint(OBJECT *t, short obj, const char *hint)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    free(e->hint);
    e->hint = hint && *hint ? strdup(hint) : NULL;
}

void edit_x_align(OBJECT *t, short obj, short align)
{
    XEDITINFO *e = info_of(t, obj);
    if (e)
        e->align = align;
}

void edit_x_mode(OBJECT *t, short obj, short mode, long passchar, long maxlen)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    e->mode = mode, e->passchar = passchar, e->maxlen = maxlen;
    keep_in_view(t, obj, e);
}

void edit_x_select(OBJECT *t, short obj, long anchor, long cursor)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    e->anchor = anchor < 0 ? 0 : anchor > e->txtlen ? e->txtlen : anchor;
    move(e, cursor, 1);
    keep_in_view(t, obj, e);
}

void edit_x_get_select(OBJECT *t, short obj, long *bsel, long *esel, long *cursor)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    sel_of(e);
    if (bsel)
        *bsel = e->bsel;
    if (esel)
        *esel = e->esel;
    if (cursor)
        *cursor = e->cursor;
}

void edit_x_point(OBJECT *t, short obj, short whdl, short mx, short my, short extend, short words)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    long p = place_point(t, obj, e, mx, my);
    if (words) {                            /* the word there */
        long a = p, b = p;
        if (p < e->txtlen && wordch(e, p)) {
            while (a > 0 && wordch(e, back_one(e, a)))
                a = back_one(e, a);
            while (b < e->txtlen && wordch(e, b))
                b = forward_one(e, b);
        } else if (p < e->txtlen) {
            b = forward_one(e, p);
        }
        e->anchor = a;
        move(e, b, 1);
    } else {
        move(e, p, extend);
    }
    keep_in_view(t, obj, e);
    e->shown = 1;
    if (whdl > 0)
        redraw(t, obj, whdl);
}

void edit_x_set_text(OBJECT *t, short obj, const char *text)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e)
        return;
    if (text) {
        size_t n = strlen(text);
        if ((long)n >= e->buflen)
            n = (size_t)e->buflen - 1;
        memmove(e->buf, text, n);
        e->buf[n] = 0;
    }
    e->txtlen = (long)strlen(e->buf);
    e->cursor = e->anchor = e->txtlen;      /* VCL: the cursor at the end, nothing selected */
    sel_of(e);
    e->xpix = 0, e->first = 0;
    e->changes++;
    keep_in_view(t, obj, e);
}

void edit_x_insert(OBJECT *t, short obj, short whdl, const char *text)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e || !text)
        return;
    insert(e, text, (long)strlen(text));
    keep_in_view(t, obj, e);
    redraw(t, obj, whdl);
}

short edit_x_copy(OBJECT *t, short obj)
{
    XEDITINFO *e = info_of(t, obj);
    return (short)(e && copy_sel(e));
}

short edit_x_cut(OBJECT *t, short obj, short whdl)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e || (e->mode & EDIT_X_READONLY) || !copy_sel(e))
        return 0;
    erase_sel(e);
    keep_in_view(t, obj, e);
    redraw(t, obj, whdl);
    return 1;
}

short edit_x_paste(OBJECT *t, short obj, short whdl)
{
    XEDITINFO *e = info_of(t, obj);
    if (!e || (e->mode & EDIT_X_READONLY))
        return 0;
    int r = paste(e);
    keep_in_view(t, obj, e);
    redraw(t, obj, whdl);
    return (short)r;
}

long edit_x_changes(OBJECT *t, short obj)
{
    XEDITINFO *e = info_of(t, obj);
    return e ? e->changes : 0;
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
        sel_of(e);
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
        e->cursor = e->bsel = e->esel = e->anchor = 0, e->first = 0, e->xscroll = 0, e->xpix = 0, e->dirty = 0;
        e->changes++;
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
            e->cursor = e->anchor = (char *)p1 - e->buf;
        sel_of(e);
        keep_in_view(t, obj, e);
        return 1;
    case 5: {                               /* edit_set_pos(xscroll a, yscroll v, cyscroll, cursor, cx b, cy c) */
        long room = e->txtlen;
        e->xscroll = a < 0 ? 0 : a;
        e->first = v < 0 ? 0 : v;
        if (p2 && (char *)p2 >= e->buf && (char *)p2 - e->buf <= room)
            e->cursor = e->bsel = e->esel = e->anchor = (char *)p2 - e->buf;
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
