/* OpenTOS -- G5e's second program (WINB.PRG): a window of another program's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it beside WINDOWS.PRG.  It does
 * what WINDOWS.PRG's messages (0x4745, "GE") ask and answers each:
 *   1 open a window where msg[4..7] say  -> 0x4746, its handle
 *   2 wind_update: BEG_UPDATE|0x100 (the screen held: 0), then BEG_UPDATE,
 *     waiting                            -> 0x4748 the first's answer, then
 *                                           0x4749 once it has the screen
 *   3 its window gone, and it ends
 * and a key it gets, the top window's owner's -> 0x4747, the key.
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>

static short me, them, ws;

/* WM_REDRAW: its work area painted white through its rectangle list */
static void redraw(const short m[8])
{
    GRECT want = { m[4], m[5], m[6], m[7] }, r;
    wind_update(BEG_UPDATE);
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
    wind_update(END_UPDATE);
}

static void reply(short type, short a)
{
    short m[8] = { type, me, 0, a, 0, 0, 0, 0 };
    appl_write(them, 16, m);
}

int main(void)
{
    me = appl_init();
    short wc, hc, wb, hb, in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57];
    ws = graf_handle(&wc, &hc, &wb, &hb);
    v_opnvwk(in, &ws, out);
    short h = -1;
    for (;;) {
        short m[8], mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_KEYBD, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 0, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if (which & MU_KEYBD)
            reply(0x4747, key);
        if ((which & MU_MESAG) && m[0] == WM_REDRAW)
            redraw(m);
        if (!(which & MU_MESAG) || m[0] != 0x4745)
            continue;
        them = m[1];
        switch (m[3]) {
        case 1:
            h = wind_create(NAME | MOVER, m[4], m[5], m[6], m[7]);
            wind_set_str(h, WF_NAME, " WINB ");
            wind_open(h, m[4], m[5], m[6], m[7]);
            reply(0x4746, h);
            break;
        case 2: {
            short first = wind_update(BEG_UPDATE | BEG_CHECK);
            reply(0x4748, first);
            wind_update(BEG_UPDATE);        /* until WINDOWS.PRG lets go */
            reply(0x4749, 1);
            wind_update(END_UPDATE);
            break;
        }
        case 3:
            if (h > 0) {
                wind_close(h);
                wind_delete(h);
            }
            appl_exit();
            printf("G5E: WINB ended\n");
            return 0;
        }
    }
}
