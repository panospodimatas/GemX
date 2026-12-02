/* GemX -- AES.SLB's menus: the bar's copy for GEM.PRG, the items'
 * states, pop-ups and submenus (G5f, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * menu_bar puts the program's menu tree -- and the submenus attached to
 * its items -- in a shared memory of the program's own (gemmenu.h), and
 * GEM.PRG shows it, opens its drop-downs and sends MN_SELECTED.
 * menu_icheck, menu_ienable, menu_tnormal and menu_text change the
 * program's tree, as GEM's do, and copy it again when it is the bar's.
 * menu_popup is the program's own: the menu shown with its item under the
 * mouse, the item under the mouse selected as it moves, a submenu opened
 * to the right of its item, until a press -- or a release, if the button
 * was down when it opened.  menu_attach, menu_istart and menu_settings
 * keep their tables here.  A tree is read through the accessors.
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "gemmenu.h"
#include "objacc.h"
#include "../sys/gemsys.h"

#define MAX_OBJ ((GEM_MENU_SIZE / 2 - sizeof(struct gem_menu)) / sizeof(struct gem_mobj))

static OBJECT *bar;                         /* the tree shown as the menu bar */
static struct gem_menu *copy;               /* its copy, GEM.PRG's to read */

static struct attached {
    OBJECT *tree;
    short item;
    MENU m;                                 /* the submenu: its tree and box, its first item */
} subs[GEM_MENU_SUBS];
static int nsubs;

static MN_SET settings = { 200, 10000, 250, 0, 16 };

/* ---- the copy -------------------------------------------------------------------- */

static const char *text_of(OBJECT *t, short i)
{
    unsigned ty = ob_type(t, i);
    OBSPEC sp = ob_spec(t, i);
    if (ty == G_STRING || ty == G_TITLE || ty == G_BUTTON)
        return sp.free_string;
    if (ty == G_TEXT || ty == G_BOXTEXT || ty == G_FTEXT || ty == G_FBOXTEXT)
        return sp.tedinfo ? sp.tedinfo->te_ptext : NULL;
    return NULL;
}

/* tree's objects into the copy from its object n; their texts at *tp: n after */
static uint32_t put_tree(OBJECT *t, uint32_t n, char *base, uint32_t *tp, uint32_t room)
{
    short last = ob_last(t);
    int16_t at = (int16_t)n;                /* its links counted from its place in the copy */
    for (short i = 0; i <= last && n < MAX_OBJ; i++, n++) {
        struct gem_mobj *o = &copy->o[n];
        GRECT r;
        ob_rect(t, i, &r);
        unsigned ty = ob_type(t, i);
        short nx = ob_next(t, i), hd = ob_head(t, i), tl = ob_tail(t, i);
        o->next = nx >= 0 ? (int16_t)(nx + at) : nx;
        o->head = hd >= 0 ? (int16_t)(hd + at) : hd;
        o->tail = tl >= 0 ? (int16_t)(tl + at) : tl;
        o->type = (uint16_t)ty, o->flags = (uint16_t)ob_flags(t, i), o->state = (uint16_t)ob_state(t, i);
        o->x = r.g_x, o->y = r.g_y, o->w = r.g_w, o->h = r.g_h;
        o->spec = (ty == G_BOX || ty == G_IBOX || ty == G_BOXCHAR) ? (int32_t)ob_spec(t, i).index : 0;
        o->text = 0;
        if ((ty & 0xFF) == G_IMAGE && ob_spec(t, i).bitblk && ob_spec(t, i).bitblk->bi_pdata) {
            /* an image (a title's, G6b): its BITBLK's five words, then its bits */
            BITBLK *b = ob_spec(t, i).bitblk;
            uint32_t at2 = (*tp + 7) & ~7u, bytes = (uint32_t)b->bi_wb * (uint32_t)b->bi_hl;
            if (at2 + 16 + bytes < room) {
                int16_t *h = (int16_t *)(base + at2);
                h[0] = b->bi_wb, h[1] = b->bi_hl, h[2] = b->bi_x, h[3] = b->bi_y, h[4] = b->bi_color;
                memcpy(base + at2 + 16, b->bi_pdata, bytes);
                o->text = at2;
                *tp = at2 + 16 + bytes;
            }
            continue;
        }
        const char *s = text_of(t, i);
        if (s) {
            size_t len = strnlen(s, 120);
            if (*tp + len + 1 < room) {
                memcpy(base + *tp, s, len);
                base[*tp + len] = 0;
                o->text = *tp;
                *tp += (uint32_t)len + 1;
            }
        }
    }
    return n;
}

static void flatten(void)
{
    if (!copy) {
        char name[24];
        snprintf(name, sizeof(name), GEM_MENU, aes_slot());
        void *a = gemsys_shm_create(name, GEM_MENU_SIZE);
        if (!a) {
            a = gemsys_shm_open(name, NULL);
            if (!a)
                return;
        }
        copy = (struct gem_menu *)a;
    }
    char *base = (char *)copy;
    uint32_t n = 0, tp = GEM_MENU_SIZE / 2;         /* the objects below, the texts above */
    n = put_tree(bar, 0, base, &tp, GEM_MENU_SIZE);
    copy->nsub = 0;
    for (int k = 0; k < nsubs && copy->nsub < GEM_MENU_SUBS; k++) {
        /* the submenus of the bar's items, and of those submenus' */
        if (subs[k].tree != bar)
            continue;                               /* (the bar's items' submenus; deeper ones are pop-ups') */
        int at = subs[k].item;
        uint32_t first = n;
        n = put_tree(subs[k].m.mn_tree, n, base, &tp, GEM_MENU_SIZE);
        struct gem_msub *s = &copy->sub[copy->nsub++];
        s->at = (int16_t)at;
        s->root = (int16_t)(first + (uint32_t)subs[k].m.mn_menu);
        s->start = (int16_t)(first + (uint32_t)subs[k].m.mn_item);
        s->scroll = subs[k].m.mn_scroll;
    }
    copy->n = n;
    copy->magic = GEM_MENU_MAGIC;
    copy->seq++;
}

/* where GEM.PRG put the titles and their drop-downs (packed against each other, D104), from the copy into the
 * program's tree: objc_offset on it finds them where they are drawn.  The bar's objects come first in the copy, at
 * their own numbers. */
static void placed(OBJECT *tree)
{
    short last = ob_last(tree);
    for (short i = 0; i <= last && (uint32_t)i < copy->n; i++) {
        unsigned ty = ob_type(tree, i);
        if (ty == G_TITLE || ty == G_BOX) {
            tree[i].ob_x = copy->o[i].x;
            if (ty == G_TITLE)
                tree[i].ob_width = copy->o[i].w;
        }
    }
}

/* the copy made again and GEM.PRG told, if tree is the bar's */
static void changed(OBJECT *tree)
{
    if (tree != bar || !bar)
        return;
    flatten();
    short in[1] = { 2 };
    aes_server(30, in, 1, NULL, 0);
}

short aes_menu_bar(OBJECT *tree, short show)
{
    short in[1] = { show };
    if (show == MENU_INQUIRE)
        return aes_server(30, in, 1, NULL, 0);
    if (show == MENU_SHOW || show == MENU_CHANGED) {
        bar = tree;
        flatten();
        if (!copy)
            return 0;
    } else if (show == MENU_HIDE) {
        bar = NULL;
    }
    short r = aes_server(30, in, 1, NULL, 0);
    if (show == MENU_SHOW && bar && copy && r)
        placed(bar);
    return r;
}

short aes_menu_icheck(OBJECT *tree, short item, short check)
{
    unsigned s = ob_state(tree, item);
    set_state(tree, item, check ? s | OS_CHECKED : s & ~(unsigned)OS_CHECKED);
    changed(tree);
    return 1;
}

short aes_menu_ienable(OBJECT *tree, short item, short enable)
{
    short obj = (short)(item & 0x7FFF);     /* bit 15: AES 4's "draw it now", the same here */
    unsigned s = ob_state(tree, obj);
    set_state(tree, obj, enable ? s & ~(unsigned)OS_DISABLED : s | OS_DISABLED);
    changed(tree);
    return 1;
}

short aes_menu_tnormal(OBJECT *tree, short title, short normal)
{
    unsigned s = ob_state(tree, title);
    set_state(tree, title, normal ? s & ~(unsigned)OS_SELECTED : s | OS_SELECTED);
    changed(tree);
    return 1;
}

/* GEM's: the new text copied over the item's own */
short aes_menu_text(OBJECT *tree, short item, const char *text)
{
    unsigned ty = ob_type(tree, item);
    if (ty != G_STRING && ty != G_TITLE && ty != G_BUTTON)
        return 0;
    char *s = ob_spec(tree, item).free_string;
    if (!s || !text)
        return 0;
    strcpy(s, text);
    changed(tree);
    return 1;
}

short aes_menu_register(short ap_id, const char *name)
{
    short in[1] = { ap_id };
    return aes_server(35, in, 1, name, name ? (int)strnlen(name, 31) : 0);
}

/* ---- submenus ------------------------------------------------------------------- */

static struct attached *find(OBJECT *tree, short item)
{
    for (int k = 0; k < nsubs; k++)
        if (subs[k].tree == tree && subs[k].item == item)
            return &subs[k];
    return NULL;
}

short aes_menu_attach(short flag, OBJECT *tree, short item, MENU *mdata)
{
    struct attached *a = find(tree, item);
    switch (flag) {
    case ME_INQUIRE:
        if (!a)
            return 0;
        if (mdata)
            *mdata = a->m;
        return 1;
    case ME_ATTACH:
        if (!mdata || !mdata->mn_tree) {
            flag = ME_REMOVE;               /* AES 4.1: no submenu, the attachment removed */
            break;
        }
        if (!a) {
            if (nsubs == GEM_MENU_SUBS)
                return 0;
            a = &subs[nsubs++];
        }
        a->tree = tree, a->item = item, a->m = *mdata;
        tree[item].ob_flags |= OF_SUBMENU;  /* (the arrow beside the item) */
        changed(tree);
        return 1;
    case ME_REMOVE:
        break;
    default:
        return 0;
    }
    if (!a)
        return 0;
    tree[item].ob_flags &= (unsigned short)~OF_SUBMENU;
    *a = subs[--nsubs];
    changed(tree);
    return 1;
}

short aes_menu_istart(short flag, OBJECT *tree, short imenu, short item)
{
    for (int k = 0; k < nsubs; k++)
        if (subs[k].m.mn_tree == tree && subs[k].m.mn_menu == imenu) {
            if (flag == MIS_SETALIGN) {
                subs[k].m.mn_item = item;
                changed(subs[k].tree);
            }
            return subs[k].m.mn_item;
        }
    return 0;
}

short aes_menu_settings(short flag, MN_SET *values)
{
    if (!values)
        return 0;
    if (flag == MN_INQUIRE)
        *values = settings;
    else
        settings = *values;
    return 1;
}

/* ---- menu_popup ------------------------------------------------------------------- */

static int in_box(OBJECT *t, short box, short x, short y)
{
    short bx, by;
    GRECT r;
    aes_objc_offset(t, box, &bx, &by);
    ob_rect(t, box, &r);
    return x >= bx && y >= by && x < bx + r.g_w && y < by + r.g_h;
}

/* the selectable item of box under (x, y): -1 none */
static short item_at(OBJECT *t, short box, short x, short y)
{
    short o = aes_objc_find(t, box, MAX_DEPTH, x, y);
    if (o <= 0 || o == box || (ob_state(t, o) & OS_DISABLED))
        return -1;
    return o;
}

static void hilite(OBJECT *t, short o, int on)
{
    if (o < 0)
        return;
    short x, y;
    GRECT r;
    aes_objc_offset(t, o, &x, &y);
    ob_rect(t, o, &r);
    unsigned s = ob_state(t, o);
    aes_objc_change(t, o, x, y, r.g_w, r.g_h, (short)(on ? s | OS_SELECTED : s & ~(unsigned)OS_SELECTED), 1);
}

/* box of t shown with its item at (x, y), followed until a press (or the
 * release, when held) -- in it, an item, or one of a submenu opened to an
 * item's right; out its tree, box and item, 1; 0 none */
static int popup(OBJECT *t, short box, short item, short x, short y, int held, MENU *out, int depth)
{
    short ix = 0, iy = 0, bx, by;
    if (item > 0)
        aes_objc_offset(t, item, &ix, &iy);
    aes_objc_offset(t, box, &bx, &by);
    GRECT br;
    ob_rect(t, box, &br);
    /* the box where its item is at (x, y), kept on the screen */
    short nx = (short)(x - (item > 0 ? ix - bx : 0)), ny = (short)(y - (item > 0 ? iy - by : 0));
    if (nx + br.g_w > aes_screen_width())
        nx = (short)(aes_screen_width() - br.g_w);
    if (ny + br.g_h > aes_screen_height())
        ny = (short)(aes_screen_height() - br.g_h);
    if (nx < 0)
        nx = 0;
    if (ny < 19)
        ny = 19;
    short px = 0, py = 0, parent = ob_parent(t, box);
    if (parent != NIL)
        aes_objc_offset(t, parent, &px, &py);
    short ox = br.g_x, oy = br.g_y;
    set_xy(t, box, (short)(nx - px), (short)(ny - py));
    aes_screen_keep((short)(nx - 3), (short)(ny - 3), (short)(br.g_w + 6), (short)(br.g_h + 6));
    aes_objc_draw(t, box, MAX_DEPTH, (short)(nx - 3), (short)(ny - 3), (short)(br.g_w + 6), (short)(br.g_h + 6));
    short on = -1, mx, my, mb, ks;
    int chosen = 0;
    graf_mkstate(&mx, &my, &mb, &ks);
    for (;;) {
        short o = item_at(t, box, mx, my);
        if (o != on) {
            hilite(t, on, 0);
            hilite(t, o, 1);
            on = o;
        }
        struct attached *a = on > 0 ? find(t, on) : NULL;
        if (a && depth < 4) {                       /* its submenu, to the item's right */
            short sx, sy;
            GRECT ir;
            aes_objc_offset(t, on, &sx, &sy);
            ob_rect(t, on, &ir);
            if (popup(a->m.mn_tree, a->m.mn_menu, a->m.mn_item, (short)(sx + ir.g_w), sy, held, out, depth + 1)) {
                chosen = 1;
                break;
            }
            graf_mkstate(&mx, &my, &mb, &ks);
            if (!(mb & 1) && held)
                break;
            continue;
        }
        short m[8], k, c;
        short which = evnt_multi((short)(MU_BUTTON | MU_M1), 1, 1, held ? 0 : 1, 1, mx, my, 1, 1, 0, 0, 0, 0, 0,
                                 m, 0, &mx, &my, &mb, &ks, &k, &c);
        if (which & MU_BUTTON) {
            if (on > 0) {
                out->mn_tree = t, out->mn_menu = box, out->mn_item = on, out->mn_keystate = ks;
                chosen = 1;
            }
            break;
        }
        if (depth && !in_box(t, box, mx, my) && mx < nx)
            break;                                  /* back to the menu that opened it */
    }
    hilite(t, on, 0);
    aes_screen_back();
    set_xy(t, box, ox, oy);
    return chosen;
}

short aes_menu_popup(MENU *in, short x, short y, MENU *out)
{
    if (!in || !in->mn_tree || !out)
        return 0;
    short mx, my, mb, ks;
    graf_mkstate(&mx, &my, &mb, &ks);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    int r = popup(in->mn_tree, in->mn_menu, in->mn_item, x, y, mb & 1, out, 0);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    if (!r)
        memset(out, 0, sizeof(*out));
    return (short)r;
}

/* MN_SELECTED come for the bar: its title selected in the program's tree
 * too, as GEM.PRG shows it, until menu_tnormal */
void aes_menu_selected(short title)
{
    if (bar && title > 0)
        set_state(bar, title, ob_state(bar, title) | OS_SELECTED);
}
