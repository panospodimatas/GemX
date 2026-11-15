/* OpenTOS -- G5c's test: objects and resources (OBJECTS.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi.  GEM.PRG starts it (GEMVDI /X OBJECTS.PRG).
 * TEST.RSC and TESTPC.RSC, tools/g5/mkrsc.py's, beside it: loaded in
 * both byte orders and found the same; tree 0 drawn and read back from
 * DISPLAY$ -- the box, its frame, a string, the default button, the
 * formatted text, a box character, an image, an icon, a 3D button;
 * objc_find, objc_offset, objc_change, objc_edit; a tree made in memory
 * changed by objc_add, objc_delete and objc_order; rsrc_gaddr's kinds;
 * objc_sysvar.  Each check prints "G5C ok: ..." or "G5C FAIL: ...".
 */
#include "g5screen.h"     /* OpenTOS: the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("G5C %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static const uint8_t *fb;
static unsigned pitch;

static uint32_t at(int x, int y)
{
    return g5px(x, y);
}

static int ink(int x1, int y1, int x2, int y2, uint32_t bg)
{
    int n = 0;
    for (int y = y1; y <= y2; y++)
        for (int x = x1; x <= x2; x++)
            n += at(x, y) != bg;
    return n;
}

/* the ink's width in a box: its leftmost column to its rightmost */
static int ink_width(int x1, int y1, int x2, int y2, uint32_t bg)
{
    int l = -1, r = -1;
    for (int x = x1; x <= x2; x++)
        for (int y = y1; y <= y2; y++)
            if (at(x, y) != bg) {
                if (l < 0)
                    l = x;
                r = x;
                break;
            }
    return l < 0 ? 0 : r - l + 1;
}

#define CYAN_PX 0x00FFFF
#define WHITE_PX 0xFFFFFF

/* the same tree in both: types, flags, places, strings */
static int same_tree(OBJECT *a, OBJECT *b, int n)
{
    for (int i = 0; i < n; i++) {
        if (a[i].ob_next != b[i].ob_next || a[i].ob_type != b[i].ob_type || a[i].ob_flags != b[i].ob_flags ||
            a[i].ob_x != b[i].ob_x || a[i].ob_y != b[i].ob_y || a[i].ob_width != b[i].ob_width ||
            a[i].ob_height != b[i].ob_height)
            return 0;
        unsigned t = a[i].ob_type & 0xFF;
        if ((t == G_STRING || t == G_BUTTON) && strcmp(a[i].ob_spec.free_string, b[i].ob_spec.free_string))
            return 0;
        if (t == G_BOX && a[i].ob_spec.index != b[i].ob_spec.index)
            return 0;
    }
    return 1;
}

int main(void)
{
    short id = appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    g5_map(&fb, &pitch);         /* OpenTOS: Vsetscreen's, DISPLAY$'s on OpenTOS */

    /* both byte orders, the same */
    OBJECT pc[12];
    int lp = rsrc_load("TESTPC.RSC");
    OBJECT *t = NULL;
    rsrc_gaddr(R_TREE, 0, &t);
    if (lp && t)
        memcpy(pc, t, sizeof(pc));
    char pcstr[40] = "", pcold[40] = "", *old = NULL;
    if (lp && t)
        strncpy(pcstr, pc[1].ob_spec.free_string, sizeof(pcstr) - 1);
    if (lp && rsrc_gaddr(R_STRING, 1, &old) && old)
        strncpy(pcold, old, sizeof(pcold) - 1);
    int la = rsrc_load("TEST.RSC");
    rsrc_gaddr(R_TREE, 0, &t);
    printf("G5C = loaded: PC %d, ST %d; root %dx%d\n", lp, la, t ? t[0].ob_width : -1, t ? t[0].ob_height : -1);
    int same = lp && la && t && same_tree(t, pc, 11) && !strcmp(pcstr, "Hello, GEM");
    check(same && t[0].ob_width == 320 && t[0].ob_height == 192,
          "rsrc_load: an ST's .RSC and a PC's, the same tree; its places fixed to pixels, 8x16 a cell");
    if (!t) {
        printf("G5C: %d failed\n", failed + 16);
        return 1;
    }

    OBJECT *t1 = NULL;
    char *alert = NULL;
    BITBLK **fi = NULL;
    rsrc_gaddr(R_TREE, 1, &t1);
    rsrc_gaddr(R_STRING, 0, &alert);
    rsrc_gaddr(R_FRIMG, 0, &fi);
    check(t1 && t1[0].ob_type == G_BOX && alert && !strcmp(alert, "[1][An alert][OK]") && fi && *fi &&
              (*fi)->bi_wb == 1 && (*fi)->bi_hl == 8 && ((unsigned short *)(*fi)->bi_pdata)[0] == 0xFF00,
          "rsrc_gaddr: tree 1, the free string, the free image (its words in the program's order)");
    check(t[10].ob_x == 19 && t[10].ob_y == 112, "rsrc_obfix: 2 characters and 3 pixels: 19; 7 rows: 112");
    old = NULL;
    rsrc_gaddr(R_STRING, 1, &old);
    printf("G5C = old character sets: ST \"%s\", PC \"%s\"\n", old ? old : "", pcold);
    check(old && !strcmp(old, "Gr\xC3\xBC\xC3\x9F" "e") && !strcmp(pcold, "Gr\xC3\xBC\xC3\x9F" "e"),
          "rsrc_load: an old file's strings in its machine's set (an Atari's, a PC's code page 437) made UTF-8: "
          "Gr\xC3\xBC\xC3\x9F" "e");

    /* drawn */
    short rx = 0, ry = 16;
    t[0].ob_x = rx;
    t[0].ob_y = ry;
    graf_mouse(M_OFF, NULL);
    objc_draw(t, ROOT, MAX_DEPTH, 0, 0, 320, 240);
    check(at(rx, ry) == 0 && at(rx + 1, ry + 1) == 0 && at(rx + 2, ry + 2) == CYAN_PX && at(rx + 150, ry + 180) == CYAN_PX,
          "objc_draw: the box cyan, framed 2 pixels inward in black");
    check(ink(rx + 16, ry + 16, rx + 95, ry + 31, CYAN_PX) > 30, "a G_STRING: its ink in its place");
    short bx = (short)(rx + 240), by = (short)(ry + 144);
    check(at(bx - 1, by) == 0 && at(bx - 3, by + 5) == 0 && at(bx - 4, by + 5) == CYAN_PX && at(bx + 2, by + 2) == WHITE_PX &&
              ink(bx, by, bx + 63, by + 15, WHITE_PX) > 10,
          "the default exit button: white, its frame 3 outward, OK on it");
    check(ink(rx + 16, ry + 48, rx + 127, ry + 63, CYAN_PX) > 40, "a G_FTEXT: its template drawn, Name: ________");
    short cx = (short)(rx + 16), cy = (short)(ry + 80);
    check(at(cx, cy) == 0 && at(cx + 2, cy + 2) == WHITE_PX && ink(cx + 1, cy + 1, cx + 14, cy + 14, WHITE_PX) > 8,
          "a G_BOXCHAR: framed, white, its X");
    short ix = (short)(rx + 80), iy = (short)(ry + 80);
    int img = 1;
    for (int j = 0; j < 16; j++)
        for (int i = 0; i < 16; i++) {
            int on = ((j % 2 == 0 ? 0xAAAA : 0x5555) >> (15 - i)) & 1;
            img &= at(ix + i, iy + j) == (on ? 0u : CYAN_PX);
        }
    check(img, "a G_IMAGE: its 16x16 checker, every pixel, its zeros the box's");
    short icx = (short)(rx + 208 + 8), icy = (short)(ry + 64);
    check(at(icx, icy) == 0 && at(icx + 1, icy) == WHITE_PX && at(icx + 15, icy) == 0 && at(icx + 5, icy + 5) == 0 &&
              at(icx + 5, icy + 6) == WHITE_PX,
          "a G_ICON: its mask white, its data black");
    short dx = (short)(rx + 16), dy = (short)(ry + 144);
    check(at(dx + 5, dy) == WHITE_PX && at(dx + 5, dy + 15) != WHITE_PX && at(dx + 47, dy + 5) != WHITE_PX &&
              at(dx + 20, dy + 8) != CYAN_PX,
          "a 3D button: its light top edge, its dark bottom and right");

    /* found, offset */
    short ox, oy;
    objc_offset(t, 7, &ox, &oy);
    short f2 = objc_find(t, ROOT, MAX_DEPTH, (short)(bx + 30), (short)(by + 8));
    short f7 = objc_find(t, ROOT, MAX_DEPTH, (short)(ox + 4), (short)(oy + 4));
    short f4 = objc_find(t, ROOT, MAX_DEPTH, (short)(cx + 4), (short)(cy + 4));
    short fn = objc_find(t, ROOT, MAX_DEPTH, 330, 300);
    check(ox == rx + 160 + 8 && oy == ry + 80 && f2 == 2 && f7 == 0 && f4 == 4 && fn == -1,
          "objc_offset; objc_find: the button, not the hidden box (its parent's root), the box character, nothing");

    objc_change(t, 2, 0, 0, 0, 320, 240, SELECTED, 1);
    check(at(bx + 2, by + 2) == 0 && (t[2].ob_state & SELECTED), "objc_change: the button selected, drawn inverted");

    short idx = 0;
    objc_edit(t, 3, 0, &idx, ED_INIT);
    short i0 = idx;
    objc_edit(t, 3, 0x1E61, &idx, ED_CHAR);     /* a */
    objc_edit(t, 3, 0x3062, &idx, ED_CHAR);     /* b */
    objc_edit(t, 3, 0x0433, &idx, ED_CHAR);     /* 3: not a capital, refused */
    char typed[12];
    strcpy(typed, t[3].ob_spec.tedinfo->te_ptext);
    short i2 = idx;
    objc_edit(t, 3, 0x0E08, &idx, ED_CHAR);     /* Backspace */
    objc_edit(t, 3, 0, &idx, ED_END);
    printf("G5C = edit: %d, \"%s\" at %d, then \"%s\" at %d\n", i0, typed, i2, t[3].ob_spec.tedinfo->te_ptext, idx);
    check(i0 == 0 && !strcmp(typed, "AB") && i2 == 2 && !strcmp(t[3].ob_spec.tedinfo->te_ptext, "A") && idx == 1,
          "objc_edit: a and b as capitals, 3 refused by the validation, Backspace");

    /* a tree made here */
    OBJECT m[4];
    memset(m, 0, sizeof(m));
    m[0] = (OBJECT){ -1, -1, -1, G_BOX, 0, 0, { 0x1171 }, 0, 0, 100, 100 };
    for (int k = 1; k < 4; k++)
        m[k] = (OBJECT){ -1, -1, -1, G_BOX, 0, 0, { 0x1171 }, (short)(k * 10), 0, 5, 5 };
    objc_add(m, 0, 1);
    objc_add(m, 0, 2);
    objc_add(m, 0, 3);
    int added = m[0].ob_head == 1 && m[0].ob_tail == 3 && m[1].ob_next == 2 && m[3].ob_next == 0;
    objc_order(m, 3, 0);
    int ordered = m[0].ob_head == 3 && m[3].ob_next == 1 && m[0].ob_tail == 2;
    objc_delete(m, 1);
    int deleted = m[0].ob_head == 3 && m[3].ob_next == 2 && m[2].ob_next == 0;
    check(added && ordered && deleted, "objc_add, objc_order, objc_delete: the children's list as they say");

    short s1, s2, b1, b2;
    objc_sysvar(SV_INQUIRE, LK3DIND, 0, 0, &s1, &s2);
    objc_sysvar(SV_SET, BACKGRCOL, CYAN, 0, &b1, &b2);
    objc_sysvar(SV_INQUIRE, BACKGRCOL, 0, 0, &b1, &b2);
    check(s1 == 0 && s2 == 1 && b1 == CYAN, "objc_sysvar: the 3D look inquired and set");

    /* the fonts (D53): strings in Noto Sans, proportional; an edited field monospaced */
    char tmpl[] = "________", valid[] = "XXXXXXXX", text[] = "iiiiiiii";
    TEDINFO te = { text, tmpl, valid, IBM, 0, 0, 0x1180, 0, 0, 9, 9 };
    OBJECT f[4];
    memset(f, 0, sizeof(f));
    f[0] = (OBJECT){ -1, 1, 3, G_BOX, 0, 0, { 0x1170 }, 0, 280, 320, 80 };
    f[1] = (OBJECT){ 2, -1, -1, G_STRING, 0, 0, { 0 }, 8, 8, 160, 16 };
    f[2] = (OBJECT){ 3, -1, -1, G_STRING, 0, 0, { 0 }, 8, 32, 160, 16 };
    f[3] = (OBJECT){ 0, -1, -1, G_FTEXT, LASTOB, 0, { 0 }, 8, 56, 160, 16 };
    f[1].ob_spec.free_string = "iiiiiiii";
    f[2].ob_spec.free_string = "WWWWWWWW";
    f[3].ob_spec.tedinfo = &te;
    graf_mouse(M_OFF, NULL);
    objc_draw(f, ROOT, MAX_DEPTH, 0, 280, 320, 80);
    int wi = ink_width(0, 288, 200, 303, WHITE_PX), wW = ink_width(0, 312, 200, 327, WHITE_PX);
    int wf = ink_width(0, 336, 200, 351, WHITE_PX);
    printf("G5C = fonts: iiiiiiii %d pixels, WWWWWWWW %d, the field's iiiiiiii %d\n", wi, wW, wf);
    check(wi > 0 && wW > 2 * wi && wf >= 7 * 8 + 1 && wf <= 8 * 8,
          "the system font: strings proportional (Noto Sans), an editable field's text monospaced, 8 a cell (D53)");

    graf_mouse(M_ON, NULL);
    rsrc_free();
    appl_exit();
    (void)id;
    (void)vh;
    printf("G5C: %d failed\n", failed);
    return failed;
}
