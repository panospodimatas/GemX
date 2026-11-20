/* GemX -- NAPPAES.SLB's views: the program's own view, the list of
 * columns, the tree (G6a3, design.md D57, D71).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A view is drawn by the program: its NAE_ONDRAW listener is given NappAES's
 * workstation, clipped to what shows, and where the content's 0,0 is on
 * the screen -- the content as large as nae_view_content_size says,
 * scrolled by the view's scroll bars (NAE_SCROLL), framed (NAE_BORDER).
 * The mouse in it is told as NAppGUI's views are: pressed (NAE_ONDOWN),
 * moved with a button held (NAE_ONDRAG), let go (NAE_ONUP), a click
 * (NAE_ONCLICK); its keys (NAE_ONKEYDOWN) while it has the focus; the focus
 * had and lost (NAE_ONFOCUS).
 * A list of columns and a tree are NappAES's own, drawn on the same frame
 * and scroll bars: a list's header and rows, a click or the keys choosing
 * one (NAE_ONSELECT); a tree's rows, each with its children under it,
 * opened and closed by its arrow or Right and Left (NAE_ONOPEN).
 */
#include <stdlib.h>
#include <string.h>
#include <osbind.h>                     /* C9b6a: the bare-metal edition's <addos.h> */
#include "nappaes_int.h"

#define BAR         (look_metric(TM_BOX_STYLE) == 1 ? 15 : 16)                  /* a scroll bar's breadth */
#define INDENT      nae_metric(TM_TREE_INDENT, 16)  /* a tree's level */
#define CLICK_SLOP  3                   /* moved no more than this: a click */

/* ---- the frame and the scroll bars, every kind's ---- */

/* The visible area inside the frame and the scroll bars. */
static void inner(const struct widget *w, short x, short y, short ww, short h, short *ix, short *iy, short *iw,
                  short *ih, int *vbar, int *hbar)
{
    short b = (w->flags & NAE_BORDER) ? 2 : 0;
    *ix = (short)(x + b);
    *iy = (short)(y + b);
    *iw = (short)(ww - 2 * b);
    *ih = (short)(h - 2 * b);
    *vbar = *hbar = 0;
    if (w->flags & NAE_SCROLL) {
        *vbar = w->content_h > *ih;
        *hbar = w->content_w > *iw - (*vbar ? BAR : 0);
        if (*hbar && !*vbar)
            *vbar = w->content_h > *ih - BAR;
        if (*vbar)
            *iw = (short)(*iw - BAR);
        if (*hbar)
            *ih = (short)(*ih - BAR);
    }
}

static void clamp_scroll(struct widget *w, short iw, short ih)
{
    short mx = (short)(w->content_w > iw ? w->content_w - iw : 0);
    short my = (short)(w->content_h > ih ? w->content_h - ih : 0);
    if (w->scroll_x > mx)
        w->scroll_x = mx;
    if (w->scroll_y > my)
        w->scroll_y = my;
    if (w->scroll_x < 0)
        w->scroll_x = 0;
    if (w->scroll_y < 0)
        w->scroll_y = 0;
}

/* a scroll bar: its track and its thumb (vertical, or not) */
/* flat: the theme's trough, a rounded thumb inset in it */
static void scroll_flat(short x, short y, short len, int vertical, short pos, short page, short total)
{
    if (vertical)
        bar(x, y, BAR, len, nae_pen(TC_SCROLL_TROUGH));
    else
        bar(x, y, len, BAR, nae_pen(TC_SCROLL_TROUGH));
    if (total <= 0 || page >= total)
        return;
    short tl = (short)((long)len * page / total), at = (short)((long)(len - (tl < 12 ? 12 : tl)) * pos /
                                                                 (total - page));
    if (tl < 12)
        tl = 12;
    if (vertical)
        rbar((short)(x + 3), (short)(y + at + 1), BAR - 6, (short)(tl - 2), 4, nae_pen(TC_SCROLL_THUMB));
    else
        rbar((short)(x + at + 1), (short)(y + 3), (short)(tl - 2), BAR - 6, 4, nae_pen(TC_SCROLL_THUMB));
}

static void scroll_bar(short x, short y, short len, int vertical, short pos, short page, short total)
{
    if (nae_flat()) {
        scroll_flat(x, y, len, vertical, pos, page, total);
        return;
    }
    short bg = background();
    if (nae_tos()) {                                    /* TOS-X4's: the dark trough, the knob framed in #202020 */
        short bw = vertical ? BAR : len, bh = vertical ? len : BAR;
        nae_tos_trough(x, y, bw, bh);
        if (total <= 0 || page >= total)
            return;
        short tl = (short)((long)len * page / total);
        short at = (short)((long)(len - (tl < 12 ? 12 : tl)) * pos / (total - page));
        if (tl < 12)
            tl = 12;
        if (vertical)
            nae_tos_bar_box(x, (short)(y + at), BAR, tl, 0, -1);
        else
            nae_tos_bar_box((short)(x + at), y, tl, BAR, 0, -1);
        return;
    }
    if (nae_gtk()) {                                    /* Fl_Scrollbar's trough and knob, gtk+ */
        short bw = vertical ? BAR : len, bh = vertical ? len : BAR;
        bar(x, y, bw, bh, LOOK_PEN(TC_SCROLL_TROUGH));
        if (total <= 0 || page >= total)
            return;
        short tl = (short)((long)len * page / total);
        short at = (short)((long)(len - (tl < 12 ? 12 : tl)) * pos / (total - page));
        if (tl < 12)
            tl = 12;
        if (vertical) {
            nae_gtk_boxf(x, (short)(y + at), BAR, tl, 0, TC_BUTTON);
            nae_gtk_grippers(x, (short)(y + at), BAR, tl);
        } else {
            nae_gtk_boxf((short)(x + at), y, tl, BAR, 0, TC_BUTTON);
            nae_gtk_grippers((short)(x + at), y, tl, BAR);
        }
        return;
    }
    if (vertical) {
        bar(x, y, BAR, len, LWHITE);
        edge3d(x, y, BAR, len, 1);
    } else {
        bar(x, y, len, BAR, LWHITE);
        edge3d(x, y, len, BAR, 1);
    }
    if (total <= 0 || page >= total)
        return;
    short tl = (short)((long)len * page / total), at = (short)((long)(len - (tl < 12 ? 12 : tl)) * pos /
                                                                 (total - page));
    if (tl < 12)
        tl = 12;
    if (vertical) {
        bar((short)(x + 1), (short)(y + at), BAR - 2, tl, bg);
        edge3d((short)(x + 1), (short)(y + at), BAR - 2, tl, 0);
    } else {
        bar((short)(x + at), (short)(y + 1), tl, BAR - 2, bg);
        edge3d((short)(x + at), (short)(y + 1), tl, BAR - 2, 0);
    }
}

static void frame_and_bars(struct widget *w, short x, short y, short ww, short h)
{
    short ix, iy, iw, ih;
    int vb, hb;
    inner(w, x, y, ww, h, &ix, &iy, &iw, &ih, &vb, &hb);
    clamp_scroll(w, iw, ih);
    if ((w->flags & NAE_BORDER) && nae_flat()) {   /* a line, the view's ground inside it */
        short line = nae_pen(TC_BUTTON_FRAME), g = nae_pen_view();
        bar(x, y, ww, 1, line), bar(x, (short)(y + h - 1), ww, 1, line);
        bar(x, y, 1, h, line), bar((short)(x + ww - 1), y, 1, h, line);
        bar((short)(x + 1), (short)(y + 1), (short)(ww - 2), 1, g), bar((short)(x + 1), (short)(y + h - 2), (short)(ww - 2), 1, g);
        bar((short)(x + 1), (short)(y + 1), 1, (short)(h - 2), g), bar((short)(x + ww - 2), (short)(y + 1), 1, (short)(h - 2), g);
    } else if (w->flags & NAE_BORDER) {
        edge3d_on(x, y, ww, h, 1, TC_WINDOW);
        edge3d_on((short)(x + 1), (short)(y + 1), (short)(ww - 2), (short)(h - 2), 1, TC_WINDOW);
    }
    if (vb)
        scroll_bar((short)(ix + iw), iy, ih, 1, w->scroll_y, ih, (short)w->content_h);
    if (hb)
        scroll_bar(ix, (short)(iy + ih), iw, 0, w->scroll_x, iw, (short)w->content_w);
    if (vb && hb)
        bar((short)(ix + iw), (short)(iy + ih), BAR, BAR, background());
}

/* A click on a scroll bar: a page that way (1), or nothing (0). */
static int bar_click(struct widget *w, short x, short y, short ww, short h, short mx, short my)
{
    short ix, iy, iw, ih;
    int vb, hb;
    inner(w, x, y, ww, h, &ix, &iy, &iw, &ih, &vb, &hb);
    if (vb && mx >= ix + iw && mx < ix + iw + BAR && my >= iy && my < iy + ih) {
        short len = ih, tl = (short)((long)len * ih / w->content_h);
        if (tl < 12)
            tl = 12;
        short at = (short)((long)(len - tl) * w->scroll_y / (w->content_h - ih > 0 ? w->content_h - ih : 1));
        w->scroll_y = (short)(my < iy + at ? w->scroll_y - ih : my >= iy + at + tl ? w->scroll_y + ih
                                                                                    : w->scroll_y);
        clamp_scroll(w, iw, ih);
        return 1;
    }
    if (hb && my >= iy + ih && my < iy + ih + BAR && mx >= ix && mx < ix + iw) {
        short len = iw, tl = (short)((long)len * iw / w->content_w);
        if (tl < 12)
            tl = 12;
        short at = (short)((long)(len - tl) * w->scroll_x / (w->content_w - iw > 0 ? w->content_w - iw : 1));
        w->scroll_x = (short)(mx < ix + at ? w->scroll_x - iw : mx >= ix + at + tl ? w->scroll_x + iw
                                                                                    : w->scroll_x);
        clamp_scroll(w, iw, ih);
        return 1;
    }
    return 0;
}

/* ---- the view ---- */

int nae_view_create(OBJECT *tree, short obj, uint32_t flags)
{
    return widget_make(tree, obj, NAE_VIEW, flags) ? 0 : -1;
}

void nae_view_scroll(OBJECT *tree, short obj, short x, short y)
{
    struct widget *w = widget_of(tree, obj);
    if (!w)
        return;
    w->scroll_x = x;
    w->scroll_y = y;
}

void nae_view_scroll_get(OBJECT *tree, short obj, short *x, short *y)
{
    struct widget *w = widget_of(tree, obj);
    *x = w ? w->scroll_x : 0;
    *y = w ? w->scroll_y : 0;
}

void nae_view_content_size(OBJECT *tree, short obj, short ww, short h)
{
    struct widget *w = widget_of(tree, obj);
    if (!w)
        return;
    w->content_w = ww;
    w->content_h = h;
}

void nae_view_need_display(OBJECT *tree, short obj)
{
    if (widget_of(tree, obj))
        nae_redraw(tree, obj);
}

/* ---- the list ---- */

static short header_h(const struct widget *w)
{
    return (short)(text_height(w) + 6);
}

int nae_list_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_LIST, flags);
    if (!w)
        return -1;
    w->sel_row = -1;
    return 0;
}

static void list_size(struct widget *w)
{
    short cw = 0;
    for (uint32_t c = 0; c < w->ncols; c++)
        cw = (short)(cw + w->col_w[c]);
    w->content_w = cw;
    w->content_h = (short)(w->nrows * nae_row_height());
}

int nae_list_column(OBJECT *tree, short obj, int op, uint32_t index, const char *title, short width)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_LIST || op != NAE_ADD || w->ncols >= NAE_COLUMNS)
        return -1;
    (void)index;
    w->col_title[w->ncols] = strdup(title ? title : "");
    w->col_w[w->ncols] = width;
    w->ncols++;
    list_size(w);
    return 0;
}

int nae_list_row(OBJECT *tree, short obj, int op, uint32_t index, const char *const *cells)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_LIST)
        return -1;
    if (op == NAE_ADD)
        index = w->nrows;
    if (op == NAE_DELETE) {
        if (index >= w->nrows)
            return -1;
        for (uint32_t c = 0; c < w->ncols; c++)
            free(w->cells[index * NAE_COLUMNS + c]);
        memmove(&w->cells[index * NAE_COLUMNS], &w->cells[(index + 1) * NAE_COLUMNS],
                (w->nrows - index - 1) * NAE_COLUMNS * sizeof(char *));
        w->nrows--;
        list_size(w);
        return 0;
    }
    if (op == NAE_SET) {
        if (index >= w->nrows)
            return -1;
        for (uint32_t c = 0; c < w->ncols; c++) {
            free(w->cells[index * NAE_COLUMNS + c]);
            w->cells[index * NAE_COLUMNS + c] = strdup(cells && cells[c] ? cells[c] : "");
        }
        return 0;
    }
    if (index > w->nrows)
        return -1;
    char **cl = realloc(w->cells, (w->nrows + 1) * NAE_COLUMNS * sizeof(char *));
    if (!cl)
        return -1;
    w->cells = cl;
    memmove(&w->cells[(index + 1) * NAE_COLUMNS], &w->cells[index * NAE_COLUMNS],
            (w->nrows - index) * NAE_COLUMNS * sizeof(char *));
    for (uint32_t c = 0; c < NAE_COLUMNS; c++)
        w->cells[index * NAE_COLUMNS + c] = c < w->ncols ? strdup(cells && cells[c] ? cells[c] : "") : NULL;
    w->nrows++;
    list_size(w);
    return 0;
}

/* a row brought into what shows */
static void list_show_row(struct widget *w, int32_t row)
{
    OBJECT *o = &w->tree[w->obj];
    short ix, iy, iw, ih;
    int vb, hb;
    inner(w, 0, 0, o->ob_width, (short)(o->ob_height - header_h(w)), &ix, &iy, &iw, &ih, &vb, &hb);
    short rh = nae_row_height(), top = (short)(row * rh);
    if (top < w->scroll_y)
        w->scroll_y = top;
    else if (top + rh > w->scroll_y + ih)
        w->scroll_y = (short)(top + rh - ih);
    clamp_scroll(w, iw, ih);
}

void nae_list_selected(OBJECT *tree, short obj, int32_t row)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_LIST || row >= (int32_t)w->nrows)
        return;
    w->sel_row = row;
    if (row >= 0)
        list_show_row(w, row);
}

int32_t nae_list_get_selected(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_LIST ? w->sel_row : -1;
}

short nae_list_header_height(void)
{
    return (short)(text_height(NULL) + 2 * nae_metric(TM_HEADER_PAD, 3));
}

/* ---- the tree ---- */

int nae_tree_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_TREE, flags);
    if (!w)
        return -1;
    w->sel_row = -1;
    return 0;
}

/* the rows shown: each open node's children under it */
static void tree_rows(struct widget *w)
{
    w->nshown = 0;
    int32_t stack[64];
    int depth[64];
    int sp = 0;
    /* the roots, last first, so that the first comes out first */
    for (int32_t i = (int32_t)w->nnodes - 1; i >= 0; i--)
        if (w->nodes[i].parent < 0 && sp < 64) {
            stack[sp] = i;
            depth[sp++] = 0;
        }
    while (sp) {
        int32_t n = stack[--sp];
        int d = depth[sp];
        if (w->nshown < NAE_TREE_ROWS) {
            w->shown[w->nshown] = n;
            w->shown_depth[w->nshown++] = (short)d;
        }
        if (!w->nodes[n].open)
            continue;
        for (int32_t i = (int32_t)w->nnodes - 1; i >= 0; i--)
            if (w->nodes[i].parent == n && sp < 64) {
                stack[sp] = i;
                depth[sp++] = d + 1;
            }
    }
    w->content_h = (short)(w->nshown * nae_row_height());
    short widest = 0;
    for (uint32_t r = 0; r < w->nshown; r++) {
        short tw = (short)(w->shown_depth[r] * INDENT + INDENT + text_width(w, w->nodes[w->shown[r]].text) + 8);
        if (tw > widest)
            widest = tw;
    }
    w->content_w = widest;
}

static int has_children(const struct widget *w, int32_t n)
{
    for (uint32_t i = 0; i < w->nnodes; i++)
        if (w->nodes[i].parent == n)
            return 1;
    return 0;
}

/* a node with a sibling after it (the rows keep the order the nodes were added in) */
static int has_next(const struct widget *w, int32_t n)
{
    for (uint32_t i = (uint32_t)n + 1; i < w->nnodes; i++)
        if (w->nodes[i].parent == w->nodes[n].parent)
            return 1;
    return 0;
}

/* TOS-X4's tree lines (#828282): from each child to its parent's triangle, and down past it to the
 * siblings after it -- an ancestor's line too, where that ancestor has siblings still to come */
static void tree_lines(const struct widget *w, uint32_t r, short ix, short ry, short rh)
{
    int32_t n = w->shown[r];
    short d = w->shown_depth[r], pen = nae_pen(TC_FM_LINE), mid = (short)(ry + rh / 2);
    if (d < 1)
        return;
    short px = (short)(ix + (d - 1) * INDENT + INDENT / 2 - w->scroll_x);       /* the parent's triangle */
    short to = (short)(ix + d * INDENT + (has_children(w, n) ? INDENT / 2 - 6 : INDENT) - w->scroll_x);
    bar(px, mid, (short)(to - px), 1, pen);
    bar(px, ry, 1, (short)(has_next(w, n) ? rh : rh / 2 + 1), pen);
    int32_t a = w->nodes[n].parent;
    for (short k = (short)(d - 1); k >= 1 && a >= 0; k--, a = w->nodes[a].parent)
        if (has_next(w, a))
            bar((short)(ix + (k - 1) * INDENT + INDENT / 2 - w->scroll_x), ry, 1, rh, pen);
}

int32_t nae_tree_add(OBJECT *tree, short obj, int32_t parent, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TREE || (parent >= (int32_t)w->nnodes))
        return -1;
    struct tree_node *nd = realloc(w->nodes, (w->nnodes + 1) * sizeof(*nd));
    if (!nd)
        return -1;
    w->nodes = nd;
    w->nodes[w->nnodes].parent = parent;
    w->nodes[w->nnodes].open = 0;
    w->nodes[w->nnodes].text = strdup(text ? text : "");
    w->nnodes++;
    tree_rows(w);
    return (int32_t)w->nnodes - 1;
}

void nae_tree_open(OBJECT *tree, short obj, int32_t id, int open)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TREE || id < 0 || id >= (int32_t)w->nnodes)
        return;
    w->nodes[id].open = open != 0;
    tree_rows(w);
}

void nae_tree_selected(OBJECT *tree, short obj, int32_t id)
{
    struct widget *w = widget_of(tree, obj);
    if (w && w->kind == NAE_TREE && id < (int32_t)w->nnodes)
        w->sel_row = id;
}

int32_t nae_tree_get_selected(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_TREE ? w->sel_row : -1;
}

/* where a node's row is on the screen: 0, or -1 if it is not shown */
int nae_tree_row_rect(OBJECT *tree, short obj, int32_t id, short *x, short *y, short *ww, short *h)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_TREE)
        return -1;
    short ox, oy, ix, iy, iw, ih;
    int vb, hb;
    objc_offset(tree, obj, &ox, &oy);
    inner(w, ox, oy, tree[obj].ob_width, tree[obj].ob_height, &ix, &iy, &iw, &ih, &vb, &hb);
    for (uint32_t r = 0; r < w->nshown; r++)
        if (w->shown[r] == id) {
            *x = (short)(ix + w->shown_depth[r] * INDENT - w->scroll_x);
            *y = (short)(iy + r * nae_row_height() - w->scroll_y);
            *ww = (short)(iw - w->shown_depth[r] * INDENT);
            *h = nae_row_height();
            return 0;
        }
    return -1;
}

/* ---- drawing ---- */

void views_draw(struct widget *w, short x, short y, short ww, short h)
{
    short top = 0;
    if (w->kind == NAE_LIST) {                   /* the header, over the rows */
        top = header_h(w);
        short hx = (short)(x + ((w->flags & NAE_BORDER) ? 2 : 0) - w->scroll_x);
        short hy = (short)(y + ((w->flags & NAE_BORDER) ? 2 : 0));
        if (nae_tos()) {                        /* TOS-X4's: the header inside the list's frame */
            bar(x, y, ww, top, BLACK);
            bar((short)(x + 1), (short)(y + 1), (short)(ww - 2), (short)(top - 1), WHITE);
        } else {
            bar(x, y, ww, top, background());
        }
        int flat = nae_flat();
        for (uint32_t c = 0; c < w->ncols; c++) {
            if (flat) {                         /* the theme's head, a line after each column */
                bar(hx, hy, w->col_w[c], (short)(top - 2), nae_pen(TC_FM_HEAD));
                bar((short)(hx + w->col_w[c] - 1), (short)(hy + 3), 1, (short)(top - 8), nae_pen(TC_FM_LINE));
                bar(hx, (short)(hy + top - 3), w->col_w[c], 1, nae_pen(TC_FM_LINE));
            } else if (nae_tos()) {             /* TOS-X4's: the face, #808080 at the right and below, 6 in */
                nae_tos_header(hx, hy, w->col_w[c], (short)(top - 2));
                text_at(w, (short)(hx + 6), (short)(hy + 2), w->col_title[c], nae_pen_ink());
                hx = (short)(hx + w->col_w[c]);
                continue;
            } else {
                bar(hx, hy, w->col_w[c], (short)(top - 2), background());
                edge3d(hx, hy, w->col_w[c], (short)(top - 2), 0);
            }
            text_at(w, (short)(hx + 4), (short)(hy + 2), w->col_title[c], nae_pen_ink());
            hx = (short)(hx + w->col_w[c]);
        }
    }
    short by = (short)(y + top), bh = (short)(h - top);
    short ix, iy, iw, ih;
    int vb, hb;
    inner(w, x, by, ww, bh, &ix, &iy, &iw, &ih, &vb, &hb);
    clamp_scroll(w, iw, ih);
    bar(ix, iy, iw, ih, nae_pen_view());
    frame_and_bars(w, x, by, ww, bh);
    short clip[4] = { ix, iy, (short)(ix + iw - 1), (short)(iy + ih - 1) };
    vs_clip(nae_vh, 1, clip);
    short rh = nae_row_height();
    if (w->kind == NAE_VIEW) {
        NAE_EVENT e;
        memset(&e, 0, sizeof(e));
        e.index = -1;
        e.x = (short)(ix - w->scroll_x);            /* the content's 0,0 on the screen */
        e.y = (short)(iy - w->scroll_y);
        e.w = iw;
        e.h = ih;
        e.vh = nae_vh;
        widget_fire(w, NAE_ONDRAW, &e);
    } else if (w->kind == NAE_LIST) {
        for (uint32_t r = (uint32_t)(w->scroll_y / rh); r < w->nrows && (short)(r * rh) < w->scroll_y + ih; r++) {
            short ry = (short)(iy + r * rh - w->scroll_y);
            int sel = (int32_t)r == w->sel_row;
            if (sel)
                bar(ix, ry, iw, rh, nae_pen_sel());
            short cx = (short)(ix - w->scroll_x);
            for (uint32_t c = 0; c < w->ncols; c++) {
                const char *t = w->cells[r * NAE_COLUMNS + c];
                if (t)
                    text_at(w, (short)(cx + 4), (short)(ry + 2), t, sel ? nae_pen_seltext() : nae_pen_ink());
                cx = (short)(cx + w->col_w[c]);
            }
        }
    } else if (w->kind == NAE_TREE) {
        for (uint32_t r = (uint32_t)(w->scroll_y / rh); r < w->nshown && (short)(r * rh) < w->scroll_y + ih; r++) {
            int32_t n = w->shown[r];
            short ry = (short)(iy + r * rh - w->scroll_y), rx = (short)(ix + w->shown_depth[r] * INDENT - w->scroll_x);
            int sel = n == w->sel_row;
            if (nae_tos())
                tree_lines(w, r, ix, ry, rh);
            if (has_children(w, n)) {
                if (w->nodes[n].open)                       /* open: pointing down; closed: right */
                    triangle((short)(rx + INDENT / 2), (short)(ry + rh / 2), 8, 1, nae_pen_ink());
                else
                    triangle_right((short)(rx + INDENT / 2), (short)(ry + rh / 2), 8, nae_pen_ink());
            }
            if (sel)
                bar((short)(rx + INDENT), ry, (short)(text_width(w, w->nodes[n].text) + 8), rh, nae_pen_sel());
            text_at(w, (short)(rx + INDENT + 4), (short)(ry + 2), w->nodes[n].text,
                    sel ? nae_pen_seltext() : nae_pen_ink());
        }
    }
    vs_clip(nae_vh, 0, clip);
}

/* ---- the mouse and the keys ---- */

static void tell(struct widget *w, int event, short x, short y, short button, short clicks, short ks)
{
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    e.x = x;
    e.y = y;
    e.button = button;
    e.clicks = clicks;
    e.kstate = ks;
    widget_fire(w, event, &e);
}

int views_click(struct widget *w, short mx, short my, short clicks)
{
    short x, y;
    objc_offset(w->tree, w->obj, &x, &y);
    short ww = w->tree[w->obj].ob_width, h = w->tree[w->obj].ob_height;
    short top = w->kind == NAE_LIST ? header_h(w) : 0;
    if (my < y + top)
        return 1;                               /* the header: nothing yet (sorting, later) */
    short by = (short)(y + top), bh = (short)(h - top);
    if (bar_click(w, x, by, ww, bh, mx, my)) {
        nae_redraw(w->tree, w->obj);
        return 1;
    }
    short ix, iy, iw, ih;
    int vb, hb;
    inner(w, x, by, ww, bh, &ix, &iy, &iw, &ih, &vb, &hb);
    short cx = (short)(mx - ix + w->scroll_x), cy = (short)(my - iy + w->scroll_y);   /* in the content */
    short rh = nae_row_height();
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    if (w->kind == NAE_VIEW) {
        short bx = mx, byy = my, b = 1, ks = 0, lx = mx, ly = my;
        graf_mkstate(&bx, &byy, &b, &ks);
        tell(w, NAE_ONDOWN, cx, cy, 1, clicks, ks);
        int moved = 0;
        while (b & 1) {
            evnt_timer(20);
            graf_mkstate(&bx, &byy, &b, &ks);
            if ((b & 1) && (bx != lx || byy != ly)) {
                lx = bx;
                ly = byy;
                if (abs(bx - mx) > CLICK_SLOP || abs(byy - my) > CLICK_SLOP)
                    moved = 1;
                tell(w, NAE_ONDRAG, (short)(bx - ix + w->scroll_x), (short)(byy - iy + w->scroll_y), 1, clicks, ks);
            }
        }
        tell(w, NAE_ONUP, (short)(lx - ix + w->scroll_x), (short)(ly - iy + w->scroll_y), 1, clicks, ks);
        if (!moved)
            tell(w, NAE_ONCLICK, cx, cy, 1, clicks, ks);
        if (!w->focused) {
            w->focused = 1;
            e.index = 1;
            widget_fire(w, NAE_ONFOCUS, &e);
        }
        return 1;
    }
    if (w->kind == NAE_LIST) {
        int32_t row = cy / rh;
        if (row >= 0 && row < (int32_t)w->nrows) {
            w->sel_row = row;
            nae_redraw(w->tree, w->obj);
            e.index = row;
            e.clicks = clicks;
            widget_fire(w, NAE_ONSELECT, &e);
        }
        return 1;
    }
    if (w->kind == NAE_TREE) {
        int32_t r = cy / rh;
        if (r < 0 || r >= (int32_t)w->nshown)
            return 1;
        int32_t n = w->shown[r];
        short rx = (short)(w->shown_depth[r] * INDENT);
        if (cx >= rx && cx < rx + INDENT && has_children(w, n)) {     /* its arrow */
            w->nodes[n].open = !w->nodes[n].open;
            tree_rows(w);
            nae_redraw(w->tree, w->obj);
            e.index = n;
            e.delta = (short)w->nodes[n].open;
            widget_fire(w, NAE_ONOPEN, &e);
        } else {
            w->sel_row = n;
            nae_redraw(w->tree, w->obj);
            e.index = n;
            e.clicks = clicks;
            widget_fire(w, NAE_ONSELECT, &e);
        }
        return 1;
    }
    return 0;
}

int views_key(struct widget *w, short key, short kstate)
{
    int scan = (key >> 8) & 0xFF;
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    if (w->kind == NAE_VIEW) {
        e.key = key;
        e.kstate = kstate;                              /* the event's: the shift keys at the key's press */
        widget_fire(w, NAE_ONKEYDOWN, &e);
        return 1;
    }
    if (w->kind == NAE_LIST && w->nrows) {
        OBJECT *o = &w->tree[w->obj];
        int32_t page = (int32_t)((o->ob_height - header_h(w)) / nae_row_height()) - 1, r = w->sel_row;
        if (scan == 0x50)
            r++;
        else if (scan == 0x48)
            r--;
        else if (scan == 0x47)
            r = 0;
        else if (scan == 0x4F)
            r = (int32_t)w->nrows - 1;
        else if (scan == 0x51)
            r += page > 0 ? page : 1;
        else if (scan == 0x49)
            r -= page > 0 ? page : 1;
        else
            return 0;
        r = r < 0 ? 0 : r >= (int32_t)w->nrows ? (int32_t)w->nrows - 1 : r;
        if (r != w->sel_row) {
            w->sel_row = r;
            list_show_row(w, r);
            nae_redraw(w->tree, w->obj);
            e.index = r;
            widget_fire(w, NAE_ONSELECT, &e);
        }
        return 1;
    }
    if (w->kind == NAE_TREE && w->nshown) {
        uint32_t at = 0;
        for (uint32_t r = 0; r < w->nshown; r++)
            if (w->shown[r] == w->sel_row)
                at = r;
        int32_t n = w->sel_row >= 0 ? w->sel_row : w->shown[0];
        if (scan == 0x50 && at + 1 < w->nshown)
            n = w->shown[at + 1];
        else if (scan == 0x48 && at > 0)
            n = w->shown[at - 1];
        else if ((scan == 0x4D || scan == 0x4B) && has_children(w, n)) {
            int open = scan == 0x4D;
            if (w->nodes[n].open != open) {
                w->nodes[n].open = open;
                tree_rows(w);
                nae_redraw(w->tree, w->obj);
                e.index = n;
                e.delta = (short)open;
                widget_fire(w, NAE_ONOPEN, &e);
            }
            return 1;
        } else if (scan != 0x50 && scan != 0x48) {
            return 0;
        }
        if (n != w->sel_row) {
            w->sel_row = n;
            nae_redraw(w->tree, w->obj);
            e.index = n;
            widget_fire(w, NAE_ONSELECT, &e);
        }
        return 1;
    }
    return 0;
}

void views_blur(struct widget *w)
{
    if (w->kind == NAE_VIEW && w->focused) {
        w->focused = 0;
        NAE_EVENT e;
        memset(&e, 0, sizeof(e));
        e.index = 0;
        widget_fire(w, NAE_ONFOCUS, &e);
    }
}

void views_free(struct widget *w)
{
    for (uint32_t c = 0; c < w->ncols; c++)
        free(w->col_title[c]);
    for (uint32_t r = 0; r < w->nrows; r++)
        for (uint32_t c = 0; c < w->ncols; c++)
            free(w->cells[r * NAE_COLUMNS + c]);
    free(w->cells);
    for (uint32_t n = 0; n < w->nnodes; n++)
        free(w->nodes[n].text);
    free(w->nodes);
}
