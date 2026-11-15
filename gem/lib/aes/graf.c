/* OpenTOS -- AES.SLB's graf_* that follow the mouse or draw boxes moving,
 * in the program (G5f, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The ones that follow the mouse -- graf_rubberbox, graf_dragbox,
 * graf_watchbox (and MagiC's graf_wwatchbox), graf_slidebox -- take the
 * mouse (wind_update's BEG_MCTRL: every press GEM.PRG's screen manager
 * would have taken is this program's) and the screen (BEG_UPDATE), and
 * wait for the mouse to leave the pixel it is on or the button to be let
 * go -- evnt_multi's MU_M1 and MU_BUTTON, GEM's way, never polling.  An
 * outline is drawn in XOR on the AES's workstation, so drawing it again
 * takes it away.  graf_growbox, graf_shrinkbox and graf_movebox draw a
 * box's outline from one place to another in eight steps.
 */
#include <stdlib.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"

#define STEPS           8

static void xor_box(short x, short y, short w, short h)
{
    if (w <= 0 || h <= 0)
        return;
    short vh = aes_screen_handle();
    short p[10] = { x, y, (short)(x + w - 1), y, (short)(x + w - 1), (short)(y + h - 1), x, (short)(y + h - 1),
                    x, y };
    vswr_mode(vh, MD_XOR);
    vsl_color(vh, BLACK);
    vsl_type(vh, 1);
    vsl_width(vh, 1);
    v_hide_c(vh);
    v_pline(vh, 5, p);
    v_show_c(vh, 1);
    vswr_mode(vh, MD_REPLACE);
}

static void take(void)
{
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
}

static void give(void)
{
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
}

/* the mouse's next move off (x, y), or the button let go: 1 still held */
static int follow(short *x, short *y)
{
    short m[8], b, ks, key, clicks;
    short which = evnt_multi(MU_BUTTON | MU_M1, 1, 1, 0, 1, *x, *y, 1, 1, 0, 0, 0, 0, 0, m, 0, x, y, &b, &ks, &key,
                             &clicks);
    return !(which & MU_BUTTON) && (b & 1);
}

/* ---- the boxes that move ---------------------------------------------------------- */

static void animate(short x0, short y0, short w0, short h0, short x1, short y1, short w1, short h1)
{
    for (int k = 1; k <= STEPS; k++) {
        short x = (short)(x0 + (x1 - x0) * k / STEPS), y = (short)(y0 + (y1 - y0) * k / STEPS);
        short w = (short)(w0 + (w1 - w0) * k / STEPS), h = (short)(h0 + (h1 - h0) * k / STEPS);
        xor_box(x, y, w, h);
        evnt_timer(10);
        xor_box(x, y, w, h);
    }
}

short aes_graf_movebox(short w, short h, short sx, short sy, short dx, short dy)
{
    animate(sx, sy, w, h, dx, dy, w, h);
    return 1;
}

short aes_graf_growbox(short sx, short sy, short sw, short sh, short fx, short fy, short fw, short fh)
{
    animate(sx, sy, sw, sh, fx, fy, fw, fh);
    return 1;
}

short aes_graf_shrinkbox(short fx, short fy, short fw, short fh, short sx, short sy, short sw, short sh)
{
    animate(sx, sy, sw, sh, fx, fy, fw, fh);
    return 1;
}

/* ---- the ones that follow the mouse ------------------------------------------------- */

/* an outline from (x, y) to the mouse, at least minw by minh, until let go */
short aes_graf_rubberbox(short x, short y, short minw, short minh, short *lw, short *lh)
{
    short mx, my, b, ks;
    take();
    graf_mkstate(&mx, &my, &b, &ks);
    short w = (short)(mx - x + 1 < minw ? minw : mx - x + 1), h = (short)(my - y + 1 < minh ? minh : my - y + 1);
    xor_box(x, y, w, h);
    while (b & 1) {
        int held = follow(&mx, &my);
        short nw = (short)(mx - x + 1 < minw ? minw : mx - x + 1), nh = (short)(my - y + 1 < minh ? minh : my - y + 1);
        if (nw != w || nh != h) {
            xor_box(x, y, w, h);
            w = nw, h = nh;
            xor_box(x, y, w, h);
        }
        if (!held)
            break;
    }
    xor_box(x, y, w, h);
    give();
    *lw = w, *lh = h;
    return 1;
}

/* a w by h outline at (sx, sy) moved with the mouse inside (bx, by, bw, bh) */
short aes_graf_dragbox(short w, short h, short sx, short sy, short bx, short by, short bw, short bh, short *fx,
                       short *fy)
{
    short mx, my, b, ks;
    take();
    graf_mkstate(&mx, &my, &b, &ks);
    short ox = (short)(mx - sx), oy = (short)(my - sy), x = sx, y = sy;
    xor_box(x, y, w, h);
    while (b & 1) {
        int held = follow(&mx, &my);
        short nx = (short)(mx - ox), ny = (short)(my - oy);
        if (nx < bx)
            nx = bx;
        if (ny < by)
            ny = by;
        if (nx + w > bx + bw)
            nx = (short)(bx + bw - w);
        if (ny + h > by + bh)
            ny = (short)(by + bh - h);
        if (nx != x || ny != y) {
            xor_box(x, y, w, h);
            x = nx, y = ny;
            xor_box(x, y, w, h);
        }
        if (!held)
            break;
    }
    xor_box(x, y, w, h);
    give();
    *fx = x, *fy = y;
    return 1;
}

/* while the button is held: obj in instate while the mouse is on it,
 * outstate off it; 1 if let go on it */
static short watch(OBJECT *t, short obj, short instate, short outstate, short whandle)
{
    short mx, my, b, ks, x, y;
    GRECT r;
    take();
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    graf_mkstate(&mx, &my, &b, &ks);
    int in = -1;
    for (;;) {
        int now = mx >= x && my >= y && mx < x + r.g_w && my < y + r.g_h;
        if (now != in) {
            in = now;
            aes_objc_window(whandle);
            aes_objc_change(t, obj, x, y, r.g_w, r.g_h, in ? instate : outstate, 1);
            aes_objc_window(0);
        }
        if (!(b & 1))
            break;
        /* let go: once more round, for where it was let go -- a move back
         * onto obj and the release can come in one answer (a loaded guest
         * asks late), and the move must not be lost */
        if (follow(&mx, &my))
            graf_mkstate(&mx, &my, &b, &ks);
        else
            b = 0;
    }
    give();
    return (short)in;
}

short aes_graf_watchbox(OBJECT *t, short obj, short instate, short outstate)
{
    return watch(t, obj, instate, outstate, 0);
}

short aes_graf_wwatchbox(OBJECT *t, short obj, short instate, short outstate, short whandle)
{
    return watch(t, obj, instate, outstate, whandle);
}

/* obj dragged in its parent along one way (vertical 1): its place, 0-1000 */
short aes_graf_slidebox(OBJECT *t, short parent, short obj, short vertical)
{
    short px, py, ox, oy, fx, fy;
    GRECT pr, orr;
    aes_objc_offset(t, parent, &px, &py);
    aes_objc_offset(t, obj, &ox, &oy);
    ob_rect(t, parent, &pr);
    ob_rect(t, obj, &orr);
    if (vertical)
        aes_graf_dragbox(orr.g_w, orr.g_h, ox, oy, ox, py, orr.g_w, pr.g_h, &fx, &fy);
    else
        aes_graf_dragbox(orr.g_w, orr.g_h, ox, oy, px, oy, pr.g_w, orr.g_h, &fx, &fy);
    int room = vertical ? pr.g_h - orr.g_h : pr.g_w - orr.g_w;
    int at = vertical ? fy - py : fx - px;
    return (short)(room > 0 ? at * 1000 / room : 0);
}
