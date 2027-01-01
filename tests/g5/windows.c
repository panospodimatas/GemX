/* GemX -- G5e's test: windows and the screen manager (WINDOWS.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it and WINB.PRG (GEMVDI /X
 * WINDOWS.PRG WINB.PRG).  The gate's QMP script clicks, drags and types
 * when it asks ("G5E: ..."), the mouse put where it must by appl_tplay
 * first, each click asked for once the last one's release was taken.
 * wind_calc; the desktop; windows made, opened, their frames on DISPLAY$,
 * their redraw messages, a rectangle list round a window above;
 * wind_find; topping; the screen manager's messages for a click on a
 * window under, a closer, a fuller, an arrow, a track, a drag of the
 * title bar; wind_set's place and sliders; the desktop drawn again where
 * a window was; the keys the top window's owner's; objc_wdraw clipped by
 * a window above; wind_update's lock between two programs; wind_new;
 * the mouse's wheel (GemX): over a window with arrows WM_ARROWED, three
 * lines a notch; asked for with WF_WHEEL, WM_WHEEL; off again, the AES's
 * way back; a status bar in the frame (WF_STATUSBAR): the sliders over it,
 * the sizer in it, its rows the program's.
 * Each check prints "G5E ok: ..." or "G5E FAIL: ...".
 */
#include "g5screen.h"     /* the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>

static int failed;
static short me, winb = -1;

static void check(int ok, const char *what)
{
    printf("G5E %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;
static int sw, sh;

static uint32_t px(int x, int y)
{
    return g5px(x, y);
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

/* the button let go: the click before taken whole (AESTRACE says so), so
 * that the gate's next press, sent when asked, is one of its own */
static void released(void)
{
    short x, y, b, ks;
    evnt_button(1, 1, 0, &x, &y, &b, &ks);
}

static short ws;                            /* its workstation, for its windows' work areas */

/* WM_REDRAW, as a GEM program answers it: the window's work area painted
 * white where the rectangle to redraw meets its rectangle list */
static void redraw(const short m[8])
{
    GRECT want = { m[4], m[5], m[6], m[7] }, r;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    vsf_color(ws, WHITE);
    vsf_interior(ws, FIS_SOLID);
    vsf_perimeter(ws, 0);
    for (wind_get_grect(m[3], WF_FIRSTXYWH, &r); r.g_w && r.g_h; wind_get_grect(m[3], WF_NEXTXYWH, &r)) {
        short x0 = r.g_x > want.g_x ? r.g_x : want.g_x, y0 = r.g_y > want.g_y ? r.g_y : want.g_y;
        short x1 = r.g_x + r.g_w < want.g_x + want.g_w ? r.g_x + r.g_w : want.g_x + want.g_w;
        short y1 = r.g_y + r.g_h < want.g_y + want.g_h ? r.g_y + r.g_h : want.g_y + want.g_h;
        if (x1 > x0 && y1 > y0) {
            short p[4] = { x0, y0, (short)(x1 - 1), (short)(y1 - 1) };
            vr_recfl(ws, p);
        }
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/* a message of this type (and window, if h >= 0), the others passed over
 * (redraws answered); 0 if none comes in ms */
static int wait_msg(short type, short h, short m[8], long ms)
{
    for (long left = ms; left > 0; left -= 100) {
        short mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == WM_REDRAW)
            redraw(m);
        if ((which & MU_MESAG) && m[0] == type && (h < 0 || m[3] == h))
            return 1;
    }
    return 0;
}

static void tell_winb(short what, short x, short y, short w, short h)
{
    short m[8] = { 0x4745, me, 0, what, x, y, w, h };
    appl_write(winb, 16, m);
}

static GRECT rect(short h, short field)
{
    GRECT r;
    wind_get_grect(h, field, &r);
    return r;
}

static long area(GRECT r)
{
    return r.g_w > 0 && r.g_h > 0 ? (long)r.g_w * r.g_h : 0;
}

static GRECT isect(GRECT a, GRECT b);

/* the window's rectangle list: its pixels, 0 if one meets one of the n in no[] */
static long listed(short h, const GRECT *no, int n)
{
    GRECT r;
    long sum = 0;
    int bad = 0;
    for (wind_get_grect(h, WF_FIRSTXYWH, &r); r.g_w && r.g_h; wind_get_grect(h, WF_NEXTXYWH, &r)) {
        sum += area(r);
        for (int k = 0; k < n; k++)
            bad |= area(isect(r, no[k])) != 0;
    }
    return bad ? 0 : sum;
}

/* a press in the window's status bar, which the gate gives when asked: the program's own, 1 if it came */
static int press_here(void)
{
    short m[8], mx, my, mb, ks, key, clicks;
    for (int k = 0; k < 50; k++) {
        short which = evnt_multi(MU_MESAG | MU_BUTTON | MU_TIMER, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == WM_REDRAW)
            redraw(m);
        if (which & MU_BUTTON)
            return 1;
    }
    return 0;
}

static GRECT isect(GRECT a, GRECT b)
{
    short x0 = a.g_x > b.g_x ? a.g_x : b.g_x, y0 = a.g_y > b.g_y ? a.g_y : b.g_y;
    short x1 = a.g_x + a.g_w < b.g_x + b.g_w ? a.g_x + a.g_w : b.g_x + b.g_w;
    short y1 = a.g_y + a.g_h < b.g_y + b.g_h ? a.g_y + a.g_h : b.g_y + b.g_h;
    return (GRECT){ x0, y0, (short)(x1 - x0), (short)(y1 - y0) };
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the releases taken, in the console */
    me = appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    ws = h;
    sw = out[0] + 1, sh = out[1] + 1;
    g5_map(&fb, &pitch);         /* Vsetscreen's, DISPLAY$'s on the bare-metal edition */
    printf("G5E = the screen: pitch %u, %u bits; the VDI's %dx%d\n", pitch, g5_bits, sw, sh);
    for (int k = 0; k < 50 && (winb = appl_find("WINB")) < 0; k++)
        evnt_timer(100);
    graf_mouse(M_OFF, NULL);
    short m[8];

    /* wind_calc, the desktop */
    short bx, by, bw, bh, wx, wy, ww, wh;
    short all = NAME | CLOSER | FULLER | MOVER | INFO | SIZER | UPARROW | DNARROW | VSLIDE | LFARROW |
                RTARROW | HSLIDE;
    wind_calc(WC_BORDER, all, 100, 100, 200, 150, &bx, &by, &bw, &bh);
    wind_calc(WC_WORK, all, bx, by, bw, bh, &wx, &wy, &ww, &wh);
    check(bx == 99 && by == 63 && bw == 220 && bh == 206 && wx == 100 && wy == 100 && ww == 200 && wh == 150,
          "wind_calc: the frame round a work area (title, info, both bars), and back");
    GRECT desk = rect(0, WF_WORKXYWH);
    check(desk.g_x == 0 && desk.g_y == 19 && desk.g_w == sw && desk.g_h == sh - 19,
          "wind_get(0): the desktop under the menu bar");
    uint32_t desk_px = px(420, 280);

    /* two windows */
    short h1 = wind_create(all, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    wind_set_str(h1, WF_NAME, " One ");
    wind_set_str(h1, WF_INFO, "an info line");
    wind_open(h1, 40, 60, 300, 200);
    GRECT w1 = rect(h1, WF_WORKXYWH);
    int got = wait_msg(WM_REDRAW, h1, m, 2000);
    check(h1 > 0 && got && m[4] == w1.g_x && m[5] == w1.g_y && m[6] == w1.g_w && m[7] == w1.g_h,
          "wind_open: WM_REDRAW for its whole work area");
    short t1, t2, t3, t4;
    wind_get(0, WF_TOP, &t1, &t2, &t3, &t4);
    check(t1 == h1 && t2 == me && px(40, 60) == 0 && px(70, 63) == 0 && px(70, 64) != 0 && px(339, 259) == 0,
          "the top window and its frame on the screen: its corners, its title bar's lines");

    short h2 = wind_create(NAME | CLOSER | FULLER | MOVER, desk.g_x, desk.g_y, desk.g_w, desk.g_h);
    wind_set_str(h2, WF_NAME, " Two ");
    wind_open(h2, 200, 120, 250, 180);
    wind_get(0, WF_TOP, &t1, &t2, &t3, &t4);
    check(t1 == h2 && t3 == h1, "a second window on top, the first under it");
    GRECT c2 = rect(h2, WF_CURRXYWH), rl;
    long sum = 0;
    int n = 0;
    for (wind_get_grect(h1, WF_FIRSTXYWH, &rl); rl.g_w && rl.g_h; wind_get_grect(h1, WF_NEXTXYWH, &rl))
        sum += area(rl), n++;
    printf("G5E = h1's rectangles: %d, %ld pixels of %ld\n", n, sum, area(w1) - area(isect(w1, c2)));
    check(n >= 2 && sum == area(w1) - area(isect(w1, c2)),
          "wind_get's rectangle list: the first's work area less the second's frame");
    check(wind_find(300, 200) == h2 && wind_find(60, 200) == h1 && wind_find(600, 450) == 0,
          "wind_find: the top one, the one under, the desktop");

    wait_msg(-1, -1, m, 200);                   /* (the messages so far taken) */
    wind_set(h1, WF_TOP, 0, 0, 0, 0);
    wind_get(0, WF_TOP, &t1, &t2, &t3, &t4);
    got = wait_msg(WM_REDRAW, h1, m, 2000);
    check(t1 == h1 && got, "wind_set(WF_TOP): the first on top again, told to redraw what it covered");

    /* the screen manager */
    mouse_to(400, 128);                         /* the second's title bar, beside the first */
    printf("G5E: click h2\n");
    check(wait_msg(WM_TOPPED, h2, m, 5000), "a click on a window under: WM_TOPPED to its owner");
    wind_set(h2, WF_TOP, 0, 0, 0, 0);
    mouse_to(c2.g_x + 9, c2.g_y + 9);
    released();
    printf("G5E: click closer\n");
    check(wait_msg(WM_CLOSED, h2, m, 5000), "the closer: WM_CLOSED");
    mouse_to(c2.g_x + c2.g_w - 10, c2.g_y + 9);
    released();
    printf("G5E: click fuller\n");
    check(wait_msg(WM_FULLED, h2, m, 5000), "the fuller: WM_FULLED");

    wind_close(h2);
    wind_delete(h2);
    evnt_timer(200);
    check(px(420, 280) == desk_px && wind_find(420, 280) == 0,
          "wind_close: the desktop drawn again where the window was");

    GRECT c1 = rect(h1, WF_CURRXYWH);
    mouse_to(c1.g_x + c1.g_w - 10, c1.g_y + c1.g_h - 19 - 9);
    released();
    printf("G5E: click down arrow\n");
    int down = wait_msg(WM_ARROWED, h1, m, 5000) && m[4] == WA_DNLINE;
    mouse_to(c1.g_x + c1.g_w - 10, c1.g_y + 140);
    released();
    printf("G5E: click track\n");
    int page = wait_msg(WM_ARROWED, h1, m, 5000) && m[4] == WA_DNPAGE;
    check(down && page, "an arrow: WM_ARROWED a line; the track under the slider: a page");
    wind_set(h1, WF_VSLIDE, 500, 0, 0, 0);
    wind_set(h1, WF_VSLSIZE, 300, 0, 0, 0);
    short vs, vz;
    wind_get(h1, WF_VSLIDE, &vs, &t2, &t3, &t4);
    wind_get(h1, WF_VSLSIZE, &vz, &t2, &t3, &t4);
    check(vs == 500 && vz == 300, "wind_set: the vertical slider's place and size");

    /* the wheel (GemX), the mouse in h1's work area: the gate turns QEMU's wheel a notch when asked */
    short mx_w = (short)(c1.g_x + 60), my_w = (short)(c1.g_y + 60), on, mode;
    mouse_to(mx_w, my_w);
    released();
    printf("G5E: wheel down\n");
    int lines = 0;
    while (lines < 3 && wait_msg(WM_ARROWED, h1, m, 5000) && m[4] == WA_DNLINE)
        lines++;
    wind_get(h1, WF_WHEEL, &on, &mode, &t3, &t4);
    check(lines == 3 && !on && mode == WHEEL_ARROWED,
          "the wheel over a window with arrows: WM_ARROWED, three lines down a notch (WF_WHEEL: the AES's way)");
    wind_set(h1, WF_WHEEL, 1, WHEEL_MESAG, 0, 0);
    wind_get(h1, WF_WHEEL, &on, &mode, &t3, &t4);
    printf("G5E: wheel up\n");
    int wgot = wait_msg(WM_WHEEL, h1, m, 5000);
    printf("G5E: WM_WHEEL %d: %d,%d keys %04x lines %d (the mouse at %d,%d)\n", wgot, m[4], m[5], (unsigned short)m[6],
           m[7], mx_w, my_w);
    check(on == 1 && mode == WHEEL_MESAG && wgot && m[7] == -3 && !(m[6] & 0x100) && m[4] == mx_w && m[5] == my_w,
          "WF_WHEEL asked for: WM_WHEEL, the mouse where it is, three lines up a notch");
    wind_set(h1, WF_WHEEL, 0, 0, 0, 0);
    wind_get(h1, WF_WHEEL, &on, &mode, &t3, &t4);
    check(!on && mode == WHEEL_ARROWED, "WF_WHEEL off: the AES's way again");

    /* the status bar in the frame (GemX): 22 rows of h1's, its sliders over them, its sizer in them */
    short has, foot, grip, b22 = 22;
    int x1 = c1.g_x + c1.g_w - 1, y1 = c1.g_y + c1.g_h - 1, sy = y1 - b22;      /* the frame's right and last; the line */
    wind_get(0, WF_STATUSBAR, &has, &t2, &t3, &t4);
    wind_get(h1, WF_STATUSBAR, &foot, &grip, &t3, &t4);
    check(has == 1 && !foot && !grip, "WF_STATUSBAR: this AES has it; a window has none unasked");
    wait_msg(-1, -1, m, 300);
    wind_set(h1, WF_STATUSBAR, b22, 1, 0, 0);
    int told = wait_msg(WM_REDRAW, h1, m, 2000);
    GRECT sw1 = rect(h1, WF_WORKXYWH), sm = { m[4], m[5], m[6], m[7] };
    wind_get(h1, WF_STATUSBAR, &foot, &grip, &t3, &t4);
    check(told && !memcmp(&sm, &sw1, sizeof(sm)) && foot == b22 && grip == 1 && sw1.g_x == c1.g_x + 1 &&
              sw1.g_y == c1.g_y + 37 && sw1.g_w == c1.g_w - 2 && sw1.g_h == c1.g_h - 38,
          "WF_STATUSBAR 22: the work area all of the window's inside, WM_REDRAW for it");
    GRECT mine[4] = { { c1.g_x, (short)(sy - 18), c1.g_w, 19 }, { (short)(x1 - 18), c1.g_y, 19, c1.g_h },
                      { c1.g_x, (short)sy, c1.g_w, 1 }, { (short)(x1 - 18), (short)sy, 19, 23 } };
    long left = listed(h1, mine, 4), want = (long)(c1.g_w - 20) * (sw1.g_h - 19);
    printf("G5E = the status bar's window: %ld pixels to draw, %ld expected\n", left, want);
    check(left == want, "its rectangle list: neither slider, nor the line, nor the sizer in it");
    evnt_timer(200);
    int cx = c1.g_x + 100;
    check(px(cx, sy) == 0 && px(cx, sy - 18) == 0 && px(x1 - 18, sy + 10) == 0 && px(x1 - 18, sy - 40) == 0 &&
              px(cx, sy + 10) == 0xFFFFFF && px(cx, y1) == 0,
          "on the screen: the bottom slider over the bar, the sizer at its right end, the bar the program's");
    mouse_to(cx, sy + 10);
    released();
    printf("G5E: click status\n");
    check(press_here(), "a press on the bar: the program's");
    mouse_to(x1 - 9, sy - 18 - 9);
    released();
    printf("G5E: click status down\n");
    int sdown = wait_msg(WM_ARROWED, h1, m, 5000) && m[4] == WA_DNLINE;
    mouse_to(x1 - 9, sy - 9);
    released();
    printf("G5E: click status right\n");
    int sright = wait_msg(WM_ARROWED, h1, m, 5000) && m[4] == WA_RTLINE;
    check(sdown && sright, "the sliders' arrows over the bar: down, and right at the window's edge");
    mouse_to(x1 - 9, sy + 11);
    released();
    printf("G5E: size status\n");
    int ssized = wait_msg(WM_SIZED, h1, m, 8000);
    printf("G5E = sized to %d %d %d %d\n", m[4], m[5], m[6], m[7]);
    check(ssized && m[4] == c1.g_x && m[5] == c1.g_y && m[6] == c1.g_w + 30 && m[7] == c1.g_h + 20,
          "the sizer in the bar dragged: WM_SIZED");
    wind_set(h1, WF_STATUSBAR, 0, 0, 0, 0);
    told = wait_msg(WM_REDRAW, h1, m, 2000);
    GRECT nw1 = rect(h1, WF_WORKXYWH);
    check(told && !memcmp(&nw1, &w1, sizeof(w1)) && listed(h1, NULL, 0) == area(w1),
          "WF_STATUSBAR 0: the window as it was");

    short mx0 = (short)(c1.g_x + 150), my0 = (short)(c1.g_y + 9), mx1, my1, mb, ks;
    mouse_to(mx0, my0);
    released();
    printf("G5E: drag\n");
    got = wait_msg(WM_MOVED, h1, m, 8000);
    graf_mkstate(&mx1, &my1, &mb, &ks);
    printf("G5E = moved to %d %d %d %d, the mouse by %d %d\n", m[4], m[5], m[6], m[7], mx1 - mx0, my1 - my0);
    check(got && m[4] - c1.g_x == mx1 - mx0 && m[5] - c1.g_y == my1 - my0 && m[6] == c1.g_w &&
              m[7] == c1.g_h && mx1 != mx0,
          "the title bar dragged: WM_MOVED, the frame where the mouse took it");
    GRECT to = { m[4], m[5], m[6], m[7] };
    wind_set_grect(h1, WF_CURRXYWH, &to);
    GRECT now = rect(h1, WF_CURRXYWH), prev = rect(h1, WF_PREVXYWH);
    check(!memcmp(&now, &to, sizeof(to)) && !memcmp(&prev, &c1, sizeof(c1)),
          "wind_set(WF_CURRXYWH): moved; WF_PREVXYWH where it was");
    /* where it is again: nothing redrawn, as TOS's; made bigger: its old and new places redrawn in ONE WM_REDRAW,
     * the server's while one of its waits merged into it, as TOS's AES does (Papyrus inverted its selection again for
     * each, 2026-11-22) */
    wait_msg(-1, -1, m, 300);
    wind_set_grect(h1, WF_CURRXYWH, &to);
    int same = wait_msg(WM_REDRAW, h1, m, 600);
    GRECT big = { to.g_x, to.g_y, (short)(to.g_w + 40), (short)(to.g_h + 30) };
    wind_set_grect(h1, WF_CURRXYWH, &big);
    GRECT bwork = rect(h1, WF_WORKXYWH), u = { 0, 0, 0, 0 };
    evnt_timer(300);                            /* (both sent before it asks) */
    int nrd = 0;
    while (wait_msg(WM_REDRAW, h1, m, 400)) {
        nrd++;
        u = (GRECT){ m[4], m[5], m[6], m[7] };
    }
    printf("G5E = redraws: same place %d, bigger %d (%d %d %d %d, work %d %d %d %d)\n", same, nrd, u.g_x, u.g_y, u.g_w,
           u.g_h, bwork.g_x, bwork.g_y, bwork.g_w, bwork.g_h);
    check(!same && nrd == 1 && !memcmp(&u, &bwork, sizeof(u)),
          "wind_set(WF_CURRXYWH): the same place, no WM_REDRAW; bigger, one, its old and new parts merged");
    wind_set_grect(h1, WF_CURRXYWH, &to);
    wait_msg(-1, -1, m, 300);
    w1 = rect(h1, WF_WORKXYWH);

    /* its own window on top: the keys its, whichever program registered last */
    printf("G5E: type j\n");
    got = 0;
    short key = 0;
    for (int k = 0; k < 50 && !got; k++) {
        short mx, my, b2, k2, clicks;
        short which = evnt_multi(MU_MESAG | MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100,
                                 &mx, &my, &b2, &k2, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == WM_REDRAW)
            redraw(m);
        if ((which & MU_MESAG) && m[0] == 0x4747)
            break;                              /* WINB's: wrong */
        got = (which & MU_KEYBD) && (key & 0xFF) == 'j';
    }
    check(got, "a key: the top window's owner's (this one's), not the last program's to register");

    /* another program's window on top: the keys its, objc_wdraw clipped */
    short bwx = (short)(w1.g_x + 60), bwy = (short)(w1.g_y + 30);
    tell_winb(1, bwx, bwy, 120, 90);
    got = wait_msg(0x4746, -1, m, 5000);
    short hb2 = m[3];
    wind_get(0, WF_TOP, &t1, &t2, &t3, &t4);
    check(got && hb2 > 0 && t1 == hb2 && t2 == winb, "another program's window on top, its owner WINB");
    printf("G5E: type k\n");
    got = 0;
    key = 0;
    for (int k = 0; k < 50 && !got; k++) {
        short mx, my, b2, k2, clicks;
        short which = evnt_multi(MU_MESAG | MU_KEYBD | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100,
                                 &mx, &my, &b2, &k2, &key, &clicks);
        if (which & MU_KEYBD)
            break;                              /* the key here: wrong */
        if ((which & MU_MESAG) && m[0] == WM_REDRAW)
            redraw(m);
        got = (which & MU_MESAG) && m[0] == 0x4747;
    }
    check(got && (m[3] & 0xFF) == 'k', "a key: the top window's owner's (WINB's), not this one's");

    OBJECT red[1] = { { -1, -1, -1, G_BOX, LASTOB, 0, { .index = 0x1172 }, w1.g_x, w1.g_y, w1.g_w, w1.g_h } };
    objc_wdraw(red, ROOT, MAX_DEPTH, &w1, h1);
    GRECT bc = rect(hb2, WF_CURRXYWH);
    uint32_t inside = px(bc.g_x + bc.g_w / 2, bc.g_y + bc.g_h / 2), outside = px(w1.g_x + 5, w1.g_y + 5);
    printf("G5E = objc_wdraw: %06x under WINB's window, %06x beside it\n", (unsigned)inside, (unsigned)outside);
    check(outside == 0xFF0000 && inside != 0xFF0000, "objc_wdraw: the first's work area drawn, not under WINB's window");

    /* wind_update between two programs */
    wind_update(BEG_UPDATE);
    tell_winb(2, 0, 0, 0, 0);
    int first = wait_msg(0x4748, -1, m, 5000) && m[3] == 0;
    int early = wait_msg(0x4749, -1, m, 400);   /* it must not have the screen yet */
    wind_update(END_UPDATE);
    int later = wait_msg(0x4749, -1, m, 5000);
    check(first && !early && later,
          "wind_update: the screen held -- another's BEG_UPDATE|0x100 0, its BEG_UPDATE waiting until let go");

    tell_winb(3, 0, 0, 0, 0);
    evnt_timer(300);
    wind_new();
    wind_get(0, WF_TOP, &t1, &t2, &t3, &t4);
    check(t1 == 0 && !wind_close(h1), "wind_new: every window of its gone");

    v_clsvwk(h);
    appl_exit();
    printf("G5E: %d failed\n", failed);
    return failed;
}
