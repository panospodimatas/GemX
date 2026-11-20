/* boxdraw.h - the theme's boxes drawn a rectangle at a time (TOS4's, tosbox.h)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The primitives TOS4's box style (tosbox.h) draws with, through a
 * callback that fills one rectangle in one colour, so the AES (objc.c,
 * colorsel.c) and GEM.PRG's window parts (wind.c) share them; the palette
 * entry the colours go through, and the VDI's level of a colour.  (The bare-metal edition
 * kept them in gtkbox.h beside FLTK's gtk+ boxes, ClassicPlus's, which
 * the NetBSD edition dropped with that theme.)
 */
#ifndef BOXDRAW_H
#define BOXDRAW_H

#include "theme.h"

typedef void (*box_rect_f)(void *ctx, int x, int y, int w, int h, struct theme_rgba c);

/* the palette index the style puts its shades on, one at a time: past the
 * theme's own slots (THEME_SLOT_BASE up) */
#define BOX_SCRATCH_PEN  255

/* a theme colour as the VDI's vs_color wants it: 0..1000 per channel, the
 * least value whose high byte of the 16-bit channel is c (look.c's) */
static inline short box_level(unsigned char c)
{
    return (short)(((long)c * 256 * 1000 + 65534) / 65535);
}

/* a horizontal line from x1 to x2, and a vertical one from y1 to y2 */
static inline void box_h(box_rect_f r, void *ctx, int x1, int x2, int y, struct theme_rgba c)
{
    if (x2 >= x1)
        r(ctx, x1, y, x2 - x1 + 1, 1, c);
}

static inline void box_v(box_rect_f r, void *ctx, int x, int y1, int y2, struct theme_rgba c)
{
    if (y2 >= y1)
        r(ctx, x, y1, 1, y2 - y1 + 1, c);
}

#endif
