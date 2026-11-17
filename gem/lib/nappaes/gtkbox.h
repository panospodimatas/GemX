/* OpenTOS -- the "gtk+" box style (theme metric box-style = 1): raised and
 * sunken boxes with cut corners, a lit gradient on top and a shaded one
 * below, and a frame in the face colour darkened by half.
 * SPDX-License-Identifier: LGPL-2.0-only WITH FLTK-exception
 *
 * The rules are those of FLTK 1.4's "gtk+" scheme (src/fl_gtk.cxx,
 * Copyright 2006-2010 Michael Sweet, after Red Hat's Bluecurve theme;
 * https://www.fltk.org/COPYING.php) -- the pixel lines of gtk_up_box,
 * gtk_down_box, their frames and thin kinds -- rewritten to draw through a
 * callback that fills one rectangle in one colour, so the AES (objc.c),
 * ADAES.SLB and GEM.PRG's window parts share them.  Only the look is
 * taken from FLTK, none of its code beyond these lines.
 *
 * fl_color_average(FL_WHITE, c, f) is f of white and the rest c.
 */
#ifndef GTKBOX_H
#define GTKBOX_H

#include "theme.h"

typedef void (*gtk_rect_f)(void *ctx, int x, int y, int w, int h, struct theme_rgba c);

/* the palette index the style puts its shades on, one at a time: past the
 * theme's own slots (THEME_SLOT_BASE up) */
#define GTK_SCRATCH_PEN  255

/* a theme colour as the VDI's vs_color wants it: 0..1000 per channel, the
 * least value whose high byte of the 16-bit channel is c (look.c's) */
static inline short gtk_level(unsigned char c)
{
    return (short)(((long)c * 256 * 1000 + 65534) / 65535);
}

static inline struct theme_rgba gtk_avg(int white, struct theme_rgba c, int per1000)
{
    int k = white ? 255 : 0;
    struct theme_rgba o = c;
    o.r = (unsigned char)((k * per1000 + c.r * (1000 - per1000)) / 1000);
    o.g = (unsigned char)((k * per1000 + c.g * (1000 - per1000)) / 1000);
    o.b = (unsigned char)((k * per1000 + c.b * (1000 - per1000)) / 1000);
    o.a = 255;
    return o;
}

static inline void gtk_h(gtk_rect_f r, void *ctx, int x1, int x2, int y, struct theme_rgba c)
{
    if (x2 >= x1)
        r(ctx, x1, y, x2 - x1 + 1, 1, c);
}

static inline void gtk_v(gtk_rect_f r, void *ctx, int x, int y1, int y2, struct theme_rgba c)
{
    if (y2 >= y1)
        r(ctx, x, y1, 1, y2 - y1 + 1, c);
}

/* the outline with its corners cut */
static inline void gtk_outline(gtk_rect_f r, void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    gtk_h(r, ctx, x + 2, x + w - 3, y, c);
    gtk_h(r, ctx, x + 2, x + w - 3, y + h - 1, c);
    gtk_v(r, ctx, x, y + 2, y + h - 3, c);
    gtk_v(r, ctx, x + w - 1, y + 2, y + h - 3, c);
    r(ctx, x + 1, y + 1, 1, 1, c);
    r(ctx, x + w - 2, y + 1, 1, 1, c);
    r(ctx, x + 1, y + h - 2, 1, 1, c);
    r(ctx, x + w - 2, y + h - 2, 1, 1, c);
}

/* the thin kinds, for anything under eight pixels in a direction */
static inline int gtk_thin(int w, int h)
{
    return w < 8 || h < 8;
}

static inline void gtk_thin_frame(gtk_rect_f r, void *ctx, int x, int y, int w, int h, int pressed,
                                  struct theme_rgba c)
{
    struct theme_rgba lit = gtk_avg(1, c, 600), dark = gtk_avg(0, c, 400);
    if (pressed) {
        struct theme_rgba t = lit;
        lit = dark, dark = t;
    }
    gtk_h(r, ctx, x + 1, x + w - 2, y, lit);
    gtk_v(r, ctx, x, y + 1, y + h - 2, lit);
    gtk_h(r, ctx, x + 1, x + w - 2, y + h - 1, dark);
    gtk_v(r, ctx, x + w - 1, y + 1, y + h - 2, dark);
}

/* gtk_thin_up_box / gtk_thin_down_box (Fl_Tabs' boxes, small things): square corners, a one-pixel frame */
static inline void gtk_thin_box(gtk_rect_f r, void *ctx, int x, int y, int w, int h, int pressed,
                                struct theme_rgba c, int fill)
{
    if (w < 2 || h < 2)
        return;
    if (fill)
        r(ctx, x, y, w, h, c);
    gtk_thin_frame(r, ctx, x, y, w, h, pressed, c);
    if (fill && !pressed && h >= 8 && w >= 3) {
        gtk_h(r, ctx, x + 1, x + w - 2, y + 1, gtk_avg(1, c, 400));
        gtk_h(r, ctx, x + 1, x + w - 2, y + 2, gtk_avg(1, c, 200));
        gtk_h(r, ctx, x + 1, x + w - 2, y + 3, gtk_avg(1, c, 100));
        gtk_h(r, ctx, x + 1, x + w - 2, y + h - 4, gtk_avg(0, c, 25));
        gtk_h(r, ctx, x + 1, x + w - 2, y + h - 3, gtk_avg(0, c, 50));
        gtk_h(r, ctx, x + 1, x + w - 2, y + h - 2, gtk_avg(0, c, 100));
    }
}

/* gtk_up_frame / gtk_down_frame: the outline and the lit (or shaded) lines
 * just inside it; fill: the box's ground too (gtk_up_box, gtk_down_box,
 * thin_up_box, thin_down_box), else the gradient's rows only, over what the
 * caller has filled with the face */
static inline void gtk_box(gtk_rect_f r, void *ctx, int x, int y, int w, int h, int pressed, struct theme_rgba c,
                           int fill)
{
    if (w < 2 || h < 2)
        return;
    if (gtk_thin(w, h)) {
        gtk_thin_box(r, ctx, x, y, w, h, pressed, c, fill);
        return;
    }
    if (!pressed) {
        gtk_h(r, ctx, x + 2, x + w - 3, y + 1, gtk_avg(1, c, 500));
        gtk_v(r, ctx, x + 1, y + 2, y + h - 3, gtk_avg(1, c, 500));
        gtk_outline(r, ctx, x, y, w, h, gtk_avg(0, c, 500));
        gtk_h(r, ctx, x + 2, x + w - 3, y + 2, gtk_avg(1, c, 400));
        gtk_h(r, ctx, x + 2, x + w - 3, y + 3, gtk_avg(1, c, 200));
        gtk_h(r, ctx, x + 2, x + w - 3, y + 4, gtk_avg(1, c, 100));
        if (fill)
            r(ctx, x + 2, y + 5, w - 4, h - 7, c);
        gtk_h(r, ctx, x + 2, x + w - 3, y + h - 4, gtk_avg(0, c, 25));
        gtk_h(r, ctx, x + 2, x + w - 3, y + h - 3, gtk_avg(0, c, 50));
        gtk_h(r, ctx, x + 2, x + w - 3, y + h - 2, gtk_avg(0, c, 100));
        gtk_v(r, ctx, x + w - 2, y + 2, y + h - 3, gtk_avg(0, c, 100));
    } else {
        if (fill) {
            r(ctx, x + 3, y + 3, w - 5, h - 4, c);
            gtk_v(r, ctx, x + w - 2, y + 3, y + h - 3, c);
        }
        gtk_outline(r, ctx, x, y, w, h, gtk_avg(0, c, 500));
        gtk_h(r, ctx, x + 2, x + w - 3, y + 1, gtk_avg(0, c, 100));
        gtk_v(r, ctx, x + 1, y + 2, y + h - 3, gtk_avg(0, c, 100));
        gtk_v(r, ctx, x + 2, y + 2, y + h - 2, gtk_avg(0, c, 50));
        gtk_h(r, ctx, x + 3, x + w - 2, y + 2, gtk_avg(0, c, 50));
    }
}

/* a disc of diameter d: row j's span [*x0, *x1) from the left (buttons.c's disc) */
static inline void gtk_span(int d, int j, int *x0, int *x1)
{
    int dy = 2 * j + 1 - d, hw2 = d * d - dy * dy, hw = 0;
    while ((hw + 1) * (hw + 1) <= hw2)
        hw++;
    *x0 = (d - hw + 1) / 2;
    *x1 = (d + hw + 1) / 2;
}

/* the ring of the disc of diameter d at (x, y) that the disc two smaller inside it leaves, its upper-left
 * half (below the anti-diagonal) or its lower-right, in c */
static inline void gtk_ring(gtk_rect_f r, void *ctx, int x, int y, int d, int half, int whole, struct theme_rgba c)
{
    for (int j = 0; j < d; j++) {
        int a0, a1, b0 = 0, b1 = 0, inner = j >= 1 && j <= d - 2 && d > 2;
        gtk_span(d, j, &a0, &a1);
        if (inner)
            gtk_span(d - 2, j - 1, &b0, &b1), b0 += 1, b1 += 1;
        for (int i = a0; i < a1; i++) {
            if (inner && i >= b0 && i < b1)
                continue;
            if (!whole) {
                int ul = (2 * i + 1 - d) + (2 * j + 1 - d) < 0;
                if (ul != (half == 0))
                    continue;
            }
            r(ctx, x + i, y + j, 1, 1, c);
        }
    }
}

/* gtk_round_up_box / gtk_round_down_box, square w by w: the disc, its bands lit above left and shaded below
 * right (or the other way about), the closed outline half-darkened */
static inline void gtk_round_box(gtk_rect_f r, void *ctx, int x, int y, int w, int h, int pressed,
                                 struct theme_rgba c)
{
    int d = w < h ? w : h;
    if (d < 6) {
        gtk_box(r, ctx, x, y, w, h, pressed, c, 1);
        return;
    }
    x += (w - d) / 2, y += (h - d) / 2;
    for (int j = 0; j < d - 4; j++) {                           /* the fill, inset 2 */
        int a0, a1;
        gtk_span(d - 4, j, &a0, &a1);
        r(ctx, x + 2 + a0, y + 2 + j, a1 - a0, 1, c);
    }
    const int ll = pressed ? 1 : 0;
    static const int up_lr[3] = { 100, 50, 25 }, up_ul[4] = { 500, 400, 200, 100 };
    static const int dn_lr[3] = { 500, 200, 100 }, dn_ul[2] = { 100, 50 };
    for (int t = 3; t >= 1; t--)                                /* lower right, innermost first */
        if (t <= 3)
            gtk_ring(r, ctx, x + t, y + t, d - 2 * t, 1, 0,
                     gtk_avg(ll, c, (ll ? dn_lr : up_lr)[t - 1]));
    for (int t = ll ? 2 : 4; t >= 1; t--)
        gtk_ring(r, ctx, x + t, y + t, d - 2 * t, 0, 0, gtk_avg(ll ? 0 : 1, c, (ll ? dn_ul : up_ul)[t - 1]));
    gtk_ring(r, ctx, x, y, d, 0, 1, gtk_avg(0, c, 500));
}

/* the slider's grippers (Fl_Slider::draw, gtk+ only): three diagonal lines, darker and, a pixel on, lighter than
 * the knob, when it is more than eight pixels longer than it is broad */
static inline void gtk_grippers(gtk_rect_f r, void *ctx, int xsl, int ysl, int wsl, int hsl, struct theme_rgba c)
{
    struct theme_rgba dk = gtk_avg(0, c, 330), lt = gtk_avg(1, c, 330);     /* fl_darker, fl_lighter */
    if (wsl > hsl + 8 && wsl > hsl) {
        int hh = hsl - 8, xx = xsl + (wsl - hsl - 4) / 2, yy = ysl + 3;
        for (int k = 0; k < 3; k++)
            for (int i = 0; i <= hh; i++) {
                r(ctx, xx + 6 * k + i, yy + hh - i, 1, 1, dk);
                r(ctx, xx + 1 + 6 * k + i, yy + hh - i, 1, 1, lt);
            }
    } else if (hsl > wsl + 8) {
        int ww = wsl - 8, xx = xsl + 4, yy = ysl + (hsl - wsl - 4) / 2;
        for (int k = 0; k < 3; k++)
            for (int i = 0; i <= ww; i++) {
                r(ctx, xx + i, yy + ww + 6 * k - i, 1, 1, dk);
                r(ctx, xx + i, yy + 1 + ww + 6 * k - i, 1, 1, lt);
            }
    }
}

/* a filled triangle, one pixel row at a time (fl_polygon's three points) */
static inline void gtk_tri(gtk_rect_f r, void *ctx, int x1, int y1, int x2, int y2, int x3, int y3,
                           struct theme_rgba c)
{
    int xs[3] = { x1, x2, x3 }, ys[3] = { y1, y2, y3 }, lo = y1, hi = y1;
    for (int k = 1; k < 3; k++)
        lo = ys[k] < lo ? ys[k] : lo, hi = ys[k] > hi ? ys[k] : hi;
    for (int y = lo; y <= hi; y++) {
        int a = 100000, b = -100000;
        for (int k = 0; k < 3; k++) {
            int j = (k + 1) % 3, ya = ys[k], yb = ys[j];
            if (ya == yb) {
                if (ya == y) {
                    a = xs[k] < a ? xs[k] : a, b = xs[k] > b ? xs[k] : b;
                    a = xs[j] < a ? xs[j] : a, b = xs[j] > b ? xs[j] : b;
                }
                continue;
            }
            if (y < (ya < yb ? ya : yb) || y > (ya > yb ? ya : yb))
                continue;
            int x = xs[k] + (xs[j] - xs[k]) * (y - ya) / (yb - ya);
            a = x < a ? x : a, b = x > b ? x : b;
        }
        if (b >= a)
            gtk_h(r, ctx, a, b, y, c);
    }
}

/* fl_draw_arrow's single arrow in the box x, y, w, h (the caller's inset taken): o 0 up, 1 down, 2 left, 3 right;
 * its size min((side - 2) / 2 across, (length - 2)), 2 to 6 -- fl_draw_arrow_single's, gtk_chevron off */
static inline void gtk_arrow(gtk_rect_f r, void *ctx, int x, int y, int w, int h, int o, struct theme_rgba c)
{
    int d1 = o >= 2 ? w - 2 : h - 2, d2 = (o >= 2 ? h - 2 : w - 2) / 2, d = d1 < d2 ? d1 : d2;
    if (d < 2)
        d = 2;
    else if (d > 6)
        d = 6;
    int x1 = x, y1 = y;
    switch (o) {
    case 2:
        x1 += (w - d) / 2 - 1, y1 += h / 2;
        gtk_tri(r, ctx, x1, y1, x1 + d, y1 - d, x1 + d, y1 + d, c);
        break;
    case 3:
        x1 += (w - d) / 2, y1 += h / 2;
        gtk_tri(r, ctx, x1, y1 - d, x1, y1 + d, x1 + d, y1, c);
        break;
    case 0:
        x1 += w / 2, y1 += (h - d) / 2 - 1;
        gtk_tri(r, ctx, x1, y1, x1 + d, y1 + d, x1 - d, y1 + d, c);
        break;
    default:
        x1 += w / 2 - d, y1 += (h - d) / 2;
        gtk_tri(r, ctx, x1, y1, x1 + d, y1 + d, x1 + 2 * d, y1, c);
        break;
    }
}

/* the gtk+ choice arrow: two small triangles, up and down, in the box x, y, w, h */
static inline void gtk_choice_arrow(gtk_rect_f r, void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    int x1 = x + (w - 6) / 2, y1 = y + h / 2;
    gtk_tri(r, ctx, x1, y1 - 2, x1 + 3, y1 - 5, x1 + 6, y1 - 2, c);
    gtk_tri(r, ctx, x1, y1 + 2, x1 + 3, y1 + 5, x1 + 6, y1 + 2, c);
}

/* the divider Fl_Choice draws left of its arrow: fl_darker, fl_lighter beside it */
static inline void gtk_divider(gtk_rect_f r, void *ctx, int x, int y1, int y2, struct theme_rgba face)
{
    gtk_v(r, ctx, x, y1, y2, gtk_avg(0, face, 330));
    gtk_v(r, ctx, x + 1, y1, y2, gtk_avg(1, face, 330));
}

#endif
