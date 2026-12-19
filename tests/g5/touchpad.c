/* GemX -- the touchpad's gate (gem0d part p): what GEM makes of a touchpad (TOUCHPAD.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * PADHELP's touchpad made first (root's, 10 units a millimetre); each "G5P: do ..." line is the gate's to
 * write to it.  One finger moves the pointer by its millimetres (6 px each when slow, more when fast);
 * two scroll a window without sliders -- WM_WHEEL, a line each 2 mm, the content following the fingers --
 * and leave the pointer where it is; a click with two fingers is the right button's, with one the left's.
 * Each check prints "G5P ok: ..." or "G5P FAIL: ...".
 */
#include <stdio.h>
#include <stdlib.h>
#include <aes.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("G5P %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
    evnt_timer(300);
}

static void ask(const char *what)
{
    printf("G5P: do %s\n", what);
    fflush(stdout);
}

/* where the pointer comes to rest after the gate's gesture: changed, then still for 0.4 s (5 s at most) */
static void rest(short x0, short y0, short *x, short *y)
{
    short mb, ks, lx = x0, ly = y0;
    int still = 0, moved = 0;
    for (int k = 0; k < 100 && !(moved && still >= 8); k++) {
        evnt_timer(50);
        graf_mkstate(x, y, &mb, &ks);
        moved |= *x != x0 || *y != y0;
        still = *x == lx && *y == ly ? still + 1 : 0;
        lx = *x, ly = *y;
    }
}

/* the WM_WHEEL lines for window h until 1 s passes without one (6 s at most); across: any horizontal */
static int wheel_lines(short h, int *across)
{
    int sum = 0, quiet = 0;
    *across = 0;
    for (int k = 0; k < 60 && quiet < 10; k++) {
        short m[8], mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == WM_WHEEL && m[3] == h) {
            sum += m[7];
            *across |= (m[6] & 0x100) != 0;
            quiet = 0;
        } else if (sum) {
            quiet++;
        }
    }
    return sum;
}

/* the buttons seen while the gate clicks: their bits or'ed (3 s) */
static int buttons_seen(void)
{
    short x, y, mb, ks;
    int seen = 0, gone = 0;
    for (int k = 0; k < 60 && !(seen && gone); k++) {
        evnt_timer(50);
        graf_mkstate(&x, &y, &mb, &ks);
        seen |= mb;
        gone = seen && !mb;
    }
    return seen;
}

int main(void)
{
    char s[160];
    appl_init();
    short dx, dy, dw, dh, x0, y0, x, y, mb, ks;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);

    /* one finger: 10 mm slowly (1 mm a frame), then 30 mm fast (3 mm a frame) */
    mouse_to(dx + dw / 4, dy + dh / 2);
    graf_mkstate(&x0, &y0, &mb, &ks);
    ask("move 100 0");
    rest(x0, y0, &x, &y);
    snprintf(s, sizeof(s), "one finger 10 mm right, slowly: the pointer about 60 px right (%d, %d)", x - x0, y - y0);
    check(x - x0 >= 54 && x - x0 <= 66 && y == y0, s);
    mouse_to(dx + dw / 4, dy + dh / 2);
    graf_mkstate(&x0, &y0, &mb, &ks);
    ask("move 300 0");
    rest(x0, y0, &x, &y);
    snprintf(s, sizeof(s), "30 mm fast: farther than three slow 10 mm (%d px; slow 180)", x - x0);
    check(x - x0 > 200 && x - x0 <= 360 && y == y0, s);

    /* two fingers over a window without sliders */
    short h = wind_create(NAME | MOVER, dx, dy, dw, dh);
    wind_set_str(h, WF_NAME, "Touchpad");
    wind_open(h, (short)(dx + 40), (short)(dy + 40), 400, 300);
    short cx = (short)(dx + 240), cy = (short)(dy + 190);
    mouse_to(cx, cy);
    int across;
    ask("scroll 0 -100");
    int lines = wheel_lines(h, &across);
    graf_mkstate(&x, &y, &mb, &ks);
    snprintf(s, sizeof(s), "two fingers 10 mm up: WM_WHEEL, 5 lines down, the pointer still (%d%s; at %d,%d)", lines,
             across ? " across" : "", x - cx, y - cy);
    check(lines == 5 && !across && x == cx && y == cy, s);
    ask("scroll 100 0");
    lines = wheel_lines(h, &across);
    snprintf(s, sizeof(s), "two fingers 10 mm right: the horizontal wheel, 5 lines left (%d%s)", lines,
             across ? " across" : "");
    check(lines == -5 && across, s);

    /* the clickpad pressed */
    ask("click 2");
    int b = buttons_seen();
    snprintf(s, sizeof(s), "a click with two fingers: the right button (buttons %d)", b);
    check(b == 2, s);
    ask("click 1");
    b = buttons_seen();
    snprintf(s, sizeof(s), "a click with one: the left button (buttons %d)", b);
    check(b == 1, s);

    wind_close(h);
    wind_delete(h);
    ask("quit");
    appl_exit();
    return failed != 0;
}
