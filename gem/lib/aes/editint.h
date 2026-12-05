/* GemX -- the editor object's insides (G5g4, design.md D50): its
 * XEDITINFO, its lines, its font -- edit.c's and editdraw.c's, the second
 * GEM.PRG's too (objc.c draws a G_EDIT wherever a tree has one).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AESXCL's additions (A2, to go back into GemX at A7): a mode (one line,
 * read-only, a field's frame, disabled), a password character, the
 * selection's anchor, the first pixel shown of a single line, a count of the
 * changes to the text.
 */
#ifndef OT_EDITINT_H
#define OT_EDITINT_H

#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"
#include "aesx_edit.h"

struct _xeditinfo {
    char *buf;
    long buflen, txtlen;                    /* its room, its text's bytes */
    long cursor, bsel, esel;                /* places in the buffer; the selection bsel..esel, bsel <= esel */
    long first;                             /* the first line shown */
    short xscroll;                          /* the first column shown */
    short tabwidth, autowrap;
    short tcolour, bcolour;
    short font, points, pixels, mono;
    short dirty, open, shown;               /* changed; edit_open's; the cursor drawn */
    char *own;                              /* edit_create's own buffer, freed by edit_delete */
    /* AESXCL (A2) */
    short mode;                             /* EDIT_X_ */
    long passchar;                          /* shown for each character (a password), 0 none */
    long anchor;                            /* the selection's other end: the cursor is one, the anchor the other */
    short xpix;                             /* one line: the first pixel shown */
    long changes;                           /* the text changed so many times */
    long maxlen;                            /* characters at most, 0 the buffer's room */
    /* AESXCL (A6b) */
    char *hint;                             /* shown, grey, while it is empty and closed (TextHint); NULL none */
    short align;                            /* one line's text: 0 left, 1 centred, 2 right (Alignment), when it fits */
};

static inline XEDITINFO *info_of(OBJECT *t, short obj)
{
    if (!t || obj < 0 || (ob_type(t, obj) & 0xFF) != G_EDIT)
        return NULL;
    return (XEDITINFO *)ob_spec(t, obj).indirect;
}

/* the selection from the anchor and the cursor */
static inline void sel_of(XEDITINFO *e)
{
    e->bsel = e->anchor < e->cursor ? e->anchor : e->cursor;
    e->esel = e->anchor < e->cursor ? e->cursor : e->anchor;
}

/* ---- lines ------------------------------------------------------------------------- */

static inline long line_start(const XEDITINFO *e, long line)
{
    long p = 0;
    for (long l = 0; l < line && p < e->txtlen; p++)
        if (e->buf[p] == '\n')
            l++;
    return p;
}

static inline long line_of(const XEDITINFO *e, long pos)
{
    long l = 0;
    for (long p = 0; p < pos && p < e->txtlen; p++)
        l += e->buf[p] == '\n';
    return l;
}

static inline long count_lines(const XEDITINFO *e)
{
    return line_of(e, e->txtlen) + 1;
}

static inline long line_end(const XEDITINFO *e, long start)
{
    long p = start;
    while (p < e->txtlen && e->buf[p] != '\n')
        p++;
    return p;
}

/* ---- drawing ------------------------------------------------------------------------ */

static inline short cell_h(const XEDITINFO *e)
{
    return (short)(e->pixels > 0 ? e->pixels : 16);
}

static inline void set_font(const XEDITINFO *e, short vh)
{
    short cw, ch, bw, bh, ha, va;
    vst_font(vh, e->font > 0 ? e->font : 1);
    if (e->points > 0)
        vst_point(vh, e->points, &cw, &ch, &bw, &bh);
    else
        vst_height(vh, (short)(cell_h(e) * 3 / 4), &cw, &ch, &bw, &bh);
    vst_effects(vh, 0);
    vst_color(vh, e->tcolour);
    vst_alignment(vh, 0, 5, &ha, &va);
}

/* a line's text from..to as it shows: its tabs out to the next stop, or the password character for each
 * character */
static inline void line_text(const XEDITINFO *e, long from, long to, char *out, size_t room)
{
    size_t k = 0;
    if (e->passchar) {
        char pc[4];
        long u = e->passchar;
        int n = u < 0x80 ? (pc[0] = (char)u, 1)
              : u < 0x800 ? (pc[0] = (char)(0xC0 | u >> 6), pc[1] = (char)(0x80 | (u & 0x3F)), 2)
              : (pc[0] = (char)(0xE0 | u >> 12), pc[1] = (char)(0x80 | (u >> 6 & 0x3F)), pc[2] = (char)(0x80 | (u & 0x3F)), 3);
        for (long p = from; p < to && k + (size_t)n < room; p++)
            if (((unsigned char)e->buf[p] & 0xC0) != 0x80)
                memcpy(out + k, pc, (size_t)n), k += (size_t)n;
        out[k] = 0;
        return;
    }
    for (long p = from; p < to && k + 1 < room; p++) {
        if (e->buf[p] == '\t') {
            short tw = e->tabwidth > 0 ? e->tabwidth : 4;
            do
                out[k++] = ' ';
            while (k % (size_t)tw && k + 1 < room);
        } else
            out[k++] = e->buf[p];
    }
    out[k] = 0;
}

static inline short text_width(short vh, const char *s)
{
    short ext[8];
    vqt_extent(vh, (char *)s, ext);
    return ext[2];
}

/* the inside of the object, where the text is: inside its frame if it has one */
static inline void text_area(const XEDITINFO *e, short x, short y, short w, short h, short *in)
{
    int f = e && (e->mode & EDIT_X_FRAME) ? 2 : 0;
    in[0] = (short)(x + f), in[1] = (short)(y + f), in[2] = (short)(w - 2 * f), in[3] = (short)(h - 2 * f);
}

/* the pixels from the start of line s to p, in the font set */
static inline short width_to(const XEDITINFO *e, short vh, long s, long p)
{
    char buf[1024];
    line_text(e, s, p, buf, sizeof(buf));
    return text_width(vh, buf);
}

/* one line's text: how far in it starts (its Alignment), when it fits in w (A6b) */
static inline short align_dx(const XEDITINFO *e, short vh, short w)
{
    if (!(e->mode & EDIT_X_SINGLE) || !e->align || e->xpix > 0)
        return 0;
    short tw = width_to(e, vh, 0, e->txtlen), room = (short)(w - 3);
    if (tw >= room)
        return 0;
    return e->align == 2 ? (short)(room - tw) : (short)((room - tw) / 2);
}

#endif
