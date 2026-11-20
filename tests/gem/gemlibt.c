/* The NetBSD edition (N6e; the bare-metal edition's tests/gem/gemlibt.c) -- a program written for gemlib (<gem.h>, -lgem): the bare-metal edition's G10d
 * GEMTEST.PRG, GEMLIBT.PRG here (C9b6a: the bare-metal edition's GEMTEST.PRG is AES.SLB's).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The bare-metal edition: run from the console window by its tests/qemu/gem64.py, which clicks
 * the window's closer where "GEMTEST: window at" says it is (its
 * G9TEST.PRG found it over RFB).
 *
 * As the Atari's GNU C programs are written: its own global[] given to the
 * mt_ calls, gemlib's names and numbers, GRECTs, an object's colours set
 * by gemlib's bit fields.  It checks what it can itself ("GEMTEST n ok"),
 * then shows a window -- a red box drawn by objc_draw_grect in it -- that
 * G9TEST.PRG's GEMLIB script reads over RFB and closes by its closer.
 */
#include <gem.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static short my_global[AES_GLOBMAX];
static int fails, n;

static void check(int ok, const char *what)
{
    printf("GEMTEST %d %s: %s\n", ++n, ok ? "ok" : "not ok", what);
    fflush(stdout);
    if (!ok)
        fails++;
}

/* the window's contents: a white box with a red one inside, as a tree */
static OBJECT tree[2];

static void make_tree(const GRECT *work)
{
    memset(tree, 0, sizeof tree);
    tree[0].ob_next = -1;
    tree[0].ob_head = tree[0].ob_tail = 1;
    tree[0].ob_type = G_BOX;
    tree[0].ob_spec.index = 0x00001170L;        /* white, no frame */
    tree[0].ob_x = work->g_x;
    tree[0].ob_y = work->g_y;
    tree[0].ob_width = work->g_w;
    tree[0].ob_height = work->g_h;
    tree[1].ob_next = 0;
    tree[1].ob_head = tree[1].ob_tail = -1;
    tree[1].ob_type = G_BOX;
    tree[1].ob_flags = OF_LASTOB;
    tree[1].ob_spec.obspec.framesize = -1;      /* gemlib's bit fields */
    tree[1].ob_spec.obspec.framecol = G_BLACK;
    tree[1].ob_spec.obspec.textcol = G_BLACK;
    tree[1].ob_spec.obspec.textmode = 1;
    tree[1].ob_spec.obspec.fillpattern = 7;
    tree[1].ob_spec.obspec.interiorcol = G_RED;
    tree[1].ob_x = 20;
    tree[1].ob_y = 20;
    tree[1].ob_width = 120;
    tree[1].ob_height = 60;
}

int main(void)
{
    short apid = mt_appl_init(my_global);
    check(apid >= 0 && gl_apid == apid && my_global[2] == apid && aes_global[2] == apid &&
              my_global[0] == gl_ap_version && gl_ap_version >= 0x0400,
          "mt_appl_init with the program's own global[]: the ap_id there, in gl_apid and aes_global[]; "
          "gl_ap_version AES 4");

    GRECT a = { 10, 10, 100, 50 }, b = { 60, 30, 100, 50 }, c = { 300, 300, 5, 5 }, r;
    short pxy[4];
    r = b;
    int meet = rc_intersect(&a, &r);
    int miss = rc_intersect(&a, &c);
    grect_to_array(&a, pxy);
    array_to_grect(pxy, &c);
    check(meet && r.g_x == 60 && r.g_y == 30 && r.g_w == 50 && r.g_h == 30 && !miss && pxy[2] == 109 &&
              pxy[3] == 59 && rc_equal(&c, &a),
          "rc_intersect, grect_to_array, array_to_grect, rc_equal");

    check(MU_TIMER == 0x20 && WM_REDRAW == 20 && WF_WORKXYWH == 4 && G_RED == 2 && OS_WHITEBAK == 0x0040 &&
              !strcmp(FA_STOP, "[3]") && AES_WINDOW == 11 && NOT_D == 10 && NOT_S == 12 && G_SHORTCUT == 38,
          "gemlib's numbers: events, messages, window fields, colours, states, alerts, appl_getinfo, VDI modes, "
          "MagiC's types");

    GRECT desk, out, work;
    wind_get_grect(DESKTOP_HANDLE, WF_WORKXYWH, &desk);
    GRECT want = { (short)(desk.g_x + 40), (short)(desk.g_y + 40), 360, 220 };
    short kind = NAME | CLOSER | MOVER;
    short h = mt_wind_create(kind, desk.g_x, desk.g_y, desk.g_w, desk.g_h, my_global);
    wind_set_str(h, WF_NAME, " gemlib on GemX ");
    short opened = wind_open_grect(h, &want);
    wind_get_grect(h, WF_WORKXYWH, &work);
    wind_calc_grect(WC_BORDER, kind, &work, &out);
    short top = -1;
    wind_get_int(DESKTOP_HANDLE, WF_TOP, &top);
    printf("GEMTEST: window at %d,%d %dx%d\n", want.g_x, want.g_y, want.g_w, want.g_h);
    check(h > 0 && opened && rc_equal(&out, &want) && top == h,
          "wind_create, wind_open_grect, wind_get_grect, wind_calc_grect back to its border, wind_get_int(WF_TOP)");

    make_tree(&work);
    check(tree[1].ob_spec.index == 0x00FF11F2L,
          "gemlib's BFOBSPEC: the bit fields make TOS's word (frame -1, black, replace, solid red)");

    graf_mouse(ARROW, NULL);
    EVMULT_IN in = { MU_MESAG | MU_TIMER, 0, 0, 0, 0, { 0, 0, 0, 0 }, 0, { 0, 0, 0, 0 }, 30000, 0 };
    EVMULT_OUT ev;
    short msg[8];
    int drawn = 0, closed = 0;
    while (!closed) {
        time_t t0 = time(NULL);
        short e = evnt_multi_fast(&in, msg, &ev);
        if (e & MU_TIMER) {                  /* said, for the gate */
            printf("GEMTEST = the time ran out: events %x after %ld s\n", e, (long)(time(NULL) - t0));
            break;
        }
        if (e & MU_MESAG) {
            printf("GEMTEST = message %d for %d\n", msg[0], msg[3]);
            fflush(stdout);
        }
        if (!(e & MU_MESAG))
            continue;
        if (msg[0] == WM_REDRAW && msg[3] == h) {
            GRECT dirty = { msg[4], msg[5], msg[6], msg[7] }, g;
            wind_update(BEG_UPDATE);
            wind_get_grect(h, WF_FIRSTXYWH, &g);
            while (g.g_w && g.g_h) {
                if (rc_intersect(&dirty, &g))
                    objc_draw_grect(tree, ROOT, MAX_DEPTH, &g);
                wind_get_grect(h, WF_NEXTXYWH, &g);
            }
            wind_update(END_UPDATE);
            if (!drawn++)
                printf("GEMTEST: drawn at %d,%d\n", work.g_x, work.g_y);
        } else if (msg[0] == WM_CLOSED && msg[3] == h) {
            closed = 1;
        } else if (msg[0] == WM_MOVED && msg[3] == h) {
            GRECT m = { msg[4], msg[5], msg[6], msg[7] };
            wind_set_grect(h, WF_CURRXYWH, &m);
            wind_get_grect(h, WF_WORKXYWH, &work);
            tree[0].ob_x = work.g_x;
            tree[0].ob_y = work.g_y;
        }
    }
    check(drawn && closed, "evnt_multi_fast: WM_REDRAW drawn by objc_draw_grect, WM_CLOSED by its closer");
    wind_close(h);
    wind_delete(h);
    mt_appl_exit(my_global);
    printf("GEMTEST done, %d\n", fails);
    return fails;
}
