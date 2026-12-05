/* GemX -- AES.SLB's object library: trees drawn, searched and
 * changed (G5c, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A tree is read and written only through the accessors (objacc.h,
 * design.md §7): GemX's native objects here; M11's 16-bit trees in an
 * emulated program's memory will have their own behind the same names.
 *
 * Drawing is the program's own VDI.SLB, on the AES's workstation
 * (graf_handle's), in the AES's cell: the system font, Unifont, at 16
 * pixels (D97).  An object's colour word is GEM's: border colour 15-12,
 * text colour 11-8, replace (1) or transparent (0) text 7, fill pattern
 * 6-4 (0 hollow, 7 solid, the dithers between), interior colour 3-0; a
 * frame's thickness a signed byte, inward if positive, outward if
 * negative.  The 3D flags (AES 3.4) draw a raised or pressed edge in
 * objc_sysvar's colours.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "look.h"
#include "boxdraw.h"
#include "tosbox.h"
#include "objacc.h"

/* ---- a window's rectangles (MagiC's objc_wdraw and the others, G5e) ----------------- */

static short wclip;                         /* the window: what is drawn its visible parts only; 0 none */

void aes_objc_window(short whandle)
{
    wclip = whandle;
}

/* the window's rectangles that meet (x, y, w, h), clipped to it */
static int window_rects(short x, short y, short w, short h, GRECT *out, int max)
{
    GRECT r;
    int n = 0;
    for (wind_get_grect(wclip, WF_FIRSTXYWH, &r); r.g_w && r.g_h && n < max; wind_get_grect(wclip, WF_NEXTXYWH, &r)) {
        short x0 = r.g_x > x ? r.g_x : x, y0 = r.g_y > y ? r.g_y : y;
        short x1 = r.g_x + r.g_w < x + w ? r.g_x + r.g_w : x + w, y1 = r.g_y + r.g_h < y + h ? r.g_y + r.g_h : y + h;
        if (x1 > x0 && y1 > y0)
            out[n++] = (GRECT){ x0, y0, (short)(x1 - x0), (short)(y1 - y0) };
    }
    return n;
}

/* ---- the tree's shape ------------------------------------------------------------- */

short aes_objc_offset(OBJECT *t, short obj, short *x, short *y)
{
    int ax = 0, ay = 0;
    for (short i = obj; i != NIL; i = ob_parent(t, i)) {
        ax += t[i].ob_x;
        ay += t[i].ob_y;
    }
    *x = (short)ax;
    *y = (short)ay;
    return 1;
}

short aes_objc_add(OBJECT *t, short parent, short child)
{
    if (parent < 0 || child <= 0)
        return 0;
    t[child].ob_next = parent;
    if (t[parent].ob_tail == NIL) {
        t[parent].ob_head = t[parent].ob_tail = child;
    } else {
        t[t[parent].ob_tail].ob_next = child;
        t[parent].ob_tail = child;
    }
    return 1;
}

short aes_objc_delete(OBJECT *t, short obj)
{
    short p = ob_parent(t, obj);
    if (p == NIL)
        return 0;
    if (t[p].ob_head == obj) {
        if (t[p].ob_tail == obj)
            t[p].ob_head = t[p].ob_tail = NIL;
        else
            t[p].ob_head = t[obj].ob_next;
    } else {
        short i = t[p].ob_head;
        while (t[i].ob_next != obj)
            i = t[i].ob_next;
        t[i].ob_next = t[obj].ob_next;
        if (t[p].ob_tail == obj)
            t[p].ob_tail = i;
    }
    t[obj].ob_next = NIL;
    return 1;
}

/* objc_order: obj's place among its siblings -- 0 the first (drawn
 * first, under the others), -1 the last; n the nth. */
short aes_objc_order(OBJECT *t, short obj, short newpos)
{
    short p = ob_parent(t, obj);
    if (p == NIL || !aes_objc_delete(t, obj))
        return 0;
    t[obj].ob_next = p;                     /* (delete left it NIL) */
    if (newpos == -1 || t[p].ob_head == NIL) {
        if (t[p].ob_head == NIL) {
            t[p].ob_head = t[p].ob_tail = obj;
        } else {
            t[t[p].ob_tail].ob_next = obj;
            t[p].ob_tail = obj;
        }
        return 1;
    }
    if (newpos == 0) {
        t[obj].ob_next = t[p].ob_head;
        t[p].ob_head = obj;
        return 1;
    }
    short i = t[p].ob_head;
    for (int k = 1; k < newpos && i != t[p].ob_tail; k++)
        i = t[i].ob_next;
    if (i == t[p].ob_tail) {
        t[i].ob_next = obj;
        t[p].ob_tail = obj;
    } else {
        t[obj].ob_next = t[i].ob_next;
        t[i].ob_next = obj;
    }
    return 1;
}

/* ---- objc_sysvar's 3D values -------------------------------------------------------- */

static short lk3dind[2] = { 0, 1 }, lk3dact[2] = { 1, 0 };
static short indbutcol = LWHITE, actbutcol = LWHITE, backgrcol = LWHITE, ad3dval[2] = { 2, 2 };

short aes_objc_sysvar(short mode, short which, short in1, short in2, short *out1, short *out2)
{
    *out1 = *out2 = 0;
    switch (which) {
    case LK3DIND:
        if (mode == SV_SET)
            lk3dind[0] = in1, lk3dind[1] = in2;
        *out1 = lk3dind[0], *out2 = lk3dind[1];
        return 1;
    case LK3DACT:
        if (mode == SV_SET)
            lk3dact[0] = in1, lk3dact[1] = in2;
        *out1 = lk3dact[0], *out2 = lk3dact[1];
        return 1;
    case INDBUTCOL:
        if (mode == SV_SET)
            indbutcol = in1;
        *out1 = indbutcol;
        return 1;
    case ACTBUTCOL:
        if (mode == SV_SET)
            actbutcol = in1;
        *out1 = actbutcol;
        return 1;
    case BACKGRCOL:
        if (mode == SV_SET)
            backgrcol = in1;
        *out1 = backgrcol;
        return 1;
    case AD3DVAL:
        *out1 = ad3dval[0], *out2 = ad3dval[1];
        return 1;
    }
    return 0;
}

/* ---- drawing ------------------------------------------------------------------------ */

static short vh;                            /* the AES's workstation */
#include "aes_obfont.h"
int (*aes_obfont_hook)(void *tree, short obj, struct aes_obfont *f);
static struct aes_obfont own = AES_OBFONT_NONE;   /* the object being drawn's (AES Everywhere A6b) */
static short cell_w = 8, cell_h = 16;

/* The text's kinds (D53): the system font, Noto Sans 10pt, for strings,
 * buttons, titles and text that is not edited; the monospaced one, the
 * theme's (font.mono: Fira Code 10pt, D96; the system font, Unifont, the
 * AES's 8x16 cell, where it is not there), for editable fields, their
 * template's characters each a cell; the system font small; GEM's own
 * glyphs -- G_BOXCHAR's, the Atari's 01h-04h and 7Fh -- in the system
 * font, which has them. */
enum { TEXT_SYSTEM, TEXT_SMALL, TEXT_MONO, TEXT_GLYPH, TEXT_BOLD };

/* the system font's id on the AES's workstation: its fonts loaded once,
 * Noto Sans found by name (font 1, Unifont, if it is not there) */
static short system_id(void)
{
    static short id = -1, on = -1;
    if (id >= 0 && on == vh)
        return id;
    on = vh;
    id = 1;
    short n = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (!strcmp(name, "Noto Sans")) {
            id = f;
            break;
        }
    }
    return id;
}

/* the theme's monospace font on the AES's workstation, by its family's name (font.mono): its id and points, or
 * 0 -- the system font then */
static short mono_id(short *points)
{
    static short id = -1, on = -1;
    static char fam[64];
    const struct theme *t = look();
    if (id >= 0 && on == vh && !strcmp(fam, t->font[TF_MONO].family)) {
        *points = (short)t->font[TF_MONO].points;
        return id;
    }
    on = vh;
    id = 0;
    snprintf(fam, sizeof(fam), "%s", t->font[TF_MONO].family);
    size_t n = strncmp(fam, "Unifont", 7) && strncmp(fam, "Terminus", 8) ? strlen(fam) : 0;   /* font 1 (G5's) */
    short nf = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 2; k <= nf && n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (!strcmp(name, fam)) {          /* its regular style: the family's name alone (D99) */
            id = f;
            break;
        }
    }
    *points = (short)t->font[TF_MONO].points;
    return id;
}

static void text_font(int kind)
{
    if (own.font > 0 && kind != TEXT_GLYPH) {        /* the object's own font (AES Everywhere A6b) */
        short cw_, ch_, bw_, bh_, ha_, va_;
        vst_font(vh, own.font);
        vst_point(vh, own.points > 0 ? own.points : 10, &cw_, &ch_, &bw_, &bh_);
        vst_effects(vh, own.effects);
        vst_alignment(vh, 0, 5, &ha_, &va_);
        return;
    }
    short cw, ch, bw, bh, pts = 0, mono = kind == TEXT_MONO ? mono_id(&pts) : 0;
    if (mono > 0 && pts > 0) {                      /* the theme's monospace: Fira Code 10pt (D96) */
        vst_font(vh, mono);
        vst_point(vh, pts, &cw, &ch, &bw, &bh);
    } else if (kind == TEXT_SYSTEM || kind == TEXT_BOLD) {
        vst_font(vh, system_id());
        vst_point(vh, 10, &cw, &ch, &bw, &bh);
    } else {
        vst_font(vh, 1);
        if (kind == TEXT_SMALL)
            vst_height(vh, 6, &cw, &ch, &bw, &bh);
        else
            vst_point(vh, 12, &cw, &ch, &bw, &bh);  /* 16 pixels: the AES's 8x16 cell */
    }
    vst_effects(vh, kind == TEXT_BOLD ? 1 : 0);     /* thickened: the menu bar's first title (D130) */
    short ha, va;
    vst_alignment(vh, 0, 5, &ha, &va);              /* left, top */
}

/* a string's width in the system font, for what lays out text (the alerts) */
short aes_text_width(const char *s)
{
    vh = aes_screen_handle();
    text_font(TEXT_SYSTEM);
    short ext[8];
    vqt_extent(vh, (char *)s, ext);
    return ext[2];
}

static void bar(short x, short y, short w, short h, short pen, short pattern)
{
    if (w <= 0 || h <= 0)
        return;
    short p[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    vsf_color(vh, pen);
    if (pattern <= 0) {
        vsf_interior(vh, FIS_HOLLOW);
    } else if (pattern >= 7) {
        vsf_interior(vh, FIS_SOLID);
    } else {
        vsf_interior(vh, FIS_PATTERN);
        vsf_style(vh, pattern);
    }
    vsf_perimeter(vh, 0);
    vr_recfl(vh, p);
}

/* A frame t pixels thick around the rectangle, inward (t > 0) or outward. */
static void frame(short x, short y, short w, short h, int t, short pen)
{
    if (!t)
        return;
    if (t < 0) {
        x = (short)(x + t), y = (short)(y + t), w = (short)(w - 2 * t), h = (short)(h - 2 * t);
        t = -t;
    }
    bar(x, y, w, (short)t, pen, 7);
    bar(x, (short)(y + h - t), w, (short)t, pen, 7);
    bar(x, (short)(y + t), (short)t, (short)(h - 2 * t), pen, 7);
    bar((short)(x + w - t), (short)(y + t), (short)t, (short)(h - 2 * t), pen, 7);
}

static void text_at(short x, short y, const char *s, short pen, int replace)
{
    vst_color(vh, own.ink >= 0 ? own.ink : pen);
    vswr_mode(vh, replace ? MD_REPLACE : MD_TRANS);
    v_gtext(vh, x, y, (char *)s);
    vswr_mode(vh, MD_REPLACE);
}

static int gem_ways(void);
static short P(short gem_pen);

/* s in the rectangle by justification, centred vertically.  Replace mode's
 * ground is VDI's pen 0, GEM's white; in a theme of its own it is the
 * theme's white instead, filled first under the text drawn transparent (an
 * editable field's in a dark theme: light text on pen 0's white, unread) */
static void text_in(short x, short y, short w, short h, const char *s, int just, short pen, int replace,
                    int kind)
{
    text_font(kind);
    short ext[8];
    vqt_extent(vh, (char *)s, ext);
    short tw = ext[2], th = (short)(kind == TEXT_SMALL ? 8 : kind == TEXT_MONO || kind == TEXT_GLYPH ? cell_h : ext[5]);
    short tx = just == TE_RIGHT ? (short)(x + w - tw) : just == TE_CNTR ? (short)(x + (w - tw) / 2) : x;
    short ty = (short)(y + (h - th) / 2);
    if (replace && !gem_ways()) {               /* the text's ground, inside its object: a font taller than the
                                                 * box (GEMBENCH's one-line titles) leaves its frame alone */
        short by = ty > y ? ty : y, bh = (short)((ty + th < y + h ? ty + th : y + h) - by);
        if (bh > 0)
            bar(tx, by, tw, bh, P(WHITE), 7);
        replace = 0;
    }
    text_at(tx, ty, s, pen, replace);
}

/* TOS4's boxes (boxdraw.h, tosbox.h): their lines through the VDI, one palette entry
 * retuned for each colour */
static void box_put(void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    (void)ctx;
    if (w <= 0 || h <= 0)
        return;
    short rgb[3] = { box_level(c.r), box_level(c.g), box_level(c.b) };
    vs_color(vh, BOX_SCRATCH_PEN, rgb);
    bar((short)x, (short)y, (short)w, (short)h, BOX_SCRATCH_PEN, 7);
}

/* the TOS4 theme's boxes (box-style 2, tosbox.h): TOS 4's */
static int tos_style(void)
{
    return look_metric(TM_BOX_STYLE) == 2;
}

/* A raised (or, selected, pressed) 3D edge just inside the rectangle. */
static void edge3d(short x, short y, short w, short h, int pressed)
{
    if (tos_style()) {                                  /* TOS 4's ring; pressed, the face the shade */
        tos_bevel(box_put, NULL, x, y, w, h, pressed, look()->color[TC_BUTTON], pressed);
        return;
    }
    short lit = LOOK_PEN(TC_LIGHT), shade = LOOK_PEN(TC_DARK);     /* GEM's WHITE, LBLACK in its own */
    short light = pressed ? shade : lit, dark = pressed ? lit : shade;
    bar(x, y, w, 1, light, 7);
    bar(x, y, 1, h, light, 7);
    bar(x, (short)(y + h - 1), w, 1, dark, 7);
    bar((short)(x + w - 1), y, 1, h, dark, 7);
}

/* a 1-plane image at (x, y), its ones in pen (transparent) */
static void image(short x, short y, const short *data, int wb, int h, short pen, int bg_pen)
{
    MFDB src = { (void *)data, (short)(wb * 8), (short)h, (short)((wb + 1) / 2), 0, 1, 0, 0, 0 }, scr = { 0 };
    short pxy[8] = { 0, 0, (short)(wb * 8 - 1), (short)(h - 1), x, y, (short)(x + wb * 8 - 1), (short)(y + h - 1) };
    short pens[2] = { pen, (short)(bg_pen < 0 ? 0 : bg_pen) };
    vrt_cpyfm(vh, bg_pen < 0 ? MD_TRANS : MD_REPLACE, pxy, &src, &scr, pens);
}

/* The formatted text of an FTEXT: the template's underscores the text's
 * characters, the rest the template's. */
static void formatted(const TEDINFO *te, char *out, size_t n)
{
    const char *t = te->te_ptmplt, *s = te->te_ptext;
    size_t k = 0;
    for (; t && *t && k + 1 < n; t++) {
        if (*t != '_' || !s || !*s) {
            out[k++] = *t == '_' ? '_' : *t;
            continue;
        }
        do                                      /* N7j: the text UTF-8, a character a place */
            out[k++] = *s++;
        while (k + 1 < n && (*s & 0xC0) == 0x80);
    }
    out[k] = 0;
}

/* ---- the theme (G6c, D73) ---------------------------------------------------------- */

/* GEM's own ways -- a selected object inverted, a disabled one dotted --
 * when the theme's selection is GEM's black and white (the gem and
 * classic themes); else the theme's selection and dimmed colours */
static int gem_ways(void)
{
    const struct theme *t = look();
    int menu = look_in() != LOOK_OBJECTS;
    struct theme_rgba b = t->color[menu ? TC_SELECTION : TC_SELECTED];
    struct theme_rgba f = t->color[menu ? TC_SELECTION_TEXT : TC_SELECTED_TEXT];
    return !b.r && !b.g && !b.b && f.r == 255 && f.g == 255 && f.b == 255;
}

static short sel_pen(int text)
{
    if (look_in() != LOOK_OBJECTS)
        return LOOK_PEN(text ? TC_SELECTION_TEXT : TC_SELECTION);
    return LOOK_PEN(text ? TC_SELECTED_TEXT : TC_SELECTED);
}

/* a corner's inset on row i (0 the outermost) of a radius r */
static int corner_inset(int r, int i)
{
    if (i >= r)
        return 0;
    int d = 2 * (r - i) - 1, k = 0;                 /* the row's middle, in half pixels */
    while ((k + 1) * (k + 1) * 4 + d * d <= 4 * r * r)
        k++;
    return r - k;
}

/* a rectangle filled with its corners rounded by r */
static void rbar(short x, short y, short w, short h, int r, short pen)
{
    if (r <= 0 || w < 2 * r || h < 2 * r) {
        bar(x, y, w, h, pen, 7);
        return;
    }
    for (int i = 0; i < r; i++) {
        int in = corner_inset(r, i);
        bar((short)(x + in), (short)(y + i), (short)(w - 2 * in), 1, pen, 7);
        bar((short)(x + in), (short)(y + h - 1 - i), (short)(w - 2 * in), 1, pen, 7);
    }
    bar(x, (short)(y + r), w, (short)(h - 2 * r), pen, 7);
}

/* a button in a flat theme: its frame th pixels outside it and its ground
 * inside, corners rounded, in the theme's button colours */
static void flat_button(short x, short y, short w, short h, int th, int dflt, int sel)
{
    int r = look_metric(TM_BUTTON_RADIUS);
    short line = LOOK_PEN(dflt ? TC_BUTTON_DEFAULT_FRAME : TC_BUTTON_FRAME);
    short ground = LOOK_PEN(sel ? TC_BUTTON_SELECTED : dflt ? TC_BUTTON_DEFAULT : TC_BUTTON);
    rbar((short)(x - th), (short)(y - th), (short)(w + 2 * th), (short)(h + 2 * th), r + (r ? th - 1 : 0), line);
    rbar(x, y, w, h, r > 1 ? r - 1 : r, ground);
}

static short P(short gem_pen)
{
    return look_pen(gem_pen);
}

/* a box's fill: in a flat theme TOS 4's panel grey -- the 3D objects'
 * background colour, LWHITE unless objc_sysvar set another -- is the
 * theme's paper, as a dialog's panel; elsewhere GEM's colour */
static short F(short fill, int gem)
{
    if (!gem && fill == backgrcol && look_metric(TM_BEVEL) == 0)
        return LOOK_PEN(TC_PAPER);
    return P(fill);
}


/* ---- MagiC's object styles (WHITEBAK and ob_state's high byte), in the theme ------------------------
 * A string, fully underlined (the byte FFh) or one character of it (0-15: its index); a button that is a group's
 * frame with its title (FEh; CHECKED: the small font), a check box or a round radio button (bit 15; FFh: no
 * shortcut, else the shortcut's index in bits 8-14), or an exit button with its shortcut underlined.  CF-Lib,
 * WinDom and FlyDials draw these themselves unless appl_getinfo(13) says the AES does (it does: aes.c). */

#define MX_BOX 13                               /* a check box's and a radio disc's side (Windows 2000's) */

/* s in the rectangle, left or centred, as text_in puts it, with character ul underlined (-2: all of it) */
static void text_ul(short x, short y, short w, short h, const char *s, int just, short pen, int kind, int ul)
{
    text_in(x, y, w, h, s, just, pen, 0, kind);
    if (ul == -1 || !s || !*s)
        return;
    short ext[8];
    vqt_extent(vh, (char *)s, ext);
    short tw = ext[2], th = (short)(kind == TEXT_SMALL ? 8 : ext[5]);
    short tx = just == TE_CNTR ? (short)(x + (w - tw) / 2) : x, ty = (short)(y + (h - th) / 2);
    short ux = tx, uw = tw;
    if (ul >= 0) {
        int n = (int)strlen(s);
        if (ul >= n)
            return;
        char pre[256];
        int k = ul < (int)sizeof(pre) - 1 ? ul : (int)sizeof(pre) - 1;
        memcpy(pre, s, (size_t)k), pre[k] = 0;
        vqt_extent(vh, pre, ext);
        ux = (short)(tx + ext[2]);
        char one[2] = { s[ul], 0 };
        vqt_extent(vh, one, ext);
        uw = ext[2];
    }
    short uy = (short)(ty + th - 1);
    if (uy > y + h - 3)                         /* inside the frame: an 18-pixel button's last row was its edge, and
                                                 * the line went under it (Papyrus's questions) */
        uy = (short)(y + h - 3);
    bar(ux, uy, uw, 1, pen, 7);
}

/* a disc of diameter d at x, y, to the pixel */
static void disc(short x, short y, short d, short pen)
{
    int r2 = d * d;
    for (short i = 0; i < d; i++) {
        int dy = 2 * i + 1 - d, hw2 = r2 - dy * dy;
        short hw = 0;
        while ((hw + 1) * (hw + 1) <= hw2)
            hw++;
        short x0 = (short)((d - hw + 1) / 2), x1 = (short)((d + hw + 1) / 2);
        bar((short)(x + x0), (short)(y + i), (short)(x1 - x0), 1, pen, 7);
    }
}

/* a line two pixels thick (a tick's strokes) */
static void thick_line(short x0, short y0, short x1, short y1, short pen)
{
    short dx = (short)(x1 - x0), dy = (short)(y1 - y0);
    short n = (short)((dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy));
    for (short k = 0; k <= n; k++) {
        short px = (short)(x0 + (n ? (dx * k + (dx >= 0 ? n / 2 : -n / 2)) / n : 0));
        short py = (short)(y0 + (n ? (dy * k + (dy >= 0 ? n / 2 : -n / 2)) / n : 0));
        bar(px, py, 2, 2, pen, 7);
    }
}

/* a check box (st 1 ticked -- TOS 4's X in GemX --, 2 mixed) or a radio disc (st on) at x, y, in the theme's way:
 * a flat theme's rounded box and disc in the accent, TOS4's box and disc (TOS-X4's, D100),
 * TOS 4's sunken box and disc.  NappAES's check boxes and radios are these (D93) */
static void mx_mark(short x, short y, int radio, int st, int enabled)
{
    short d = MX_BOX;
    int on = st != 0, flat = look_metric(TM_BEVEL) == 0 && !gem_ways();
    short ink = enabled ? (flat ? LOOK_PEN(TC_INK) : P(BLACK)) : LOOK_PEN(TC_MENU_DISABLED);
    short ground = flat ? LOOK_PEN(TC_WINDOW) : P(WHITE);
    if (flat) {
        short line = LOOK_PEN(TC_SCROLL_LINE), accent = LOOK_PEN(TC_ACCENT), tick = LOOK_PEN(TC_SELECTED_TEXT);
        if (!enabled)
            line = accent = LOOK_PEN(TC_MENU_DISABLED);
        if (radio) {
            disc(x, y, d, on ? accent : line);
            disc((short)(x + 1), (short)(y + 1), (short)(d - 2), on ? accent : ground);
            if (on)
                disc((short)(x + 4), (short)(y + 4), (short)(d - 8), tick);
            return;
        }
        rbar(x, y, d, d, 3, on ? accent : line);
        rbar((short)(x + 1), (short)(y + 1), (short)(d - 2), (short)(d - 2), 2, on ? accent : ground);
        if (st == 1) {
            thick_line((short)(x + 3), (short)(y + 6), (short)(x + 5), (short)(y + 8), tick);
            thick_line((short)(x + 5), (short)(y + 8), (short)(x + 9), (short)(y + 3), tick);
        } else if (st == 2) {
            bar((short)(x + 3), (short)(y + d / 2 - 1), (short)(d - 6), 2, tick, 7);
        }
        return;
    }
    if (tos_style()) {
        if (radio)
            tos_radio(box_put, NULL, x, y, d, st, enabled);     /* 2: mixed, TOS-X4's bar */
        else
            tos_check(box_put, NULL, x, y, d, st, enabled);
        return;
    }
    if (radio) {
        disc(x, y, d, LOOK_PEN(TC_DARK));
        disc((short)(x + 1), (short)(y + 1), (short)(d - 2), ground);
        if (on)
            disc((short)(x + 4), (short)(y + 4), (short)(d - 8), ink);
        return;
    }
    bar(x, y, d, d, ground, 7);
    edge3d(x, y, d, d, 1);
    if (st == 1) {
        thick_line((short)(x + 3), (short)(y + 6), (short)(x + 5), (short)(y + 8), ink);
        thick_line((short)(x + 5), (short)(y + 8), (short)(x + 9), (short)(y + 3), ink);
    } else if (st == 2) {
        bar((short)(x + 3), (short)(y + d / 2 - 1), (short)(d - 6), 2, ink, 7);
    }
}

/* a MagiC-styled object, drawn: 1, or 0 for one of GEM's own */
static int magic_style(unsigned type, unsigned flags, unsigned state, OBSPEC sp, short x, short y, short w, short h)
{
    if (!(state & OS_WHITEBAK))
        return 0;
    unsigned us = (state >> 8) & 0xFF;
    int enabled = !(state & OS_DISABLED);
    short ink = enabled ? LOOK_PEN(TC_INK) : LOOK_PEN(TC_MENU_DISABLED);
    if (type == G_STRING && sp.free_string) {
        if (us == 0xFF || (us & 0xF0) == 0) {
            text_ul(x, y, w, h, sp.free_string, TE_LEFT, ink, 0, us == 0xFF ? -2 : (int)us);
            return 1;
        }
        return 0;
    }
    if (type != G_BUTTON || !sp.free_string)
        return 0;
    if (us == 0xFE) {                           /* a group's frame, its title over the top line */
        int kind = (state & OS_CHECKED) ? TEXT_SMALL : TEXT_SYSTEM;
        text_font(kind);
        short ext[8];
        vqt_extent(vh, (char *)sp.free_string, ext);
        short th = (short)(kind == TEXT_SMALL ? 8 : ext[5]), top = (short)(y + th / 2);
        if (tos_style()) {                      /* TOS-X4's frame: one line of #828282 */
            tos_frame(box_put, NULL, x, top, w, (short)(h - th / 2), TOS_BORDERS);
        } else {
            frame(x, top, w, (short)(h - th / 2), 1, LOOK_PEN(TC_DARK));
        }
        bar((short)(x + 6), y, (short)(ext[2] + 4), th, LOOK_PEN(TC_PAPER), 7);
        text_in((short)(x + 8), y, ext[2], th, sp.free_string, TE_LEFT, ink, 0, kind);
        return 1;
    }
    if (us & 0x80) {                            /* a check box or a radio button, its label after it */
        int radio = (flags & OF_RBUTTON) != 0, st = (state & OS_SELECTED) ? ((state & OS_CROSSED) ? 2 : 1) : 0;
        mx_mark(x, (short)(y + (h - MX_BOX) / 2), radio, st, enabled);   /* SELECTED|CROSSED: mixed (GemX's) */
        short tx = (short)(x + MX_BOX + 6);
        text_ul(tx, y, (short)(w - (tx - x)), h, sp.free_string, TE_LEFT, ink, 0, us == 0xFF ? -1 : (int)(us & 0x7F));
        return 1;
    }
    return 0;                                   /* an exit button: GEM's, its shortcut underlined after (draw_one) */
}

/* GemX's: one object of the given type, flags, state and ob_spec drawn at x, y (w by h), clipped to cx, cy, cw,
 * ch, as objc_draw draws it -- in the theme, MagiC's styles too.  The libraries that draw objects of their own
 * (WinDom's extended types, FlyDials' shortcut buttons, titles and frames) call it from their USERDEFs, so every
 * program looks the same (the system's theme) and their behaviour stays theirs. */
void ot_objc_styled(short x, short y, short w, short h, unsigned type, unsigned flags, unsigned state, long spec,
                    short cx, short cy, short cw, short ch)
{
    OBJECT o[1];
    memset(o, 0, sizeof(o));
    o[0].ob_next = o[0].ob_head = o[0].ob_tail = -1;
    o[0].ob_type = (unsigned short)type;
    o[0].ob_flags = (unsigned short)(flags | OF_LASTOB);
    o[0].ob_state = (unsigned short)state;
    o[0].ob_spec.index = spec;
    o[0].ob_x = x, o[0].ob_y = y, o[0].ob_width = w, o[0].ob_height = h;
    aes_objc_draw(o, 0, 0, cx, cy, cw, ch);
}

/* ---- a tab (ot_objc_styled's OT_G_TAB: WinDom's) in the theme -------------------------------------------------
 * A tab not chosen stands 3 pixels lower (under its page: higher); the chosen one is its whole height and reaches 2
 * pixels into its page, covering the page's edge so it opens into it.  TOS4's as TOS-X4 draws them (NappAES's
 * too): framed in #101010, the chosen one the face, the others #9e9e9e, their text dark; a flat
 * theme's names on the paper, the chosen one underlined in the accent; else TOS's light and dark. */
static void draw_tab(short x, short y, short w, short h, const char *s, unsigned state)
{
    int sel = (state & OS_SELECTED) != 0, off = (state & OS_DISABLED) != 0, down = (state & 0x8000) != 0;
    unsigned us = (state >> 8) & 0x7F;
    int ul = us == 0x7F ? -1 : (int)us;
    short top = sel ? y : (short)(y + (down ? 0 : 3)), th = sel ? (short)(h + 2) : (short)(h - 3);
    if (down && sel)
        top = (short)(y - 2);
    short ground = look_metric(TM_BEVEL) == 0 && !gem_ways() ? LOOK_PEN(TC_PAPER) : actbutcol;
    short ink = off ? LOOK_PEN(TC_MENU_DISABLED) : LOOK_PEN(TC_BUTTON_TEXT);
    short ty = sel ? (short)(down ? y : y) : top, tth = (short)(sel ? h : h - 3);
    if (tos_style()) {                          /* TOS-X4's: a frame of #101010, the chosen one open into its page */
        if (sel && !down) {
            tos_tab(box_put, NULL, x, top, w, th, 1);
        } else if (sel) {                       /* under its page: open at its top */
            tos_tab(box_put, NULL, x, top, w, th, 0);
            bar((short)(x + 1), top, (short)(w - 2), 3, LOOK_PEN(TC_BUTTON), 7);
        } else {
            tos_tab(box_put, NULL, x, top, w, th, 0);
        }
    } else if (look_metric(TM_BEVEL) == 0 && !gem_ways()) {
        bar(x, y, w, h, ground, 7);
        if (sel)
            bar(x, down ? y : (short)(y + h - 3), w, 3, LOOK_PEN(TC_ACCENT), 7);
        ty = y, tth = h;
    } else {
        short lit = gem_ways() ? P(BLACK) : LOOK_PEN(TC_LIGHT), shade = gem_ways() ? P(BLACK) : LOOK_PEN(TC_DARK);
        bar(x, top, w, th, ground, 7);
        bar(x, down ? (short)(top + th - 1) : top, w, 1, down ? shade : lit, 7);
        bar(x, top, 1, th, lit, 7);
        bar((short)(x + w - 1), top, 1, th, shade, 7);
    }
    text_ul(x, ty, w, tth, s, TE_CNTR, ink, 0, ul);
}

/* GEM's popup button (MagiC's, CF-Lib's): a box with text, SHADOWED and TOUCHEXIT.  In a theme of boxes
 * (TOS4's) it is that theme's popup instead -- a raised face, its text, the popup's arrow at its right -- and no
 * shadow: no box casts one there */
static int themed_boxes(void)
{
    return tos_style();                         /* TOS4's: its own selection black or not */
}

static int is_popup(unsigned type, unsigned flags, unsigned state)
{
    return themed_boxes() && (state & OS_SHADOWED) && (flags & OF_TOUCHEXIT) &&
           (type == G_BOXTEXT || type == G_FBOXTEXT);
}

/* s cut to w pixels in the system font, an ellipsis where it ends, as a combo box shows a long choice (Papyrus's
 * font popup: "Liberation Sans Narrow" in 100 pixels ran over the size popup beside it) */
static const char *fit(const char *s, short w, char *buf, size_t n)
{
    short ext[8];
    text_font(TEXT_SYSTEM);
    vqt_extent(vh, (char *)s, ext);
    if (ext[2] <= w)
        return s;
    size_t k = strlen(s);
    if (k > n - 4)
        k = n - 4;
    for (;;) {
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80)
            k--;                                /* back to a character's start (UTF-8) */
        while (k > 0 && s[k - 1] == ' ')
            k--;
        memcpy(buf, s, k);
        memcpy(buf + k, "\xE2\x80\xA6", 4);     /* U+2026 */
        if (k == 0)
            return s;                           /* an ellipsis alone says less than the text over the arrow */
        vqt_extent(vh, buf, ext);
        if (ext[2] <= w)
            return buf;
        k--;
    }
}

static void draw_popup(short x, short y, short w, short h, const char *s, int sel, int off)
{
    short aw = (short)(look_metric(TM_ARROW_W) > 0 ? look_metric(TM_ARROW_W) : 18);   /* the arrow's part */
    if (aw > w / 2)
        aw = (short)(w / 2);
    char cut[256];
    /* the text from x + 4 up to the arrow, cut only where it would run into it (its advance's last 2 pixels the
     * glyph's own spacing): TOS4's arrow a 7-pixel triangle in the middle of its part (tos_popup), so Papyrus's
     * "100 %" in 56 pixels whole, as before */
    short end = tos_style() ? (short)(w - aw + (aw - 9) / 2) : (short)(w - aw);
    s = fit(s, (short)(end - 4 + 2), cut, sizeof(cut));
    struct theme_rgba ink = off ? look()->color[TC_MENU_DISABLED] : look()->color[TC_BUTTON_TEXT];
    if (tos_style()) {                          /* TOS-X4's combo box button: white, GEM's shadow, GEM's arrow */
        tos_popup(box_put, NULL, x, y, w, h, aw, sel, !off);
        text_ul((short)(x + 4), y, (short)(w - aw - 8), (short)(h - 2), s, TE_LEFT,
                off ? LOOK_PEN(TC_MENU_DISABLED) : P(BLACK), 0, -1);
        return;
    }
    text_ul((short)(x + 4), y, (short)(w - aw - 6), h, s, TE_LEFT,
            off ? LOOK_PEN(TC_MENU_DISABLED) : LOOK_PEN(TC_BUTTON_TEXT), 0, -1);
}

/* the tabs' page (OT_G_TABPAGE) under them: raised (TOS-X4's, TOS's edges), or in a flat
 * theme the paper in the frame's colour */
static void draw_tabpage(short x, short y, short w, short h)
{
    int flat = look_metric(TM_BEVEL) == 0 && !gem_ways();
    short ground = flat ? LOOK_PEN(TC_PAPER) : actbutcol;
    bar(x, y, w, h, ground, 7);
    if (tos_style())
        tos_raised(box_put, NULL, x, y, w, h);
    else if (flat)
        frame(x, y, w, h, 1, LOOK_PEN(TC_BUTTON_FRAME));
    else
        edge3d(x, y, w, h, 0);
}

static void draw_one_(OBJECT *t, short i, short x, short y);
static void draw_one(OBJECT *t, short i, short x, short y)
{
    static const struct aes_obfont none = AES_OBFONT_NONE;
    own = none;
    if (aes_obfont_hook && !aes_obfont_hook(t, i, &own))
        own = none;
    draw_one_(t, i, x, y);
    own = none;
}

static void draw_one_(OBJECT *t, short i, short x, short y)
{
    unsigned type = ob_type(t, i), flags = ob_flags(t, i), state = ob_state(t, i);
    OBSPEC sp = ob_spec(t, i);
    short w = t[i].ob_width, h = t[i].ob_height;
    int sel = (state & OS_SELECTED) != 0;
    int threed = (flags & OF_FL3DACT) != 0;
    int gem = gem_ways();
    if (threed && !gem && look_metric(TM_BEVEL) == 0)
        threed = 0;                             /* a flat theme: TOS 4's 3D objects flat, its colours */
    /* the theme's selection, or dimmed text, instead of GEM's inversion and dots */
    short sbg = -1, tover = -1;
    /* a hollow, transparent box with no children of its own laid over other objects is a highlight: GEM inverts
     * what is under it, and so does the theme -- its selection's colour would cover it (Timeworks Publisher's tool
     * panel: a box over each tool's picture, the chosen tool's a black square) */
    int overlay = (type == G_IBOX || (type == G_BOX && !((unsigned long)sp.index & 0xF0u) &&
                                      !((unsigned long)sp.index & 0x80u))) && t[i].ob_head < 0;
    if (sel && !threed && !gem && !overlay && type != G_BUTTON && type != G_ICON && type != G_CICON &&
        type != G_IMAGE && type != G_USERDEF && type != G_EDIT) {
        sbg = sel_pen(0);
        tover = sel_pen(1);
    } else if ((state & OS_DISABLED) && !gem) {
        tover = LOOK_PEN(TC_MENU_DISABLED);
    }
    if (own.back >= 0 && sbg < 0 && !sel)        /* the object's own ground (AES Everywhere A6b) */
        sbg = own.back;
    int sel_done = sbg >= 0;
    if (type == OT_G_TAB) {                     /* GemX's, for WinDom's tabs (ot_objc_styled) */
        if (sp.free_string)
            draw_tab(x, y, w, h, sp.free_string, state);
        return;
    }
    if (type == OT_G_TABPAGE) {
        draw_tabpage(x, y, w, h);
        return;
    }
    if (magic_style(type, flags, state, sp, x, y, w, h))
        return;                                 /* MagiC's styles: their selection their own */
    switch (type) {
    case G_BOX:
    case G_IBOX:
    case G_BOXCHAR: {
        unsigned long v = (unsigned long)sp.index;
        int ch = (int)((v >> 24) & 0xFF);
        int fr = (signed char)((v >> 16) & 0xFF);
        unsigned cw = (unsigned)(v & 0xFFFF);
        short border = (short)((cw >> 12) & 15), tpen = (short)((cw >> 8) & 15);
        short pat = (short)((cw >> 4) & 7), fill = (short)(cw & 15);
        if (sbg >= 0)
            bar(x, y, w, h, sbg, 7);
        else if (type != G_IBOX && !overlay) {  /* (a transparent hollow one leaves what is under it, as GEM) */
            if (threed && fill == WHITE && pat == 0)
                bar(x, y, w, h, (flags & OF_FL3DACT) == OF_FL3DIND ? indbutcol : actbutcol, 7);
            else if (pat == 0)
                bar(x, y, w, h, P(WHITE), 7);   /* hollow: pen 0, the theme's paper */
            else
                bar(x, y, w, h, F(fill, gem), pat);
        }
        frame(x, y, w, h, fr, P(border));
        if (threed)
            edge3d(x, y, w, h, sel);
        if (type == G_BOXCHAR && ch >= 1 && ch <= 4 && tos_style() && sbg < 0 &&
                   (pat == 0 || (threed && fill == WHITE))) {
            /* the TOS4 theme: the Atari's arrows (01h up, 02h down, 03h right, 04h left) as TOS 4 draws them, on
             * a plain or 3D box (a filled one keeps its glyph in its own colours: FlyDials' popups) */
            static const int dir[5] = { 0, 0, 1, 3, 2 };
            int off = (state & OS_DISABLED) != 0;
            tos_arrow(box_put, NULL, x, y, w, h, dir[ch], sel ? TOS_LIGHT : off ? TOS_SHADE : TOS_BLACK);
        } else if (type == G_BOXCHAR && ch) {
            /* GEM's system font, Terminus: its arrows, triangles and the
             * Atari's 01h-04h (the VDI's legacy set), which the UI font has not */
            char s[2] = { (char)ch, 0 };
            text_in(x, y, w, h, s, TE_CNTR, tover >= 0 ? tover : P(tpen), (cw & 0x80) != 0 && sbg < 0, TEXT_GLYPH);
        }
        break;
    }
    case G_TEXT:
    case G_BOXTEXT:
    case G_FTEXT:
    case G_FBOXTEXT: {
        TEDINFO *te = sp.tedinfo;
        if (!te)
            break;
        if (is_popup(type, flags, state)) {         /* GEM's popup button, the theme's popup */
            char pb[256];
            if (type == G_FBOXTEXT)
                formatted(te, pb, sizeof(pb));
            else
                strncpy(pb, te->te_ptext ? te->te_ptext : "", sizeof(pb) - 1), pb[sizeof(pb) - 1] = 0;
            const char *t = pb;
            while (*t == ' ')
                t++;
            draw_popup(x, y, w, h, t, sel, (state & OS_DISABLED) != 0);
            break;
        }
        unsigned cw = (unsigned short)te->te_color;
        short border = (short)((cw >> 12) & 15), tpen = (short)((cw >> 8) & 15);
        short pat = (short)((cw >> 4) & 7), fill = (short)(cw & 15);
        if (sbg >= 0)
            bar(x, y, w, h, sbg, 7);
        if (type == G_BOXTEXT || type == G_FBOXTEXT) {
            if (sbg < 0) {
                if (threed && fill == WHITE && pat == 0)
                    bar(x, y, w, h, (flags & OF_FL3DACT) == OF_FL3DIND ? indbutcol : actbutcol, 7);
                else if (pat == 0)
                    bar(x, y, w, h, P(WHITE), 7);
                else
                    bar(x, y, w, h, F(fill, gem), pat);
            }
        }
        char buf[256];
        if (type == G_FTEXT || type == G_FBOXTEXT)
            formatted(te, buf, sizeof(buf));
        else
            strncpy(buf, te->te_ptext ? te->te_ptext : "", sizeof(buf) - 1), buf[sizeof(buf) - 1] = 0;
        text_in(x, y, w, h, buf, te->te_just, tover >= 0 ? tover : P(tpen), (cw & 0x80) != 0 && sbg < 0,
                te->te_font == SMALL ? TEXT_SMALL
                : type == G_FTEXT || type == G_FBOXTEXT || te->te_font == GDOS_MONO ? TEXT_MONO   /* GDOS's
                  monospace: the Desktop's viewer and print queue, columns that line up */
                : TEXT_SYSTEM);
        if (type == G_BOXTEXT || type == G_FBOXTEXT) {  /* the frame and TOS 4's edge after the text, over it */
            frame(x, y, w, h, te->te_thickness, P(border));
            if (threed)
                edge3d(x, y, w, h, sel);
        }
        break;
    }
    case G_STRING:
    case G_TITLE:
        if (sbg >= 0)
            bar(x, y, w, h, sbg, 7);
        if (sp.free_string) {
            short pen = tover >= 0 ? tover : P(BLACK);
            const char *s = sp.free_string;
            short lx = x, lw = w;
            int kind = 0;
            if (type == G_TITLE && s[0] == '\x02') {   /* the bar's first title: bold */
                s++;
                kind = TEXT_BOLD;
            }
            if (type == G_STRING && s[0] == '\x01') {  /* a menu item (D130): its words a fixed 22 pixels in, past the check mark */
                s++;
                lx = (short)(x + 22), lw = (short)(w - 22);
            }
            const char *tab = type == G_STRING ? strchr(s, '\t') : NULL;
            const char *dash = s;
            while (type == G_STRING && *dash == '-')
                dash++;
            if (type == G_STRING && dash - s >= 3 && !*dash) {  /* a menu's line: across the whole box, its keys' column too */
                for (short xx = (short)(x + 2); xx < (short)(x + w - 2); xx = (short)(xx + 4))
                    bar(xx, (short)(y + h / 2), (short)(xx + 2 <= x + w - 2 ? 2 : x + w - 2 - xx), 1, pen, 7);
            } else if (tab) {                   /* ... and its key, in its column: 3 digits of pixels, then the key */
                char words[256];
                size_t n = (size_t)(tab - s);
                if (n >= sizeof(words))
                    n = sizeof(words) - 1;
                memcpy(words, s, n);
                words[n] = 0;
                int off = tab[1] >= '0' && tab[1] <= '9' ? (tab[1] - '0') * 100 + (tab[2] - '0') * 10 + (tab[3] - '0') : 0;
                text_in(lx, y, lw, h, words, TE_LEFT, pen, 0, 0);
                text_in((short)(x + off), y, (short)(w - off), h, tab + 4, TE_LEFT, pen, 0, 0);
            } else {
                text_in(lx, y, lw, h, s, TE_LEFT, pen, 0, kind);
            }
        }
        break;
    case G_BUTTON: {
        int dflt = (flags & OF_DEFAULT) != 0;
        int th = 1 + ((flags & OF_EXIT) != 0) + dflt;           /* GEM's rule */
        int ft = look_metric(dflt ? TM_BUTTON_DEFAULT_FRAME : TM_BUTTON_FRAME);
        int bev = threed || look_metric(TM_BEVEL) > 0;          /* Classic's buttons all 3D */
        short ink;
        if (bev) {
            bar(x, y, w, h, threed ? ((flags & OF_FL3DACT) == OF_FL3DIND ? indbutcol : actbutcol)
                                   : LOOK_PEN(TC_BUTTON), 7);
            frame(x, y, w, h, -th, LOOK_PEN(TC_BUTTON_FRAME));
            edge3d(x, y, w, h, sel);
            ink = LOOK_PEN(sel && tos_style() ? TC_BUTTON_SELECTED_TEXT : TC_BUTTON_TEXT);   /* TOS 4: light on the dark face */
            threed = 1;                                         /* pressed, not inverted */
        } else if (gem) {
            bar(x, y, w, h, LOOK_PEN(TC_BUTTON), 7);
            frame(x, y, w, h, -(ft ? ft : th), LOOK_PEN(dflt ? TC_BUTTON_DEFAULT_FRAME : TC_BUTTON_FRAME));
            ink = LOOK_PEN(TC_BUTTON_TEXT);
        } else {
            flat_button(x, y, w, h, ft ? ft : th, dflt, sel);
            ink = LOOK_PEN(sel ? TC_BUTTON_SELECTED_TEXT : dflt ? TC_BUTTON_DEFAULT_TEXT : TC_BUTTON_TEXT);
            sel_done = 1;
        }
        if (sp.free_string) {
            unsigned us = (state >> 8) & 0xFF;
            int ul = (state & OS_WHITEBAK) && (flags & OF_EXIT) && us < 0x80 ? (int)us : -1;   /* MagiC: the shortcut */
            text_ul(x, y, w, h, sp.free_string, TE_CNTR, (state & OS_DISABLED) && !gem ? tover : ink, 0, ul);
        }
        break;
    }
    case G_IMAGE: {
        BITBLK *b = sp.bitblk;
        /* selected: the theme's selection (GEM's inversion in its own themes) -- also a 3D one, which has no edge
         * to press: Papyrus's alignment buttons (images, FL3DBAK, a radio group) showed no choice at all */
        int isel = sel && !sel_done && !gem;
        if (isel)
            bar(x, y, w, h, sel_pen(0), 7);
        if (b && b->bi_pdata)
            image((short)(x + b->bi_x), (short)(y + b->bi_y), b->bi_pdata, b->bi_wb, b->bi_hl,
                  isel ? sel_pen(1) : b->bi_color, -1);
        if (sel && gem && threed) {
            vswr_mode(vh, MD_XOR);
            bar(x, y, w, h, BLACK, 7);
            vswr_mode(vh, MD_REPLACE);
        }
        if (isel)
            sel = 0;
        break;
    }
    case G_ICON:
    case G_CICON: {
        ICONBLK *ib = type == G_CICON ? (sp.ciconblk ? &sp.ciconblk->monoblk : NULL) : sp.iconblk;
        if (!ib)
            break;
        short fg = P((short)((ib->ib_char >> 12) & 15)), bg = (short)((ib->ib_char >> 8) & 15);
        bg = bg == WHITE ? LOOK_PEN(TC_WINDOW) : P(bg);     /* a name on a list's ground: GEM's and TOS's white */
        short tfg = fg, tbg = bg;
        if (sel) {                          /* selected: the colours swapped */
            short t2 = fg;
            fg = bg, bg = t2;
            tfg = gem ? fg : sel_pen(1), tbg = gem ? bg : sel_pen(0);   /* its name the theme's selection */
        }
        int wb = (ib->ib_wicon + 7) / 8;
        if (ib->ib_pmask)
            image((short)(x + ib->ib_xicon), (short)(y + ib->ib_yicon), ib->ib_pmask, wb, ib->ib_hicon, bg, -1);
        if (ib->ib_pdata)
            image((short)(x + ib->ib_xicon), (short)(y + ib->ib_yicon), ib->ib_pdata, wb, ib->ib_hicon, fg, -1);
        if (ib->ib_ptext && ib->ib_wtext > 0) {
            /* GEM's small font in a box of its size (a resource's 8 pixels);
             * the system font where the box has room for it (the Desktop's) */
            bar((short)(x + ib->ib_xtext), (short)(y + ib->ib_ytext), ib->ib_wtext, ib->ib_htext, tbg, 7);
            text_in((short)(x + ib->ib_xtext), (short)(y + ib->ib_ytext), ib->ib_wtext, ib->ib_htext, ib->ib_ptext,
                    TE_CNTR, tfg, 0, ib->ib_htext >= 16 ? TEXT_SYSTEM : TEXT_SMALL);
        }
        sel = 0;                            /* (its own way of being selected) */
        break;
    }
    case G_EDIT:                            /* MagiC's editor object (edit.c, G5g4) */
        aes_edit_draw(t, i, x, y, w, h);
        break;
    case G_USERDEF: {
        USERBLK *ub = sp.userblk;
        if (ub && ub->ub_code) {
            short cx, cy, cwd, chg;
            aes_objc_clip(&cx, &cy, &cwd, &chg);
            PARMBLK pb = { t, i, (short)state, (short)state, x, y, w, h, cx, cy, cwd, chg, ub->ub_parm };
            state = (unsigned short)ub->ub_code(&pb);   /* the states it leaves the AES to draw */
            sel = (state & OS_SELECTED) != 0;
        }
        break;
    }
    }
    /* the states GEM draws over an object */
    if (sel && !threed && !sel_done) {
        vswr_mode(vh, MD_XOR);
        bar(x, y, w, h, BLACK, 7);
        vswr_mode(vh, MD_REPLACE);
    }
    if (state & OS_CROSSED) {
        short l1[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
        short l2[4] = { x, (short)(y + h - 1), (short)(x + w - 1), y };
        vsl_color(vh, P(WHITE));
        v_pline(vh, 2, l1);
        v_pline(vh, 2, l2);
        vsl_color(vh, P(BLACK));
    }
    short mark = gem ? P(sel && !threed ? WHITE : BLACK) : tover >= 0 ? tover : P(BLACK);
    if (flags & OF_SUBMENU) {                       /* a submenu's: an arrow at its right */
        short a[6] = { (short)(x + w - 10), (short)(y + h / 2 - 4), (short)(x + w - 10), (short)(y + h / 2 + 4),
                       (short)(x + w - 6), (short)(y + h / 2) };
        vsf_color(vh, gem ? P((state & OS_SELECTED) ? WHITE : BLACK) : mark);
        vsf_interior(vh, FIS_SOLID);
        vsf_perimeter(vh, 0);
        v_fillarea(vh, 3, a);
    }
    if (state & OS_CHECKED) {
        short ck[6] = { (short)(x + 2), (short)(y + h / 2), (short)(x + 5), (short)(y + h / 2 + 3),
                        (short)(x + 10), (short)(y + h / 2 - 4) };
        vsl_color(vh, mark);                        /* on a selected one's inverted ground, white */
        v_pline(vh, 3, ck);
        vsl_color(vh, P(BLACK));
    }
    if (state & OS_OUTLINED) {
        frame(x, y, w, h, -3, P(WHITE));
        frame((short)(x - 3), (short)(y - 3), (short)(w + 6), (short)(h + 6), -1, LOOK_PEN(TC_DIALOG_FRAME));
    }
    if ((state & OS_SHADOWED) && !(themed_boxes() && (type == G_BOX || type == G_BOXTEXT || type == G_FBOXTEXT ||
                                                      type == G_BOXCHAR || (type == G_USERDEF && (flags & OF_TOUCHEXIT))))) {
        bar((short)(x + w + 1), (short)(y + 2), 2, h, P(BLACK), 7);
        bar((short)(x + 2), (short)(y + h + 1), w, 2, P(BLACK), 7);
    }
    if ((state & OS_DISABLED) && gem) {     /* dimmed: every other pixel white, as GEM did */
        vswr_mode(vh, MD_TRANS);
        vsf_color(vh, P(WHITE));
        vsf_interior(vh, FIS_PATTERN);
        vsf_style(vh, 4);
        short p[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
        vr_recfl(vh, p);
        vswr_mode(vh, MD_REPLACE);
    }
}

static short clip_x, clip_y, clip_w, clip_h;

void aes_objc_clip(short *x, short *y, short *w, short *h)
{
    *x = clip_x, *y = clip_y, *w = clip_w, *h = clip_h;
}

static void draw_tree(OBJECT *t, short i, int depth, short px, short py)
{
    if (ob_flags(t, i) & OF_HIDETREE)
        return;
    short x = (short)(px + t[i].ob_x), y = (short)(py + t[i].ob_y);
    draw_one(t, i, x, y);
    if (depth <= 0 || ob_head(t, i) == NIL)
        return;
    /* its children: within its box (objc_find finds them only there) and the caller's clip (AES Everywhere A3) */
    short ox = clip_x, oy = clip_y, ow = clip_w, oh = clip_h;
    short x1 = x > ox ? x : ox, y1 = y > oy ? y : oy;
    short x2 = (short)(x + t[i].ob_width < ox + ow ? x + t[i].ob_width : ox + ow);
    short y2 = (short)(y + t[i].ob_height < oy + oh ? y + t[i].ob_height : oy + oh);
    if (x2 <= x1 || y2 <= y1)
        return;
    short in[4] = { x1, y1, (short)(x2 - 1), (short)(y2 - 1) };
    clip_x = x1, clip_y = y1, clip_w = (short)(x2 - x1), clip_h = (short)(y2 - y1);
    vs_clip(vh, 1, in);
    for (short c = ob_head(t, i); c != NIL && c != i; c = ob_next(t, c))
        draw_tree(t, c, depth - 1, x, y);
    short back[4] = { ox, oy, (short)(ox + ow - 1), (short)(oy + oh - 1) };
    clip_x = ox, clip_y = oy, clip_w = ow, clip_h = oh;
    vs_clip(vh, 1, back);
}

short aes_objc_draw(OBJECT *t, short start, short depth_arg, short cx, short cy, short cw, short ch)
{
    if (wclip > 0) {                        /* each of the window's rectangles in turn */
        GRECT r[64];
        int n = window_rects(cx, cy, cw, ch, r, 64);
        short w = wclip;
        wclip = 0;
        for (int k = 0; k < n; k++)
            aes_objc_draw(t, start, depth_arg, r[k].g_x, r[k].g_y, r[k].g_w, r[k].g_h);
        wclip = w;
        return 1;
    }
    vh = aes_screen_handle();
    static int depth;                       /* a draw inside a USERDEF's (NappAES's, ot_objc_styled) */
    short outer[4] = { clip_x, clip_y, clip_w, clip_h };
    int nested = depth++ > 0;
    clip_x = cx, clip_y = cy, clip_w = cw, clip_h = ch;
    short clip[4] = { cx, cy, (short)(cx + cw - 1), (short)(cy + ch - 1) };
    vs_clip(vh, 1, clip);
    short px = 0, py = 0;
    short p = ob_parent(t, start);
    if (p != NIL)
        aes_objc_offset(t, p, &px, &py);
    v_hide_c(vh);
    draw_tree(t, start, depth_arg, px, py);
    v_show_c(vh, 1);
    depth--;
    if (nested) {                           /* the outer draw's clip again, for what it draws after */
        clip_x = outer[0], clip_y = outer[1], clip_w = outer[2], clip_h = outer[3];
        short oc[4] = { outer[0], outer[1], (short)(outer[0] + outer[2] - 1), (short)(outer[1] + outer[3] - 1) };
        vs_clip(vh, 1, oc);
    } else {
        vs_clip(vh, 0, clip);
    }
    return 1;
}

/* objc_find: the deepest object under (x, y) from start, depth levels
 * down; the last child drawn wins, as it is on top. */
/* hidden: MagiC's objc_xfind, the hidden ones and their children found too */
static short find(OBJECT *t, short i, int depth, short px, short py, short x, short y, int hidden)
{
    if (!hidden && (ob_flags(t, i) & OF_HIDETREE))
        return NIL;
    short ox = (short)(px + t[i].ob_x), oy = (short)(py + t[i].ob_y);
    if (x < ox || y < oy || x >= ox + t[i].ob_width || y >= oy + t[i].ob_height)
        return NIL;
    short found = i;
    if (depth > 0)
        for (short c = ob_head(t, i); c != NIL && c != i; c = ob_next(t, c)) {
            short f = find(t, c, depth - 1, ox, oy, x, y, hidden);
            if (f != NIL)
                found = f;
        }
    return found;
}

short aes_objc_find(OBJECT *t, short start, short depth, short x, short y)
{
    short px = 0, py = 0;
    short p = ob_parent(t, start);
    if (p != NIL)
        aes_objc_offset(t, p, &px, &py);
    return find(t, start, depth, px, py, x, y, 0);
}

short aes_objc_xfind(OBJECT *t, short start, short depth, short x, short y)
{
    short px = 0, py = 0;
    short p = ob_parent(t, start);
    if (p != NIL)
        aes_objc_offset(t, p, &px, &py);
    return find(t, start, depth, px, py, x, y, 1);
}

short aes_objc_change(OBJECT *t, short obj, short cx, short cy, short cw, short ch, short newstate, short redraw)
{
    set_state(t, obj, (unsigned short)newstate);
    if (!redraw)
        return 1;
    /* drawn again from the box behind it, in its rectangle (3 pixels more
     * for a frame or an outline): a string or a title has no ground of its
     * own, and drawn alone, let go of SELECTED, kept its inverted box (G5f's
     * pop-up) */
    short from = ob_parent(t, obj);
    while (from != NIL && (ob_type(t, from) & 0xFF) == G_IBOX && ob_parent(t, from) != NIL)
        from = ob_parent(t, from);
    if (from == NIL)
        from = obj;
    short x, y;
    GRECT r;
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    short x1 = (short)(x - 3 > cx ? x - 3 : cx), y1 = (short)(y - 3 > cy ? y - 3 : cy);
    short x2 = (short)(x + r.g_w + 3 < cx + cw ? x + r.g_w + 3 : cx + cw);
    short y2 = (short)(y + r.g_h + 3 < cy + ch ? y + r.g_h + 3 : cy + ch);
    if (x2 > x1 && y2 > y1)
        aes_objc_draw(t, from, MAX_DEPTH, x1, y1, (short)(x2 - x1), (short)(y2 - y1));
    return 1;
}

/* ---- objc_edit ---------------------------------------------------------------------- */

/* Whether c may stand where the validation character v is. */
static int valid(char v, long c)
{
    if (c >= 0x80)                          /* N7j: a character past ASCII -- a letter, as far as GEM can tell */
        return v != '9';
    switch (v) {
    case '9': return c >= '0' && c <= '9';
    case 'A': return (c >= 'A' && c <= 'Z') || c == ' ';
    case 'a': return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' ';
    case 'N': return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ';
    case 'n': return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ';
    case 'F': return c > ' ' && c < 0x7F && !strchr(":\\/", c);
    case 'P': return c > ' ' && c < 0x7F;
    case 'p': return c > ' ' && c < 0x7F && !strchr("*?", c);
    default: return c >= ' ';
    }
}

/* The text cursor: a line inverted before the idx'th character's place. */
static void field_cursor(OBJECT *t, short obj, short idx)
{
    TEDINFO *te = ob_spec(t, obj).tedinfo;
    short x, y;
    aes_objc_offset(t, obj, &x, &y);
    int k = 0, n = 0;
    for (const char *p = te->te_ptmplt; p && *p; p++, k++) {
        if (*p == '_') {
            if (n == idx)
                break;
            n++;
        }
    }
    vh = aes_screen_handle();
    text_font(te->te_font == SMALL ? TEXT_SMALL : TEXT_MONO);     /* an editable field's */
    char full[256];
    formatted(te, full, sizeof(full));
    short ext[8];
    vqt_extent(vh, full, ext);
    short w = t[obj].ob_width, h = t[obj].ob_height;
    short x0 = te->te_just == TE_RIGHT ? (short)(x + w - ext[2])
             : te->te_just == TE_CNTR ? (short)(x + (w - ext[2]) / 2) : x;
    short line[4] = { (short)(x0 + k * cell_w), (short)(y + (h - cell_h) / 2), (short)(x0 + k * cell_w),
                      (short)(y + (h - cell_h) / 2 + cell_h - 1) };
    vswr_mode(vh, MD_XOR);
    v_hide_c(vh);
    if (wclip > 0) {                        /* the window's rectangles: each once, so the XOR is */
        GRECT r[64];
        int n = window_rects(line[0], line[1], 1, (short)(line[3] - line[1] + 1), r, 64);
        for (int k = 0; k < n; k++) {
            short c[4] = { r[k].g_x, r[k].g_y, (short)(r[k].g_x + r[k].g_w - 1), (short)(r[k].g_y + r[k].g_h - 1) };
            vs_clip(vh, 1, c);
            v_pline(vh, 2, line);
        }
        vs_clip(vh, 0, line);
    } else {
        v_pline(vh, 2, line);
    }
    v_show_c(vh, 1);
    vswr_mode(vh, MD_REPLACE);
}

/* N7j: a field's UTF-8 -- its characters, the i'th's byte, a character's bytes */
static int u8_count(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

static int u8_at(const char *s, int i)
{
    int b = 0;
    for (; s[b] && i > 0; i--)
        for (b++; (s[b] & 0xC0) == 0x80; b++)
            ;
    return b;
}

static int u8_put(char *o, long u)
{
    if (u < 0x80) {
        o[0] = (char)u;
        return 1;
    }
    if (u < 0x800) {
        o[0] = (char)(0xC0 | u >> 6);
        o[1] = (char)(0x80 | (u & 0x3F));
        return 2;
    }
    o[0] = (char)(0xE0 | u >> 12);
    o[1] = (char)(0x80 | (u >> 6 & 0x3F));
    o[2] = (char)(0x80 | (u & 0x3F));
    return 3;
}

short aes_objc_edit(OBJECT *t, short obj, short key, short *idx, short kind)
{
    TEDINFO *te = ob_spec(t, obj).tedinfo;
    if (!te || !te->te_ptext)
        return 0;
    char *s = te->te_ptext;
    int len = (int)strlen(s), max = te->te_txtlen > 0 ? te->te_txtlen - 1 : 0;
    switch (kind) {
    case ED_INIT:
        *idx = (short)u8_count(s);                      /* N7j: characters, not bytes */
        field_cursor(t, obj, *idx);
        return 1;
    case ED_END:
        field_cursor(t, obj, *idx);
        return 1;
    case ED_CHAR: {
        /* N7j (D19's one keyboard path): the text is UTF-8 and idx counts characters; the key's character
         * is the server's Unicode (ot_key_char), so a Greek letter or a composed one goes in whole */
        int c = key & 0xFF, scan = (key >> 8) & 0xFF, n = u8_count(s), i = *idx > n ? n : *idx;
        long u = ot_key_char(key);
        int slots = 0;
        for (const char *p = te->te_ptmplt; p && *p; p++)
            slots += *p == '_';
        field_cursor(t, obj, *idx);                      /* off */
        if (c == 8) {                                   /* Backspace */
            if (i > 0) {
                int a = u8_at(s, i - 1), b = u8_at(s, i);
                memmove(s + a, s + b, (size_t)(len - b + 1));
                i--;
            }
        } else if (c == 0x7F || scan == 0x53) {         /* Delete */
            if (i < n) {
                int a = u8_at(s, i), b = u8_at(s, i + 1);
                memmove(s + a, s + b, (size_t)(len - b + 1));
            }
        } else if (c == 0x1B) {                         /* Escape: all of it */
            s[0] = 0;
            i = 0;
        } else if (!c && !u && scan == 0x4B) {          /* Left */
            if (i > 0)
                i--;
        } else if (!c && !u && scan == 0x4D) {          /* Right */
            if (i < n)
                i++;
        } else if (u >= ' ' && u != 0x7F && (!slots || n < slots)) {
            char v = te->te_pvalid && (int)strlen(te->te_pvalid) > i ? te->te_pvalid[i] : 'X';
            if ((v == 'A' || v == 'N') && u >= 'a' && u <= 'z')
                u -= 32;                                /* capitals: made so, then checked */
            char b[4];
            int k = u8_put(b, u);
            if (valid(v, u) && len + k <= max) {
                int a = u8_at(s, i);
                memmove(s + a + k, s + a, (size_t)(len - a + 1));
                memcpy(s + a, b, (size_t)k);
                i++;
            }
        }
        *idx = (short)i;
        short ox, oy;
        aes_objc_offset(t, obj, &ox, &oy);
        aes_objc_draw(t, obj, 0, ox, oy, t[obj].ob_width, t[obj].ob_height);
        field_cursor(t, obj, *idx);                      /* on */
        return 1;
    }
    }
    return 1;
}
