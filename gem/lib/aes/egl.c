/* GemX -- GL in GEM windows: the AES's side of Mesa's gemx EGL platform (N12).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Mesa's platform (recipes/mesa: src/egl/drivers/dri2/platform_gemx.c) draws a window surface's frames on
 * the GPU into a linear image and finds these two with dlsym, so that Mesa builds without GemX's headers
 * or libraries: the window's work area, and the frame put on the window's visible rectangles as any GEM
 * program's pixels go -- the VDI's copy (vro_cpyfm, which marks the tiles it draws for GEM.PRG's copier),
 * clipped to each rectangle, the screen held meanwhile (wind_update) and the mouse off, so that the other
 * windows, the menu bar and the cursor stay right.  A window surface's native window is the window's
 * handle: (EGLNativeWindowType)handle.  As the bare-metal edition's EGL platform did.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "aes.h"
#include "vdi.h"

static short vh;                        /* the platform's own VDI workstation, opened at the first frame */
static void *rows;                      /* a frame whose rows the VDI cannot take as they are, copied first */
static size_t rows_size;

/* window win's work area: 0, -1 when win is no window of this program */
int ot_egl_window_size(long win, int *w, int *h)
{
    short x, y, ww, hh;
    if (win <= 0 || win > 0x7FFF || !wind_get((short)win, WF_WORKXYWH, &x, &y, &ww, &hh))
        return -1;
    *w = ww;
    *h = hh;
    return 0;
}

static int open_vdi(void)
{
    short d, in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57];
    if (vh > 0)
        return 0;
    vh = graf_handle(&d, &d, &d, &d);
    v_opnvwk(in, &vh, out);
    return vh > 0 ? 0 : -1;
}

static int intersect(short ax, short ay, short aw, short ah, short *x, short *y, short *w, short *h)
{
    int x1 = ax > *x ? ax : *x, y1 = ay > *y ? ay : *y;
    int x2 = ax + aw < *x + *w ? ax + aw : *x + *w, y2 = ay + ah < *y + *h ? ay + ah : *y + *h;
    if (x2 <= x1 || y2 <= y1)
        return 0;
    *x = (short)x1;
    *y = (short)y1;
    *w = (short)(x2 - x1);
    *h = (short)(y2 - y1);
    return 1;
}

/* a w x h XRGB8888 frame (stride bytes a row, the top row first) onto window win's visible rectangles */
void ot_egl_window_present(long win, const void *pixels, int stride, int w, int h)
{
    short wx, wy, ww, wh, vx, vy, vw, vhh;
    if (w <= 0 || h <= 0 || open_vdi() != 0 || win <= 0 || win > 0x7FFF ||
        !wind_get((short)win, WF_WORKXYWH, &wx, &wy, &ww, &wh))
        return;
    /* a VDI form's rows are a whole number of 16-pixel words: 64 bytes at 32 planes */
    if (stride & 63) {
        int s = (w * 4 + 63) & ~63;
        size_t need = (size_t)s * h;
        if (need > rows_size) {
            void *p = realloc(rows, need);
            if (!p)
                return;
            rows = p;
            rows_size = need;
        }
        for (int y = 0; y < h; y++)
            memcpy((char *)rows + (size_t)y * s, (const char *)pixels + (size_t)y * stride, (size_t)w * 4);
        pixels = rows;
        stride = s;
    }
    MFDB src = { (void *)pixels, (short)(stride / 4), (short)h, (short)(stride / 64), 0, 32, 0, 0, 0 };
    MFDB scr;
    memset(&scr, 0, sizeof(scr));
    if (ww > w)
        ww = (short)w;
    if (wh > h)
        wh = (short)h;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get((short)win, WF_FIRSTXYWH, &vx, &vy, &vw, &vhh);
    while (vw && vhh) {
        short cx = wx, cy = wy, cw = ww, ch = wh;
        if (intersect(vx, vy, vw, vhh, &cx, &cy, &cw, &ch)) {
            short clip[4] = { cx, cy, (short)(cx + cw - 1), (short)(cy + ch - 1) };
            short pxy[8] = { (short)(cx - wx), (short)(cy - wy), (short)(cx - wx + cw - 1), (short)(cy - wy + ch - 1),
                             clip[0], clip[1], clip[2], clip[3] };
            vs_clip(vh, 1, clip);
            vro_cpyfm(vh, S_ONLY, pxy, &src, &scr);
        }
        wind_get((short)win, WF_NEXTXYWH, &vx, &vy, &vw, &vhh);
    }
    short none[4] = { 0, 0, 0, 0 };
    vs_clip(vh, 0, none);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}
