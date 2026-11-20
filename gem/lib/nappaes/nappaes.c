/* GemX -- NAPPAES.SLB: the widgets GEM's AES lacks (G6a, design.md D57,
 * D71).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A widget is a G_USERDEF object whose USERBLK is NappAES's: its ub_code
 * draws it (objc_draw calls it, in the program), its ub_parm is its state
 * here.  Its kind is in the object's type's high byte, as a resource marks
 * a stand-in for nae_rsrc_fix.  The look is the AES's (lib/aes/objc.c):
 * Noto Sans 10pt, the dialog's light grey, white and dark grey edges.
 * G6a1: progress bars, sliders, tabs; nae_form_do and nae_evnt.  G6a2:
 * popups, combo boxes, up-downs (choose.c).  G6a3: the program's view,
 * lists of columns, trees (views.c).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <osbind.h>                     /* C9b6a: the bare-metal edition's <addos.h> */
#include <vdi.h>
#include "nappaes_int.h"
#include "gtkbox.h"
#include "tosbox.h"

#define TAB_PAD         nae_metric(TM_TAB_PAD_X, 10)    /* a tab's text from its sides */
#define KNOB            12              /* a slider's knob, across the track */

/* ---- the look ---- */

short nae_vh = -1;                       /* NappAES's own workstation */
static short sys_font = 1;              /* Noto Sans, found by name */

void look_open(void)
{
    if (nae_vh >= 0)
        return;
    short wc, hc, wb, hb;
    short h = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57];
    v_opnvwk(in, &h, out);
    nae_vh = h;
    look_pens(nae_vh);                       /* the theme's colours (G6c) */
    short n = (short)(1 + vst_load_fonts(nae_vh, 0));
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short f = vqt_name(nae_vh, k, name);
        if (!strcmp(name, "Noto Sans")) {
            sys_font = f;
            break;
        }
    }
}

void text_font(const struct widget *w)
{
    short cw, ch, bw, bh, ha, va;
    vst_font(nae_vh, w && w->font ? w->font : sys_font);
    vst_point(nae_vh, w && w->points ? w->points : 10, &cw, &ch, &bw, &bh);
    vst_effects(nae_vh, 0);
    vst_alignment(nae_vh, 0, 5, &ha, &va);             /* left, top */
}

short text_width(const struct widget *w, const char *s)
{
    look_open();
    text_font(w);
    short ext[8];
    vqt_extent(nae_vh, (char *)s, ext);
    return ext[2];
}

short text_height(const struct widget *w)
{
    look_open();
    text_font(w);
    short ext[8];
    vqt_extent(nae_vh, "Xg", ext);
    return ext[5];
}

void bar(short x, short y, short w, short h, short pen)
{
    if (w <= 0 || h <= 0)
        return;
    short p[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    vsf_color(nae_vh, pen);
    vsf_interior(nae_vh, FIS_SOLID);
    vsf_perimeter(nae_vh, 0);
    vr_recfl(nae_vh, p);
}

/* a raised (or pressed) edge just inside the rectangle, as the AES's */
/* the gtk+ box style (theme metric box-style 1, lib/theme/gtkbox.h) and TOS4's (tosbox.h): each line in its own
 * colour.  GemX: filled in that colour itself, NVDI 5's vsf_fg_color in RGB (libvdi's vdix.c) -- the bare-metal edition retuned
 * one palette entry (GTK_SCRATCH_PEN) for every line, vs_color then the bar, and rounded each channel to the
 * VDI's 0..1000 */
static void gtk_put(void *ctx, int x, int y, int w, int h, struct theme_rgba c)
{
    if (ctx) {                                  /* clipped to the columns x0 .. x1 - 1 (a progress bar's two halves) */
        const int *clip = ctx;
        int r = x + w;
        x = x < clip[0] ? clip[0] : x;
        r = r > clip[1] ? clip[1] : r;
        w = r - x;
    }
    if (w <= 0 || h <= 0)
        return;
    COLOR_ENTRY ce = { .rgb = { 0, (unsigned short)(c.r * 257), (unsigned short)(c.g * 257), (unsigned short)(c.b * 257) } };
    short p[4] = { (short)x, (short)y, (short)(x + w - 1), (short)(y + h - 1) };
    vsf_interior(nae_vh, FIS_SOLID);
    vsf_perimeter(nae_vh, 0);
    vsf_fg_color(nae_vh, CSPACE_RGB, &ce);
    vr_recfl(nae_vh, p);
}

int nae_gtk(void)
{
    return look_metric(TM_BOX_STYLE) == 1;
}

/* ---- TOS4 (box-style 2, tosbox.h): TOS 4 as TOS-X4 draws it, everything (D100) ---- */

int nae_tos(void)
{
    return look_metric(TM_BOX_STYLE) == 2;
}

void nae_tos_button(short x, short y, short w, short h, int pressed)
{
    tos_button(gtk_put, NULL, x, y, w, h, pressed, look()->color[TC_BUTTON], 1, TOS_BLACK);
}

void nae_tos_arrow(short x, short y, short w, short h, int o, int enabled)
{
    tos_arrow(gtk_put, NULL, x, y, w, h, o, enabled ? TOS_BLACK : TOS_SHADE);
}

void nae_tos_check(short x, short y, short d, int state, int enabled)
{
    tos_check(gtk_put, NULL, x, y, d, state, enabled);
}

void nae_tos_radio(short x, short y, short d, int on, int enabled)
{
    tos_radio(gtk_put, NULL, x, y, d, on, enabled);
}

void nae_tos_sunken(short x, short y, short w, short h)
{
    tos_field(gtk_put, NULL, x, y, w, h);
}

void nae_tos_raised(short x, short y, short w, short h)
{
    tos_raised(gtk_put, NULL, x, y, w, h);
}

void nae_tos_progress(short x, short y, short w, short h, int from, int to, int vertical)
{
    tos_progress(gtk_put, NULL, x, y, w, h, from, to, vertical);
}

void nae_tos_trough(short x, short y, short w, short h)
{
    tos_trough(gtk_put, NULL, x, y, w, h);
}

void nae_tos_bar_box(short x, short y, short w, short h, int pressed, int arrow)
{
    tos_bar_box(gtk_put, NULL, x, y, w, h, pressed, arrow);
}

void nae_tos_frame(short x, short y, short w, short h)
{
    tos_frame(gtk_put, NULL, x, y, w, h, TOS_BLACK);
}

void nae_tos_group(short x, short y, short w, short h)
{
    tos_frame(gtk_put, NULL, x, y, w, h, TOS_BORDERS);
}

void nae_tos_highlight(short x, short y, short w, short h)
{
    tos_highlight(gtk_put, NULL, x, y, w, h);
}

void nae_tos_header(short x, short y, short w, short h)
{
    tos_header(gtk_put, NULL, x, y, w, h);
}

void nae_tos_slider(short x, short y, short w, short h, short c, int vertical, int enabled)
{
    tos_slider(gtk_put, NULL, x, y, w, h, c, vertical, enabled);
}

void nae_tos_sign(short x, short y, short w, short h, int plus, int enabled)
{
    tos_sign(gtk_put, NULL, x, y, w, h, plus, enabled ? TOS_BLACK : TOS_SHADE);
}

void nae_tos_popup(short x, short y, short w, short h, short aw, int enabled)
{
    tos_popup(gtk_put, NULL, x, y, w, h, aw, 0, enabled);
}

/* a gtk+ box with its ground (a button's, a knob's), on the theme colour tok */
void nae_gtk_boxf(short x, short y, short w, short h, int pressed, int tok)
{
    gtk_box(gtk_put, NULL, x, y, w, h, pressed, look()->color[tok], 1);
}

/* fl_draw_arrow's single arrow (o 0 up, 1 down, 2 left, 3 right) in the box x, y, w, h, inset two (one under 8) */
void nae_gtk_arrow(short x, short y, short w, short h, int o, int enabled)
{
    int inset = w < 8 || h < 8 ? 1 : 2;
    gtk_arrow(gtk_put, NULL, x + inset, y + inset, w - 2 * inset, h - 2 * inset, o,
              look()->color[enabled ? TC_INK : TC_MENU_DISABLED]);
}

/* Fl_Choice's right end in the gtk+ scheme: the divider, then the two small arrows, in a box of x, y, w, h whose
 * arrow part is the last 20 pixels */
void nae_gtk_choice(short x, short y, short w, short h, int enabled)
{
    const struct theme_rgba face = look()->color[TC_BUTTON];
    int aw = 20, x1 = x + w - aw - 4;
    gtk_divider(gtk_put, NULL, x1, y + 2, y + h - 3, face);
    gtk_choice_arrow(gtk_put, NULL, x + w - aw - 2, y + 2, aw, h - 4, look()->color[enabled ? TC_INK : TC_MENU_DISABLED]);
}

/* Fl_Progress, horizontal: the box FL_DOWN_BOX in the ground, the columns from..to of it again in the selection
 * colour (the box clipped, so no frame at the cut) */
void nae_gtk_progress(short x, short y, short w, short h, int from, int to)
{
    int whole[2] = { x, x + w }, part[2] = { x + from, x + to };
    struct theme_rgba blue = { 0, 0, 255, 255 };
    gtk_box(gtk_put, whole, x, y, w, h, 1, look()->color[TC_WINDOW], 1);
    if (to > from)
        gtk_box(gtk_put, part, x, y, w, h, 1, blue, 1);
}

/* a thin gtk+ box (a tab's, the tab page's): fill selects the ground too */
void nae_gtk_thin(short x, short y, short w, short h, int pressed, int fill)
{
    gtk_thin_box(gtk_put, NULL, x, y, w, h, pressed, look()->color[TC_BUTTON], fill);
}

/* a round gtk+ box (a radio button's), its ground filled */
void nae_gtk_round(short x, short y, short d, int pressed, int tok)
{
    gtk_round_box(gtk_put, NULL, x, y, d, d, pressed, look()->color[tok]);
}

/* the grippers of a slider's knob or a scroll bar's, when gtk+ and long enough */
void nae_gtk_grippers(short x, short y, short w, short h)
{
    if (nae_gtk())
        gtk_grippers(gtk_put, NULL, x, y, w, h, look()->color[TC_BUTTON]);
}

/* edge3d on a ground of the theme colour tok (gtk+ shades that colour: a field's white, a button's grey) */
void edge3d_on(short x, short y, short w, short h, int pressed, int tok)
{
    if (nae_tos()) {                            /* a field's edge (TOS-X4's #202020), or a button's ring */
        if (pressed)
            tos_field(gtk_put, NULL, x, y, w, h);
        else
            tos_bevel(gtk_put, NULL, x, y, w, h, 0, look()->color[tok], 0);
        return;
    }
    if (nae_gtk()) {
        gtk_box(gtk_put, NULL, x, y, w, h, pressed, look()->color[tok], 0);
        return;
    }
    edge3d(x, y, w, h, pressed);
}

void edge3d(short x, short y, short w, short h, int pressed)
{
    if (nae_tos()) {                            /* TOS 4's ring; pressed, the face the shade */
        tos_bevel(gtk_put, NULL, x, y, w, h, pressed, look()->color[TC_BUTTON], pressed);
        return;
    }
    if (nae_gtk()) {
        gtk_box(gtk_put, NULL, x, y, w, h, pressed, look()->color[TC_BUTTON], 0);
        return;
    }
    short lit = LOOK_PEN(TC_LIGHT), shade = LOOK_PEN(TC_DARK);     /* GEM's WHITE, LBLACK in gem */
    short light = pressed ? shade : lit, dark = pressed ? lit : shade;
    bar(x, y, w, 1, light);
    bar(x, y, 1, h, light);
    bar(x, (short)(y + h - 1), w, 1, dark);
    bar((short)(x + w - 1), y, 1, h, dark);
}

void text_at(const struct widget *w, short x, short y, const char *s, short pen)
{
    text_font(w);
    vst_color(nae_vh, pen);
    vswr_mode(nae_vh, MD_TRANS);
    v_gtext(nae_vh, x, y, (char *)s);
    vswr_mode(nae_vh, MD_REPLACE);
}

/* a filled triangle, size pixels wide, centred on (x, y), pointing down
 * or up */
void triangle(short x, short y, short size, int down, short pen)
{
    short h = (short)(size / 2);
    short p[6] = { (short)(x - h), (short)(down ? y - h / 2 : y + h / 2), (short)(x + h),
                   (short)(down ? y - h / 2 : y + h / 2), x, (short)(down ? y + h / 2 + 1 : y - h / 2 - 1) };
    vsf_color(nae_vh, pen);
    vsf_interior(nae_vh, FIS_SOLID);
    vsf_perimeter(nae_vh, 0);
    v_fillarea(nae_vh, 3, p);
}

/* pointing right: a tree's closed node */
void triangle_right(short x, short y, short size, short pen)
{
    short h = (short)(size / 2);
    short p[6] = { (short)(x - h / 2), (short)(y - h), (short)(x - h / 2), (short)(y + h), (short)(x + h / 2 + 1), y };
    vsf_color(nae_vh, pen);
    vsf_interior(nae_vh, FIS_SOLID);
    vsf_perimeter(nae_vh, 0);
    v_fillarea(nae_vh, 3, p);
}

short background(void)
{
    if (nae_flat())
        return LOOK_PEN(TC_PAPER);
    short c, d;
    objc_sysvar(0, BACKGRCOL, 0, 0, &c, &d);
    return c;
}

/* ---- the theme (G6c, D73) ---- */

int nae_flat(void)
{
    const struct theme *t = look();
    struct theme_rgba b = t->color[TC_SELECTED], f = t->color[TC_SELECTED_TEXT];
    int gem = !b.r && !b.g && !b.b && f.r == 255 && f.g == 255 && f.b == 255;
    return t->metric[TM_BEVEL] == 0 && !gem;
}

short nae_pen(int tok)
{
    return LOOK_PEN(tok);
}

short nae_pen_sel(void)
{
    return nae_flat() || nae_tos() ? LOOK_PEN(TC_SELECTED) : BLUE;    /* TOS-X4's row:selected, #101010 */
}

short nae_pen_seltext(void)
{
    return nae_flat() || nae_tos() ? LOOK_PEN(TC_SELECTED_TEXT) : WHITE;
}

short nae_pen_ink(void)
{
    return nae_flat() ? LOOK_PEN(TC_INK) : BLACK;
}

short nae_pen_view(void)
{
    return nae_flat() ? LOOK_PEN(TC_WINDOW) : WHITE;
}

short nae_pen_dim(void)
{
    return nae_flat() ? LOOK_PEN(TC_MENU_DISABLED) : LBLACK;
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

void rbar(short x, short y, short w, short h, int r, short pen)
{
    if (r > w / 2)
        r = w / 2;
    if (r > h / 2)
        r = h / 2;
    if (r <= 0) {
        bar(x, y, w, h, pen);
        return;
    }
    for (int i = 0; i < r; i++) {
        int in = corner_inset(r, i);
        bar((short)(x + in), (short)(y + i), (short)(w - 2 * in), 1, pen);
        bar((short)(x + in), (short)(y + h - 1 - i), (short)(w - 2 * in), 1, pen);
    }
    bar(x, (short)(y + r), w, (short)(h - 2 * r), pen);
}

/* a rounded box: its one-pixel line, its ground inside */
void rframe(short x, short y, short w, short h, int r, short line, short ground)
{
    rbar(x, y, w, h, r, line);
    rbar((short)(x + 1), (short)(y + 1), (short)(w - 2), (short)(h - 2), r > 1 ? r - 1 : r, ground);
}

/* ---- the widgets' state ---- */

static short draw_widget(PARMBLK *pb);

struct widget *widget_of(OBJECT *tree, short obj)
{
    if (!tree || obj < 0 || (tree[obj].ob_type & 0xFF) != G_USERDEF)
        return NULL;
    USERBLK *ub = tree[obj].ob_spec.userblk;
    if (!ub || ub->ub_code != draw_widget)
        return NULL;
    return (struct widget *)ub->ub_parm;
}

struct widget *widget_make(OBJECT *tree, short obj, int kind, uint32_t flags)
{
    if (!tree || obj < 0)
        return NULL;
    struct widget *w = widget_of(tree, obj);
    if (w)
        nae_destroy(tree, obj);
    w = calloc(1, sizeof(*w));
    if (!w)
        return NULL;
    w->kind = kind;
    w->tree = tree;
    w->obj = obj;
    w->flags = flags;
    w->ub.ub_code = draw_widget;
    w->ub.ub_parm = (long)w;
    tree[obj].ob_type = (unsigned short)(kind << 8 | G_USERDEF);
    tree[obj].ob_spec.userblk = &w->ub;
    look_open();
    return w;
}

void widget_fire(struct widget *w, int event, NAE_EVENT *e)
{
    if (event <= 0 || event >= LISTENERS || !w->on[event].fn)
        return;
    e->event = event;
    e->obj = w->obj;
    w->on[event].fn(w->tree, e, w->on[event].data);
}

void nae_redraw(OBJECT *tree, short obj)
{
    short x, y;
    objc_offset(tree, obj, &x, &y);
    graf_mouse(M_OFF, NULL);
    objc_draw(tree, obj, MAX_DEPTH, x, y, tree[obj].ob_width, tree[obj].ob_height);
    graf_mouse(M_ON, NULL);
}

void nae_destroy(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    if (!w)
        return;
    for (uint32_t i = 0; i < w->nitems; i++)
        free(w->items[i]);
    free(w->items);
    free(w->pages);
    free(w->tooltip);
    choose_free(w);
    views_free(w);
    button_free(w);
    tree[obj].ob_type = G_BOX;
    tree[obj].ob_spec.index = 0x00001100L;      /* a box, no frame, light grey */
    free(w);
}

int nae_on(OBJECT *tree, short obj, int event, NAE_LISTENER fn, void *data)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || event <= 0 || event >= LISTENERS)
        return -1;
    w->on[event].fn = fn;
    w->on[event].data = data;
    return 0;
}

int nae_tooltip(OBJECT *tree, short obj, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (!w)
        return -1;
    free(w->tooltip);
    w->tooltip = text ? strdup(text) : NULL;
    return 0;
}

int nae_font(OBJECT *tree, short obj, short font_id, short points)
{
    struct widget *w = widget_of(tree, obj);
    if (!w)
        return -1;
    w->font = font_id;
    w->points = points;
    return 0;
}

int nae_enabled(OBJECT *tree, short obj, int enabled)
{
    if (!widget_of(tree, obj))
        return -1;
    if (enabled)
        tree[obj].ob_state &= (unsigned short)~DISABLED;
    else
        tree[obj].ob_state |= DISABLED;
    return 0;
}

int nae_visible(OBJECT *tree, short obj, int visible)
{
    if (!widget_of(tree, obj))
        return -1;
    if (visible)
        tree[obj].ob_flags &= (unsigned short)~HIDETREE;
    else
        tree[obj].ob_flags |= HIDETREE;
    return 0;
}

/* items: a copy of text into slot index by op */
int widget_items(struct widget *w, int op, uint32_t index, const char *text)
{
    if (op == NAE_DELETE) {
        if (index >= w->nitems)
            return -1;
        free(w->items[index]);
        memmove(&w->items[index], &w->items[index + 1], (w->nitems - index - 1) * sizeof(char *));
        if (w->pages)
            memmove(&w->pages[index], &w->pages[index + 1], (w->nitems - index - 1) * sizeof(short));
        w->nitems--;
        if (w->selected >= w->nitems && w->nitems)
            w->selected = w->nitems - 1;
        return 0;
    }
    if (op == NAE_SET) {
        if (index >= w->nitems)
            return -1;
        char *c = strdup(text ? text : "");
        if (!c)
            return -1;
        free(w->items[index]);
        w->items[index] = c;
        return 0;
    }
    if (op == NAE_ADD)
        index = w->nitems;
    if (index > w->nitems)
        return -1;
    char **it = realloc(w->items, (w->nitems + 1) * sizeof(char *));
    short *pg = realloc(w->pages, (w->nitems + 1) * sizeof(short));
    char *c = strdup(text ? text : "");
    if (it)
        w->items = it;
    if (pg)
        w->pages = pg;
    if (!it || !pg || !c) {
        free(c);
        return -1;
    }
    memmove(&w->items[index + 1], &w->items[index], (w->nitems - index) * sizeof(char *));
    memmove(&w->pages[index + 1], &w->pages[index], (w->nitems - index) * sizeof(short));
    w->items[index] = c;
    w->pages[index] = NIL;
    w->nitems++;
    return 0;
}

/* ---- progress ---- */

int nae_progress_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_PROGRESS, flags);
    if (!w)
        return -1;
    w->position = flags & NAE_UNDETERMINED ? -1 : 0;
    return 0;
}

void nae_progress_position(OBJECT *tree, short obj, float position)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_PROGRESS)
        return;
    w->position = position < 0 ? -1 : position > 1 ? 1 : position;
}

short nae_progress_thickness(short size)
{
    return (short)(size <= 0 ? 8 : size == 1 ? nae_metric(TM_PROGRESS_THICK, 14) : 20);
}

/* flat: a rounded track, filled in the accent */
static void progress_flat(struct widget *w, short x, short y, short ww, short h)
{
    int vert = w->flags & NAE_VERTICAL;
    short len = vert ? h : ww, thick = vert ? ww : h;
    int r = thick / 2 < 3 ? thick / 2 : 3;
    rbar(x, y, ww, h, r, LOOK_PEN(TC_SCROLL_THUMB));
    short a = 0, b;
    if (w->position < 0) {                  /* undetermined: a block moving along */
        short block = (short)(len / 4 > 8 ? len / 4 : 8);
        w->busy_step += 4;
        short at = (short)(w->busy_step % (len + block) - block);
        a = at < 0 ? 0 : at, b = (short)(at + block > len ? len : at + block);
    } else {
        b = (short)(w->position * len + 0.5f);
    }
    if (b <= a)
        return;
    if (vert)
        rbar(x, (short)(y + h - b), ww, (short)(b - a), r, LOOK_PEN(TC_ACCENT));
    else
        rbar((short)(x + a), y, (short)(b - a), h, r, LOOK_PEN(TC_ACCENT));
}

static void progress_draw(struct widget *w, short x, short y, short ww, short h)
{
    if (nae_flat()) {
        progress_flat(w, x, y, ww, h);
        return;
    }
    if (nae_tos()) {                                        /* TOS-X4: a #b3b3b3 trough, the bar #101010 */
        int vert = (w->flags & NAE_VERTICAL) != 0, len = (vert ? h : ww) - 2, from = 0, to;
        if (w->position < 0) {
            short block = (short)(len / 4 > 8 ? len / 4 : 8);
            w->busy_step += 4;
            short at = (short)(w->busy_step % (len + block) - block);
            from = at < 0 ? 0 : at, to = at + block > len ? len : at + block;
        } else {
            to = (int)(w->position * len + 0.5f);
        }
        nae_tos_progress(x, y, ww, h, from, to, vert);
        return;
    }
    if (nae_gtk() && !(w->flags & NAE_VERTICAL)) {          /* Fl_Progress, gtk+ */
        int from = 0, to;
        if (w->position < 0) {                  /* undetermined: a block moving along, a step a redraw */
            short block = (short)(ww / 4 > 8 ? ww / 4 : 8);
            w->busy_step += 4;
            short at = (short)(w->busy_step % (ww + block) - block);
            from = at < 0 ? 0 : at, to = at + block > ww ? ww : at + block;
        } else {
            to = (int)(w->position * ww + 0.5f);
        }
        nae_gtk_progress(x, y, ww, h, from, to);
        return;
    }
    bar(x, y, ww, h, WHITE);
    edge3d(x, y, ww, h, 1);
    short ix = (short)(x + 1), iy = (short)(y + 1), iw = (short)(ww - 2), ih = (short)(h - 2);
    int vert = w->flags & NAE_VERTICAL;
    short len = vert ? ih : iw;
    if (w->position < 0) {                  /* undetermined: a block moving along, a step a redraw */
        short block = (short)(len / 4 > 8 ? len / 4 : 8);
        w->busy_step += 4;
        short at = (short)(w->busy_step % (len + block) - block);
        short a = at < 0 ? 0 : at, b = (short)(at + block > len ? len : at + block);
        if (vert)
            bar(ix, (short)(iy + ih - b), iw, (short)(b - a), BLUE);
        else
            bar((short)(ix + a), iy, (short)(b - a), ih, BLUE);
        return;
    }
    short fill = (short)(w->position * len + 0.5f);
    if (vert)
        bar(ix, (short)(iy + ih - fill), iw, fill, BLUE);
    else
        bar(ix, iy, fill, ih, BLUE);
}

/* ---- slider ---- */

int nae_slider_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_SLIDER, flags);
    if (!w)
        return -1;
    if (flags & NAE_TICKS)
        w->ticks = 5;
    return 0;
}

void nae_slider_position(OBJECT *tree, short obj, float position)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_SLIDER)
        return;
    w->position = position < 0 ? 0 : position > 1 ? 1 : position;
}

float nae_slider_get_position(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_SLIDER ? w->position : 0;
}

void nae_slider_tickmarks(OBJECT *tree, short obj, uint32_t n, int left_top)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_SLIDER)
        return;
    w->ticks = n;
    w->ticks_lt = left_top;
}

int nae_metric(int tm, int dflt)
{
    int v = look_metric(tm);
    return v > 0 ? v : dflt;
}

void nae_slider_bounds(short length, short knob, short *w, short *h)
{
    short k = (short)(knob > 0 ? knob : KNOB);
    int thumb = nae_metric(TM_SLIDER_THUMB, 0);
    *w = length;
    *h = (short)(thumb > 0 && knob <= 0 ? thumb + 4 : k + 8);      /* the knob across the track, in the box's 2 px edges */
}

/* the track's ends along the slider (its knob's centre's range) */
static void track(const struct widget *w, short x, short y, short ww, short h, short *a, short *b)
{
    if (w->flags & NAE_VERTICAL) {
        *a = (short)(y + KNOB / 2 + 1);
        *b = (short)(y + h - KNOB / 2 - 2);
    } else {
        *a = (short)(x + KNOB / 2 + 1);
        *b = (short)(x + ww - KNOB / 2 - 2);
    }
}

/* flat: a thin track, the accent up to a round knob */
static void slider_flat(struct widget *w, short x, short y, short ww, short h, short a, short b)
{
    int vert = w->flags & NAE_VERTICAL;
    short c = (short)(vert ? b - (short)(w->position * (b - a) + 0.5f) : a + (short)(w->position * (b - a) + 0.5f));
    short mid = vert ? (short)(x + ww / 2) : (short)(y + h / 2);
    if (vert) {
        rbar((short)(mid - 2), a, 4, (short)(b - a + 1), 2, LOOK_PEN(TC_SCROLL_THUMB));
        rbar((short)(mid - 2), c, 4, (short)(b - c + 1), 2, LOOK_PEN(TC_ACCENT));
    } else {
        rbar(a, (short)(mid - 2), (short)(b - a + 1), 4, 2, LOOK_PEN(TC_SCROLL_THUMB));
        rbar(a, (short)(mid - 2), (short)(c - a + 1), 4, 2, LOOK_PEN(TC_ACCENT));
    }
    for (uint32_t t = 0; w->ticks > 1 && t < w->ticks; t++) {
        short at = (short)(a + (int)(b - a) * (int)t / (int)(w->ticks - 1));
        if (vert)
            bar(w->ticks_lt ? x : (short)(x + ww - 4), at, 4, 1, LOOK_PEN(TC_SCROLL_LINE));
        else
            bar(at, w->ticks_lt ? y : (short)(y + h - 4), 1, 4, LOOK_PEN(TC_SCROLL_LINE));
    }
    short kx = vert ? (short)(mid - KNOB / 2) : (short)(c - KNOB / 2), ky = vert ? (short)(c - KNOB / 2) : (short)(mid - KNOB / 2);
    rbar(kx, ky, KNOB, KNOB, KNOB / 2, LOOK_PEN(TC_ACCENT));
}

static void slider_draw(struct widget *w, short x, short y, short ww, short h)
{
    short a, b;
    track(w, x, y, ww, h, &a, &b);
    if (nae_flat()) {
        slider_flat(w, x, y, ww, h, a, b);
        return;
    }
    int vert = w->flags & NAE_VERTICAL;
    if (nae_tos()) {                            /* TOS-X4's: a thin trough, green to the knob, a small square knob */
        short c = (short)(vert ? b - (short)(w->position * (b - a) + 0.5f) : a + (short)(w->position * (b - a) + 0.5f));
        for (uint32_t t = 0; w->ticks > 1 && t < w->ticks; t++) {
            short at = (short)(a + (int)(b - a) * (int)t / (int)(w->ticks - 1));
            if (vert)
                bar(w->ticks_lt ? x : (short)(x + ww - 3), at, 3, 1, BLACK);
            else
                bar(at, w->ticks_lt ? y : (short)(y + h - 3), 1, 3, BLACK);
        }
        if (vert)
            nae_tos_slider(x, a, ww, (short)(b - a + 1), c, 1, !tree_disabled(w));
        else
            nae_tos_slider(a, y, (short)(b - a + 1), h, c, 0, !tree_disabled(w));
        return;
    }
    if (nae_gtk()) {                            /* Fl_Slider, gtk+: the whole box sunken, the knob raised in it */
        nae_gtk_boxf(x, y, ww, h, 1, TC_PAPER);
        short c = (short)(vert ? b - (short)(w->position * (b - a) + 0.5f) : a + (short)(w->position * (b - a) + 0.5f));
        short in = (short)((vert ? ww : h) - 4), kl = (short)(in / 2 + 1);   /* S = (breadth / 2) + 1 */
        if (nae_metric(TM_SLIDER_THUMB, 0) > 0)
            kl = (short)((in / 2) | 1);                                      /* Windows 2000's thumb: half its length, made odd */
        if (vert) {
            nae_gtk_boxf((short)(x + 2), (short)(c - kl / 2), in, kl, 0, TC_BUTTON);
            nae_gtk_grippers((short)(x + 2), (short)(c - kl / 2), in, kl);
        } else {
            nae_gtk_boxf((short)(c - kl / 2), (short)(y + 2), kl, in, 0, TC_BUTTON);
            nae_gtk_grippers((short)(c - kl / 2), (short)(y + 2), kl, in);
        }
        return;
    }
    /* the groove */
    if (vert)
        edge3d((short)(x + ww / 2 - 2), a, 4, (short)(b - a + 1), 1);
    else
        edge3d(a, (short)(y + h / 2 - 2), (short)(b - a + 1), 4, 1);
    /* the marks */
    for (uint32_t t = 0; w->ticks > 1 && t < w->ticks; t++) {
        short at = (short)(a + (int)(b - a) * (int)t / (int)(w->ticks - 1));
        if (vert)
            bar(w->ticks_lt ? x : (short)(x + ww - 4), at, 4, 1, LBLACK);
        else
            bar(at, w->ticks_lt ? y : (short)(y + h - 4), 1, 4, LBLACK);
    }
    /* the knob */
    short c = (short)(vert ? b - (short)(w->position * (b - a) + 0.5f) : a + (short)(w->position * (b - a) + 0.5f));
    short kx = vert ? (short)(x + 2) : (short)(c - KNOB / 2), ky = vert ? (short)(c - KNOB / 2) : (short)(y + 2);
    short kw = vert ? (short)(ww - 4) : KNOB, kh = vert ? KNOB : (short)(h - 4);
    bar(kx, ky, kw, kh, background());
    edge3d(kx, ky, kw, kh, 0);
    nae_gtk_grippers(kx, ky, kw, kh);
}

/* the position at a point along the slider */
static float slider_at(const struct widget *w, short x, short y, short ww, short h, short mx, short my)
{
    short a, b;
    track(w, x, y, ww, h, &a, &b);
    if (b <= a)
        return 0;
    float p = w->flags & NAE_VERTICAL ? (float)(b - my) / (float)(b - a) : (float)(mx - a) / (float)(b - a);
    if (p < 0)
        p = 0;
    if (p > 1)
        p = 1;
    if (w->ticks > 1) {                     /* to the nearest mark */
        float step = 1.0f / (float)(w->ticks - 1);
        p = (float)(int)(p / step + 0.5f) * step;
    }
    return p;
}

/* ---- tabs ---- */

static short tab_height(const struct widget *w)
{
    return (short)(text_height(w) + 8);
}

int nae_tabs_create(OBJECT *tree, short obj, uint32_t flags)
{
    return widget_make(tree, obj, NAE_TABS, flags) ? 0 : -1;
}

int nae_tabs_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TABS)
        return -1;
    return widget_items(w, op, index, text);
}

/* A tab's page: an object shown while the tab is chosen (HIDETREE the
 * others'). */
int nae_tabs_page(OBJECT *tree, short obj, uint32_t index, short page)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TABS || index >= w->nitems)
        return -1;
    w->pages[index] = page;
    for (uint32_t i = 0; i < w->nitems; i++)
        if (w->pages[i] != NIL) {
            if (i == w->selected)
                tree[w->pages[i]].ob_flags &= (unsigned short)~HIDETREE;
            else
                tree[w->pages[i]].ob_flags |= HIDETREE;
        }
    return 0;
}

void nae_tabs_selected(OBJECT *tree, short obj, uint32_t index)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TABS || index >= w->nitems)
        return;
    w->selected = index;
    for (uint32_t i = 0; i < w->nitems; i++)
        if (w->pages[i] != NIL) {
            if (i == index)
                tree[w->pages[i]].ob_flags &= (unsigned short)~HIDETREE;
            else
                tree[w->pages[i]].ob_flags |= HIDETREE;
        }
}

uint32_t nae_tabs_get_selected(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_TABS ? w->selected : 0;
}

void nae_tabs_bounds(OBJECT *tree, short obj, short length, short *ww, short *h)
{
    struct widget *w = widget_of(tree, obj);
    short sum = 4;
    for (uint32_t i = 0; w && i < w->nitems; i++)
        sum = (short)(sum + text_width(w, w->items[i]) + 2 * TAB_PAD);
    *ww = length > sum ? length : sum;
    *h = tab_height(w);
}

/* tab i's rectangle, from the object's (x, y) */
static void tab_rect(struct widget *w, uint32_t i, short x, short y, short *tx, short *tw)
{
    short at = (short)(x + 4);
    for (uint32_t k = 0; k < i; k++)
        at = (short)(at + text_width(w, w->items[k]) + 2 * TAB_PAD);
    *tx = at;
    *tw = (short)(text_width(w, w->items[i]) + 2 * TAB_PAD);
    (void)y;
}

/* tab index's rectangle on the screen (the tree where it is drawn) */
int nae_tabs_rect(OBJECT *tree, short obj, uint32_t index, short *x, short *y, short *ww, short *h)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TABS || index >= w->nitems)
        return -1;
    short ox, oy;
    objc_offset(tree, obj, &ox, &oy);
    tab_rect(w, index, ox, oy, x, ww);
    *y = oy;
    *h = tab_height(w);
    return 0;
}

/* flat: the tabs' names on the panel, the chosen one underlined in the
 * accent, a line under them and around the page */
static void tabs_flat(struct widget *w, short x, short y, short ww, short h)
{
    short th = tab_height(w), line = LOOK_PEN(TC_BUTTON_FRAME);
    bar(x, y, ww, h, LOOK_PEN(TC_PAPER));
    bar(x, (short)(y + th - 1), ww, 1, line);
    bar(x, (short)(y + th - 1), 1, (short)(h - th + 1), line);
    bar((short)(x + ww - 1), (short)(y + th - 1), 1, (short)(h - th + 1), line);
    bar(x, (short)(y + h - 1), ww, 1, line);
    for (uint32_t i = 0; i < w->nitems; i++) {
        short tx, tw;
        tab_rect(w, i, x, y, &tx, &tw);
        if (i == w->selected)
            bar(tx, (short)(y + th - 3), tw, 3, LOOK_PEN(TC_ACCENT));
        text_at(w, (short)(tx + TAB_PAD), (short)(y + 4), w->items[i], tree_disabled(w) ? nae_pen_dim() : nae_pen_ink());
    }
}

static void tabs_draw(struct widget *w, short x, short y, short ww, short h)
{
    if (nae_flat()) {
        tabs_flat(w, x, y, ww, h);
        return;
    }
    short th = tab_height(w), bg = background();
    bar(x, y, ww, h, bg);
    {                                       /* the AES's tabs and page (OT_G_TAB, OT_G_TABPAGE), WinDom's the same */
        unsigned off = tree_disabled(w) ? OS_DISABLED : 0;
        nae_styled(x, (short)(y + th - 1), ww, (short)(h - th + 1), OT_G_TABPAGE, 0, 0, 0);
        for (int pass = 0; pass < 2; pass++)            /* the others, then the chosen one over them */
            for (uint32_t i = 0; i < w->nitems; i++) {
                int sel = i == w->selected;
                if (sel != pass)
                    continue;
                short tx, tw;
                tab_rect(w, i, x, y, &tx, &tw);
                nae_styled(tx, y, tw, (short)(th - 1), OT_G_TAB, 0, (sel ? OS_SELECTED : 0) | off | (0x7Fu << 8),
                           (long)w->items[i]);
            }
        return;
    }
    if (nae_tos()) {                        /* TOS-X4: the page raised; the tabs (the AES's draw them, above) */
        nae_tos_raised(x, (short)(y + th - 1), ww, (short)(h - th + 1));
        for (int pass = 0; pass < 2; pass++)
            for (uint32_t i = 0; i < w->nitems; i++) {
                int sel = i == w->selected;
                if (sel != pass)
                    continue;
                short tx, tw, top = sel ? y : (short)(y + 2);
                tab_rect(w, i, x, y, &tx, &tw);
                short tabh = (short)(y + th - top);
                if (sel) {
                    bar(tx, top, tw, tabh, bg);
                    nae_tos_raised(tx, top, tw, (short)(tabh + 1));
                    bar((short)(tx + 1), (short)(y + th - 1), (short)(tw - 2), 2, bg);
                } else {
                    bar(tx, top, tw, (short)(tabh - 1), LOOK_PEN(TC_DARK));
                    nae_tos_frame(tx, top, tw, (short)(tabh - 1));
                }
                text_at(w, (short)(tx + TAB_PAD), (short)(top + 4), w->items[i],
                        tree_disabled(w) ? LBLACK : sel ? BLACK : WHITE);
            }
        return;
    }
    if (nae_gtk()) {                        /* Fl_Tabs, gtk+: thin up boxes, the chosen tab a pixel higher and open */
        nae_gtk_thin(x, (short)(y + th - 1), ww, (short)(h - th + 1), 0, 1);        /* the page */
        for (int pass = 0; pass < 2; pass++)                    /* the others, then the chosen one over them */
            for (uint32_t i = 0; i < w->nitems; i++) {
                int sel = i == w->selected;
                if (sel != pass)
                    continue;
                short tx, tw, top = sel ? y : (short)(y + 2);
                tab_rect(w, i, x, y, &tx, &tw);
                nae_gtk_thin(tx, top, tw, (short)(y + th - top), 0, 1);
                if (sel)
                    bar((short)(tx + 1), (short)(y + th - 1), (short)(tw - 2), 1, bg);
                text_at(w, (short)(tx + TAB_PAD), (short)(top + 4), w->items[i],
                        tree_disabled(w) ? LBLACK : BLACK);
            }
        return;
    }
    /* the page's frame below the tabs: raised */
    edge3d(x, (short)(y + th - 1), ww, (short)(h - th + 1), 0);
    for (uint32_t i = 0; i < w->nitems; i++) {
        short tx, tw;
        tab_rect(w, i, x, y, &tx, &tw);
        int sel = i == w->selected;
        short top = sel ? y : (short)(y + 2);
        bar(tx, top, tw, (short)(y + th - top), bg);
        bar(tx, top, tw, 1, WHITE);                         /* its top, left: light */
        bar(tx, top, 1, (short)(y + th - top), WHITE);
        bar((short)(tx + tw - 1), top, 1, (short)(y + th - top), LBLACK);   /* its right: dark */
        if (sel)
            bar((short)(tx + 1), (short)(y + th - 1), (short)(tw - 2), 1, bg);   /* open into its page */
        text_at(w, (short)(tx + TAB_PAD), (short)(top + 4), w->items[i],
                tree_disabled(w) ? LBLACK : BLACK);
    }
}

/* ---- drawing, by objc_draw ---- */

int tree_disabled(const struct widget *w)
{
    return (w->tree[w->obj].ob_state & DISABLED) != 0;
}

/* the clip of the widget being drawn (draw_widget's), for nae_styled */
static short cur_clip[4];

/* one object drawn by the AES in the theme (ot_objc_styled, D93): NappAES's check boxes and radios, tabs, popups and
 * arrow buttons are the AES's -- WinDom's, CF-Lib's and FlyDials' too -- so every library draws one widget one way */
void nae_styled(short x, short y, short w, short h, unsigned type, unsigned flags, unsigned state, long spec)
{
    ot_objc_styled(x, y, w, h, type, flags, state, spec, cur_clip[0], cur_clip[1],
                   (short)(cur_clip[2] - cur_clip[0] + 1), (short)(cur_clip[3] - cur_clip[1] + 1));
    vs_clip(nae_vh, 1, cur_clip);
}

static short draw_widget(PARMBLK *pb)
{
    struct widget *w = (struct widget *)pb->pb_parm;
    look_open();
    short clip[4] = { pb->pb_xc, pb->pb_yc, (short)(pb->pb_xc + pb->pb_wc - 1), (short)(pb->pb_yc + pb->pb_hc - 1) };
    for (int k = 0; k < 4; k++)
        cur_clip[k] = clip[k];
    vs_clip(nae_vh, 1, clip);
    switch (w->kind) {
    case NAE_PROGRESS:
        progress_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h);
        break;
    case NAE_SLIDER:
        bar(pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h, background());
        slider_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h);
        break;
    case NAE_TABS:
        tabs_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h);
        break;
    case NAE_POPUP:
    case NAE_COMBO:
    case NAE_UPDOWN:
        choose_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h);
        break;
    case NAE_VIEW:
    case NAE_LIST:
    case NAE_TREE:
        views_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h);
        break;
    case NAE_BUTTON:
        button_draw(w, pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h, clip);
        break;
    default:
        bar(pb->pb_x, pb->pb_y, pb->pb_w, pb->pb_h, background());
        break;
    }
    vs_clip(nae_vh, 0, clip);
    return 0;                               /* nothing more for the AES to draw */
}

/* ---- the stand-ins of a resource ---- */

int nae_rsrc_fix(OBJECT *tree)
{
    int n = 0;
    for (short i = 0; tree; i++) {
        int kind = NAE_KIND(tree[i].ob_type);
        int base = tree[i].ob_type & 0xFF;
        if (kind >= NAE_PROGRESS && kind <= NAE_TREE && base != G_USERDEF) {
            /* a stand-in's text, '|' between items: the tabs' */
            char text[256] = "";
            if ((base == G_BUTTON || base == G_STRING) && tree[i].ob_spec.free_string)
                snprintf(text, sizeof(text), "%s", tree[i].ob_spec.free_string);
            int ok = -1;
            switch (kind) {
            case NAE_PROGRESS:
                ok = nae_progress_create(tree, i, 0);
                break;
            case NAE_SLIDER:
                ok = nae_slider_create(tree, i, tree[i].ob_width < tree[i].ob_height ? NAE_VERTICAL : 0);
                break;
            case NAE_UPDOWN:
                ok = nae_updown_create(tree, i, 0);
                break;
            case NAE_VIEW:
                ok = nae_view_create(tree, i, NAE_BORDER | NAE_SCROLL);
                break;
            case NAE_LIST:
                ok = nae_list_create(tree, i, NAE_BORDER | NAE_SCROLL);
                break;
            case NAE_TREE:
                ok = nae_tree_create(tree, i, NAE_BORDER | NAE_SCROLL);
                break;
            case NAE_TABS:
            case NAE_POPUP:
            case NAE_COMBO:
                ok = kind == NAE_TABS ? nae_tabs_create(tree, i, 0) : kind == NAE_POPUP ? nae_popup_create(tree, i, 0)
                                                                    : nae_combo_create(tree, i, NAE_EDITABLE);
                for (char *s = text, *e; ok == 0 && *s; s = *e ? e + 1 : e) {
                    e = strchr(s, '|');
                    if (!e)
                        e = s + strlen(s);
                    char c = *e;
                    *e = 0;
                    if (kind == NAE_TABS)
                        nae_tabs_elem(tree, i, NAE_ADD, 0, s);
                    else if (kind == NAE_POPUP)
                        nae_popup_elem(tree, i, NAE_ADD, 0, s);
                    else
                        nae_combo_elem(tree, i, NAE_ADD, 0, s);
                    *e = c;
                }
                break;
            default:
                break;
            }
            if (!ok)
                n++;
        }
        if (tree[i].ob_flags & LASTOB)
            break;
    }
    return n;
}

/* ---- mouse and keys ---- */

static OBJECT *focus_tree;
static short focus_obj = NIL;

/* a click on a widget: 1 taken */
static int widget_click(struct widget *w, short mx, short my, short clicks)
{
    (void)clicks;
    if (tree_disabled(w))
        return 1;
    short x, y;
    objc_offset(w->tree, w->obj, &x, &y);
    short ww = w->tree[w->obj].ob_width, h = w->tree[w->obj].ob_height;
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    switch (w->kind) {
    case NAE_SLIDER: {
        focus_tree = w->tree;
        focus_obj = w->obj;
        /* to where it was clicked, then with the mouse while it is held */
        short bx = mx, by = my, button = 1, ks;
        for (int k = 0; button & 1; k++) {
            float p = slider_at(w, x, y, ww, h, bx, by);
            if (p != w->position) {
                w->position = p;
                nae_redraw(w->tree, w->obj);
                e.position = p;
                widget_fire(w, NAE_ONMOVED, &e);
            }
            evnt_timer(20);
            graf_mkstate(&bx, &by, &button, &ks);
        }
        return 1;
    }
    case NAE_TABS:
        for (uint32_t i = 0; i < w->nitems; i++) {
            short tx, tw;
            tab_rect(w, i, x, y, &tx, &tw);
            if (mx >= tx && mx < tx + tw && my >= y && my < y + tab_height(w)) {
                if (i != w->selected) {
                    nae_tabs_selected(w->tree, w->obj, i);
                    nae_redraw(w->tree, ROOT);       /* the pages too */
                    e.index = (int32_t)i;
                    widget_fire(w, NAE_ONSELECT, &e);
                }
                return 1;
            }
        }
        return 1;
    case NAE_BUTTON:
        return button_click_at(w, mx, my);
    default:
        return w->kind >= NAE_VIEW ? views_click(w, mx, my, clicks) : choose_click(w, mx, my, clicks);
    }
}

/* a key for the widget with the focus: 1 taken */
static int widget_key(struct widget *w, short key, short kstate)
{
    int scan = (key >> 8) & 0xFF;
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    if (w->kind == NAE_SLIDER) {
        float step = w->ticks > 1 ? 1.0f / (float)(w->ticks - 1) : 0.05f, p = w->position;
        if (scan == 0x4D || scan == 0x48)           /* Right, Up */
            p += step;
        else if (scan == 0x4B || scan == 0x50)      /* Left, Down */
            p -= step;
        else if (scan == 0x47)                      /* Home */
            p = 0;
        else if (scan == 0x4F)                      /* End */
            p = 1;
        else
            return 0;
        p = p < 0 ? 0 : p > 1 ? 1 : p;
        if (p != w->position) {
            w->position = p;
            nae_redraw(w->tree, w->obj);
            e.position = p;
            widget_fire(w, NAE_ONMOVED, &e);
        }
        return 1;
    }
    if (w->kind == NAE_TABS && (scan == 0x4B || scan == 0x4D) && w->nitems) {
        uint32_t i = scan == 0x4D ? (w->selected + 1) % w->nitems : (w->selected + w->nitems - 1) % w->nitems;
        nae_tabs_selected(w->tree, w->obj, i);
        nae_redraw(w->tree, ROOT);
        e.index = (int32_t)i;
        widget_fire(w, NAE_ONSELECT, &e);
        return 1;
    }
    if (w->kind == NAE_BUTTON)
        return button_key(w, key);
    return w->kind >= NAE_VIEW ? views_key(w, key, kstate) : choose_key(w, key);
}

/* progress bars with no position in tree: drawn again, a step on */
static int busy_bars(OBJECT *tree, int draw)
{
    int n = 0;
    for (short i = 0;; i++) {
        struct widget *w = widget_of(tree, i);
        if (w && w->kind == NAE_PROGRESS && w->position < 0 && !(tree[i].ob_flags & HIDETREE)) {
            n++;
            if (draw)
                nae_redraw(tree, i);
        }
        if (tree[i].ob_flags & LASTOB)
            break;
    }
    return n;
}

int nae_evnt(OBJECT *tree, EVNT *ev)
{
    int took = 0;
    if (ev->mwhich & MU_TIMER)
        busy_bars(tree, 1);
    if (ev->mwhich & MU_BUTTON) {
        short obj = objc_find(tree, ROOT, MAX_DEPTH, ev->mx, ev->my);
        struct widget *w = widget_of(tree, obj);
        if (focus_tree == tree && focus_obj != NIL && focus_obj != obj) {
            struct widget *f = widget_of(tree, focus_obj);
            if (f) {
                choose_blur(f);             /* a combo's text told as it leaves */
                views_blur(f);              /* a view told it lost the focus */
            }
            focus_obj = NIL;                /* a click elsewhere: no widget's focus */
        }
        if (w) {
            focus_tree = tree;
            focus_obj = obj;                /* the keys its, if it takes any */
            widget_click(w, ev->mx, ev->my, ev->mclicks);
            ev->mwhich &= (short)~MU_BUTTON;
            took = 1;
        }
    }
    if ((ev->mwhich & MU_KEYBD) && focus_tree == tree && focus_obj != NIL) {
        struct widget *w = widget_of(tree, focus_obj);
        if (w && (ev->key & 0xFF) == 9) {  /* Tab: the dialog's; the focus leaves the widget */
            choose_blur(w);
            views_blur(w);
            focus_obj = NIL;
        } else if (w && widget_key(w, ev->key, ev->kstate)) {
            ev->mwhich &= (short)~MU_KEYBD;
            took = 1;
        }
    }
    return took;
}

static short form_do_owned(OBJECT *tree, short start);

/* C9b6a: the screen and the mouse the dialog's while it runs, as TOS's form_do takes them (the bare-metal edition's
 * aes_form_do too): a press where another program's window or the desktop is is the dialog's */
short nae_form_do(OBJECT *tree, short start)
{
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    short r = form_do_owned(tree, start);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    return r;
}

static short form_do_owned(OBJECT *tree, short start)
{
    short edit = start;
    if (edit <= 0 || !(tree[edit].ob_flags & EDITABLE)) {
        edit = NIL;
        for (short i = 0;; i++) {
            if ((tree[i].ob_flags & EDITABLE) && !(tree[i].ob_flags & HIDETREE) && !(tree[i].ob_state & DISABLED)) {
                edit = i;
                break;
            }
            if (tree[i].ob_flags & LASTOB)
                break;
        }
    }
    short idx = 0;
    if (edit != NIL)
        objc_edit(tree, edit, 0, &idx, ED_INIT);
    focus_tree = tree;
    focus_obj = NIL;
    for (;;) {
        short mx, my, mb, ks, key, clicks, msg[8];
        int busy = busy_bars(tree, 0);
        short which = evnt_multi((short)(MU_KEYBD | MU_BUTTON | (busy ? MU_TIMER : 0)), 2, 1, 1, 0, 0, 0, 0, 0, 0, 0,
                                 0, 0, 0, msg, 100, &mx, &my, &mb, &ks, &key, &clicks);
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = which;
        ev.mx = mx;
        ev.my = my;
        ev.mbutton = mb;
        ev.kstate = ks;
        ev.key = key;
        ev.mclicks = clicks;
        nae_evnt(tree, &ev);
        which = ev.mwhich;
        short next = edit, out = 0;
        int going = 1;
        if (which & MU_KEYBD) {
            going = form_keybd(tree, edit, edit, key, &next, &out);
            if (going && out && edit != NIL)
                objc_edit(tree, edit, out, &idx, ED_CHAR);
        }
        if (going && (which & MU_BUTTON)) {
            short obj = objc_find(tree, ROOT, MAX_DEPTH, mx, my);
            if (obj != NIL) {
                going = form_button(tree, obj, clicks, &next);
                if (!going) {
                    if (edit != NIL)
                        objc_edit(tree, edit, 0, &idx, ED_END);
                    focus_tree = NULL;
                    return (short)(next | (clicks > 1 ? 0x8000 : 0));
                }
            }
        }
        if (!going) {
            if (edit != NIL)
                objc_edit(tree, edit, 0, &idx, ED_END);
            focus_tree = NULL;
            return next;
        }
        if (next != edit && next != 0 && next != NIL && (tree[next].ob_flags & EDITABLE)) {
            if (edit != NIL)
                objc_edit(tree, edit, 0, &idx, ED_END);
            edit = next;
            objc_edit(tree, edit, 0, &idx, ED_INIT);
        }
    }
}
