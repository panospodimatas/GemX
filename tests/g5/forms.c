/* OpenTOS -- G5d's test: forms and alerts (FORMS.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi.  GEM.PRG starts it (GEMVDI /X FORMS.PRG); the
 * gate's QMP script types and clicks when it asks ("G5D: ...") -- the
 * mouse put where it must click by appl_tplay first, each key after
 * AES.SLB has said the last was taken (AESTRACE).  form_center;
 * form_dial keeping and giving back the screen; form_alert and
 * form_error ended by Return, the screen as it was after; form_do on
 * TEST.RSC's dialog, typed into and ended by a click on OK; form_keybd;
 * form_button's radio buttons and exits; MagiC's form_popup and
 * form_xerr.  Each check prints "G5D ok: ..." or "G5D FAIL: ...".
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
    printf("G5D %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;
static int sw, sh;

/* the screen as a number */
static uint64_t screen(void)
{
    uint64_t s = 0;
    for (int y = 0; y < sh; y++)
        for (int x = 0; x < sw; x++)
            s = s * 31 + (g5px(x, y));
    return s;
}

/* the mouse put at (x, y) */
static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the keys taken, for the gate to wait on */
    appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    sw = out[0] + 1, sh = out[1] + 1;
    g5_map(&fb, &pitch);         /* OpenTOS: Vsetscreen's, DISPLAY$'s on OpenTOS */

    OBJECT *t = NULL;
    rsrc_load("TEST.RSC");
    rsrc_gaddr(R_TREE, 0, &t);
    if (!t) {
        printf("G5D FAIL: TEST.RSC\nG5D: 1 failed\n");
        return 1;
    }
    short x, y, w, hh;
    form_center(t, &x, &y, &w, &hh);
    check(x == (sw - t[0].ob_width) / 2 && y == (sh - t[0].ob_height) / 2 && w == t[0].ob_width && hh == t[0].ob_height &&
              t[0].ob_x == x && t[0].ob_y == y,
          "form_center: the dialog in the screen's middle, its rectangle");

    graf_mouse(M_OFF, NULL);
    v_clrwk(h);
    short bar[4] = { 0, 0, (short)(sw - 1), (short)(sh - 1) };
    vsf_interior(h, FIS_PATTERN);
    vsf_style(h, 4);
    vsf_color(h, RED);
    vr_recfl(h, bar);                       /* (the cursor hidden from here on: the screens compared) */
    uint64_t before = screen();
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, hh);
    objc_draw(t, ROOT, MAX_DEPTH, x, y, w, hh);
    uint64_t drawn = screen();
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, hh);
    check(drawn != before && screen() == before, "form_dial: the dialog drawn over what it kept, then that back");

    printf("G5D: Return for the alert\n");
    short a = form_alert(2, "[1][An alert|in two lines][One|Two|Three]");
    check(a == 2 && screen() == before, "form_alert: Return its default, the second button; the screen as it was");

    printf("G5D: Return for the error\n");
    short e = form_error(2);
    check(e == 1 && screen() == before, "form_error: the DOS's file not found, its one button");

    /* form_do: typed into, then OK clicked */
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, hh);
    objc_draw(t, ROOT, MAX_DEPTH, x, y, w, hh);
    short okx, oky;
    objc_offset(t, 2, &okx, &oky);
    mouse_to(okx + t[2].ob_width / 2, oky + t[2].ob_height / 2);
    printf("G5D: type ab, then click\n");
    short exit = form_do(t, 3);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, hh);
    printf("G5D = form_do: %d, \"%s\"\n", exit, t[3].ob_spec.tedinfo->te_ptext);
    check(exit == 2 && !strcmp(t[3].ob_spec.tedinfo->te_ptext, "AB") && (t[2].ob_state & SELECTED),
          "form_do: the editable field typed into, ended by a click on OK, OK selected");
    t[2].ob_state &= (unsigned short)~SELECTED;

    short next, kout;
    short k1 = form_keybd(t, 3, 3, 0x0F09, &next, &kout);     /* Tab: the only field, itself */
    short n1 = next, o1 = kout;
    short k2 = form_keybd(t, 3, 3, 0x1C0D, &next, &kout);     /* Return: the default */
    check(k1 == 1 && n1 == 3 && o1 == 0 && k2 == 0 && next == 2 && (t[2].ob_state & SELECTED),
          "form_keybd: Tab to the next field, Return the default object and the end");

    /* radio buttons, an exit, a field */
    OBJECT m[6];
    m[0] = (OBJECT){ -1, 1, 5, G_BOX, 0, 0, { 0x1170 }, 0, 0, 200, 100 };
    for (int k = 1; k <= 3; k++)
        m[k] = (OBJECT){ (short)(k + 1), -1, -1, G_BUTTON, SELECTABLE | RBUTTON, 0, { .free_string = "R" },
                         (short)(k * 30), 10, 20, 16 };
    m[4] = (OBJECT){ 5, -1, -1, G_BUTTON, SELECTABLE | EXIT, 0, { .free_string = "X" }, 10, 50, 30, 16 };
    static char txt[4] = "", tmpl[] = "___", valid[] = "XXX";
    static TEDINFO te = { txt, tmpl, valid, 3, 0, 0, 0x1180, 0, 0, 4, 4 };
    m[5] = (OBJECT){ 0, -1, -1, G_FTEXT, EDITABLE | LASTOB, 0, { .tedinfo = &te }, 60, 50, 24, 16 };
    m[0].ob_x = 2000, m[0].ob_y = 2000;             /* (off the screen: drawn, not seen) */
    short nb;
    short b1 = form_button(m, 1, 1, &nb);
    short b2 = form_button(m, 2, 1, &nb);
    int radio = b1 == 1 && b2 == 1 && !(m[1].ob_state & SELECTED) && (m[2].ob_state & SELECTED) &&
                !(m[3].ob_state & SELECTED);
    short b3 = form_button(m, 4, 1, &nb);
    short n3 = nb;
    short b4 = form_button(m, 5, 1, &nb);
    check(radio && b3 == 0 && n3 == 4 && b4 == 1 && nb == 5,
          "form_button: radio buttons one at a time; an exit ends it; a field takes the cursor");

    /* MagiC's form_popup */
    OBJECT p[4];
    p[0] = (OBJECT){ -1, 1, 3, G_BOX, 0, 0, { (long)((1 << 16) | 0x1170) }, 0, 0, 80, 48 };
    const char *items[3] = { " One", " Two", " Three" };
    for (int k = 1; k <= 3; k++)
        p[k] = (OBJECT){ (short)(k < 3 ? k + 1 : 0), -1, -1, G_STRING, SELECTABLE | (k == 3 ? LASTOB : 0), 0,
                         { .free_string = (char *)items[k - 1] }, 0, (short)((k - 1) * 16), 80, 16 };
    before = screen();                      /* form_keybd's default drawn since, on the dialog's place */
    mouse_to(40 + 20, 40 + 16 + 8);
    check(screen() == before, "appl_tplay: the mouse moved, the cursor still hidden (graf_mouse M_OFF)");
    printf("G5D: popup click\n");
    short pk = form_popup(p, 40, 40);
    int same = screen() == before;
    printf("G5D = form_popup: %d, the screen %s\n", pk, same ? "as it was" : "changed");
    check(pk == 2 && same, "form_popup: the second item clicked; the screen as it was");

    printf("G5D: Return for xerr\n");
    short xe = form_xerr(5, "C:\\NOT\\THERE.TXT");
    check(xe == 1 && screen() == before, "form_xerr: the DOS's error with the file's name");

    rsrc_free();
    v_clsvwk(h);
    appl_exit();
    printf("G5D: %d failed\n", failed);
    return failed;
}
