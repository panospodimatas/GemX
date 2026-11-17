/* OpenTOS -- NAPPAES.SLB: scroll bars of a control (design.md D84).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What NAppGUI's scrolled panels and views show where they are not the
 * window's own sliders: a bar with an arrow at each end, a track and a
 * knob in it, as long in the track as the page is in the range.  Its
 * geometry (the arrows', track's and knob's places, for the hit tests) and
 * its drawing, in the theme: in a 3D theme (the gem and Classic) the
 * arrows' boxes raised and, pressed, sunken, the track the theme's trough,
 * the knob raised; in a flat one (FlatLaf, Adwaita) a trough with small
 * arrows at its ends and a rounded knob.
 */
#include <aes.h>
#include <vdi.h>
#include "nappaes_int.h"

#define MIN_KNOB        12

/* the parts of a bar of w by h: [0] the first arrow, [1] the track, [2] the knob, [3] the last arrow;
 * each as its start and length along the bar.  pos is the knob's place in the range, 0 to max - page. */
void nae_scrollbar_parts(short w, short h, int vertical, uint32_t pos, uint32_t max, uint32_t page, short parts[4][2])
{
    int32_t len = vertical ? h : w, thick = vertical ? w : h;
    int32_t box = thick > len / 2 ? len / 2 : thick;
    if (box < 0)
        box = 0;
    int32_t tlen = len - 2 * box, klen = tlen, kpos = 0;
    if (tlen < 0)
        tlen = klen = 0;
    if (max > page && max > 0 && tlen > 0) {
        uint32_t range = max - page, p = pos < range ? pos : range;
        klen = (int32_t)(((uint64_t)tlen * page) / max);
        if (klen < MIN_KNOB)
            klen = MIN_KNOB;
        if (klen > tlen)
            klen = tlen;
        kpos = (int32_t)(((uint64_t)(tlen - klen) * p) / range);
    }
    parts[0][0] = 0, parts[0][1] = (short)box;
    parts[1][0] = (short)box, parts[1][1] = (short)tlen;
    parts[2][0] = (short)(box + kpos), parts[2][1] = (short)klen;
    parts[3][0] = (short)(len - box), parts[3][1] = (short)box;
}

/* an arrow in the box x, y, w, h: 0 up, 1 down, 2 left, 3 right */
static void arrow(short x, short y, short w, short h, int dir, short pen)
{
    short n = (short)((w < h ? w : h) / 4);
    short cx = (short)(x + w / 2), cy = (short)(y + h / 2);
    for (short i = 0; i < n; i++) {
        short k = (short)(dir == 1 || dir == 3 ? n - 1 - i : i);        /* the i-th line from the tip: 2k + 1 pixels */
        if (dir <= 1)
            bar((short)(cx - k), (short)(cy - n / 2 + i), (short)(2 * k + 1), 1, pen);
        else
            bar((short)(cx - n / 2 + i), (short)(cy - k), 1, (short)(2 * k + 1), pen);
    }
}

/* the bar drawn at x, y, w by h, clipped to clip (x1, y1, x2, y2): pressed 1 the first arrow's, 2 the last's */
void nae_scrollbar_draw(short x, short y, short w, short h, int vertical, uint32_t pos, uint32_t max, uint32_t page,
                        int pressed, const short *clip)
{
    look_open();
    if (clip)
        vs_clip(nae_vh, 1, (short *)clip);
    short parts[4][2];
    nae_scrollbar_parts(w, h, vertical, pos, max, page, parts);
    short ink = nae_pen_ink();
    short bx[4], by[4], bw[4], bh[4];
    for (int k = 0; k < 4; k++) {
        bx[k] = vertical ? x : (short)(x + parts[k][0]);
        by[k] = vertical ? (short)(y + parts[k][0]) : y;
        bw[k] = vertical ? w : parts[k][1];
        bh[k] = vertical ? parts[k][1] : h;
    }
    int has_knob = max > page && parts[2][1] > 0;
    if (nae_flat()) {
        bar(x, y, w, h, LOOK_PEN(TC_SCROLL_TROUGH));
        if (has_knob) {
            if (vertical)
                rbar((short)(bx[2] + 3), (short)(by[2] + 1), (short)(bw[2] - 6), (short)(bh[2] - 2), 4, LOOK_PEN(TC_SCROLL_THUMB));
            else
                rbar((short)(bx[2] + 1), (short)(by[2] + 3), (short)(bw[2] - 2), (short)(bh[2] - 6), 4, LOOK_PEN(TC_SCROLL_THUMB));
        }
        short line = LOOK_PEN(TC_SCROLL_LINE);
        arrow(bx[0], by[0], bw[0], bh[0], vertical ? 0 : 2, pressed == 1 ? ink : line);
        arrow(bx[3], by[3], bw[3], bh[3], vertical ? 1 : 3, pressed == 2 ? ink : line);
    } else if (nae_tos()) {                     /* TOS-X4's: the dark trough, knob and arrow boxes framed in #202020 */
        nae_tos_trough(x, y, w, h);
        if (has_knob)
            nae_tos_bar_box(bx[2], by[2], bw[2], bh[2], 0, -1);
        for (int k = 0; k < 4; k += 3) {
            if (bw[k] <= 0 || bh[k] <= 0)
                continue;
            nae_tos_bar_box(bx[k], by[k], bw[k], bh[k], pressed == (k ? 2 : 1), vertical ? (k ? 1 : 0) : (k ? 3 : 2));
        }
    } else if (nae_gtk()) {
        bar(x, y, w, h, LOOK_PEN(TC_SCROLL_TROUGH));
        if (has_knob) {
            nae_gtk_boxf(bx[2], by[2], bw[2], bh[2], 0, TC_BUTTON);
            nae_gtk_grippers(bx[2], by[2], bw[2], bh[2]);
        }
        for (int k = 0; k < 4; k += 3) {
            if (bw[k] <= 0 || bh[k] <= 0)
                continue;
            nae_gtk_boxf(bx[k], by[k], bw[k], bh[k], pressed == (k ? 2 : 1), TC_BUTTON);
            nae_gtk_arrow(bx[k], by[k], bw[k], bh[k], vertical ? (k ? 1 : 0) : (k ? 3 : 2), 1);
        }
    } else {
        bar(bx[1], by[1], bw[1], bh[1], LOOK_PEN(TC_SCROLL_TROUGH));
        if (has_knob) {
            bar(bx[2], by[2], bw[2], bh[2], background());
            edge3d(bx[2], by[2], bw[2], bh[2], 0);
            nae_gtk_grippers(bx[2], by[2], bw[2], bh[2]);
        }
        for (int k = 0; k < 4; k += 3) {
            int down = pressed == (k ? 2 : 1);
            if (bw[k] <= 0 || bh[k] <= 0)
                continue;
            bar(bx[k], by[k], bw[k], bh[k], background());
            edge3d(bx[k], by[k], bw[k], bh[k], down);
            arrow(bx[k], by[k], bw[k], bh[k], vertical ? (k ? 1 : 0) : (k ? 3 : 2), ink);
        }
    }
    if (clip)
        vs_clip(nae_vh, 0, (short *)clip);
}

/* A field's frame (an edit box's, a text view's, a bordered view's), one pixel, just inside x, y, w, h: in a
 * 3D theme sunken (the theme's shade above and left, its light below and right), the ink round it when it has
 * the focus; in a flat one the theme's line, the accent when focused; disabled, the dimmed one. */
void nae_field_frame(short x, short y, short w, short h, int focused, int enabled, const short *clip)
{
    look_open();
    if (clip)
        vs_clip(nae_vh, 1, (short *)clip);
    if (nae_flat()) {
        short line = !enabled ? nae_pen_dim() : focused ? LOOK_PEN(TC_ACCENT) : LOOK_PEN(TC_BUTTON_FRAME);
        bar(x, y, w, 1, line);
        bar(x, (short)(y + h - 1), w, 1, line);
        bar(x, y, 1, h, line);
        bar((short)(x + w - 1), y, 1, h, line);
    } else if (nae_tos()) {                     /* TOS-X4's entry: a frame of #202020 */
        nae_tos_sunken(x, y, w, h);
    } else if (focused && enabled) {
        short ink = nae_pen_ink();
        bar(x, y, w, 1, ink);
        bar(x, (short)(y + h - 1), w, 1, ink);
        bar(x, y, 1, h, ink);
        bar((short)(x + w - 1), y, 1, h, ink);
    } else {
        edge3d_on(x, y, w, h, 1, TC_WINDOW);
    }
    if (clip)
        vs_clip(nae_vh, 0, (short *)clip);
}

/* A group box's frame (a panel's titled frame), one pixel just inside x, y, w, h: etched in a 3D theme (the
 * shade, the light just inside it), the theme's line in a flat one. */
void nae_group_frame(short x, short y, short w, short h, const short *clip)
{
    look_open();
    if (clip)
        vs_clip(nae_vh, 1, (short *)clip);
    if (nae_flat()) {
        short line = LOOK_PEN(TC_MENU_SEPARATOR);
        bar(x, y, w, 1, line);
        bar(x, (short)(y + h - 1), w, 1, line);
        bar(x, y, 1, h, line);
        bar((short)(x + w - 1), y, 1, h, line);
    } else if (nae_tos()) {                     /* TOS-X4's frame: one line of #828282 */
        nae_tos_group(x, y, w, h);
    } else {
        edge3d(x, y, w, h, 1);
        edge3d((short)(x + 1), (short)(y + 1), (short)(w - 2), (short)(h - 2), 0);
    }
    if (clip)
        vs_clip(nae_vh, 0, (short *)clip);
}

/* A separator line across x, y, w, h (its short side one or two pixels): in a 3D theme the shade with the
 * light beside it, in a flat one the theme's line. */
void nae_line_draw(short x, short y, short w, short h, int vertical, const short *clip)
{
    look_open();
    if (clip)
        vs_clip(nae_vh, 1, (short *)clip);
    if (nae_flat()) {
        short line = LOOK_PEN(TC_MENU_SEPARATOR);
        if (vertical)
            bar((short)(x + (w - 1) / 2), y, 1, h, line);
        else
            bar(x, (short)(y + (h - 1) / 2), w, 1, line);
    } else if (vertical) {
        short mx = (short)(x + (w - 2) / 2);
        bar(mx, y, 1, h, LOOK_PEN(TC_DARK));
        bar((short)(mx + 1), y, 1, h, LOOK_PEN(TC_LIGHT));
    } else {
        short my = (short)(y + (h - 2) / 2);
        bar(x, my, w, 1, LOOK_PEN(TC_DARK));
        bar(x, (short)(my + 1), w, 1, LOOK_PEN(TC_LIGHT));
    }
    if (clip)
        vs_clip(nae_vh, 0, (short *)clip);
}
