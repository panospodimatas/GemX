/* OpenTOS -- AES.SLB's window dialogs and list boxes: MagiC's WDIALOG
 * wdlg_* and lbox_* (G5g2, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A window dialog is a tree in a window of its own, run not by form_do
 * but by the program's own event loop: each evnt_multi's answer, in an
 * EVNT, goes to wdlg_evnt, which takes what is the dialog's -- its
 * window's messages (redrawn through the rectangle list, topped, moved,
 * closed), a click on its tree, a key while its window is on top -- and
 * calls the program's handler for an exit object, a closer, a message,
 * an edit; the handler's 0 ends it.  The tree's place is the window's
 * work area.  Clicks and keys are form_button's and form_keybd's, drawn
 * through the window's rectangles (objc_wdraw's, G5e).
 *
 * A list box shows `visible` of a list of LBOX_ITEMs in objects of a
 * tree, the program's SET_ITEM putting each item into its object; its
 * arrows, its track and its slider scroll it (lbox_do), a click on an
 * object selects its item -- one alone (LBOX_SNGL), or toggled
 * (LBOX_TOGGLE) -- and the program's SLCT_ITEM is told.  Its second
 * dimension (LBOX_2SLDRS) is kept, not drawn.
 */
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include "aes_int.h"
#include "objacc.h"

struct _dialog {
    HNDL_OBJ handler;
    OBJECT *tree;
    void *udata;
    short flags, whandle, open, kind;
    short edit, idx;                        /* the field edited, the cursor's place */
};

/* ---- the window's drawing ------------------------------------------------------------ */

static void in_window(DIALOG *d, short obj, short depth, short x, short y, short w, short h)
{
    aes_objc_window(d->whandle);
    aes_objc_draw(d->tree, obj, depth, x, y, w, h);
    aes_objc_window(0);
}

static void dlg_cursor(DIALOG *d, int on)
{
    if (d->edit <= 0 || !d->open)
        return;
    aes_objc_window(d->whandle);
    aes_objc_edit(d->tree, d->edit, 0, &d->idx, on ? ED_INIT : ED_END);
    aes_objc_window(0);
}

/* the tree's root at the window's work area */
static void place_tree(DIALOG *d)
{
    short x, y, w, h;
    wind_get(d->whandle, WF_WORKXYWH, &x, &y, &w, &h);
    set_xy(d->tree, ROOT, x, y);
}

/* whether object i is drawn: neither it nor a parent hidden (C9b5: the
 * Desktop's Settings hide whole pages, their fields' boxes) */
static int shown(OBJECT *t, short i)
{
    int guard = 0;
    while (i > 0 && guard++ < 1000) {
        if (ob_flags(t, i) & OF_HIDETREE)
            return 0;
        short p = i, n;                     /* the parent: the first next whose tail is the one before */
        while ((n = t[p].ob_next) >= 0 && t[n].ob_tail != p && guard++ < 1000)
            p = n;
        if (n < 0)
            return 1;
        i = n;
    }
    return !(ob_flags(t, 0) & OF_HIDETREE);
}

static short first_editable(OBJECT *t)
{
    short last = ob_last(t);
    for (short i = 0; i <= last; i++)
        if ((ob_flags(t, i) & OF_EDITABLE) && shown(t, i))
            return i;
    return 0;
}

/* ---- wdlg_* ---------------------------------------------------------------------------- */

DIALOG *aes_wdlg_create(HNDL_OBJ handler, OBJECT *tree, void *udata, short code, void *data, short flags)
{
    DIALOG *d = calloc(1, sizeof(*d));
    if (!d)
        return NULL;
    d->handler = handler, d->tree = tree, d->udata = udata, d->flags = flags;
    d->whandle = -1;
    if (handler && !handler(d, NULL, HNDL_INIT, code, data)) {
        free(d);
        return NULL;
    }
    return d;
}

short aes_wdlg_open(DIALOG *d, const char *title, short kind, short x, short y, short code, void *data)
{
    if (!d || d->open)
        return 0;
    GRECT r;
    ob_rect(d->tree, ROOT, &r);
    short bx, by, bw, bh;
    wind_calc(WC_BORDER, kind, 0, 0, r.g_w, r.g_h, &bx, &by, &bw, &bh);
    int sw = aes_screen_width(), sh = aes_screen_height();
    if (x == -1 || y == -1) {               /* -1: centred */
        x = (short)((sw - bw) / 2);
        y = (short)((sh - bh) / 2);
    }
    if (y < 19)
        y = 19;
    short h = wind_create(kind, x, y, bw, bh);
    if (h <= 0)
        return 0;
    d->whandle = h, d->kind = kind;
    if (title)
        wind_set_str(h, WF_NAME, title);
    if (!wind_open(h, x, y, bw, bh)) {
        wind_delete(h);
        d->whandle = -1;
        return 0;
    }
    d->open = 1;
    place_tree(d);
    if (d->handler)
        d->handler(d, NULL, HNDL_OPEN, code, data);
    if (!d->edit)
        d->edit = first_editable(d->tree);
    d->idx = 0;
    return h;
}

short aes_wdlg_close(DIALOG *d, short *x, short *y)
{
    if (!d || !d->open)
        return 0;
    short cx, cy, cw, ch;
    wind_get(d->whandle, WF_CURRXYWH, &cx, &cy, &cw, &ch);
    if (x)
        *x = cx;
    if (y)
        *y = cy;
    wind_close(d->whandle);
    wind_delete(d->whandle);
    d->whandle = -1;
    d->open = 0;
    return 1;
}

short aes_wdlg_delete(DIALOG *d)
{
    if (!d)
        return 0;
    if (d->open)
        aes_wdlg_close(d, NULL, NULL);
    free(d);
    return 1;
}

short aes_wdlg_get(short what, DIALOG *d, void *p1, void *p2, void **out)
{
    if (!d)
        return 0;
    switch (what) {
    case 0:                                 /* wdlg_get_tree(tree, rect) */
        if (p1)
            *(OBJECT **)p1 = d->tree;
        if (p2)
            ob_rect(d->tree, ROOT, p2), ((GRECT *)p2)->g_x = d->tree[0].ob_x, ((GRECT *)p2)->g_y = d->tree[0].ob_y;
        return 1;
    case 1:                                 /* wdlg_get_edit(cursor) */
        if (p1)
            *(short *)p1 = d->idx;
        return d->edit;
    case 2:                                 /* wdlg_get_udata */
        if (out)
            *out = d->udata;
        return 1;
    case 3:                                 /* wdlg_get_handle */
        return d->whandle;
    default:
        return 0;
    }
}

void aes_wdlg_redraw(DIALOG *d, const GRECT *rect, short obj, short depth)
{
    if (!d || !d->open)
        return;
    GRECT r;
    if (rect)
        r = *rect;
    else {
        short x, y;
        aes_objc_offset(d->tree, obj, &x, &y);
        ob_rect(d->tree, obj, &r);
        r.g_x = x, r.g_y = y;
    }
    in_window(d, obj, depth, r.g_x, r.g_y, r.g_w, r.g_h);
}

short aes_wdlg_set(short what, DIALOG *d, short v, void *p1)
{
    if (!d)
        return 0;
    switch (what) {
    case 0:                                 /* wdlg_set_edit(obj) */
        dlg_cursor(d, 0);
        d->edit = v;
        d->idx = 0;
        dlg_cursor(d, 1);
        return d->edit;
    case 1:                                 /* wdlg_set_tree(tree) */
        if (!p1)
            return 0;
        d->tree = p1;
        d->edit = first_editable(d->tree);
        if (d->open) {
            GRECT r;
            ob_rect(d->tree, ROOT, &r);
            short cx, cy, cw, ch, bx, by, bw, bh;
            wind_get(d->whandle, WF_CURRXYWH, &cx, &cy, &cw, &ch);
            wind_calc(WC_BORDER, d->kind, 0, 0, r.g_w, r.g_h, &bx, &by, &bw, &bh);
            wind_set(d->whandle, WF_CURRXYWH, cx, cy, bw, bh);
            place_tree(d);
            aes_wdlg_redraw(d, NULL, ROOT, MAX_DEPTH);
        }
        return 1;
    case 2: {                               /* wdlg_set_size(rect): the window's work area */
        if (!p1 || !d->open)
            return 0;
        GRECT *g = p1;
        short bx, by, bw, bh;
        wind_calc(WC_BORDER, d->kind, g->g_x, g->g_y, g->g_w, g->g_h, &bx, &by, &bw, &bh);
        wind_set(d->whandle, WF_CURRXYWH, bx, by, bw, bh);
        place_tree(d);
        return 1;
    }
    case 3:                                 /* wdlg_set_iconify, uniconify: windows not iconified yet */
    case 4:
        return 1;
    default:
        return 0;
    }
}

/* the dialog's own events taken: 0 the handler ended it */
short aes_wdlg_evnt(DIALOG *d, EVNT *ev)
{
    if (!d || !d->open || !ev)
        return 1;
    short top = -1, o2, o3, o4;
    wind_get(0, WF_TOP, &top, &o2, &o3, &o4);
    short *m = ev->msg;
    if ((ev->mwhich & MU_MESAG) && m[3] == d->whandle && m[0] >= WM_REDRAW && m[0] <= WM_ONTOP) {
        ev->mwhich &= ~MU_MESAG;
        switch (m[0]) {
        case WM_REDRAW:
            dlg_cursor(d, 0);
            in_window(d, ROOT, MAX_DEPTH, m[4], m[5], m[6], m[7]);
            dlg_cursor(d, 1);
            break;
        case WM_TOPPED:
            wind_set(d->whandle, WF_TOP, 0, 0, 0, 0);
            break;
        case WM_CLOSED:
            if (d->handler && !d->handler(d, ev, HNDL_CLSD, 0, NULL))
                return 0;
            break;
        case WM_MOVED:
            wind_set(d->whandle, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
            place_tree(d);
            break;
        case WM_ONTOP:
            if (d->handler)
                d->handler(d, ev, HNDL_TOPW, 0, NULL);
            break;
        case WM_UNTOPPED:
            if (d->handler)
                d->handler(d, ev, HNDL_UNTP, 0, NULL);
            break;
        default:
            if (d->handler && !d->handler(d, ev, HNDL_MESG, 0, NULL))
                return 0;
            break;
        }
    }
    if ((ev->mwhich & MU_BUTTON) && top == d->whandle) {
        short obj = aes_objc_find(d->tree, ROOT, MAX_DEPTH, ev->mx, ev->my);
        if (obj >= 0) {
            ev->mwhich &= ~MU_BUTTON;
            unsigned fl = ob_flags(d->tree, obj);
            if ((fl & OF_EDITABLE) && obj != d->edit) {
                dlg_cursor(d, 0);
                d->edit = obj;
                d->idx = 0;
                dlg_cursor(d, 1);
                if (d->handler)
                    d->handler(d, ev, HNDL_EDIT, 0, NULL);
            }
            if (fl & (OF_SELECTABLE | OF_EXIT | OF_TOUCHEXIT)) {
                short next = obj;
                aes_objc_window(d->whandle);
                short go_on = aes_form_button(d->tree, obj, ev->mclicks, &next);
                aes_objc_window(0);
                if (!go_on && d->handler &&
                    !d->handler(d, ev, (short)(next & 0x7FFF), ev->mclicks, NULL))
                    return 0;
            }
        }
    }
    if ((ev->mwhich & MU_KEYBD) && top == d->whandle) {
        ev->mwhich &= ~MU_KEYBD;
        short next = d->edit, kout = 0;
        aes_objc_window(d->whandle);
        short go_on = aes_form_keybd(d->tree, d->edit, d->edit, ev->key, &next, &kout);
        aes_objc_window(0);
        if (!go_on) {                       /* Return: the default object */
            if (d->handler && !d->handler(d, ev, next, 1, NULL))
                return 0;
        } else {
            if (next != d->edit && next > 0) {
                dlg_cursor(d, 0);
                d->edit = next;
                d->idx = 0;
                dlg_cursor(d, 1);
            }
            if (kout && d->edit > 0) {
                aes_objc_window(d->whandle);
                aes_objc_edit(d->tree, d->edit, kout, &d->idx, ED_CHAR);
                aes_objc_window(0);
                if (d->handler)
                    d->handler(d, ev, HNDL_EDCH, 0, NULL);
            }
        }
    }
    return 1;
}

/* ---- lbox_* -------------------------------------------------------------------------- */

#define LBOX_OBJS       64

struct _lbox {
    OBJECT *tree;
    SLCT_ITEM slct;
    SET_ITEM set;
    LBOX_ITEM *items;
    short visible, first, flags, pause;
    short ctrl[9];                          /* the box, up, down, track, slider (and the second's) */
    short objs[LBOX_OBJS];
    void *udata;
    DIALOG *dialog;
    short bvisible, bfirst, bentries, bpause;
};

static short count(LBOX_ITEM *i)
{
    short n = 0;
    for (; i; i = i->next)
        n++;
    return n;
}

static LBOX_ITEM *nth(LBOX_ITEM *i, short n)
{
    for (; i && n > 0; n--)
        i = i->next;
    return n == 0 ? i : NULL;
}

static void draw_obj(LIST_BOX *b, short obj)
{
    if (obj < 0)
        return;
    short x, y;
    GRECT r;
    aes_objc_offset(b->tree, obj, &x, &y);
    ob_rect(b->tree, obj, &r);
    if (b->dialog)
        aes_wdlg_redraw(b->dialog, &(GRECT){ x, y, r.g_w, r.g_h }, obj, MAX_DEPTH);
    else
        aes_objc_draw(b->tree, obj, MAX_DEPTH, x, y, r.g_w, r.g_h);
}

/* the slider's size and place in its track */
static void slider(LIST_BOX *b)
{
    short track = b->ctrl[3], thumb = b->ctrl[4];
    if (track < 0 || thumb < 0)
        return;
    GRECT tr;
    ob_rect(b->tree, track, &tr);
    int vert = (b->flags & LBOX_VERT) != 0, n = count(b->items);
    int room = vert ? tr.g_h : tr.g_w;
    int size = n > b->visible ? room * b->visible / n : room;
    if (size < 8)
        size = 8;
    int most = n - b->visible, at = most > 0 ? (room - size) * b->first / most : 0;
    if (vert)
        b->tree[thumb].ob_height = (short)size, b->tree[thumb].ob_y = (short)at;
    else
        b->tree[thumb].ob_width = (short)size, b->tree[thumb].ob_x = (short)at;
}

/* the items from first into the objects, through the program's SET_ITEM */
static void fill(LIST_BOX *b, GRECT *rect)
{
    for (short k = 0; k < b->visible; k++) {
        LBOX_ITEM *i = nth(b->items, (short)(b->first + k));
        if (b->set)
            b->set(b, b->tree, i, b->objs[k], b->udata, rect, b->first);
        unsigned st = ob_state(b->tree, b->objs[k]) & ~(unsigned)OS_SELECTED;
        set_state(b->tree, b->objs[k], i && i->selected ? st | OS_SELECTED : st);
    }
    slider(b);
}

LIST_BOX *aes_lbox_create(OBJECT *tree, SLCT_ITEM slct, SET_ITEM set, LBOX_ITEM *items, short visible_a,
                          short first_a, const short *ctrl, const short *objs, short flags, short pause_a,
                          void *udata, DIALOG *dialog, short visible_b, short first_b, short entries_b,
                          short pause_b)
{
    if (!tree || visible_a <= 0 || visible_a > LBOX_OBJS || !objs)
        return NULL;
    LIST_BOX *b = calloc(1, sizeof(*b));
    if (!b)
        return NULL;
    b->tree = tree, b->slct = slct, b->set = set, b->items = items;
    b->visible = visible_a, b->first = first_a, b->flags = flags, b->pause = pause_a;
    for (int k = 0; k < 9; k++)
        b->ctrl[k] = (short)(ctrl && (k < 5 || (flags & LBOX_2SLDRS)) ? ctrl[k] : -1);
    memcpy(b->objs, objs, (size_t)visible_a * sizeof(short));
    b->udata = udata, b->dialog = dialog;
    b->bvisible = visible_b, b->bfirst = first_b, b->bentries = entries_b, b->bpause = pause_b;
    fill(b, NULL);
    return b;
}

void aes_lbox_update(LIST_BOX *b, GRECT *rect)
{
    if (!b)
        return;
    fill(b, rect);
    draw_obj(b, b->ctrl[0]);
    draw_obj(b, b->ctrl[3]);
}

static void scroll_to(LIST_BOX *b, short first)
{
    int most = count(b->items) - b->visible;
    if (first > most)
        first = (short)most;
    if (first < 0)
        first = 0;
    if (first == b->first)
        return;
    b->first = first;
    aes_lbox_update(b, NULL);
}

/* a click on one of its objects: an item's object selects it (its object
 * back, 0x8000 kept for a double click); an arrow, the track or the
 * slider scrolls it (-1) */
short aes_lbox_do(LIST_BOX *b, short obj)
{
    if (!b)
        return -1;
    short twice = (short)(obj & 0x8000);
    obj &= 0x7FFF;
    for (short k = 0; k < b->visible; k++) {
        if (b->objs[k] != obj)
            continue;
        LBOX_ITEM *it = nth(b->items, (short)(b->first + k));
        if (!it)
            return -1;
        short last = it->selected;
        if (b->flags & LBOX_TOGGLE)
            it->selected = !it->selected;
        else {
            if (b->flags & LBOX_SNGL)
                for (LBOX_ITEM *o = b->items; o; o = o->next)
                    o->selected = 0;
            it->selected = 1;
        }
        fill(b, NULL);
        draw_obj(b, b->ctrl[0]);
        if (b->slct)
            b->slct(b, b->tree, it, b->udata, obj, last);
        return (short)(obj | twice);
    }
    if (obj == b->ctrl[1])
        scroll_to(b, (short)(b->first - 1));
    else if (obj == b->ctrl[2])
        scroll_to(b, (short)(b->first + 1));
    else if (obj == b->ctrl[4] && b->ctrl[3] >= 0) {
        short at = aes_graf_slidebox(b->tree, b->ctrl[3], b->ctrl[4], (b->flags & LBOX_VERT) != 0);
        scroll_to(b, (short)((count(b->items) - b->visible) * at / 1000));
    } else if (obj == b->ctrl[3]) {
        short mx, my, mb, ks, tx, ty;
        graf_mkstate(&mx, &my, &mb, &ks);
        aes_objc_offset(b->tree, b->ctrl[4], &tx, &ty);
        int before = (b->flags & LBOX_VERT) ? my < ty : mx < tx;
        scroll_to(b, (short)(before ? b->first - b->visible : b->first + b->visible));
    }
    return -1;
}

short aes_lbox_delete(LIST_BOX *b)
{
    free(b);
    return 1;
}

/* lbox_get_*: what; n for lbox_get_item, search for lbox_get_idx */
void *aes_lbox_get(short what, LIST_BOX *b, short n, LBOX_ITEM *search, short *out)
{
    *out = 0;
    if (what == 9) {                        /* lbox_get_idx(items, search): b the items */
        short k = 0;
        for (LBOX_ITEM *i = (LBOX_ITEM *)b; i; i = i->next, k++)
            if (i == search) {
                *out = k;
                return NULL;
            }
        *out = -1;
        return NULL;
    }
    if (!b)
        return NULL;
    switch (what) {
    case 0: *out = count(b->items); return NULL;
    case 1: return b->tree;
    case 2: *out = b->visible; return NULL;
    case 3: return b->udata;
    case 4: *out = b->first; return NULL;
    case 5: {                               /* the first selected's index, -1 none */
        short k = 0;
        for (LBOX_ITEM *i = b->items; i; i = i->next, k++)
            if (i->selected) {
                *out = k;
                return NULL;
            }
        *out = -1;
        return NULL;
    }
    case 6: return b->items;
    case 7: return nth(b->items, n);
    case 8:
        for (LBOX_ITEM *i = b->items; i; i = i->next)
            if (i->selected)
                return i;
        return NULL;
    case 10: *out = b->bvisible; return NULL;
    case 11: *out = b->bentries; return NULL;
    case 12: *out = b->bfirst; return NULL;
    default: return NULL;
    }
}

/* lbox_set_*: what; v a number, p1 items or a rectangle */
void aes_lbox_set(short what, LIST_BOX *b, short v, void *p1)
{
    switch (what) {
    case 0:                                 /* lbox_set_asldr(first, rect) */
        if (b) {
            b->first = v;
            slider(b);
            draw_obj(b, b->ctrl[3]);
        }
        break;
    case 1:                                 /* lbox_set_items(items) */
        if (b) {
            b->items = p1;
            b->first = 0;
            fill(b, NULL);
        }
        break;
    case 2:                                 /* lbox_free_items: the list's items freed */
        if (b) {
            for (LBOX_ITEM *i = b->items, *n; i; i = n) {
                n = i->next;
                free(i);
            }
            b->items = NULL;
        }
        break;
    case 3:                                 /* lbox_free_list(items) */
        for (LBOX_ITEM *i = p1, *n; i; i = n) {
            n = i->next;
            free(i);
        }
        break;
    case 4:                                 /* lbox_ascroll_to(first, ...) */
        if (b)
            scroll_to(b, v);
        break;
    case 5:                                 /* lbox_set_bsldr(first) */
    case 7:                                 /* lbox_bscroll_to(first) */
        if (b)
            b->bfirst = v;
        break;
    case 6:                                 /* lbox_set_bentries(entries) */
        if (b)
            b->bentries = v;
        break;
    }
}
