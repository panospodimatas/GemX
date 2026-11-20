/* gemhello.c - the dev0 gate's GEM program, built on GemX (cc ... -lgem) and run under GEM.PRG (the NetBSD edition's N9f; GemX X9e)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A window "Built on GemX" with a line of text in it; says "GEMHELLO: shown" after its first redraw and
 * ends when /tmp/gemhello.done is there (a minute at most).
 */
#include <stdio.h>
#include <unistd.h>
#include <gem.h>

int main(void)
{
    short ap = appl_init();
    if (ap < 0) {
        printf("GEMHELLO: no GEM\n");
        return 1;
    }
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    v_opnvwk(wi, &vh, wo);
    short win = wind_create(NAME | MOVER | CLOSER, 0, 0, 2000, 2000);
    wind_set_str(win, WF_NAME, "Built on GemX");
    wind_open(win, 100, 100, 500, 200);
    int said = 0;
    for (int k = 0; k < 600 && access("/tmp/gemhello.done", F_OK) != 0; k++) {
        short m[8], mx, my, mb, ks, kr, br;
        short ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my, &mb,
                              &ks, &kr, &br);
        if ((ev & MU_MESAG) && m[0] == WM_REDRAW && m[3] == win) {
            short x, y, w, h;
            wind_get(win, WF_WORKXYWH, &x, &y, &w, &h);
            short a[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
            wind_update(BEG_UPDATE);
            graf_mouse(M_OFF, NULL);
            vs_clip(vh, 1, a);
            vsf_color(vh, 0);
            vsf_interior(vh, 1);
            v_bar(vh, a);
            vst_color(vh, 1);
            v_gtext(vh, (short)(x + 20), (short)(y + 60), "This program was compiled on GemX itself.");
            vs_clip(vh, 0, a);
            graf_mouse(M_ON, NULL);
            wind_update(END_UPDATE);
            if (!said++) {
                printf("GEMHELLO: shown\n");
                fflush(stdout);
            }
        }
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
