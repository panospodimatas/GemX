/* textmix.c - the gem0m gate's GEM half of the text check (D19, N8d)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Under GEM.PRG: a window, "VDI" its name, at x 40, y 120, 720 x 120, with
 * a Greek line holding an Arabic word drawn in it by libvdi -- Noto Sans
 * at 20 pixels, the Arabic in its fallback (Unifont), FriBidi's order --
 * the same line tests/gtk/textmix.c draws with Pango, so the gate's
 * screenshot shows both stacks side by side.  Says "TEXTMIX: drawn" after
 * its first redraw, then waits until /tmp/textmix.done is there (a minute
 * at most) and ends.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <aes.h>
#include <vdi.h>

#define LINE "\xCE\x9A\xCE\xB1\xCE\xBB\xCE\xB7\xCE\xBC\xCE\xAD\xCF\x81\xCE\xB1 \xCE\xBA\xCF\x8C\xCF\x83\xCE\xBC\xCE\xB5: " \
             "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 2026"      /* "Καλημέρα κόσμε: مرحبا 2026" */

static short vh, font = 1;

static void draw(short win, const short *clip)
{
    short x, y, w, h;
    wind_get(win, WF_WORKXYWH, &x, &y, &w, &h);
    short r[4] = { clip[0], clip[1], (short)(clip[0] + clip[2] - 1), (short)(clip[1] + clip[3] - 1) };
    short a[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    if (r[0] < a[0]) r[0] = a[0];
    if (r[1] < a[1]) r[1] = a[1];
    if (r[2] > a[2]) r[2] = a[2];
    if (r[3] > a[3]) r[3] = a[3];
    if (r[0] > r[2] || r[1] > r[3])
        return;
    graf_mouse(M_OFF, NULL);
    vs_clip(vh, 1, r);
    vsf_color(vh, 0);
    vsf_interior(vh, 1);
    vsf_perimeter(vh, 0);
    v_bar(vh, a);
    short cw, ch, bw, bh, ha, va;
    vst_font(vh, font);
    vst_height(vh, 20, &cw, &ch, &bw, &bh);
    vst_alignment(vh, 0, 5, &ha, &va);              /* left, top */
    vst_color(vh, 1);
    v_gtext(vh, (short)(x + 16), (short)(y + 40), LINE);
    vs_clip(vh, 0, r);
    graf_mouse(M_ON, NULL);
}

int main(void)
{
    if (appl_init() <= 0) {
        printf("TEXTMIX: no GEM\n");
        return 1;
    }
    short wc, hc, wb, hb;
    vh = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    v_opnvwk(wi, &vh, wo);
    short n = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (!strcmp(name, "Noto Sans"))
            font = f;
    }
    short win = wind_create(NAME | MOVER | CLOSER, 0, 0, 2000, 2000);
    wind_set_str(win, WF_NAME, "VDI");
    wind_open(win, 40, 120, 720, 120);
    int said = 0;
    for (int k = 0; k < 600 && access("/tmp/textmix.done", F_OK) != 0; k++) {
        short m[8], mx, my, mb, ks, kr, br;
        short ev = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my, &mb, &ks,
                              &kr, &br);
        if ((ev & MU_MESAG) && m[0] == WM_REDRAW && m[3] == win) {
            wind_update(BEG_UPDATE);
            short g[4];
            wind_get(win, WF_FIRSTXYWH, &g[0], &g[1], &g[2], &g[3]);
            while (g[2] && g[3]) {
                short c[4] = { (short)(g[0] > m[4] ? g[0] : m[4]), (short)(g[1] > m[5] ? g[1] : m[5]), 0, 0 };
                short x2 = (short)((g[0] + g[2] < m[4] + m[6]) ? g[0] + g[2] : m[4] + m[6]);
                short y2 = (short)((g[1] + g[3] < m[5] + m[7]) ? g[1] + g[3] : m[5] + m[7]);
                c[2] = (short)(x2 - c[0]);
                c[3] = (short)(y2 - c[1]);
                if (c[2] > 0 && c[3] > 0)
                    draw(win, c);
                wind_get(win, WF_NEXTXYWH, &g[0], &g[1], &g[2], &g[3]);
            }
            wind_update(END_UPDATE);
            if (!said++) {
                printf("TEXTMIX: drawn, font %d\n", font);
                fflush(stdout);
            }
        } else if ((ev & MU_MESAG) && m[0] == WM_TOPPED && m[3] == win) {
            wind_set(win, WF_TOP, 0, 0, 0, 0);
        } else if ((ev & MU_MESAG) && m[0] == WM_MOVED && m[3] == win) {
            wind_set(win, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
        } else if ((ev & MU_MESAG) && m[0] == WM_CLOSED && m[3] == win) {
            break;
        }
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    appl_exit();
    return 0;
}
