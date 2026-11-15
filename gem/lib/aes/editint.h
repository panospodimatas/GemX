/* OpenTOS -- the editor object's insides (G5g4, design.md D50): its
 * XEDITINFO, its lines, its font -- edit.c's and editdraw.c's, the second
 * GEM.PRG's too (objc.c draws a G_EDIT wherever a tree has one).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef OT_EDITINT_H
#define OT_EDITINT_H

#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"

struct _xeditinfo {
    char *buf;
    long buflen, txtlen;                    /* its room, its text's bytes */
    long cursor, bsel, esel;                /* places in the buffer */
    long first;                             /* the first line shown */
    short xscroll;                          /* the first column shown */
    short tabwidth, autowrap;
    short tcolour, bcolour;
    short font, points, pixels, mono;
    short dirty, open, shown;               /* changed; edit_open's; the cursor drawn */
    char *own;                              /* edit_create's own buffer, freed by edit_delete */
};

static inline XEDITINFO *info_of(OBJECT *t, short obj)
{
    if (!t || obj < 0 || (ob_type(t, obj) & 0xFF) != G_EDIT)
        return NULL;
    return (XEDITINFO *)ob_spec(t, obj).indirect;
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

/* a line's text up to n bytes, its tabs out to the next stop */
static inline void line_text(const XEDITINFO *e, long from, long to, char *out, size_t room)
{
    size_t k = 0;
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

#endif
