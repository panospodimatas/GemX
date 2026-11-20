/* draw.c - the gem0b gate's program: drawing that reaches the display (X5b; the NetBSD edition's N6b)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Under GEM.PRG: registers, opens a virtual workstation on the screen,
 * draws three bars (red, green, blue at y 100-199, x 100-299, 320-519,
 * 540-739) and "GemX" in the system font at 32 points, says "DRAW:
 * drawn" with the screen's size and the cell, then waits -- evnt_timer,
 * a tenth of a second at a time -- until /tmp/draw.done is there (the gate
 * makes it after its screendump; a minute at most) and ends.
 */
#include <stdio.h>
#include <unistd.h>
#include <aes.h>
#include <vdi.h>

int main(void)
{
    short id = appl_init();
    if (id <= 0) {
        printf("DRAW: no GEM\n");
        return 1;
    }
    short wc, hc, wb, hb;
    short h = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    v_opnvwk(wi, &h, wo);
    short xy[4];
    vsf_interior(h, 1);                     /* solid */
    vsf_perimeter(h, 0);
    static const short pens[3] = { 2, 3, 4 };   /* red, green, blue */
    for (int k = 0; k < 3; k++) {
        vsf_color(h, pens[k]);
        xy[0] = (short)(100 + k * 220);
        xy[1] = 100;
        xy[2] = (short)(xy[0] + 199);
        xy[3] = 199;
        v_bar(h, xy);
    }
    short cw, ch, bw, bh;
    vst_color(h, 1);                        /* black */
    vst_height(h, 32, &cw, &ch, &bw, &bh);
    v_gtext(h, 100, 300, "GemX");
    printf("DRAW: drawn, screen %dx%d, cell %dx%d\n", wo[0] + 1, wo[1] + 1, wb, hb);
    fflush(stdout);
    for (int k = 0; k < 600 && access("/tmp/draw.done", F_OK) != 0; k++)
        evnt_timer(100);
    v_clsvwk(h);
    appl_exit();
    return 0;
}
