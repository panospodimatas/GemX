/* GemX -- GEM.PRG's windows and screen manager (the bare-metal edition's G5e, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The window list is the server's: each window's owner, kind, place,
 * name and info line, sliders; the open ones in an order, the top first.
 * It draws their frames (wframe.h's parts) and the desktop under them
 * on its own workstation, and tells the programs what to draw in their
 * work areas: WM_REDRAW with the rectangle to redraw, which a program
 * draws through its window's rectangle list (wind_get's WF_FIRSTXYWH,
 * WF_NEXTXYWH) -- the parts of the work area no window above covers.
 *
 * The screen manager: a press on a window that is not the top one sends
 * its owner WM_TOPPED; on the top one's parts, WM_CLOSED, WM_FULLED,
 * WM_ARROWED (a line or a page), and dragging the title bar, the sizer
 * or a slider draws an outline that follows the mouse and sends
 * WM_MOVED, WM_SIZED, WM_VSLID or WM_HSLID when the button is let go.
 * The program then sets what it wants (wind_set).  A press on the work
 * area is the program's.  While a program holds the screen
 * (wind_update's BEG_UPDATE) a press on a frame waits until it lets go;
 * while one holds the mouse (BEG_MCTRL) every press is that one's.
 *
 * The keys go to the top window's owner (the focus).
 */
#include <string.h>
#include <vdi.h>
#include "gemsrv.h"
#include "look.h"
#include "boxdraw.h"
#include "tosbox.h"
#include "wframe.h"

/* appl_control's (MagiC; aes.h's the same) */
#define APC_HIDE        10
#define APC_SHOW        11
#define APC_TOP         12
#define APC_HIDENOT     13
#define APC_INFO        14
#define APCI_HIDDEN     0x01

#define WMAX            64                  /* handle 0 the desktop */
#define RLMAX           128

#define WM_REDRAW       20
#define WM_TOPPED       21
#define WM_CLOSED       22
#define WM_FULLED       23
#define WM_ARROWED      24
#define WM_HSLID        25
#define WM_VSLID        26
#define WM_SIZED        27
#define WM_MOVED        28
#define WM_UNTOPPED     30
#define WM_ONTOP        31
#define WM_WHEEL        345                 /* XaAES's: the mouse's wheel (wind_wheel) */

#define WA_UPPAGE       0
#define WA_DNPAGE       1
#define WA_UPLINE       2
#define WA_DNLINE       3
#define WA_LFPAGE       4
#define WA_RTPAGE       5
#define WA_LFLINE       6
#define WA_RTLINE       7

#define WF_KIND         1
#define WF_NAME         2
#define WF_INFO         3
#define WF_WORKXYWH     4
#define WF_CURRXYWH     5
#define WF_PREVXYWH     6
#define WF_FULLXYWH     7
#define WF_HSLIDE       8
#define WF_VSLIDE       9
#define WF_TOP          10
#define WF_FIRSTXYWH    11
#define WF_NEXTXYWH     12
#define WF_NEWDESK      14
#define WF_HSLSIZE      15
#define WF_VSLSIZE      16
#define WF_SCREEN       17
#define WF_OWNER        20
#define WF_BOTTOM       25
#define WF_WHEEL        40                  /* XaAES's: on, and how the wheel comes */
#define WF_STATUSBAR    0x4758              /* GemX's: the program's status bar, its height (wframe.h) */
#define WHEEL_MESAG     0                   /* WM_WHEEL */
#define WHEEL_ARROWED   1                   /* WM_ARROWED, a line at a time */
#define WHEEL_SLIDER    2                   /* WM_VSLID, WM_HSLID: the slider moved */

struct win {
    int16_t used, open, owner, kind;
    struct wrect cur, prev, full;           /* the frame's rectangles */
    char name[128], info[128];
    uint64_t name_p, info_p;                /* the program's own pointers, for wind_get */
    int16_t hslide, vslide, hsize, vsize;
    int16_t hidden;                         /* appl_control's: taken off the screen, open to its owner */
    int16_t wheel_set, wheel_mode;          /* WF_WHEEL said (its mode), else the window's kind chooses */
    int16_t status, grip;                   /* WF_STATUSBAR's: the bar's height, 0 none; as said, for wind_get */
};

static short noclip[4];                     /* vs_clip off: its corners unread */
static struct wrect screen, desk;          /* the screen; the windows' area (the desktop's work area) */
static struct wrect deskall;                /* the desktop: the screen below the menu bar */
static int desk_owner = -1;                 /* WF_NEWDESK's program (the Desktop, G6b), -1 none */
static int desk_prev = -1;                  /* the owner before it (the Desktop, while a GEM68 program has its
                                             * own desk, 2026-11-22): the desktop its again after */
static struct wrect desk_prev_area;         /* (its work area then) */
static struct win win[WMAX];
static int16_t order[WMAX];                 /* the open windows, the top first */
static int norder;

static struct {
    struct wrect r[RLMAX];
    int n, at;
} rl[GEM_SLOTS];                            /* each program's rectangle list, being walked */

static struct lock {
    int owner, count;
} upd = { -1, 0 }, mctrl = { -1, 0 };
static uint32_t ticket[GEM_SLOTS], tickets;  /* a held BEG_* call's place in the queue */

static struct {
    int kind;                               /* 0 none; 1 moving, 2 sizing, 3 the v slider, 4 the h slider */
    int h;
    int16_t x0, y0;                         /* the mouse at the press */
    struct wrect start, now;                /* the outline at the press, and drawn now */
    struct wrect track;                     /* a slider's */
} drag;

static struct {
    int on;
    int16_t x, y;
} deferred;                                 /* a press on a frame while a program held the screen */

/* ---- rectangles ---------------------------------------------------------------- */

static int isect(struct wrect a, struct wrect b, struct wrect *o)
{
    int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
    int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    int y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    if (x1 <= x0 || y1 <= y0 || a.w <= 0 || a.h <= 0 || b.w <= 0 || b.h <= 0)
        return 0;
    *o = (struct wrect){ (int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0) };
    return 1;
}

/* r less c: up to four pieces */
static int rsub(struct wrect r, struct wrect c, struct wrect out[4])
{
    struct wrect i;
    if (!isect(r, c, &i)) {
        out[0] = r;
        return 1;
    }
    int n = 0;
    if (i.y > r.y)                                                     /* above */
        out[n++] = (struct wrect){ r.x, r.y, r.w, (int16_t)(i.y - r.y) };
    if (i.y + i.h < r.y + r.h)                                         /* below */
        out[n++] = (struct wrect){ r.x, (int16_t)(i.y + i.h), r.w, (int16_t)(r.y + r.h - i.y - i.h) };
    if (i.x > r.x)                                                     /* left, beside it */
        out[n++] = (struct wrect){ r.x, i.y, (int16_t)(i.x - r.x), i.h };
    if (i.x + i.w < r.x + r.w)                                         /* right */
        out[n++] = (struct wrect){ (int16_t)(i.x + i.w), i.y, (int16_t)(r.x + r.w - i.x - i.w), i.h };
    return n;
}

static int place(int h)                     /* its place in the order, -1 closed */
{
    for (int k = 0; k < norder; k++)
        if (order[k] == h)
            return k;
    return -1;
}

/* its frame's parts */
static struct wf_parts layout(const struct win *w)
{
    return w->status > 0 ? wf_layout_status(w->kind, w->cur, w->status) : wf_layout(w->kind, w->cur);
}

/* The parts of r no window above h covers (h 0: the desktop, under all),
 * on the screen and below the menu bar; a window's in the work area too. */
static int vis(int h, struct wrect r, struct wrect *out, int max)
{
    struct wrect a;
    if (!isect(r, h ? screen : deskall, &a))
        return 0;
    if (h && !isect(a, desk, &a))
        return 0;
    int n = 1;
    out[0] = a;
    int above = h ? place(h) : norder;
    if (above < 0)
        return 0;
    for (int k = 0; k < above && n; k++) {
        struct wrect next[RLMAX];
        int m = 0;
        for (int j = 0; j < n; j++) {
            struct wrect piece[4];
            int p = rsub(out[j], win[order[k]].cur, piece);
            for (int q = 0; q < p && m < RLMAX; q++)
                next[m++] = piece[q];
        }
        n = m < max ? m : max;
        memcpy(out, next, (size_t)n * sizeof(struct wrect));
    }
    return n;
}

/* The parts of a, in h's work area, that its program draws: none of its frame's own there (WF_STATUSBAR's bars) */
static int vis_work(int h, struct wrect a, struct wrect *out, int max)
{
    struct wf_parts p = layout(&win[h]);
    struct wrect hole[8];
    int n = vis(h, a, out, max), holes = wf_holes(&p, hole);
    for (int k = 0; k < holes && n; k++) {
        struct wrect next[RLMAX];
        int m = 0;
        for (int j = 0; j < n; j++) {
            struct wrect piece[4];
            int q = rsub(out[j], hole[k], piece);
            for (int i = 0; i < q && m < RLMAX; i++)
                next[m++] = piece[i];
        }
        n = m < max ? m : max;
        memcpy(out, next, (size_t)n * sizeof(struct wrect));
    }
    return n;
}

/* ---- drawing ------------------------------------------------------------------- */

static void clip_to(struct wrect r)
{
    short c[4] = { r.x, r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1) };
    vs_clip(vh, 1, c);
}

static void fill(struct wrect r, short pen, short interior, short style)
{
    if (r.w <= 0 || r.h <= 0)
        return;
    short p[4] = { r.x, r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1) };
    vsf_color(vh, pen);
    vsf_interior(vh, interior);
    if (interior == FIS_PATTERN)
        vsf_style(vh, style);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    vr_recfl(vh, p);
}

static short pen(int tok)                   /* the theme's colour (G6c, D73) */
{
    return LOOK_PEN(tok);
}

static void outline_in(struct wrect r, short line)
{
    short p[10] = { r.x, r.y, (short)(r.x + r.w - 1), r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1),
                    r.x, (short)(r.y + r.h - 1), r.x, r.y };
    vsl_color(vh, line);
    vsl_width(vh, 1);
    vsl_type(vh, 1);
    v_pline(vh, 5, p);
}

/* TOS 4's 3D edges just inside r: lit above and left, shaded below and
 * right; pressed, the other way about */
static void box_put(void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    (void)ctx;
    if (w <= 0 || h <= 0)
        return;
    short rgb[3] = { box_level(c.r), box_level(c.g), box_level(c.b) };
    vs_color(vh, BOX_SCRATCH_PEN, rgb);
    fill((struct wrect){ (int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h }, BOX_SCRATCH_PEN, FIS_SOLID, 0);
}

/* a window part's colour: the theme's */
static short wpen(int tok)
{
    return pen(tok);
}

static void bevel(struct wrect r, int pressed)
{
    if (look_metric(TM_WINDOW_STYLE) == 2) {                    /* TOS-X4's frame parts (tosbox.h): TOS4 */
        tos_bevel(box_put, NULL, r.x, r.y, r.w, r.h, pressed, look()->color[TC_BUTTON], pressed);
        return;
    }
    short lit = pen(pressed ? TC_DARK : TC_LIGHT), shade = pen(pressed ? TC_LIGHT : TC_DARK);
    fill((struct wrect){ r.x, r.y, r.w, 1 }, lit, FIS_SOLID, 0);
    fill((struct wrect){ r.x, r.y, 1, r.h }, lit, FIS_SOLID, 0);
    fill((struct wrect){ r.x, (int16_t)(r.y + r.h - 1), r.w, 1 }, shade, FIS_SOLID, 0);
    fill((struct wrect){ (int16_t)(r.x + r.w - 1), r.y, 1, r.h }, shade, FIS_SOLID, 0);
}

/* a part: its ground, outlined in the frame's colour, raised by the
 * theme's bevel (Classic's) -- GEM's white box with black lines in its
 * own theme */
static void part(struct wrect r, int ground)
{
    if (r.w <= 0 || r.h <= 0)
        return;
    fill(r, wpen(ground), FIS_SOLID, 0);
    outline_in(r, pen(TC_WINDOW_FRAME));
    if (look_metric(TM_BEVEL) > 0 && r.w > 2 && r.h > 2)
        bevel((struct wrect){ (int16_t)(r.x + 1), (int16_t)(r.y + 1), (int16_t)(r.w - 2), (int16_t)(r.h - 2) }, 0);
}

/* a part's glyph, a box drawn inset in it: its ground, its lines the glyphs' */
static void glyph(struct wrect r, int inset, int ground, int line)
{
    struct wrect g = { (int16_t)(r.x + inset), (int16_t)(r.y + inset), (int16_t)(r.w - 2 * inset),
                       (int16_t)(r.h - 2 * inset) };
    if (g.w <= 0 || g.h <= 0)
        return;
    fill(g, wpen(ground), FIS_SOLID, 0);
    outline_in(g, wpen(line));
}

static void triangle(struct wrect r, int dir, short ink)    /* 0 up, 1 down, 2 left, 3 right */
{
    if (look_metric(TM_WINDOW_STYLE) == 2) {                    /* GEM's hollow arrow (tosbox.h): TOS4 */
        (void)ink;
        tos_arrow(box_put, NULL, r.x, r.y, r.w, r.h, dir, look()->color[TC_SCROLL_LINE]);
        return;
    }
    int cx = r.x + r.w / 2, cy = r.y + r.h / 2, s = 4;
    short p[6];
    switch (dir) {
    case 0: p[0] = (short)(cx - s), p[1] = (short)(cy + s / 2), p[2] = (short)(cx + s), p[3] = (short)(cy + s / 2),
            p[4] = (short)cx, p[5] = (short)(cy - s / 2 - 1); break;
    case 1: p[0] = (short)(cx - s), p[1] = (short)(cy - s / 2), p[2] = (short)(cx + s), p[3] = (short)(cy - s / 2),
            p[4] = (short)cx, p[5] = (short)(cy + s / 2 + 1); break;
    case 2: p[0] = (short)(cx + s / 2), p[1] = (short)(cy - s), p[2] = (short)(cx + s / 2), p[3] = (short)(cy + s),
            p[4] = (short)(cx - s / 2 - 1), p[5] = (short)cy; break;
    default: p[0] = (short)(cx - s / 2), p[1] = (short)(cy - s), p[2] = (short)(cx - s / 2), p[3] = (short)(cy + s),
             p[4] = (short)(cx + s / 2 + 1), p[5] = (short)cy; break;
    }
    vsf_color(vh, ink);
    vsl_color(vh, ink);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 1);
    v_fillarea(vh, 3, p);
}

/* the system font, Noto Sans (D53): GEM.PRG's workstation's fonts loaded
 * at the start, it found by name; font 1, Unifont, if not there */
static short system_font = 1;

static void find_system_font(void)
{
    short n = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (!strcmp(name, "Noto Sans")) {
            system_font = f;
            return;
        }
    }
}

static void text(struct wrect r, const char *s, int centred, int ground)
{
    short cw, ch, bw, bh, ha, va;
    vst_font(vh, system_font);
    vst_point(vh, system_font == 1 ? 12 : 10, &cw, &ch, &bw, &bh);   /* Noto Sans 10pt (D53) */
    vst_effects(vh, 0);
    vst_alignment(vh, 0, 5, &ha, &va);
    vst_color(vh, pen(TC_TITLE_TEXT));
    short ext[8];
    vqt_extent(vh, (char *)s, ext);
    int w = ext[2] - ext[0];
    int x = centred ? r.x + (r.w - w) / 2 : r.x + 4;
    short gap[4] = { (short)(x - 4), (short)(r.y + 1), (short)(x + w + 3), (short)(r.y + r.h - 2) };
    if (centred && s[0]) {                      /* the name on its ground, over the bar's lines */
        vsf_color(vh, pen(ground));
        vsf_interior(vh, FIS_SOLID);
        vr_recfl(vh, gap);
    }
    vswr_mode(vh, MD_TRANS);
    v_gtext(vh, (short)x, (short)(r.y + (r.h - ext[5]) / 2), (char *)s);   /* centred by its height */
    vswr_mode(vh, MD_REPLACE);
}

static int top(void)
{
    return norder ? order[0] : 0;
}

/* a scroll bar's trough: GEM's dots on its button's ground, or the
 * theme's solid colour */
static void trough(struct wrect t)
{
    int pat = look_metric(TM_TROUGH_PATTERN);
    part(t, pat ? TC_SCROLL_BUTTON : TC_SCROLL_TROUGH);
    if (pat)
        fill((struct wrect){ (int16_t)(t.x + 1), (int16_t)(t.y + 1), (int16_t)(t.w - 2), (int16_t)(t.h - 2) },
             wpen(TC_SCROLL_TROUGH), FIS_PATTERN, (short)pat);
}

/* a window's frame, inside the clip already set: each part in the
 * theme's colours (G6c, D73) -- GEM's in its own theme */
static void frame_parts(int h)
{
    struct win *w = &win[h];
    struct wf_parts p = layout(w);
    int title = h == top() ? TC_TITLE_ACTIVE : TC_TITLE_INACTIVE;
    outline_in(w->cur, pen(TC_WINDOW_FRAME));
    if (p.name.w) {
        part(p.name, title);
        if (h == top() && look_metric(TM_TITLE_LINES)) {     /* the top one's bar lined, as GEM's */
            vsl_color(vh, pen(TC_TITLE_LINES));             /* the title's text's, unless the theme says (N7i) */
            for (int y = p.name.y + 3; y < p.name.y + p.name.h - 3; y += 2) {
                short l[4] = { (short)(p.name.x + 2), (short)y, (short)(p.name.x + p.name.w - 3), (short)y };
                v_pline(vh, 2, l);
            }
        }
        text(p.name, w->name, 1, title);
    }
    if (p.closer.w) {
        part(p.closer, title);
        glyph(p.closer, 5, title, TC_TITLE_TEXT);
    }
    if (p.fuller.w) {
        part(p.fuller, title);
        glyph(p.fuller, 4, title, TC_TITLE_TEXT);
        glyph(p.fuller, 7, title, TC_TITLE_TEXT);
    }
    if (p.info.w) {
        part(p.info, TC_WINDOW);
        text(p.info, w->info, 0, TC_WINDOW);
    }
    if (p.up.w)
        part(p.up, TC_SCROLL_BUTTON), triangle(p.up, 0, pen(TC_SCROLL_LINE));
    if (p.down.w)
        part(p.down, TC_SCROLL_BUTTON), triangle(p.down, 1, pen(TC_SCROLL_LINE));
    if (p.left.w)
        part(p.left, TC_SCROLL_BUTTON), triangle(p.left, 2, pen(TC_SCROLL_LINE));
    if (p.right.w)
        part(p.right, TC_SCROLL_BUTTON), triangle(p.right, 3, pen(TC_SCROLL_LINE));
    if (p.vtrack.w) {
        trough(p.vtrack);
        if (w->kind & WK_VSLIDE)
            part(wf_slider(p.vtrack, 1, w->vslide, w->vsize), TC_SCROLL_THUMB);
    }
    if (p.htrack.w) {
        trough(p.htrack);
        if (w->kind & WK_HSLIDE)
            part(wf_slider(p.htrack, 0, w->hslide, w->hsize), TC_SCROLL_THUMB);
    }
    if (p.line.w)
        fill(p.line, pen(TC_WINDOW_FRAME), FIS_SOLID, 0);
    if (p.sizer.w) {
        part(p.sizer, TC_SCROLL_BUTTON);
        int y = p.sizer.y + (p.sizer.h - WF_BOX) / 2;           /* (a status bar's: as high as the bar) */
        if (p.sizer.h >= WF_BOX - 2) {
            glyph((struct wrect){ (int16_t)(p.sizer.x + 6), (int16_t)(y + 6), 9, 9 }, 0, TC_SCROLL_BUTTON,
                  TC_SCROLL_LINE);
            glyph((struct wrect){ (int16_t)(p.sizer.x + 3), (int16_t)(y + 3), 7, 7 }, 0, TC_SCROLL_BUTTON,
                  TC_SCROLL_LINE);
        }
    }
}

/* h's frame where a is and nothing above covers it */
static void draw_frame(int h, struct wrect a)
{
    struct wrect area, v[RLMAX];
    if (!isect(a, win[h].cur, &area))
        return;
    int n = vis(h, area, v, RLMAX);
    if (!n)
        return;
    gem_cursor_off();
    for (int k = 0; k < n; k++) {
        clip_to(v[k]);
        frame_parts(h);
    }
    vs_clip(vh, 0, noclip);
    gem_cursor_on();
}

static void message(int to, int16_t type, int16_t h, struct wrect r)
{
    int16_t m[8] = { type, 0, 0, h, r.x, r.y, r.w, r.h };
    gem_message(to, m);
}

/* The strips of the desktop the one before kept out of its work area -- the
 * Desktop's dock -- while another program has the desktop (WF_NEWDESK: an
 * Atari program's own, Calamus's, 2026-12-07): still the one before's, to
 * draw and to press, the new one's only the rest.  0 none, else how many */
static int kept_strips(struct wrect v[4])
{
    if (desk_prev < 0 || desk_prev == desk_owner || !gem_alive(desk_prev))
        return 0;
    struct wrect k = desk_prev_area, d = deskall;
    int n = 0;
    if (k.y > d.y)
        v[n++] = (struct wrect){ d.x, d.y, d.w, (int16_t)(k.y - d.y) };
    if (k.y + k.h < d.y + d.h)
        v[n++] = (struct wrect){ d.x, (int16_t)(k.y + k.h), d.w, (int16_t)(d.y + d.h - k.y - k.h) };
    if (k.x > d.x)
        v[n++] = (struct wrect){ d.x, k.y, (int16_t)(k.x - d.x), k.h };
    if (k.x + k.w < d.x + d.w)
        v[n++] = (struct wrect){ (int16_t)(k.x + k.w), k.y, (int16_t)(d.x + d.w - k.x - k.w), k.h };
    return n;
}

/* the desktop's part of a: its ground filled, and its owner (WF_NEWDESK's)
 * asked to draw the rest -- its icons -- as for a window, the server not
 * able to draw a program's tree (G6b) */
static void desktop(struct wrect a)
{
    struct wrect v[RLMAX], d;
    int n = vis(0, a, v, RLMAX);
    if (!n)
        return;
    gem_cursor_off();
    int pat = look_metric(TM_DESKTOP_PATTERN);     /* GEM's green pattern in its own theme */
    for (int k = 0; k < n; k++)
        fill(v[k], pen(TC_DESKTOP), pat ? FIS_PATTERN : FIS_SOLID, (short)pat);
    gem_cursor_on();
    struct wrect kv[4];
    int kn = kept_strips(kv);
    if (desk_owner >= 0 && gem_alive(desk_owner) && isect(a, kn ? desk_prev_area : deskall, &d))
        message(desk_owner, WM_REDRAW, 0, d);
    for (int k = 0; k < kn; k++)            /* the dock: the Desktop's still */
        if (isect(a, kv[k], &d))
            message(desk_prev, WM_REDRAW, 0, d);
}

/* everything in a drawn again: the desktop, the frames, and each window's
 * owner told to redraw its part of it */
static void redraw(struct wrect a)
{
    desktop(a);
    for (int k = norder - 1; k >= 0; k--) {
        int h = order[k];
        draw_frame(h, a);
        struct wrect wa, v[RLMAX];
        struct wrect work = layout(&win[h]).work;
        if (isect(a, work, &wa) && vis_work(h, wa, v, RLMAX))
            message(win[h].owner, WM_REDRAW, (int16_t)h, wa);
    }
}

static void focus(void)
{
    if (norder && gem_alive(win[order[0]].owner))
        gs->focus = win[order[0]].owner;
    else if (!norder && menu_owner() >= 0 && gem_alive(menu_owner()))
        gs->focus = (int16_t)menu_owner();  /* no window left: the bar's owner's (D123: an accessory's closed) */
}

/* form_dial's FMD_FINISH with nothing kept: the area drawn again, as GEM's own does */
void wind_redraw_area(int16_t x, int16_t y, int16_t w, int16_t h)
{
    if (w > 0 && h > 0)
        redraw((struct wrect){ x, y, w, h });
}

/* C9b6c: the focus again as the windows have it -- after a program that had it (appl_init gives it the
 * new one's, a dialog's without a window among them) has ended */
void wind_refocus(void)
{
    focus();
}

/* the top changed from was: both frames drawn again, both owners told */
static void new_top(int was)
{
    int now = top();
    if (was == now)
        return;
    if (was && win[was].open) {
        draw_frame(was, win[was].cur);
        message(win[was].owner, WM_UNTOPPED, (int16_t)was, win[was].cur);
    }
    if (now) {
        draw_frame(now, win[now].cur);
        message(win[now].owner, WM_ONTOP, (int16_t)now, win[now].cur);
    }
    focus();
}

static void to_top(int h)
{
    int k = place(h), was = top();
    if (k < 0)
        return;
    memmove(order + 1, order, (size_t)k * sizeof(order[0]));
    order[0] = (int16_t)h;
    redraw(win[h].cur);
    new_top(was);
}

static void to_bottom(int h)
{
    int k = place(h), was = top();
    if (k < 0)
        return;
    memmove(order + k, order + k + 1, (size_t)(norder - k - 1) * sizeof(order[0]));
    order[norder - 1] = (int16_t)h;
    redraw(win[h].cur);
    new_top(was);
}

static void close_window(int h)
{
    int k = place(h), was = top();
    if (k < 0)
        return;
    memmove(order + k, order + k + 1, (size_t)(norder - k - 1) * sizeof(order[0]));
    norder--;
    win[h].open = 0;
    redraw(win[h].cur);
    new_top(was);
}

/* everything drawn again -- the menu bar's room and its bar, the desktop,
 * the frames, every window's owner told -- in a theme chosen again (G6c) */
void wind_redraw_screen(void)
{
    int w = (int)gs->width;
    gem_cursor_off();
    fill((struct wrect){ 0, 0, (int16_t)w, (int16_t)(WF_MENU_H - 1) }, pen(TC_BAR), FIS_SOLID, 0);
    fill((struct wrect){ 0, (int16_t)(WF_MENU_H - 1), (int16_t)w, 1 }, pen(TC_BAR_RULE), FIS_SOLID, 0);
    gem_cursor_on();
    menu_redraw();
    redraw(deskall);                /* all of it: what WF_WORKXYWH left out too (the Desktop's dock) */
}

/* ---- the outline a drag draws ------------------------------------------------------ */

static void xor_outline(struct wrect r)
{
    if (r.w <= 0 || r.h <= 0)
        return;
    short p[10] = { r.x, r.y, (short)(r.x + r.w - 1), r.y, (short)(r.x + r.w - 1), (short)(r.y + r.h - 1),
                    r.x, (short)(r.y + r.h - 1), r.x, r.y };
    gem_cursor_off();
    vswr_mode(vh, MD_XOR);
    vsl_color(vh, BLACK);
    vsl_type(vh, 1);
    v_pline(vh, 5, p);
    vswr_mode(vh, MD_REPLACE);
    gem_cursor_on();
}

static struct wrect drag_rect(int16_t x, int16_t y)
{
    int dx = x - drag.x0, dy = y - drag.y0;
    struct wrect r = drag.start;
    switch (drag.kind) {
    case 1:
        r.x = (int16_t)(r.x + dx);
        r.y = (int16_t)(r.y + dy);
        if (r.y < desk.y)
            r.y = desk.y;
        break;
    case 2: {
        int min = 3 * WF_BOX;
        r.w = (int16_t)(r.w + dx < min ? min : r.w + dx);
        r.h = (int16_t)(r.h + dy < min ? min : r.h + dy);
        break;
    }
    case 3: {
        int y0 = r.y + dy;
        if (y0 < drag.track.y)
            y0 = drag.track.y;
        if (y0 + r.h > drag.track.y + drag.track.h)
            y0 = drag.track.y + drag.track.h - r.h;
        r.y = (int16_t)y0;
        break;
    }
    case 4: {
        int x0 = r.x + dx;
        if (x0 < drag.track.x)
            x0 = drag.track.x;
        if (x0 + r.w > drag.track.x + drag.track.w)
            x0 = drag.track.x + drag.track.w - r.w;
        r.x = (int16_t)x0;
        break;
    }
    }
    return r;
}

static void start_drag(int kind, int h, int16_t x, int16_t y, struct wrect r, struct wrect track)
{
    drag.kind = kind, drag.h = h, drag.x0 = x, drag.y0 = y;
    drag.start = drag.now = r;
    drag.track = track;
    xor_outline(r);
}

void wind_motion(int16_t x, int16_t y)
{
    if (!drag.kind)
        return;
    struct wrect r = drag_rect(x, y);
    if (!memcmp(&r, &drag.now, sizeof(r)))
        return;
    xor_outline(drag.now);
    drag.now = r;
    xor_outline(r);
}

int wind_release(void)
{
    if (!drag.kind)
        return 0;
    xor_outline(drag.now);
    int h = drag.h, kind = drag.kind;
    drag.kind = 0;
    if (!win[h].open)
        return 1;
    struct win *w = &win[h];
    if (kind == 1 && (drag.now.x != drag.start.x || drag.now.y != drag.start.y))
        message(w->owner, WM_MOVED, (int16_t)h, drag.now);
    else if (kind == 2 && (drag.now.w != drag.start.w || drag.now.h != drag.start.h))
        message(w->owner, WM_SIZED, (int16_t)h, drag.now);
    else if (kind == 3 || kind == 4) {
        int room = kind == 3 ? drag.track.h - drag.now.h : drag.track.w - drag.now.w;
        int at = kind == 3 ? drag.now.y - drag.track.y : drag.now.x - drag.track.x;
        int16_t pos = (int16_t)(room > 0 ? at * 1000 / room : 0);
        int16_t m[8] = { (int16_t)(kind == 3 ? WM_VSLID : WM_HSLID), 0, 0, (int16_t)h, pos, 0, 0, 0 };
        gem_message(w->owner, m);
    }
    return 1;
}

/* ---- the screen manager's press ----------------------------------------------------- */

static int window_at(int x, int y)
{
    if (!wf_in(desk, x, y))
        return 0;                               /* the menu bar, the dock: no window there */
    for (int k = 0; k < norder; k++)
        if (wf_in(win[order[k]].cur, x, y))
            return order[k];
    return 0;
}

int wind_mouse_owner(void)
{
    return mctrl.owner;
}

int wind_update_owner(void)
{
    return upd.owner;
}

static void let_go(struct lock *l, int kind);
static void upd_note(void);

/* the screen the server's while a menu is open (slot 0, GEM.PRG's own):
 * only if no program holds it */
int wind_hold(int on)
{
    if (on) {
        if (upd.owner >= 0)
            return 0;
        upd.owner = 0, upd.count = 1;
        upd_note();
        return 1;
    }
    if (upd.owner == 0)
        let_go(&upd, 1);
    return 1;
}

/* a press at x, y the desktop's owner's: under no window, below the menu bar */
int wind_desk_at(int16_t x, int16_t y)
{
    if (desk_owner < 0 || !gem_alive(desk_owner) || !wf_in(deskall, x, y) || window_at(x, y))
        return -1;
    struct wrect kv[4];
    int kn = kept_strips(kv);
    for (int k = 0; k < kn; k++)            /* the dock: the Desktop's still */
        if (wf_in(kv[k], x, y))
            return desk_prev;
    return desk_owner;
}

/* X11e: a press at x, y in the top window's work area its owner's (alive), else -1 -- not the focus's,
 * which a program just started takes (appl_init) long before it shows a window */
int wind_work_owner(int16_t x, int16_t y)
{
    int h = window_at(x, y);

    if (!h || h != top() || !gem_alive(win[h].owner))
        return -1;
    struct wf_parts p = layout(&win[h]);
    return wf_in_work(&p, x, y) ? win[h].owner : -1;
}

int wind_desk_owner(void)
{
    return desk_owner >= 0 && gem_alive(desk_owner) ? desk_owner : -1;
}

int wind_focus(void)
{
    return norder ? win[order[0]].owner : -1;
}

static void arrowed(int h, int16_t what)
{
    int16_t m[8] = { WM_ARROWED, 0, 0, (int16_t)h, what, 0, 0, 0 };
    gem_message(win[h].owner, m);
}

/* The mouse's wheel turned, the mouse at x, y: to the window under it, on top or not (as XaAES's), lines down or right
 * positive.  As its owner asked (WF_WHEEL): WM_WHEEL (handle, x, y, the shift keys -- 0x100 the horizontal wheel --,
 * lines: AES-X's, AESXCL's), WM_ARROWED a line at a time, or its slider moved (WM_VSLID, WM_HSLID).  Not asked: a
 * window with arrows or a slider that way, WM_ARROWED (every GEM program's, the Desktop's folders); without, WM_WHEEL
 * (AESXCL's forms, GTK's, WebKit's, SDL's and the console's windows).  Its owner, -1 none (the desktop, the menu bar) */
int wind_wheel(int16_t x, int16_t y, int lines, int across, int16_t kstate)
{
    int h = window_at(x, y);
    if (!h || !lines || win[h].hidden || !gem_alive(win[h].owner))
        return -1;
    struct win *w = &win[h];
    int bars = across ? (WK_LFARROW | WK_RTARROW | WK_HSLIDE) : (WK_UPARROW | WK_DNARROW | WK_VSLIDE);
    int mode = w->wheel_set ? w->wheel_mode : (w->kind & bars) ? WHEEL_ARROWED : WHEEL_MESAG;
    if (mode == WHEEL_ARROWED) {
        int16_t what = across ? (lines < 0 ? WA_LFLINE : WA_RTLINE) : (lines < 0 ? WA_UPLINE : WA_DNLINE);
        for (int n = lines < 0 ? -lines : lines; n > 0; n--)
            if (gs->slot[w->owner].qlen < GEM_QUEUE / 2)    /* a wheel spun fast: its queue not filled by them */
                arrowed(h, what);
    } else if (mode == WHEEL_SLIDER) {
        int v = (across ? w->hslide : w->vslide) + lines * 20;
        int16_t m[8] = { across ? WM_HSLID : WM_VSLID, 0, 0, (int16_t)h, (int16_t)(v < 0 ? 0 : v > 1000 ? 1000 : v),
                         0, 0, 0 };
        gem_message(w->owner, m);
    } else {
        int16_t m[8] = { WM_WHEEL, 0, 0, (int16_t)h, x, y, (int16_t)((kstate & 0xFF) | (across ? 0x100 : 0)),
                         (int16_t)lines };
        gem_message(w->owner, m);
    }
    return w->owner;
}

int wind_press(int16_t x, int16_t y)
{
    if (mctrl.owner >= 0)
        return 0;                               /* the mouse is a program's */
    int h = window_at(x, y);
    if (!h)
        return 0;                               /* the desktop: the focus's */
    struct win *w = &win[h];
    struct wf_parts p = layout(w);
    if (wf_in_work(&p, x, y) && h == top())
        return 0;                               /* the top window's work area: its owner's */
    if (upd.owner >= 0) {                       /* a program holds the screen: after it */
        deferred.on = 1, deferred.x = x, deferred.y = y;
        return 1;
    }
    if (h != top()) {
        message(w->owner, WM_TOPPED, (int16_t)h, w->cur);
        return 1;
    }
    if (wf_in(p.closer, x, y))
        message(w->owner, WM_CLOSED, (int16_t)h, w->cur);
    else if (wf_in(p.fuller, x, y))
        message(w->owner, WM_FULLED, (int16_t)h, w->cur);
    else if (wf_in(p.up, x, y))
        arrowed(h, WA_UPLINE);
    else if (wf_in(p.down, x, y))
        arrowed(h, WA_DNLINE);
    else if (wf_in(p.left, x, y))
        arrowed(h, WA_LFLINE);
    else if (wf_in(p.right, x, y))
        arrowed(h, WA_RTLINE);
    else if (wf_in(p.vtrack, x, y)) {
        struct wrect s = wf_slider(p.vtrack, 1, w->vslide, w->vsize);
        if ((w->kind & WK_VSLIDE) && wf_in(s, x, y))
            start_drag(3, h, x, y, s, p.vtrack);
        else
            arrowed(h, y < s.y ? WA_UPPAGE : WA_DNPAGE);
    } else if (wf_in(p.htrack, x, y)) {
        struct wrect s = wf_slider(p.htrack, 0, w->hslide, w->hsize);
        if ((w->kind & WK_HSLIDE) && wf_in(s, x, y))
            start_drag(4, h, x, y, s, p.htrack);
        else
            arrowed(h, x < s.x ? WA_LFPAGE : WA_RTPAGE);
    } else if (wf_in(p.sizer, x, y))
        start_drag(2, h, x, y, w->cur, w->cur);
    else if (wf_in(p.name, x, y) && (w->kind & WK_MOVER))
        start_drag(1, h, x, y, w->cur, w->cur);
    return 1;
}

/* ---- wind_update's locks ------------------------------------------------------------ */

/* a lock let go: the longest-waiting BEG_* for it given it */
static void grant(struct lock *l, int kind)
{
    int best = -1;
    for (int i = 1; i < GEM_SLOTS; i++) {
        struct gem_slot *s = &gs->slot[i];
        if (s->state == GEM_HELD && s->op == 107 && ((s->intin[0] & 0xFF) == kind) &&
            (best < 0 || ticket[i] < ticket[best]))
            best = i;
    }
    if (best < 0)
        return;
    l->owner = best, l->count = 1;
    if (l == &upd)
        upd_note();
    gs->slot[best].intout[0] = 1;
    gem_answer(best);
}

/* X11e: the screen's hold for the kernel's copier (gem_screen_hold): a program's, not the server's
 * own (a menu open), each new owner a new hold */
static void upd_note(void)
{
    static int last = -1;

    if (upd.owner > 0 && upd.owner != last)
        gem_screen_hold(1);
    else if (upd.owner <= 0 && last > 0)
        gem_screen_hold(0);
    last = upd.owner;
}

static void let_go(struct lock *l, int kind)
{
    int was = l->owner;
    l->owner = -1, l->count = 0;
    grant(l, kind);
    if (l == &upd)
        upd_note();
    if (l == &upd && upd.owner < 0 && deferred.on) {
        deferred.on = 0;
        if (wind_press(deferred.x, deferred.y) && drag.kind && !(gs->mbutton & 1))
            wind_release();                     /* the button let go meanwhile: the drag ends at once */
    }
    /* the pointer resting on a title while a program held the screen (an editor holding it for its cursor, HiSoft
     * BASIC's): its menu now that it lets go, as TOS's screen manager opens it -- not only when the pointer moves
     * again (a program's lock, never the server's own: a menu closing must not open one again) */
    if (l == &upd && was > 0 && upd.owner < 0 && mctrl.owner < 0 && gs->my < WF_MENU_H - 1)
        menu_motion(gs->mx, gs->my);
}

static int update(int i, int16_t mode)
{
    struct lock *l = (mode & 0xFF) >= 2 ? &mctrl : &upd;
    int beg = (mode & 0xFF) == 1 || (mode & 0xFF) == 3;
    struct gem_slot *s = &gs->slot[i];
    if (beg) {
        if (l->owner < 0 || l->owner == i) {
            l->owner = i;
            l->count++;
            if (l == &upd)
                upd_note();
            s->intout[0] = 1;
            return 1;
        }
        if (mode & 0x100) {                     /* AES 4's: only if free */
            s->intout[0] = 0;
            return 1;
        }
        ticket[i] = ++tickets;
        s->state = GEM_HELD;
        return 0;
    }
    if (l->owner != i) {
        s->intout[0] = 0;
        return 1;
    }
    s->intout[0] = 1;
    if (--l->count <= 0) {
        gem_answer(i);                          /* this one's answer first */
        let_go(l, (mode & 0xFF) >= 2 ? 3 : 1);
        return -1;                              /* answered already */
    }
    return 1;
}

/* ---- the calls ----------------------------------------------------------------------- */

static void out_rect(struct gem_slot *s, struct wrect r)
{
    s->intout[1] = r.x, s->intout[2] = r.y, s->intout[3] = r.w, s->intout[4] = r.h;
}

static struct wrect in_rect(const int16_t *v)
{
    return (struct wrect){ v[0], v[1], v[2], v[3] };
}

static int mine(int i, int h)
{
    return h > 0 && h < WMAX && win[h].used && win[h].owner == i;
}

static void get(int i, struct gem_slot *s)
{
    int h = s->intin[0], f = s->intin[1];
    s->intout[0] = 1;
    if (f == WF_TOP || f == WF_BOTTOM)
        h = 0;                                  /* whatever the handle, as TOS: the screen's, not a window's (HiSoft
                                                 * BASIC asks window 2's top, its own being 1, and waited for ever on
                                                 * the error -- its Run and Compile did nothing; the user's 2026-12-01) */
    if (h == 0) {                               /* the desktop */
        switch (f) {
        case WF_WORKXYWH:
        case WF_CURRXYWH:
        case WF_PREVXYWH:
        case WF_FULLXYWH:
            out_rect(s, desk);
            return;
        case WF_TOP:
            s->intout[1] = (int16_t)top();
            s->intout[2] = norder ? win[top()].owner : -1;
            s->intout[3] = norder > 1 ? order[1] : 0;
            return;
        case WF_BOTTOM:
            s->intout[1] = norder ? order[norder - 1] : 0;
            return;
        case WF_FIRSTXYWH:
            rl[i].n = vis(0, deskall, rl[i].r, RLMAX);
            rl[i].at = 0;
            /* fall through */
        case WF_NEXTXYWH:
            if (rl[i].at < rl[i].n)
                out_rect(s, rl[i].r[rl[i].at++]);
            else
                out_rect(s, (struct wrect){ 0, 0, 0, 0 });
            return;
        case WF_NEWDESK:
            s->intout[1] = (int16_t)desk_owner;     /* (TOS's tree: the server has none) */
            return;
        case WF_STATUSBAR:                          /* there is one: in GEM's frame (1) */
            s->intout[1] = 1;
            return;
        default:
            s->intout[0] = f == WF_SCREEN;
            return;
        }
    } else if (h < 0 || h >= WMAX || !win[h].used) {
        s->intout[0] = 0;
        return;
    }
    struct win *w = &win[h];
    switch (f) {
    case WF_KIND:
        s->intout[1] = w->kind;
        break;
    case WF_NAME:
    case WF_INFO: {
        uint64_t p = f == WF_NAME ? w->name_p : w->info_p;
        for (int k = 0; k < 4; k++)
            s->intout[1 + k] = (int16_t)(p >> (16 * k));
        break;
    }
    case WF_WORKXYWH:
        out_rect(s, layout(w).work);
        break;
    case WF_CURRXYWH:
        out_rect(s, w->cur);
        break;
    case WF_PREVXYWH:
        out_rect(s, w->prev);
        break;
    case WF_FULLXYWH:
        out_rect(s, w->full);
        break;
    case WF_HSLIDE:
        s->intout[1] = w->hslide;
        break;
    case WF_WHEEL:                              /* on (its own way asked), the mode */
        s->intout[1] = w->wheel_set;
        s->intout[2] = w->wheel_set ? w->wheel_mode : (w->kind & (WK_UPARROW | WK_DNARROW | WK_VSLIDE)) ? WHEEL_ARROWED
                                                                                                     : WHEEL_MESAG;
        break;
    case WF_STATUSBAR:
        s->intout[1] = w->status;
        s->intout[2] = w->grip;
        break;
    case WF_VSLIDE:
        s->intout[1] = w->vslide;
        break;
    case WF_HSLSIZE:
        s->intout[1] = w->hsize;
        break;
    case WF_VSLSIZE:
        s->intout[1] = w->vsize;
        break;
    case WF_TOP:
        s->intout[1] = (int16_t)top();
        s->intout[2] = norder ? win[top()].owner : -1;
        s->intout[3] = norder > 1 ? order[1] : 0;
        break;
    case WF_OWNER: {
        int k = place(h);
        s->intout[1] = w->owner;
        s->intout[2] = w->open;
        s->intout[3] = k > 0 ? order[k - 1] : 0;
        s->intout[4] = k >= 0 && k + 1 < norder ? order[k + 1] : 0;
        break;
    }
    case WF_BOTTOM:
        s->intout[1] = norder ? order[norder - 1] : 0;
        break;
    case WF_FIRSTXYWH:
        rl[i].n = w->open ? vis_work(h, layout(w).work, rl[i].r, RLMAX) : 0;
        rl[i].at = 0;
        /* fall through */
    case WF_NEXTXYWH:
        break;
    default:
        s->intout[0] = 0;
        return;
    }
    if (f == WF_FIRSTXYWH || f == WF_NEXTXYWH) {
        if (rl[i].at < rl[i].n)
            out_rect(s, rl[i].r[rl[i].at++]);
        else
            out_rect(s, (struct wrect){ 0, 0, 0, 0 });
    }
}

/* the desktop given up: GEM.PRG's own again, the whole of it the work area */
static void desk_release(void)
{
    if (desk_prev >= 0 && desk_prev != desk_owner && gem_alive(desk_prev)) {
        desk_owner = desk_prev;             /* the one before it: its desktop again, its work area */
        desk = desk_prev_area;
    } else {
        desk_owner = -1;
        desk = deskall;
    }
    desk_prev = -1;
    menu_desk_changed();
}

static void set(int i, struct gem_slot *s)
{
    int h = s->intin[0], f = s->intin[1];
    int16_t *v = s->intin + 2;
    s->intout[0] = 1;
    if (h == 0 && f == WF_NEWDESK) {            /* the caller the desktop's owner; zeros give it up */
        if (v[0] || v[1] || v[2] || v[3]) {
            if (desk_owner >= 0 && desk_owner != i) {
                desk_prev = desk_owner;     /* kept, to have it back when this one gives it up or ends */
                desk_prev_area = desk;
            }
            desk_owner = i;
            menu_desk_changed();
        }
        else if (desk_owner == i)
            desk_release();
        redraw(deskall);
        return;
    }
    if (h == 0 && f == WF_WORKXYWH) {           /* the desktop's owner: where windows go */
        struct wrect r = in_rect(v);
        if (desk_owner != i || !isect(r, deskall, &r)) {
            s->intout[0] = 0;
            return;
        }
        desk = r;
        redraw(deskall);
        return;
    }
    if (!mine(i, h) && !(f == WF_TOP && h > 0 && h < WMAX && win[h].open)) {
        s->intout[0] = 0;
        return;
    }
    struct win *w = &win[h];
    switch (f) {
    case WF_KIND:
        w->kind = v[0];
        if (w->open)
            redraw(w->cur);
        break;
    case WF_NAME:
    case WF_INFO: {
        char *d = f == WF_NAME ? w->name : w->info;
        size_t n = (size_t)(s->ndata > 0 ? s->ndata : 0);
        if (n > sizeof(w->name) - 1)
            n = sizeof(w->name) - 1;
        memcpy(d, s->data, n);
        d[n] = 0;
        uint64_t p = 0;
        for (int k = 0; k < 4; k++)
            p |= (uint64_t)(uint16_t)v[k] << (16 * k);
        if (f == WF_NAME)
            w->name_p = p;
        else
            w->info_p = p;
        if (w->open)
            draw_frame(h, w->cur);
        break;
    }
    case WF_CURRXYWH: {
        struct wrect old = w->cur, r = in_rect(v);
        if (r.y < desk.y)
            r.y = desk.y;
        if (r.w < 3 * WF_BOX)
            r.w = 3 * WF_BOX;
        if (r.h < 3 * WF_BOX)
            r.h = 3 * WF_BOX;
        if (!memcmp(&r, &old, sizeof(r)))
            break;                          /* where it is, as it is: nothing redrawn, as TOS's (Papyrus sets it after
                                             * each change of its text, and inverts its selection again for each
                                             * WM_REDRAW: a redraw too many left it inverted where it was not) */
        w->prev = old;
        w->cur = r;
        if (w->open) {
            redraw(old);
            redraw(r);
        }
        break;
    }
    case WF_HSLIDE:
    case WF_VSLIDE:
    case WF_HSLSIZE:
    case WF_VSLSIZE: {
        int16_t *t = f == WF_HSLIDE ? &w->hslide : f == WF_VSLIDE ? &w->vslide
                   : f == WF_HSLSIZE ? &w->hsize : &w->vsize;
        int16_t val = v[0];
        if (f == WF_HSLIDE || f == WF_VSLIDE)
            val = (int16_t)(val < 0 ? 0 : val > 1000 ? 1000 : val);
        else
            val = (int16_t)(val < 0 ? -1 : val > 1000 ? 1000 : val);
        *t = val;
        if (w->open)
            draw_frame(h, w->cur);
        break;
    }
    case WF_TOP:
        to_top(h);
        break;
    case WF_BOTTOM:
        to_bottom(h);
        break;
    case WF_WHEEL:                              /* XaAES's: on, its mode; off, the AES's own way again */
        if (v[0] && (v[1] < WHEEL_MESAG || v[1] > WHEEL_SLIDER)) {
            s->intout[0] = 0;
            break;
        }
        w->wheel_set = (int16_t)(v[0] != 0);
        w->wheel_mode = v[0] ? v[1] : 0;
        break;
    case WF_STATUSBAR: {                        /* its height, 0 none; the sizer in it (the window's kind says) */
        int16_t bar = (int16_t)(v[0] < 0 ? 0 : v[0]), was = w->status;
        w->status = bar, w->grip = (int16_t)(v[1] != 0);
        if (w->open && bar != was)
            redraw(w->cur);
        break;
    }
    default:
        s->intout[0] = 0;
        break;
    }
}

void wind_gone(int i)
{
    if (desk_prev == i)
        desk_prev = -1;
    if (desk_owner == i) {
        desk_release();
        redraw(deskall);
    }
    for (int h = 1; h < WMAX; h++)
        if (win[h].used && win[h].owner == i) {
            close_window(h);
            win[h].used = 0;
        }
    if (upd.owner == i)
        let_go(&upd, 1);
    if (mctrl.owner == i)
        let_go(&mctrl, 3);
    if (drag.kind && win[drag.h].owner == i)
        drag.kind = 0;
    rl[i].n = rl[i].at = 0;
}

/* appl_control (MagiC, G5g1): a program's windows taken off the screen
 * (APC_HIDE), put back on top (APC_SHOW), the program brought forward
 * (APC_TOP: the top one of its windows topped, its menu bar shown and the
 * keys its -- one with no window open too, as a Mac's application is), every
 * other program's hidden (APC_HIDENOT); APC_INFO's
 * out[0] APCI_HIDDEN while they are off */
static void put_back(int h)
{
    int was = top();
    win[h].open = 1;
    win[h].hidden = 0;
    memmove(order + 1, order, (size_t)norder * sizeof(order[0]));
    order[0] = (int16_t)h;
    norder++;
    redraw(win[h].cur);
    new_top(was);
}

static void hide_app(int who)
{
    for (int h = 1; h < WMAX; h++)
        if (win[h].used && win[h].owner == who && win[h].open) {
            close_window(h);
            win[h].hidden = 1;
        }
}

int wind_app(int who, int16_t what, int16_t *out)
{
    switch (what) {
    case APC_HIDE:
        hide_app(who);
        return 1;
    case APC_SHOW:
        for (int h = WMAX - 1; h >= 1; h--)
            if (win[h].used && win[h].owner == who && win[h].hidden)
                put_back(h);
        return 1;
    case APC_TOP: {
        int r = 0;
        for (int k = 0; k < norder; k++)
            if (win[order[k]].owner == who) {
                if (k)
                    to_top(order[k]);
                r = 1;
                break;
            }
        if (menu_raise(who))
            r = 1;
        if (r && gem_alive(who) && !(norder && win[order[0]].owner == who))
            gs->focus = (int16_t)who;       /* no window of its own on top: the keys its all the same */
        return r;
    }
    case APC_HIDENOT:
        for (int k = 1; k < GEM_SLOTS; k++)
            if (k != who && gem_alive(k))
                hide_app(k);
        return 1;
    case APC_INFO: {
        int hid = 0;
        for (int h = 1; h < WMAX; h++)
            hid |= win[h].used && win[h].owner == who && win[h].hidden;
        out[0] = hid ? APCI_HIDDEN : 0;
        return 1;
    }
    default:
        return 0;
    }
}

int wind_call(int i)
{
    struct gem_slot *s = &gs->slot[i];
    int16_t *in = s->intin;
    switch (s->op) {
    case 100: {                                 /* wind_create(kind, full x, y, w, h) */
        s->intout[0] = -1;
        for (int h = 1; h < WMAX; h++)
            if (!win[h].used) {
                memset(&win[h], 0, sizeof(win[h]));
                win[h].used = 1;
                win[h].owner = (int16_t)i;
                win[h].kind = in[0];
                win[h].full = in_rect(in + 1);
                win[h].hsize = win[h].vsize = -1;
                s->intout[0] = (int16_t)h;
                break;
            }
        break;
    }
    case 101: {                                 /* wind_open(h, x, y, w, h) */
        int h = in[0];
        if (!mine(i, h) || win[h].open) {
            s->intout[0] = 0;
            break;
        }
        struct wrect r = in_rect(in + 1);
        if (r.y < desk.y)
            r.y = desk.y;
        int was = top();
        win[h].cur = win[h].prev = r;
        win[h].open = 1;
        memmove(order + 1, order, (size_t)norder * sizeof(order[0]));
        order[0] = (int16_t)h;
        norder++;
        redraw(r);
        new_top(was);
        s->intout[0] = 1;
        break;
    }
    case 102:                                   /* wind_close(h) */
        s->intout[0] = mine(i, in[0]) && win[in[0]].open;
        if (s->intout[0])
            close_window(in[0]);
        break;
    case 103:                                   /* wind_delete(h) */
        s->intout[0] = mine(i, in[0]);
        if (s->intout[0]) {
            close_window(in[0]);
            win[in[0]].used = 0;
        }
        break;
    case 104:                                   /* wind_get(h, field) */
        get(i, s);
        break;
    case 105:                                   /* wind_set(h, field, 4 words; a string) */
        set(i, s);
        break;
    case 106:                                   /* wind_find(x, y) */
        s->intout[0] = (int16_t)window_at(in[0], in[1]);
        break;
    case 107: {                                 /* wind_update(mode) */
        int r = update(i, in[0]);
        if (r <= 0)
            return 1;                           /* held, or answered already */
        break;
    }
    case 109:                                   /* wind_new: the program's windows gone, its locks let go */
        wind_gone(i);
        s->intout[0] = 1;
        break;
    default:
        return 0;
    }
    gem_answer(i);
    return 1;
}

void wind_init(int w, int h)
{
    screen = (struct wrect){ 0, 0, (int16_t)w, (int16_t)h };
    desk = deskall = (struct wrect){ 0, WF_MENU_H, (int16_t)w, (int16_t)(h - WF_MENU_H) };
    find_system_font();
    gem_cursor_off();
    fill((struct wrect){ 0, 0, (int16_t)w, (int16_t)(WF_MENU_H - 1) }, pen(TC_BAR), FIS_SOLID, 0);
    fill((struct wrect){ 0, (int16_t)(WF_MENU_H - 1), (int16_t)w, 1 }, pen(TC_BAR_RULE), FIS_SOLID, 0);
    gem_cursor_on();
    desktop(deskall);
}
