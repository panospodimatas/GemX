/* GemX -- G5f's test: menus and graf_* (MENUS.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it (GEMVDI /X MENUS.PRG).  The
 * gate's QMP script clicks, presses, moves and lets go when it asks
 * ("G5F: ..."), the mouse put where it must by appl_tplay first -- which,
 * moved onto a title, opens its menu as a person's would.  A menu bar of
 * GEM's shape, built here: menu_bar, MN_SELECTED and the title left
 * selected, menu_tnormal; menu_icheck, menu_ienable (a disabled item's
 * click nothing), menu_text; a submenu (menu_attach) and its item;
 * menu_register's name in the first menu and its AC_OPEN; menu_popup;
 * menu_istart, menu_settings; graf_rubberbox, graf_dragbox,
 * graf_watchbox, graf_slidebox followed through the mouse, each move and
 * release sent once AES.SLB has said the program follows the mouse from
 * where it is (AESTRACE); graf_growbox,
 * graf_shrinkbox, graf_movebox leaving the screen as it was; the bar
 * hidden.  Each check prints "G5F ok: ..." or "G5F FAIL: ...".
 */
#include "g5screen.h"     /* the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>

static int failed;
static short me;

static void check(int ok, const char *what)
{
    printf("G5F %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;
static int sw, sh;

static uint32_t px(int x, int y)
{
    return g5px(x, y);
}

static int dark(int x0, int y0, int x1, int y1)  /* pixels darker than a mid grey */
{
    int n = 0;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            uint32_t p = px(x, y);
            n += ((p >> 16) & 0xFF) + ((p >> 8) & 0xFF) + (p & 0xFF) < 3 * 128;
        }
    return n;
}

/* "File"'s left: GEM packs the titles after the first one against each other (D104; the tree had it at 100) and
 * moves its drop-down as far; menu_bar puts both in the program's tree, so objc_offset finds them */
static int file_x = 100;

/* the screen under the menu bar: the bar's clock may say another minute by the second look */
static uint64_t screen(void)
{
    uint64_t s = 0;
    for (int y = 19; y < sh; y++)
        for (int x = 0; x < sw; x++)
            s = s * 31 + px(x, y);
    return s;
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

/* a message of this type, the others passed over; 0 if none in ms */
static int wait_msg(short type, short m[8], long ms)
{
    for (long left = ms; left > 0; left -= 100) {
        short mx, my, mb, ks, key, clicks;
        short which = evnt_multi(MU_MESAG | MU_TIMER, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 100, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        if ((which & MU_MESAG) && m[0] == type)
            return 1;
    }
    return 0;
}

/* the button let go: a menu answers a click's press, and the gate holds
 * it a while -- the next step must not take its release for its own */
static void released(void)
{
    short x, y, b, ks;
    evnt_button(1, 1, 0, &x, &y, &b, &ks);
}

/* the gate presses; the mouse where it is then */
static void pressed(short *x, short *y)
{
    short b, ks;
    evnt_button(1, 1, 1, x, y, &b, &ks);
}

/* GEM's shape: the root; the bar, its active part, two titles; the
 * screen, a box for each title -- the first's: About, a line, six places
 * for the desk accessories */
enum {
    ROOT_, BAR, ACTIVE, T_DESK, T_FILE, SCREEN, B_DESK, ABOUT, LINE, ACC1, ACC2, ACC3, ACC4, ACC5, ACC6,
    B_FILE, OPEN, CHECK, DISABLED_, MORE, QUIT, NOBJ
};

static char s_desk[] = " Desk ", s_file[] = " File ", s_about[] = "  About menus...",
            s_line[] = "-----------------", s_acc[] = "  Desk Accessory ", s_open[] = "  Open...",
            s_check[] = "  Check me", s_dis[] = "  Disabled", s_more[] = "  More", s_quit[] = "  Quit  ^Q",
            s_red[] = "  Red", s_green[] = "  Green";

static OBJECT menu[NOBJ], sub[3];

static void build(void)
{
    short W = (short)sw, IW = 176, IH = 16;
    menu[ROOT_] = (OBJECT){ -1, BAR, SCREEN, G_IBOX, 0, 0, { .index = 0 }, 0, 0, W, (short)sh };
    menu[BAR] = (OBJECT){ SCREEN, ACTIVE, ACTIVE, G_BOX, 0, 0, { .index = 0x1100 }, 0, 0, W, 19 };
    menu[ACTIVE] = (OBJECT){ BAR, T_DESK, T_FILE, G_IBOX, 0, 0, { .index = 0 }, 0, 0, W, 19 };
    menu[T_DESK] = (OBJECT){ T_FILE, -1, -1, G_TITLE, 0, 0, { .free_string = s_desk }, 8, 1, 48, 17 };
    menu[T_FILE] = (OBJECT){ ACTIVE, -1, -1, G_TITLE, 0, 0, { .free_string = s_file }, 100, 1, 48, 17 };
    menu[SCREEN] = (OBJECT){ ROOT_, B_DESK, B_FILE, G_IBOX, 0, 0, { .index = 0 }, 0, 19, W, (short)(sh - 19) };
    menu[B_DESK] = (OBJECT){ B_FILE, ABOUT, ACC6, G_BOX, 0, 0, { .index = 0xFF1100 }, 8, 0, IW, 8 * IH };
    menu[ABOUT] = (OBJECT){ LINE, -1, -1, G_STRING, 0, 0, { .free_string = s_about }, 0, 0, IW, IH };
    menu[LINE] = (OBJECT){ ACC1, -1, -1, G_STRING, 0, OS_DISABLED, { .free_string = s_line }, 0, IH, IW, IH };
    for (int k = 0; k < 6; k++)
        menu[ACC1 + k] = (OBJECT){ (short)(k < 5 ? ACC1 + k + 1 : B_DESK), -1, -1, G_STRING, 0, 0,
                                   { .free_string = s_acc }, 0, (short)((2 + k) * IH), IW, IH };
    menu[B_FILE] = (OBJECT){ SCREEN, OPEN, QUIT, G_BOX, 0, 0, { .index = 0xFF1100 }, 100, 0, IW, 5 * IH };
    char *fs[5] = { s_open, s_check, s_dis, s_more, s_quit };
    for (int k = 0; k < 5; k++)
        menu[OPEN + k] = (OBJECT){ (short)(k < 4 ? OPEN + k + 1 : B_FILE), -1, -1, G_STRING,
                                   (unsigned short)(k == 4 ? OF_LASTOB : 0), 0, { .free_string = fs[k] }, 0,
                                   (short)(k * IH), IW, IH };
    sub[0] = (OBJECT){ -1, 1, 2, G_BOX, 0, 0, { .index = 0xFF1100 }, 0, 0, 120, 2 * IH };
    sub[1] = (OBJECT){ 2, -1, -1, G_STRING, 0, 0, { .free_string = s_red }, 0, 0, 120, IH };
    sub[2] = (OBJECT){ 0, -1, -1, G_STRING, OF_LASTOB, 0, { .free_string = s_green }, 0, IH, 120, IH };
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the mouse followed, for the gate to wait on */
    me = appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    sw = out[0] + 1, sh = out[1] + 1;
    g5_map(&fb, &pitch);         /* Vsetscreen's, DISPLAY$'s on the bare-metal edition */
    graf_mouse(M_OFF, NULL);
    build();
    short m[8];

    /* the bar */
    short shown = menu_bar(menu, MENU_SHOW);
    evnt_timer(200);
    check(shown && menu_bar(NULL, MENU_INQUIRE) == me && dark(4, 2, 96, 16) > 20,
          "menu_bar: the bar shown, its titles drawn (its name at the left, D123), this program's");
    short tx, ty, bx, by;
    objc_offset(menu, T_FILE, &tx, &ty);
    objc_offset(menu, B_FILE, &bx, &by);
    file_x = tx;
    printf("G5F = File at %d, its box at %d, its words' pixels %d\n", tx, bx, dark(tx, 3, tx + 40, 15));
    check(tx > 8 && tx < 100 && bx == tx && dark(tx, 3, tx + 40, 15) > 20,
          "menu_bar: the titles packed (D104), their places and their drop-downs' in the program's tree");

    /* a title, its menu, an item */
    mouse_to(file_x + 20, 8);                            /* onto "File": its menu opens */
    evnt_timer(300);
    mouse_to(file_x + 20, 19 + 8);                       /* onto "Open..." */
    printf("G5F: click open\n");
    int got = wait_msg(MN_SELECTED, m, 5000);
    released();
    evnt_timer(100);
    int inverted = dark(file_x, 3, file_x + 48, 15) > 300;
    printf("G5F = open: got %d, title %d, item %d, dark %d, state %d\n", got, got ? m[3] : -1, got ? m[4] : -1,
           dark(file_x, 3, file_x + 48, 15), menu[T_FILE].ob_state);
    {
        char prof[100];
        for (int c = 0; c < 99; c++)
            prof[c] = dark(c * 4, 2, c * 4 + 3, 16) ? '#' : '.';
        prof[99] = 0;
        printf("G5F = bar: %s\n", prof);
    }
    check(got && m[3] == T_FILE && m[4] == OPEN && inverted && (menu[T_FILE].ob_state & OS_SELECTED),
          "a title's menu opened by the mouse, an item clicked: MN_SELECTED, the title left selected");
    menu_tnormal(menu, T_FILE, 1);
    evnt_timer(200);
    check(dark(file_x, 3, file_x + 48, 15) < 300 && !(menu[T_FILE].ob_state & OS_SELECTED), "menu_tnormal: the title normal again");

    /* the items' states */
    menu_icheck(menu, CHECK, 1);
    menu_ienable(menu, DISABLED_, 0);
    menu_text(menu, OPEN, "  Load...");    /* copied over the item's own text, as GEM's */
    check((menu[CHECK].ob_state & OS_CHECKED) && (menu[DISABLED_].ob_state & OS_DISABLED) &&
              !strcmp(menu[OPEN].ob_spec.free_string, "  Load..."),
          "menu_icheck, menu_ienable, menu_text: the program's tree changed");
    mouse_to(file_x + 20, 8);
    evnt_timer(300);
    mouse_to(file_x + 20, 19 + 2 * 16 + 8);              /* onto "Disabled" */
    printf("G5F: click disabled\n");
    got = wait_msg(MN_SELECTED, m, 1500);
    released();
    evnt_timer(200);
    int title_dark = dark(file_x, 3, file_x + 48, 15);
    printf("G5F = closed: the title's dark pixels %d\n", title_dark);
    check(!got && title_dark < 300,
          "a disabled item: its click selects nothing, the menu closes, its title drawn normal again");
    mouse_to(file_x + 20, 8);
    evnt_timer(300);
    mouse_to(file_x + 20, 19 + 16 + 8);                  /* onto "Check me", a tick before it */
    printf("G5F: click checked\n");
    got = wait_msg(MN_SELECTED, m, 5000);
    released();
    check(got && m[4] == CHECK, "a checked item: MN_SELECTED");
    menu_tnormal(menu, T_FILE, 1);

    /* a submenu */
    MENU sm = { sub, 0, 1, 0, 0 }, q = { 0 };
    short att = menu_attach(ME_ATTACH, menu, MORE, &sm);
    short inq = menu_attach(ME_INQUIRE, menu, MORE, &q);
    check(att && inq && q.mn_tree == sub && q.mn_menu == 0 && (menu[MORE].ob_flags & OF_SUBMENU),
          "menu_attach: a submenu attached to an item, and inquired");
    mouse_to(file_x + 20, 8);
    evnt_timer(300);
    mouse_to(file_x + 20, 19 + 3 * 16 + 8);              /* onto "More": its submenu opens to its right */
    evnt_timer(300);
    mouse_to(file_x + 176 + 30, 19 + 3 * 16 + 16 + 8);  /* onto "Green" */
    printf("G5F: click submenu\n");
    got = wait_msg(MN_SELECTED, m, 5000);
    released();
    printf("G5F = submenu: %d, title %d, item %d\n", got, m[3], m[4]);
    check(got && m[3] == T_FILE && m[4] == 2, "a submenu's item: MN_SELECTED, its number in its own tree");
    menu_tnormal(menu, T_FILE, 1);

    /* a desk accessory's name: after the Calculator's (GEM.PRG /ACC started it, D123) */
    short calc = -1;
    for (int k = 0; k < 100 && (calc = appl_find("CALC")) < 0; k++)
        evnt_timer(100);
    evnt_timer(1000);                           /* its name registered */
    short id = menu_register(me, "My Tool");
    mouse_to(16, 8);                            /* onto the first title, the program's name (D83, D123) */
    evnt_timer(300);
    mouse_to(40, 19 + 3 * 16 + 8);              /* onto the second accessory: after About, the line, the Calculator */
    printf("G5F: click accessory\n");
    got = wait_msg(AC_OPEN, m, 5000);
    released();
    check(id >= 0 && got && m[4] == id, "menu_register: the name in the first menu; its click AC_OPEN");

    /* the Calculator (D123): a desk accessory, a process of its own -- opened from the first menu, 7 x 6 typed
     * (it says "CALC: = 42"), its window closed */
    mouse_to(16, 8);
    evnt_timer(300);
    mouse_to(40, 19 + 2 * 16 + 8);              /* onto the first accessory */
    printf("G5F: click calculator\n");
    short top = 0, towner = -1, d;
    for (int k = 0; k < 50 && (calc < 0 || towner != calc); k++) {
        evnt_timer(100);
        wind_get(0, WF_TOP, &top, &towner, &d, &d);
    }
    int opened = calc >= 0 && towner == calc;   /* its window on top: the button the Calculator's now */
    short wx = 0, wy = 0, ww = 0, wh = 0;
    if (opened)
        wind_get(top, WF_WORKXYWH, &wx, &wy, &ww, &wh);
    int drawn = 0;                              /* its keys' frames drawn */
    for (int k = 0; k < 300 && opened && (drawn = dark(wx, wy, wx + ww - 1, wy + wh - 1)) < 800; k++)
        evnt_timer(100);
    printf("G5F = calculator drawn: %d dark pixels in %d,%d %dx%d\n", drawn, wx, wy, ww, wh);
    printf("G5F: type a sum\n");
    evnt_timer(8000);                           /* the gate types 7 x 6 and Return, a key at a time */
    short cm[8] = { WM_CLOSED, me, 0, top, 0, 0, 0, 0 };
    if (opened)
        appl_write(calc, 16, cm);               /* as its closer would */
    for (int k = 0; k < 30 && towner == calc; k++) {
        evnt_timer(100);
        wind_get(0, WF_TOP, &top, &towner, &d, &d);
    }
    printf("G5F = calculator: ap %d, opened %d, closed %d\n", calc, opened, towner != calc);
    check(opened && towner != calc, "the Calculator: started with GEM, opened from the first menu, closed");

    /* menu_popup, menu_istart, menu_settings */
    MENU pm = { menu, B_FILE, CHECK, 0, 0 }, chosen = { 0 };
    mouse_to(300, 200);
    printf("G5F: click popup\n");
    short pr = menu_popup(&pm, 300, 200, &chosen);
    released();
    check(pr == 1 && chosen.mn_tree == menu && chosen.mn_item == CHECK, "menu_popup: the item at the place asked, clicked");
    short st = menu_istart(MIS_SETALIGN, sub, 0, 2), gt = menu_istart(MIS_GETALIGN, sub, 0, 0);
    MN_SET set = { 300, 9000, 200, 0, 20 }, got_set = { 0 };
    menu_settings(MN_SET_IT, &set);
    menu_settings(MN_INQUIRE, &got_set);
    check(st == 2 && gt == 2 && got_set.display == 300 && got_set.height == 20,
          "menu_istart and menu_settings: set and read back");

    /* graf_* following the mouse */
    short x0, y0, w, hh;
    mouse_to(100, 300);
    printf("G5F: press for rubberbox\n");
    pressed(&x0, &y0);
    printf("G5F: rubbering\n");
    graf_rubberbox(x0, y0, 4, 4, &w, &hh);
    printf("G5F = rubberbox from %d %d: %d by %d\n", x0, y0, w, hh);
    check(w == 51 && hh == 31, "graf_rubberbox: the outline to the mouse, its size when let go");
    short fx, fy;
    mouse_to(150, 350);
    printf("G5F: press for dragbox\n");
    pressed(&x0, &y0);
    printf("G5F: dragging\n");
    graf_dragbox(40, 20, 140, 340, 0, 19, (short)sw, (short)(sh - 19), &fx, &fy);
    printf("G5F = dragbox: %d %d\n", fx, fy);
    check(fx == 180 && fy == 350, "graf_dragbox: the box moved with the mouse");

    static char s_btn[] = "Watch";
    OBJECT wt[2] = { { -1, 1, 1, G_BOX, 0, 0, { .index = 0x1170 }, 400, 300, 200, 100 },
                     { 0, -1, -1, G_BUTTON, OF_SELECTABLE | OF_LASTOB, 0, { .free_string = s_btn }, 20, 20, 80, 20 } };
    mouse_to(450, 330);
    printf("G5F: press for watchbox\n");
    pressed(&x0, &y0);
    printf("G5F: watching\n");
    short in_at_end = graf_watchbox(wt, 1, OS_SELECTED, 0);
    check(in_at_end == 1 && (wt[1].ob_state & OS_SELECTED), "graf_watchbox: out and back in, let go on it: 1, selected");

    OBJECT sl[2] = { { -1, 1, 1, G_BOX, 0, 0, { .index = 0x1171 }, 300, 420, 200, 20 },
                     { 0, -1, -1, G_BOX, OF_LASTOB, 0, { .index = 0x1170 }, 0, 0, 20, 20 } };
    mouse_to(305, 425);
    printf("G5F: press for slidebox\n");
    pressed(&x0, &y0);
    printf("G5F: sliding\n");
    short pos = graf_slidebox(sl, 0, 1, 0);
    printf("G5F = slidebox: %d\n", pos);
    check(pos == 500, "graf_slidebox: the slider dragged half way: 500");

    /* boxes moving: the screen as it was after */
    uint64_t before = screen();
    graf_growbox(300, 200, 10, 10, 200, 150, 200, 100);
    graf_shrinkbox(200, 150, 200, 100, 300, 200, 10, 10);
    graf_movebox(50, 30, 100, 100, 300, 300);
    form_dial(FMD_GROW, 300, 200, 10, 10, 200, 150, 200, 100);
    check(screen() == before, "graf_growbox, graf_shrinkbox, graf_movebox, FMD_GROW: drawn, and the screen as it was");

    /* an item's key (D130): Ctrl+Q chooses Quit; Ctrl+1, whose control code is Ctrl+Q's (0x11), not -- a digit is
     * no letter (Papyrus's Ctrl+0, Plain, chose its Print too) */
    printf("G5F: press ctrl-1\n");
    int one = wait_msg(MN_SELECTED, m, 1500);
    if (one)
        menu_tnormal(menu, m[3], 1);
    printf("G5F: press ctrl-q\n");
    got = wait_msg(MN_SELECTED, m, 5000);
    if (got)
        menu_tnormal(menu, m[3], 1);
    printf("G5F = keys: ctrl-1 %d, ctrl-q %d item %d\n", one, got, got ? m[4] : -1);
    check(!one && got && m[3] == T_FILE && m[4] == QUIT,
          "an item's key: Ctrl+Q chooses Quit (MN_SELECTED), Ctrl+1 nothing (its code Ctrl+Q's, a digit no letter)");

    /* a title pointed at while the program holds the screen: not opened then, opened once it lets go, the pointer
     * still -- as TOS's screen manager does (HiSoft BASIC's editor holds it for its cursor: its menus opened only
     * when the pointer came while it did not, 2026-11-22) */
    mouse_to(300, 300);
    evnt_timer(300);
    wind_update(BEG_UPDATE);
    mouse_to(file_x + 20, 8);
    evnt_timer(500);
    int held_dark = dark(file_x, 3, file_x + 48, 15);
    wind_update(END_UPDATE);
    evnt_timer(500);
    int let_dark = dark(file_x, 3, file_x + 48, 15);
    mouse_to(file_x + 20, 19 + 8);                       /* onto "Open..." */
    printf("G5F: click open again\n");
    got = wait_msg(MN_SELECTED, m, 5000);
    released();
    if (got)
        menu_tnormal(menu, m[3], 1);
    printf("G5F = held: title dark %d while held, %d after; got %d item %d\n", held_dark, let_dark, got,
           got ? m[4] : -1);
    check(held_dark < 300 && let_dark > 300 && got && m[3] == T_FILE && m[4] == OPEN,
          "a title pointed at while the screen is held: its menu opens when the program lets go");
    evnt_timer(200);

    /* the bar hidden */
    menu_bar(menu, MENU_HIDE);
    evnt_timer(200);
    check(menu_bar(NULL, MENU_INQUIRE) == -1 && dark(60, 2, 100, 16) == 0, "menu_bar(MENU_HIDE): the bar empty");

    v_clsvwk(h);
    appl_exit();
    printf("G5F: %d failed\n", failed);
    return failed;
}
