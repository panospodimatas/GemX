/* OpenTOS -- G5g4's test: MagiC's editor object (EDIT.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it (GEMVDI /X EDIT.PRG).  A
 * G_EDIT object in a window of its own, its buffer the program's, run by
 * the program's loop through edit_evnt; the gate's QMP script types into
 * it and clicks in it when it asks ("G5E4: ..."), each key after AES.SLB
 * has said the last was taken (AESTRACE).  edit_create,
 * edit_set_buf, edit_get_buf; its lines drawn; keys typed at its end, a
 * Return, a Backspace; a click putting the cursor before the first line;
 * edit_get_cursor, edit_get_dirty, edit_get_scrollinfo; a buffer full,
 * EDIT_ERANGE; the format, colours and font set and read back;
 * edit_close, edit_delete.  Each check prints "G5E4 ok: ..." or "G5E4
 * FAIL: ...".
 */
#include "g5screen.h"     /* OpenTOS: the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("G5E4 %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;

static int dark(int x0, int y0, int x1, int y1)
{
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            uint32_t p = g5px(x, y);
            n += ((p >> 16) & 0xFF) + ((p >> 8) & 0xFF) + (p & 0xFF) < 3 * 128;
        }
    return n;
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

enum { ROOT_, EDITOR, NOBJ };

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the keys taken, for the gate to wait on */
    appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    g5_map(&fb, &pitch);         /* OpenTOS: Vsetscreen's, DISPLAY$'s on OpenTOS */

    XEDITINFO *xi = edit_create();
    OBJECT t[NOBJ] = {
        { -1, EDITOR, EDITOR, G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, 320, 112 },
        { ROOT_, -1, -1, G_EDIT, OF_LASTOB, 0, { .indirect = xi }, 8, 8, 304, 96 },
    };
    static char buf[256] = "Line one\nLine two";
    edit_set_buf(t, EDITOR, buf, sizeof(buf));
    char *gb = NULL;
    long blen = 0, tlen = 0;
    edit_get_buf(t, EDITOR, &gb, &blen, &tlen);
    check(xi && gb == buf && blen == 256 && tlen == 17, "edit_create, edit_set_buf, edit_get_buf: the program's buffer");

    short kind = NAME | MOVER;
    short bx, by, bw, bh2;
    wind_calc(WC_BORDER, kind, 0, 0, 320, 112, &bx, &by, &bw, &bh2);
    short wh = wind_create(kind, 80, 60, bw, bh2);
    wind_set_str(wh, WF_NAME, "Editor");
    wind_open(wh, 80, 60, bw, bh2);
    short wx, wy, ww, whh;
    wind_get(wh, WF_WORKXYWH, &wx, &wy, &ww, &whh);
    t[ROOT_].ob_x = wx, t[ROOT_].ob_y = wy;
    edit_open(t, EDITOR);
    edit_set_cursor(t, EDITOR, buf + strlen(buf));
    int drawn = 0, step = 0, ended = 0;
    long errc = 0;
    for (int k = 0; k < 400; k++) {
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | MU_TIMER, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                               ev.msg, 100, &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
        if ((ev.mwhich & MU_MESAG) && ev.msg[0] == WM_REDRAW && ev.msg[3] == wh) {
            objc_wdraw(t, ROOT_, MAX_DEPTH, (GRECT *)&ev.msg[4], wh);
            if (!step) {
                evnt_timer(100);
                graf_mouse(M_OFF, NULL);        /* only the lines' ink: not the mouse's */
                drawn = dark(wx + 8, wy + 8, wx + 8 + 80, wy + 8 + 31);
                graf_mouse(M_ON, NULL);
                printf("G5E4: type\n");
                step = 1;
            }
            continue;
        }
        short key = (ev.mwhich & MU_KEYBD) ? ev.key : 0;
        edit_evnt(t, EDITOR, wh, &ev, &errc);
        /* the text after the Backspace: it reads so after the c too, before
         * the b (keys taken one at a time, as the gate now types them) */
        if (step == 1 && (key & 0xFF) == 8 && !strcmp(buf, "Line one\nLine two\nc")) {
            mouse_to(wx + 8 + 2, wy + 8 + 8);   /* the first line's start */
            printf("G5E4: click\n");
            step = 2;
        } else if (step == 2 && !strcmp(buf, "XLine one\nLine two\nc")) {
            ended = 1;
            break;
        }
    }
    printf("G5E4 = text \"%s\", drawn %d, step %d\n", buf, drawn, step);
    check(drawn > 150, "G_EDIT drawn by objc_wdraw: its lines' ink");   /* two lines 270; the cursor's bar 32 */
    check(step >= 2, "edit_evnt: keys typed at its end: Return, c, b, Backspace");
    char *cur = NULL;
    edit_get_cursor(t, EDITOR, &cur);
    long lines = 0, first = -1;
    short shown = 0;
    edit_get_scrollinfo(t, EDITOR, &lines, &first, &shown, NULL, NULL, NULL, NULL);
    check(ended && cur == buf + 1 && edit_get_dirty(t, EDITOR) == 1 && lines == 3 && first == 0 && shown == 6,
          "a click put the cursor before the first line, X typed there; dirty; three lines, six shown");

    /* a buffer full: EDIT_ERANGE */
    static char small[10] = "123456789";
    edit_set_buf(t, EDITOR, small, sizeof(small));
    edit_set_cursor(t, EDITOR, small + 9);
    EVNT ev = { 0 };
    ev.mwhich = MU_KEYBD;
    ev.key = 0x2C7A;                        /* z */
    long err = 0;
    edit_evnt(t, EDITOR, wh, &ev, &err);
    check(err == EDIT_ERANGE && !strcmp(small, "123456789"), "edit_evnt: the buffer full, EDIT_ERANGE, nothing written");

    edit_set_format(t, EDITOR, 8, 1);
    edit_set_colour(t, EDITOR, RED, WHITE);
    edit_set_font(t, EDITOR, 1, 12, 16, 1);
    short tw = 0, aw = 0, tc = 0, bc = -1, fid = 0, fh = 0, fp = 0, mono = 0;
    edit_get_format(t, EDITOR, &tw, &aw);
    edit_get_colour(t, EDITOR, &tc, &bc);
    edit_get_font(t, EDITOR, &fid, &fh, &fp, &mono);
    check(tw == 8 && aw == 1 && tc == RED && bc == WHITE && fid == 1 && fh == 12 && fp == 16 && mono == 1,
          "edit_set_format, _colour, _font: read back");
    edit_close(t, EDITOR);
    ev.mwhich = MU_KEYBD;
    short took = edit_evnt(t, EDITOR, wh, &ev, &err);
    edit_delete(xi);
    check(took == 0, "edit_close: no keys taken after; edit_delete");
    wind_close(wh);
    wind_delete(wh);
    v_clsvwk(h);
    appl_exit();
    printf("G5E4: %d failed\n", failed);
    return failed;
}
