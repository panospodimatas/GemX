/* OpenTOS -- G5g2's test: MagiC's window dialogs and list boxes (WDLG.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it (GEMVDI /X WDLG.PRG).  A
 * dialog in a window, run by the program's own event loop through
 * wdlg_evnt: a list box of twenty items showing five, an edited field,
 * OK.  The gate's QMP script clicks and types when it asks ("G5W: ..."),
 * the mouse put where it must by appl_tplay first: an item clicked, the
 * list scrolled by its arrow, a name typed (each key after AES.SLB has
 * said the last was taken, AESTRACE), OK.  Each check prints "G5W ok:
 * ..." or "G5W FAIL: ...".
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
    printf("G5W %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;

static uint32_t px(int x, int y)
{
    return g5px(x, y);
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

enum { ROOT_, LABEL, FIELD, LIST, IT0, IT1, IT2, IT3, IT4, UP, TRACK, THUMB, DOWN, OK_, CANCEL, NOBJ };

static char s_label[] = "Name:", s_ok[] = "OK", s_cancel[] = "Cancel";
static char text[17] = "", tmpl[17] = "________________", valid[17] = "XXXXXXXXXXXXXXXX";
static char shown[5][24];
static TEDINFO te = { text, tmpl, valid, IBM, 0, TE_LEFT, 0x1180, 0, 0, 17, 17 };
static OBJECT t[NOBJ] = {
    { -1, LABEL, CANCEL, G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, 320, 184 },
    { FIELD, -1, -1, G_STRING, 0, 0, { .free_string = s_label }, 8, 8, 48, 16 },
    { LIST, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &te }, 64, 8, 128, 16 },
    { UP, IT0, IT4, G_BOX, 0, 0, { .index = (1L << 16) | 0x1170 }, 8, 32, 200, 80 },
    { IT1, -1, -1, G_STRING, OF_TOUCHEXIT, 0, { .free_string = shown[0] }, 0, 0, 200, 16 },
    { IT2, -1, -1, G_STRING, OF_TOUCHEXIT, 0, { .free_string = shown[1] }, 0, 16, 200, 16 },
    { IT3, -1, -1, G_STRING, OF_TOUCHEXIT, 0, { .free_string = shown[2] }, 0, 32, 200, 16 },
    { IT4, -1, -1, G_STRING, OF_TOUCHEXIT, 0, { .free_string = shown[3] }, 0, 48, 200, 16 },
    { LIST, -1, -1, G_STRING, OF_TOUCHEXIT, 0, { .free_string = shown[4] }, 0, 64, 200, 16 },
    { TRACK, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = ('^' << 24) | (1L << 16) | 0x1180 }, 208, 32, 16, 16 },
    { DOWN, THUMB, THUMB, G_BOX, OF_TOUCHEXIT, 0, { .index = (1L << 16) | 0x1111 }, 208, 48, 16, 48 },
    { TRACK, -1, -1, G_BOX, OF_TOUCHEXIT, 0, { .index = (1L << 16) | 0x1171 }, 0, 0, 16, 16 },
    { OK_, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = ('v' << 24) | (1L << 16) | 0x1180 }, 208, 96, 16, 16 },
    { CANCEL, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT, 0, { .free_string = s_ok }, 232, 160, 72, 16 },
    { ROOT_, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_LASTOB, 0, { .free_string = s_cancel }, 232, 136, 72, 16 },
};

/* the list: twenty items, their names in data2 */
static LBOX_ITEM *items;
static LIST_BOX *box;
static int sets, slcts, slct_last = -1, inits, opens, init_code = -1, open_code = -1, edits, exit_obj = -1,
           exit_clicks = -1;
static LBOX_ITEM *slct_item;
static void *udata_seen;

static short set_item(LIST_BOX *b, OBJECT *tree, LBOX_ITEM *item, short obj, void *udata, GRECT *rect,
                      short first)
{
    (void)b, (void)rect, (void)first, (void)udata;
    sets++;
    snprintf(tree[obj].ob_spec.free_string, 24, " %s", item ? (char *)item->data2 : "");
    return obj;
}

static void slct_item_fn(LIST_BOX *b, OBJECT *tree, LBOX_ITEM *item, void *udata, short obj, short last)
{
    (void)b, (void)tree, (void)udata, (void)obj, (void)last;
    slcts++;
    slct_item = item;
    slct_last = last;
}

static short handler(DIALOG *d, EVNT *ev, short obj, short clicks, void *data)
{
    (void)ev, (void)data;
    switch (obj) {
    case HNDL_INIT:
        inits++;
        init_code = clicks;                 /* (the code comes in clicks' place) */
        return 1;
    case HNDL_OPEN:
        opens++;
        open_code = clicks;
        return 1;
    case HNDL_EDCH:
        edits++;
        return 1;
    case HNDL_CLSD:
        return 0;
    default:
        break;
    }
    if (obj < 0)
        return 1;
    udata_seen = wdlg_get_udata(d);
    if (obj == OK_ || obj == CANCEL) {
        exit_obj = obj, exit_clicks = clicks;
        return 0;                           /* the dialog ends */
    }
    lbox_do(box, (short)(obj | (clicks > 1 ? 0x8000 : 0)));     /* the list's own */
    return 1;
}

/* an object's middle on the screen */
static void middle(short obj, short *x, short *y)
{
    short ox, oy;
    objc_offset(t, obj, &ox, &oy);
    *x = (short)(ox + t[obj].ob_width / 2);
    *y = (short)(oy + t[obj].ob_height / 2);
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the keys taken, for the gate to wait on */
    short me = appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    g5_map(&fb, &pitch);         /* OpenTOS: Vsetscreen's, DISPLAY$'s on OpenTOS */

    for (int k = 19; k >= 0; k--) {
        LBOX_ITEM *i = calloc(1, sizeof(*i));
        char *name = malloc(16);
        snprintf(name, 16, "Item %02d", k + 1);
        i->data2 = name;
        i->next = items;
        items = i;
    }
    int udata = 1234;
    DIALOG *d = wdlg_create(handler, t, &udata, 7, NULL, 0);
    check(d && inits == 1 && init_code == 7, "wdlg_create: the handler's HNDL_INIT, with the code given");
    short wh = wdlg_open(d, "Dialog", NAME | MOVER | CLOSER, 100, 60, 8, NULL);
    short wx, wy, ww, whh;
    wind_get(wh, WF_WORKXYWH, &wx, &wy, &ww, &whh);
    OBJECT *gt = NULL;
    GRECT gr = { 0 };
    wdlg_get_tree(d, &gt, &gr);
    check(wh > 0 && opens == 1 && open_code == 8 && gt == t && gr.g_x == wx && gr.g_y == wy && gr.g_w == 320,
          "wdlg_open: a window, HNDL_OPEN with its code; the tree at its work area");
    short ctrl[5] = { LIST, UP, DOWN, TRACK, THUMB }, objs[5] = { IT0, IT1, IT2, IT3, IT4 };
    box = lbox_create(t, slct_item_fn, set_item, items, 5, 0, ctrl, objs, LBOX_VERT | LBOX_SNGL, 0, &udata, d,
                      0, 0, 0, 0);
    check(box && sets == 5 && !strcmp(shown[0], " Item 01") && !strcmp(shown[4], " Item 05") &&
              lbox_cnt_items(box) == 20 && lbox_get_visible(box) == 5,
          "lbox_create: five items set into their objects by SET_ITEM; twenty counted");

    /* the dialog's own loop: each answer through wdlg_evnt */
    int step = 0, drawn = 0, sel_dark = 0, ended = 0;
    short tx, ty;
    for (int k = 0; k < 600; k++) {
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | MU_TIMER, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                               ev.msg, 100, &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
        int redraw = (ev.mwhich & MU_MESAG) && ev.msg[0] == WM_REDRAW && ev.msg[3] == wh;
        if (!wdlg_evnt(d, &ev)) {
            ended = 1;                      /* the handler's 0, through wdlg_evnt */
            break;
        }
        if (step == 0 && redraw) {          /* drawn: the third item clicked */
            evnt_timer(100);
            short ox, oy;
            objc_offset(t, OK_, &ox, &oy);
            drawn = px(ox - 1, oy - 1) == 0 || px(ox, oy) == 0;
            middle(IT2, &tx, &ty);
            mouse_to(tx, ty);
            printf("G5W: click an item\n");
            step = 1;
        } else if (step == 1 && slcts) {
            evnt_timer(100);
            short ox, oy;
            objc_offset(t, IT2, &ox, &oy);
            sel_dark = px(ox + 2, oy + 2) == 0;
            middle(DOWN, &tx, &ty);
            mouse_to(tx, ty);
            printf("G5W: click down\n");
            step = 2;
        } else if (step == 2 && lbox_get_afirst(box) == 1) {
            printf("G5W: type a name\n");
            step = 3;
        } else if (step == 3 && !strcmp(text, "ABC")) {
            middle(OK_, &tx, &ty);
            mouse_to(tx, ty);
            printf("G5W: click OK\n");
            step = 4;
        }
    }
    printf("G5W = step %d, drawn %d, selected dark %d, first %d, \"%s\", exit %d (%d clicks)\n", step, drawn,
           sel_dark, lbox_get_afirst(box), text, exit_obj, exit_clicks);
    check(drawn, "WM_REDRAW: the dialog drawn by wdlg_evnt in its window");
    check(slcts == 1 && slct_item == lbox_get_item(box, 2) && slct_last == 0 && lbox_get_slct_idx(box) == 2 &&
              lbox_get_slct_item(box) == slct_item && sel_dark,
          "lbox_do: the item clicked selected, SLCT_ITEM told, drawn selected");
    check(lbox_get_afirst(box) == 1 && !strcmp(shown[0], " Item 02") && !strcmp(shown[4], " Item 06"),
          "lbox_do: the down arrow scrolled it by one, the items set again");
    check(!strcmp(text, "ABC") && edits >= 3, "wdlg_evnt: keys typed into the edited field, HNDL_EDCH");
    check(ended && exit_obj == OK_ && exit_clicks == 1, "wdlg_evnt: OK clicked, the handler's 0 ended the loop");
    short cursor = -1;
    check(udata_seen == &udata && wdlg_get_handle(d) == wh && wdlg_get_edit(d, &cursor) == FIELD && cursor == 3,
          "wdlg_get_udata, wdlg_get_handle, wdlg_get_edit: the dialog's");
    LBOX_ITEM *third = lbox_get_item(box, 2);
    check(lbox_get_idx(items, third) == 2 && lbox_get_tree(box) == t && lbox_get_udata(box) == &udata,
          "lbox_get_idx, lbox_get_tree, lbox_get_udata");
    lbox_ascroll_to(box, 15, NULL, NULL);
    short at15 = lbox_get_afirst(box);
    lbox_ascroll_to(box, 99, NULL, NULL);
    check(at15 == 15 && lbox_get_afirst(box) == 15 && !strcmp(shown[4], " Item 20"),
          "lbox_ascroll_to: to 15, and no further than the last five");

    short cx = -1, cy = -1, ox2, oy2, ow2, oh2;
    wind_get(wh, WF_CURRXYWH, &ox2, &oy2, &ow2, &oh2);
    short closed = wdlg_close(d, &cx, &cy);
    short top = -1, t2, t3, t4;
    wind_get(0, WF_TOP, &top, &t2, &t3, &t4);
    check(closed == 1 && cx == ox2 && cy == oy2 && top != wh, "wdlg_close: its window closed, where it was");
    lbox_free_items(box);
    check(lbox_cnt_items(box) == 0 && lbox_delete(box) == 1 && wdlg_delete(d) == 1,
          "lbox_free_items, lbox_delete, wdlg_delete");
    (void)me;
    v_clsvwk(h);
    appl_exit();
    printf("G5W: %d failed\n", failed);
    return failed;
}
