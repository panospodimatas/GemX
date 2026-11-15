/* OpenTOS -- the TOS4 theme's box style (theme metric box-style = 2, D100): Atari's TOS 4 for everything, as the
 * "Atari TOS 4 GEM Theme" (TOS-X4, GPL-2: its gtk-3.0 gtk.css, its GTK and XFWM pictures) draws it -- buttons,
 * check boxes and radios, fields, popups, tabs, progress bars and sliders, list headers, scroll bars and their
 * arrows, window frames and their gadgets (window-style 2).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Only the look is taken, as pixel rules rewritten here; no file of the theme is part of OpenTOS.  The rules, read
 * from TOS-X4's pictures (gtk-2.0/Buttons, assets, scrollbar; xfwm4) and its gtk.css:
 *
 *   a button     an outline in black (the caller's: GEM's frame), then one pixel of white along the top and the
 *                left, one of the shade (#616161) along the bottom and the right, the face (#cfcfcf) inside; the
 *                top right and bottom left corners of that ring the face; pressed: the face the shade, the
 *                bottom and right edges the face, no white
 *   a check box  white inside a one-pixel frame of #202020; checked: a bold tick; mixed: a short bar two
 *                pixels high across its middle
 *   a radio      the same, round; a black dot when chosen, the bar when mixed
 *   a field      an entry, a list: white in a one-pixel frame of #202020; a group's frame one line of #828282
 *   a popup      a combo box: white in a black frame, its right and bottom edges two pixels, a small solid
 *                triangle at its right
 *   a spin       its buttons a minus and a plus
 *   a tab        a frame of #101010; not chosen #9e9e9e, chosen the face (shade 1.05) open into its page; the
 *                page a frame of #101010 and the button's ring
 *   a trough     a progress bar's: #b3b3b3 in a frame of #303030, the progress #101010; a slider's thin,
 *                #a1a1a1, its part up to the knob #10bb10, in a frame of #0b0b0b; the knob a small square
 *                button (14 pixels)
 *   a header     a list's column: the face, a line of #808080 at its right and its bottom, its title 6 pixels in
 *   a scroll bar a trough of the shade in a frame of #202020; the knob and the arrow boxes buttons framed in
 *                #202020; an arrow drawn hollow, as GEM drew it (a head and a shaft in outline); pressed: the
 *                box #3d3d3d, the arrow in the face
 */
#ifndef TOSBOX_H
#define TOSBOX_H

#include "boxdraw.h"

#define TOS_SHADE   ((struct theme_rgba){ 0x61, 0x61, 0x61, 255 })
#define TOS_FACE    ((struct theme_rgba){ 0xcf, 0xcf, 0xcf, 255 })
#define TOS_LIGHT   ((struct theme_rgba){ 0xff, 0xff, 0xff, 255 })
#define TOS_BLACK   ((struct theme_rgba){ 0x00, 0x00, 0x00, 255 })
#define TOS_BAR     ((struct theme_rgba){ 0x20, 0x20, 0x20, 255 })     /* a scroll bar's frames */
#define TOS_PRESSED ((struct theme_rgba){ 0x3d, 0x3d, 0x3d, 255 })     /* a pressed arrow box */
#define TOS_BORDERS ((struct theme_rgba){ 0x82, 0x82, 0x82, 255 })     /* a group's frame */
#define TOS_TAB     ((struct theme_rgba){ 0x9e, 0x9e, 0x9e, 255 })     /* a tab not chosen */
#define TOS_TAB_ON  ((struct theme_rgba){ 0xd9, 0xd9, 0xd9, 255 })     /* the chosen one: shade(face, 1.05) */
#define TOS_INK     ((struct theme_rgba){ 0x10, 0x10, 0x10, 255 })     /* tabs' frames, the progress */
#define TOS_TROUGH  ((struct theme_rgba){ 0xb3, 0xb3, 0xb3, 255 })     /* a progress bar's, a slider's */
#define TOS_TROUGH_FRAME ((struct theme_rgba){ 0x30, 0x30, 0x30, 255 })
#define TOS_HIGHLIGHT ((struct theme_rgba){ 0x10, 0xbb, 0x10, 255 })   /* a slider's part up to its knob */
#define TOS_HEADER_LINE ((struct theme_rgba){ 0x80, 0x80, 0x80, 255 })

/* a one-pixel rectangle's outline */
static inline void tos_frame(box_rect_f r, void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    if (w < 1 || h < 1)
        return;
    box_h(r, ctx, x, x + w - 1, y, c);
    box_h(r, ctx, x, x + w - 1, y + h - 1, c);
    box_v(r, ctx, x, y, y + h - 1, c);
    box_v(r, ctx, x + w - 1, y, y + h - 1, c);
}

/* the button's ring and face inside x, y, w, h (the outline is the caller's); fill: the face too */
static inline void tos_bevel(box_rect_f r, void *ctx, int x, int y, int w, int h, int pressed, struct theme_rgba face,
                             int fill)
{
    if (w < 2 || h < 2)
        return;
    if (!pressed) {
        if (fill)
            r(ctx, x, y, w, h, face);
        box_h(r, ctx, x, x + w - 2, y, TOS_LIGHT);
        box_v(r, ctx, x, y, y + h - 2, TOS_LIGHT);
        box_h(r, ctx, x + 1, x + w - 1, y + h - 1, TOS_SHADE);
        box_v(r, ctx, x + w - 1, y + 1, y + h - 1, TOS_SHADE);
        r(ctx, x + w - 1, y, 1, 1, face);
        r(ctx, x, y + h - 1, 1, 1, face);
    } else {
        if (fill)
            r(ctx, x, y, w, h, TOS_SHADE);
        box_h(r, ctx, x, x + w - 1, y + h - 1, face);
        box_v(r, ctx, x + w - 1, y, y + h - 1, face);
    }
}

/* a whole button: an outline of n pixels in c, the ring and the face inside */
static inline void tos_button(box_rect_f r, void *ctx, int x, int y, int w, int h, int pressed, struct theme_rgba face,
                              int n, struct theme_rgba outline)
{
    for (int k = 0; k < n && w > 2 * k && h > 2 * k; k++)
        tos_frame(r, ctx, x + k, y + k, w - 2 * k, h - 2 * k, outline);
    tos_bevel(r, ctx, x + n, y + n, w - 2 * n, h - 2 * n, pressed, face, 1);
}

/* a check box of side d at x, y: state 0 off, 1 on (the X), 2 mixed (the bar); enabled 0: grey marks */
static inline void tos_check(box_rect_f r, void *ctx, int x, int y, int d, int state, int enabled)
{
    struct theme_rgba ink = enabled ? TOS_BLACK : TOS_SHADE;
    r(ctx, x, y, d, d, TOS_LIGHT);
    tos_frame(r, ctx, x, y, d, d, enabled ? TOS_BAR : TOS_SHADE);
    if (state == 1) {                            /* TOS-X4's tick: down from the left third, up to the top right */
        int ax = x + 3, ay = y + d / 2 - 1, bx = x + d / 2 - 2, by = y + d - 5, cx = x + d - 4, cy = y + 3;
        for (int k = 0; k <= bx - ax; k++)
            r(ctx, ax + k, ay + k * (by - ay) / (bx - ax ? bx - ax : 1), 2, 3, ink);
        for (int k = 0; k <= cx - bx; k++)
            r(ctx, bx + k, by - k * (by - cy) / (cx - bx ? cx - bx : 1), 2, 3, ink);
    } else if (state == 2) {                     /* mixed: a short bar, its ends rounded */
        r(ctx, x + 4, y + d / 2 - 1, d - 8, 2, ink);
        r(ctx, x + 3, y + d / 2 - 1, 1, 2, enabled ? TOS_SHADE : TOS_TROUGH);
        r(ctx, x + d - 4, y + d / 2 - 1, 1, 2, enabled ? TOS_SHADE : TOS_TROUGH);
    }
}

/* a small solid triangle pointing down (a combo box's, a popup's), 7 by 4, centred in x, y, w, h */
static inline void tos_triangle(box_rect_f r, void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    int ox = x + (w - 7) / 2, oy = y + (h - 4) / 2;
    for (int k = 0; k < 4; k++)
        r(ctx, ox + k, oy + k, 7 - 2 * k, 1, c);
}

/* a spin button's sign, centred in x, y, w, h: a minus, or a plus (9 across, 2 thick) */
static inline void tos_sign(box_rect_f r, void *ctx, int x, int y, int w, int h, int plus, struct theme_rgba c)
{
    int cx = x + w / 2, cy = y + h / 2;
    r(ctx, cx - 4, cy - 1, 9, 2, c);
    if (plus)
        r(ctx, cx - 1, cy - 4, 2, 9, c);
}

/* GEM's hollow arrow, as TOS-X4 draws it (gtk-3.0/assets/go-up-gem.png): 8 by 10, pointing up; a smaller one
 * (5 by 6) for a box under 12 pixels */
static const char *const tos_arrow_big[10] = {
    "...##...",
    "..####..",
    ".##..##.",
    "##....##",
    "#......#",
    "###..###",
    "..#..#..",
    "..#..#..",
    "..#..#..",
    "..####..",
};
static const char *const tos_arrow_small[6] = {
    "..#..",
    ".#.#.",
    "#...#",
    "##.##",
    ".#.#.",
    ".###.",
};

/* GEM's hollow arrow, centred in the box x, y, w, h: o 0 up, 1 down, 2 left, 3 right */
static inline void tos_arrow(box_rect_f r, void *ctx, int x, int y, int w, int h, int o, struct theme_rgba c)
{
    int horiz = o >= 2;
    int room_along = horiz ? w : h, room_across = horiz ? h : w;
    int big = room_along >= 12 && room_across >= 10;
    const char *const *bm = big ? tos_arrow_big : tos_arrow_small;
    int bw = big ? 8 : 5, bh = big ? 10 : 6;                 /* across, along: as drawn pointing up */
    int ox = x + ((horiz ? bh : bw) < w ? (w - (horiz ? bh : bw)) / 2 : 0);
    int oy = y + ((horiz ? bw : bh) < h ? (h - (horiz ? bw : bh)) / 2 : 0);
    for (int row = 0; row < bh; row++)
        for (int col = 0; col < bw; col++) {
            if (bm[row][col] != '#')
                continue;
            int px, py;
            switch (o) {
            case 0: px = col, py = row; break;                       /* up */
            case 1: px = col, py = bh - 1 - row; break;              /* down */
            case 2: px = row, py = col; break;                       /* left */
            default: px = bh - 1 - row, py = col; break;             /* right */
            }
            r(ctx, ox + px, oy + py, 1, 1, c);
        }
}

/* a scroll bar's trough: the shade in a frame of #202020 */
static inline void tos_trough(box_rect_f r, void *ctx, int x, int y, int w, int h)
{
    r(ctx, x, y, w, h, TOS_SHADE);
    tos_frame(r, ctx, x, y, w, h, TOS_BAR);
}

/* an arrow box or a knob of a scroll bar: a button framed in #202020; pressed: #3d3d3d, its arrow in the face */
static inline void tos_bar_box(box_rect_f r, void *ctx, int x, int y, int w, int h, int pressed, int arrow)
{
    if (pressed) {
        r(ctx, x, y, w, h, TOS_PRESSED);
        tos_frame(r, ctx, x, y, w, h, TOS_BAR);
    } else {
        tos_button(r, ctx, x, y, w, h, 0, TOS_FACE, 1, TOS_BAR);
    }
    if (arrow >= 0)
        tos_arrow(r, ctx, x + 1, y + 1, w - 2, h - 2, arrow, pressed ? TOS_FACE : TOS_BAR);
}

/* ---- the rest, from TOS-X4's gtk.css ---- */

/* a field (an entry, a list): a frame of #202020 (its white the caller's) */
static inline void tos_field(box_rect_f r, void *ctx, int x, int y, int w, int h)
{
    tos_frame(r, ctx, x, y, w, h, TOS_BAR);
}

/* a raised panel (a notebook's page): a frame of #101010, the button's ring inside it */
static inline void tos_raised(box_rect_f r, void *ctx, int x, int y, int w, int h)
{
    if (w < 4 || h < 4)
        return;
    tos_frame(r, ctx, x, y, w, h, TOS_INK);
    tos_bevel(r, ctx, x + 1, y + 1, w - 2, h - 2, 0, TOS_FACE, 0);
}

/* a progress bar (a slider's trough too, from = to): #b3b3b3 in a frame of #303030, the columns (rows) from..to
 * of it #101010 */
static inline void tos_progress(box_rect_f r, void *ctx, int x, int y, int w, int h, int from, int to, int vertical)
{
    r(ctx, x, y, w, h, TOS_TROUGH);
    tos_frame(r, ctx, x, y, w, h, TOS_TROUGH_FRAME);
    if (to <= from)
        return;
    if (vertical)
        r(ctx, x + 1, y + h - 1 - to, w - 2, to - from, TOS_INK);
    else
        r(ctx, x + 1 + from, y + 1, to - from, h - 2, TOS_INK);
}

/* a slider's part up to its knob: #10bb10 in a frame of #0b0b0b */
static inline void tos_highlight(box_rect_f r, void *ctx, int x, int y, int w, int h)
{
    if (w < 1 || h < 1)
        return;
    r(ctx, x, y, w, h, TOS_HIGHLIGHT);
    tos_frame(r, ctx, x, y, w, h, (struct theme_rgba){ 0x0b, 0x0b, 0x0b, 255 });
}

/* a radio button: white in a ring of #202020, of diameter d at x, y; state 1: a black dot, 2 (mixed): a bar */
static inline void tos_radio(box_rect_f r, void *ctx, int x, int y, int d, int state, int enabled)
{
    int on = state == 1;
    int c2 = d - 1;                              /* twice the centre, so odd and even sizes are both round */
    for (int py = 0; py < d; py++)
        for (int px = 0; px < d; px++) {
            int dx = 2 * px - c2, dy = 2 * py - c2, q = dx * dx + dy * dy;
            int outer = d * d, inner = (d - 2) * (d - 2);
            if (q > outer)
                continue;
            struct theme_rgba c = q > inner ? (enabled ? TOS_BAR : TOS_SHADE) : TOS_LIGHT;
            if (on && q <= (d / 3) * (d / 3) * 4)
                c = enabled ? TOS_BLACK : TOS_SHADE;
            r(ctx, x + px, y + py, 1, 1, c);
        }
    if (state == 2)
        r(ctx, x + 3, y + d / 2 - 1, d - 6, 2, enabled ? TOS_BLACK : TOS_SHADE);
}

/* a popup's button (a combo box's): white in a black frame, its right and bottom edges two pixels, a small solid
 * triangle at its right in a box aw wide; disabled: the face in the shade's frame */
static inline void tos_popup(box_rect_f r, void *ctx, int x, int y, int w, int h, int aw, int pressed, int enabled)
{
    if (w < 6 || h < 6)
        return;
    struct theme_rgba line = enabled ? TOS_BLACK : TOS_HEADER_LINE;
    r(ctx, x, y, w, h, !enabled ? (struct theme_rgba){ 0xdc, 0xdc, 0xdc, 255 } : pressed ? TOS_FACE : TOS_LIGHT);
    tos_frame(r, ctx, x, y, w, h, line);
    if (enabled) {
        box_v(r, ctx, x + w - 2, y + 1, y + h - 2, line);
        box_h(r, ctx, x + 1, x + w - 2, y + h - 2, line);
    }
    if (aw > 0)
        tos_triangle(r, ctx, x + w - aw, y, aw - 2, h - 1, enabled ? TOS_BLACK : TOS_HEADER_LINE);
}

/* a slider: its thin trough (6 high) across x, y, w, h -- #10bb10 to the knob's centre c, #a1a1a1 beyond, framed
 * in #0b0b0b -- and its knob, a 14-pixel square button centred on c (vertical: the same, turned) */
static inline void tos_slider(box_rect_f r, void *ctx, int x, int y, int w, int h, int c, int vertical, int enabled)
{
    struct theme_rgba frame = { 0x0b, 0x0b, 0x0b, 255 }, rest = { 0xa1, 0xa1, 0xa1, 255 };
    struct theme_rgba fill = enabled ? TOS_HIGHLIGHT : (struct theme_rgba){ 0x80, 0x80, 0x80, 255 };
    int k = 14;
    if (!vertical) {
        int ty = y + h / 2 - 3;
        r(ctx, x, ty, w, 6, rest);
        if (c > x)
            r(ctx, x, ty, c - x, 6, fill);
        tos_frame(r, ctx, x, ty, w, 6, frame);
        tos_button(r, ctx, c - k / 2, y + h / 2 - k / 2, k, k, 0, TOS_FACE, 1, TOS_BAR);
    } else {
        int tx = x + w / 2 - 3;
        r(ctx, tx, y, 6, h, rest);
        if (c < y + h)
            r(ctx, tx, c, 6, y + h - c, fill);
        tos_frame(r, ctx, tx, y, 6, h, frame);
        tos_button(r, ctx, x + w / 2 - k / 2, c - k / 2, k, k, 0, TOS_FACE, 1, TOS_BAR);
    }
}

/* a tab: a frame of #101010 open at its bottom; chosen the face (shade 1.05), else #9e9e9e */
static inline void tos_tab(box_rect_f r, void *ctx, int x, int y, int w, int h, int chosen)
{
    if (w < 3 || h < 2)
        return;
    r(ctx, x, y, w, h, chosen ? TOS_TAB_ON : TOS_TAB);
    box_h(r, ctx, x, x + w - 1, y, TOS_INK);
    box_v(r, ctx, x, y, y + h - 1, TOS_INK);
    box_v(r, ctx, x + w - 1, y, y + h - 1, TOS_INK);
    if (!chosen)
        box_h(r, ctx, x, x + w - 1, y + h - 1, TOS_INK);
}

/* a list's column header: the face, a line of #808080 at its right and its bottom */
static inline void tos_header(box_rect_f r, void *ctx, int x, int y, int w, int h)
{
    if (w < 1 || h < 1)
        return;
    r(ctx, x, y, w, h, TOS_LIGHT);              /* TOS-X4's header: the list's white, its lines #808080 */
    box_v(r, ctx, x + w - 1, y, y + h - 1, TOS_HEADER_LINE);
    box_h(r, ctx, x, x + w - 1, y + h - 1, TOS_HEADER_LINE);
}

#endif
