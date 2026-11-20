/*
 * NAppGUI's osgui on GEM (G13, design.md D50, D57, D64): menus.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osmenu.c
 *
 * A menu is a record of its own -- not a control -- holding its items
 * (osmenuitem.c); a menu bar's items are its titles, each with its
 * drop-down a submenu.  The AES's menu bar is a tree of GEM's shape made
 * of it each time it is shown or changes (GEM.PRG draws it, opens its
 * drop-downs and sends MN_SELECTED): the root; the bar, its active part
 * and the titles in it (G_TITLE); the screen, and under it a box for each
 * title (G_BOX), in the same order, its items G_STRINGs (a separator a
 * disabled line of dashes, a check mark CHECKED, the key written at the
 * right).  GEM's first menu is the desk's -- its third item on the desk
 * accessories' places, which GEM.PRG fills -- so a "Desk" title comes
 * first, NAppGUI's titles after it.
 *
 * A submenu of an item in a drop-down is a box of the same tree, a child
 * of the screen after the titles' boxes (so never a title's), given to its
 * item by menu_attach with the bar's own tree: every item's object number
 * is then one in one tree, which MN_SELECTED gives back (GEM.PRG opens one
 * level of submenus in the bar).  The changes of a shown bar's items:
 * enabled by menu_ienable, the check mark by menu_icheck, anything else
 * the tree made again.  MN_SELECTED (oswindow.c) is _osmenu_selected: the
 * title made normal again, the item's OnClick told.
 *
 * A pop-up (osmenu_launch) is a tree of its own -- the root and the
 * menu's box, its submenus' boxes after it, attached the same way -- run
 * by menu_popup, modal, the screen under it kept and given back; the item
 * chosen is told when the tree is gone (OnClick may destroy the menu).
 */

#include "osgui_gemx.inl"
#include "osmenu_gemx.inl"
#include "oswindow_gemx.inl"
#include "oscontrol_gemx.inl"
#include "../osmenu.h"
#include "../osgui.inl"
#include <core/arrpt.h>
#include <core/heap.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <libintl.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>

typedef struct _mtree_t MTree;
typedef struct _pending_t Pending;

/* the submenus menu_attach keeps for the whole program (lib/aes's) */
#define i_MAX_ATTACH 32

/* GEM.PRG's copy of the bar: its objects, the bar's and each submenu's
 * copy of the tree (gemmenu.h: 64 KB, objects below, texts above) */
#define i_COPY_OBJS 1300
#define i_COPY_TEXT 30000

/* what osmenuitem.c tells of a change */
#define i_CHANGE_ENABLED 1
#define i_CHANGE_STATE 2
#define i_CHANGE_LAYOUT 3

/* submenus nested at most */
#define i_MAX_DEPTH 8

struct _mtree_t
{
    OBJECT *objs;
    OSMenuItem **items;
    char_t **strs;
    char_t **keys;
    uint32_t nobjs;
    uint32_t cap;
    short about_obj, quit_obj;      /* the name menu's own items */
    uint32_t text_bytes;
    short attached[i_MAX_ATTACH];
    uint32_t nattached;
};

struct _pending_t
{
    short item_obj;
    OSMenu *menu;
    uint32_t depth;
};

struct _osmenu_t
{
    uint32_t flags;
    ArrPt(OSMenuItem) *items;
    OSMenuItem *parent;
    OSWindow *window;
    MTree *bar;
};

/* osmenuitem.c's (osmenuitem.c <-> osmenu.c) */
bool_t _osmenuitem_is_separator(const OSMenuItem *item);

const char_t *_osmenuitem_get_text(const OSMenuItem *item);

bool_t _osmenuitem_get_enabled(const OSMenuItem *item);

bool_t _osmenuitem_get_visible(const OSMenuItem *item);

gui_state_t _osmenuitem_get_state(const OSMenuItem *item);

void _osmenuitem_get_key(const OSMenuItem *item, vkey_t *key, uint32_t *modifiers);

OSMenu *_osmenuitem_get_submenu(const OSMenuItem *item);

OSMenu *_osmenuitem_get_menu(const OSMenuItem *item);

void _osmenuitem_set_menu(OSMenuItem *item, OSMenu *menu);

void _osmenuitem_click(OSMenuItem *item);

/* this file's, for osmenuitem.c */
void _osmenu_item_changed(OSMenu *menu, OSMenuItem *item, const uint32_t what);

void _osmenu_attach_to_item(OSMenu *menu, OSMenuItem *item);

void _osmenu_detach_from_item(OSMenu *menu, OSMenuItem *item);

/* an item's key pressed: its OnClick told -> TRUE (for oswindow.c's keys) */
bool_t _osmenu_shortcut(OSMenu *menu, const vkey_t key, const uint32_t modifiers);

/* the menu whose tree is the AES's menu bar now */
static OSMenu *i_SHOWN = NULL;

/* Bare-metal edition: the bar's changes held (_osmenu_hold), and one since */
static bool_t i_HOLD = FALSE;
static bool_t i_HELD_CHANGE = FALSE;

/* Bare-metal edition: the name menu's words in the person's language, the AES's catalogue's (AES.MO) */
#define i_A(s) dgettext("aes", s)

/* NAppGUI's keys as a menu writes them (core.hxx's vkey_t) */
static const char_t *i_KEY_NAME[] = {
    "", "A", "S", "D", "F", "H", "G", "Z", "X", "C",
    "V", "\\", "B", "Q", "W", "E", "R", "Y", "T", "1",
    "2", "3", "4", "6", "5", "9", "7", "8", "0", "]",
    "O", "U", "[", "I", "P", "Return", "L", "J", ";", "K",
    "'", ",", "-", "N", "M", ".", "Tab", "Space", "<", "Backspace",
    "Esc", "F17", "Num .", "Num *", "Num +", "NumLock", "Num /", "Enter", "Num -", "F18",
    "F19", "Num =", "Num 0", "Num 1", "Num 2", "Num 3", "Num 4", "Num 5", "Num 6", "Num 7",
    "Num 8", "Num 9", "F5", "F6", "F7", "F3", "F8", "F9", "F11", "F13",
    "F16", "F14", "F10", "F12", "F15", "PgUp", "Home", "Del", "F4", "PgDn",
    "F2", "End", "F1", "Left", "Right", "Down", "Up", "Shift", "Shift", "Ctrl",
    "Ctrl", "Alt", "Alt", "Ins", "!", "Menu", "Win", "Win", "Caps", "~",
    "`", "+"};

/*---------------------------------------------------------------------------*/

static char_t *i_concat(const char_t *a, const char_t *b, const char_t *c)
{
    size_t la = strlen(a), lb = strlen(b), lc = strlen(c);
    char_t *s = cast(bmem_malloc((uint32_t)(la + lb + lc + 1)), char_t);
    memcpy(s, a, la);
    memcpy(s + la, b, lb);
    memcpy(s + la + lb, c, lc + 1);
    return s;
}

/*---------------------------------------------------------------------------*/

/* the text without Windows' '&' marks ("&&" one '&') */
static char_t *i_clean(const char_t *text)
{
    size_t n = strlen(text), i, j = 0;
    char_t *s = cast(bmem_malloc((uint32_t)n + 1), char_t);
    for (i = 0; i < n; ++i)
    {
        if (text[i] == '&')
        {
            if (text[i + 1] == '&')
                s[j++] = '&', i += 1;
        }
        else
        {
            s[j++] = text[i];
        }
    }
    s[j] = '\0';
    return s;
}

/*---------------------------------------------------------------------------*/

static int16_t i_width(const char_t *text)
{
    int16_t w = 0, h = 0;
    _osgui_text_extents(text, &w, &h);
    return w;
}

/*---------------------------------------------------------------------------*/

static int16_t i_item_height(void)
{
    int16_t h = (int16_t)(_osgui_line_height() + 4);
    return h < 16 ? 16 : h;
}

/*---------------------------------------------------------------------------*/

static void i_screen(int16_t *sw, int16_t *sh, int16_t *bar_h)
{
    short wo[57];
    short x = 0, y = 0, w = 0, h = 0;
    vq_extnd(_osgui_vh(), 0, wo);
    *sw = (int16_t)(wo[0] + 1);
    *sh = (int16_t)(wo[1] + 1);
    wind_get(0, WF_WORKXYWH, &x, &y, &w, &h);
    *bar_h = (int16_t)(y > 0 ? y : 19);
}

/*---------------------------------------------------------------------------*/

/* the key as a menu writes it: "^Q", "Shift+^S", "Alt+F4"; NULL none */
static char_t *i_key_text(const OSMenuItem *item)
{
    vkey_t key;
    uint32_t modifiers;
    char_t buf[64];
    _osmenuitem_get_key(item, &key, &modifiers);
    if (key == ENUM_MAX(vkey_t) || key == ekKEY_UNDEF || (uint32_t)key >= sizeof(i_KEY_NAME) / sizeof(i_KEY_NAME[0]))
        return NULL;
    buf[0] = '\0';
    if (modifiers & ekMKEY_SHIFT)
        strcat(buf, "Shift+");
    if (modifiers & ekMKEY_ALT)
        strcat(buf, "Alt+");
    if (modifiers & (ekMKEY_CONTROL | ekMKEY_COMMAND))
        strcat(buf, "^");
    strcat(buf, i_KEY_NAME[key]);
    return _oscontrol_dup_str(buf);
}

/*---------------------------------------------------------------------------*/

static bool_t i_has_items(const OSMenu *menu)
{
    cassert_no_null(menu);
    arrpt_foreach_const(item, menu->items, OSMenuItem)
        if (_osmenuitem_get_visible(item) == TRUE)
            return TRUE;
    arrpt_end()
    return FALSE;
}

/*---------------------------------------------------------------------------*/

/* the submenu an item opens: one with items shown */
static OSMenu *i_submenu(const OSMenuItem *item)
{
    OSMenu *sub = _osmenuitem_get_submenu(item);
    if (sub != NULL && _osmenuitem_is_separator(item) == FALSE && i_has_items(sub) == TRUE)
        return sub;
    return NULL;
}

/*---------------------------------------------------------------------------*/

/* the objects a box's items take, their submenus' boxes too */
static uint32_t i_count_items(const OSMenu *menu, const uint32_t depth)
{
    uint32_t n = 0;
    cassert_no_null(menu);
    if (depth > i_MAX_DEPTH)
        return 0;
    arrpt_foreach_const(item, menu->items, OSMenuItem)
        if (_osmenuitem_get_visible(item) == TRUE)
        {
            OSMenu *sub = i_submenu(item);
            n += 1;
            if (sub != NULL && depth < i_MAX_DEPTH)
                n += 1 + i_count_items(sub, depth + 1);
        }
    arrpt_end()
    return n;
}

/*---------------------------------------------------------------------------*/

static MTree *i_tree_create(const uint32_t cap)
{
    MTree *t = heap_new0(MTree);
    t->cap = cap;
    t->objs = cast(bmem_malloc(cap * (uint32_t)sizeof(OBJECT)), OBJECT);
    t->items = cast(bmem_malloc(cap * (uint32_t)sizeof(OSMenuItem *)), OSMenuItem *);
    t->strs = cast(bmem_malloc(cap * (uint32_t)sizeof(char_t *)), char_t *);
    t->keys = cast(bmem_malloc(cap * (uint32_t)sizeof(char_t *)), char_t *);
    bmem_zero_n(t->objs, cap, OBJECT);
    bmem_set_zero(cast(t->items, byte_t), cap * (uint32_t)sizeof(OSMenuItem *));
    bmem_set_zero(cast(t->strs, byte_t), cap * (uint32_t)sizeof(char_t *));
    bmem_set_zero(cast(t->keys, byte_t), cap * (uint32_t)sizeof(char_t *));
    t->nobjs = 0;
    t->nattached = 0;
    return t;
}

/*---------------------------------------------------------------------------*/

static void i_tree_destroy(MTree **tree)
{
    MTree *t = NULL;
    uint32_t i;
    cassert_no_null(tree);
    t = *tree;
    cassert_no_null(t);
    for (i = 0; i < t->nattached; ++i)
        menu_attach(ME_REMOVE, t->objs, t->attached[i], NULL);
    for (i = 0; i < t->cap; ++i)
    {
        _oscontrol_free_str(&t->strs[i]);
        _oscontrol_free_str(&t->keys[i]);
    }
    bmem_free(cast(t->objs, byte_t));
    bmem_free(cast(t->items, byte_t));
    bmem_free(cast(t->strs, byte_t));
    bmem_free(cast(t->keys, byte_t));
    heap_delete(tree, MTree);
}

/*---------------------------------------------------------------------------*/

/* a new object, no links; its text (taken) its ob_spec */
static short i_new(MTree *t, const unsigned short type, char_t *str, OSMenuItem *item)
{
    short i = (short)t->nobjs;
    OBJECT *o = NULL;
    cassert(t->nobjs < t->cap);
    o = &t->objs[i];
    o->ob_next = -1;
    o->ob_head = -1;
    o->ob_tail = -1;
    o->ob_type = type;
    o->ob_flags = 0;
    o->ob_state = 0;
    o->ob_spec.index = 0;
    if (str != NULL)
    {
        o->ob_spec.free_string = str;
        t->text_bytes += (uint32_t)strlen(str) + 1;
    }
    t->strs[i] = str;
    t->items[i] = item;
    t->nobjs += 1;
    return i;
}

/*---------------------------------------------------------------------------*/

/* child the last of parent's children (GEM's links: the last's next the parent) */
static void i_add(MTree *t, const short parent, const short child)
{
    OBJECT *p = &t->objs[parent];
    t->objs[child].ob_next = parent;
    if (p->ob_head < 0)
    {
        p->ob_head = child;
        p->ob_tail = child;
    }
    else
    {
        t->objs[p->ob_tail].ob_next = child;
        p->ob_tail = child;
    }
}

/*---------------------------------------------------------------------------*/

static void i_set_text(MTree *t, const short obj, char_t *str)
{
    if (t->strs[obj] != NULL)
        t->text_bytes -= (uint32_t)strlen(t->strs[obj]) + 1;
    _oscontrol_free_str(&t->strs[obj]);
    t->strs[obj] = str;
    t->objs[obj].ob_spec.free_string = str;
    t->text_bytes += (uint32_t)strlen(str) + 1;
}

/*---------------------------------------------------------------------------*/

/* a box's items laid out: one under another, as wide as the widest, the
 * keys at the right, the separators' dashes across */
static void i_layout_box(MTree *t, const short box, const int16_t min_width)
{
    int16_t ih = i_item_height(), gap = 24, textw = 0, boxw = 0, k = 0;
    int16_t space = i_width(" "), dash = i_width("-");
    short c;
    if (space <= 0)
        space = 4;
    if (dash <= 0)
        dash = 4;
    for (c = t->objs[box].ob_head; c >= 0 && c != box; c = t->objs[c].ob_next)
    {
        if (t->items[c] != NULL && _osmenuitem_is_separator(t->items[c]) == FALSE)
        {
            int16_t w = i_width(t->strs[c]);
            if (t->keys[c] != NULL)
                w = (int16_t)(w + gap + i_width(t->keys[c]));
            if (w > textw)
                textw = w;
        }
    }

    boxw = (int16_t)(textw + 16);
    if (boxw < min_width)
        boxw = min_width;

    for (c = t->objs[box].ob_head; c >= 0 && c != box; c = t->objs[c].ob_next, ++k)
    {
        OBJECT *o = &t->objs[c];
        o->ob_x = 0;
        o->ob_y = (short)(k * ih);
        o->ob_width = boxw;
        o->ob_height = ih;
        if (t->items[c] != NULL && _osmenuitem_is_separator(t->items[c]) == TRUE)
        {
            int16_t n = (int16_t)(boxw / dash), i;
            char_t *s = cast(bmem_malloc((uint32_t)n + 1), char_t);
            for (i = 0; i < n; ++i)
                s[i] = '-';
            s[n] = '\0';
            i_set_text(t, c, s);
        }
        else if (t->keys[c] != NULL)
        {
            /* the key at the right: spaces between */
            int16_t lw = i_width(t->strs[c]), kw = i_width(t->keys[c]);
            int16_t n = (int16_t)((textw - lw - kw) / space), i;
            char_t *pad = NULL, *s = NULL;
            if (n < 2)
                n = 2;
            pad = cast(bmem_malloc((uint32_t)n + 1), char_t);
            for (i = 0; i < n; ++i)
                pad[i] = ' ';
            pad[n] = '\0';
            s = i_concat(t->strs[c], pad, t->keys[c]);
            bmem_free(cast(pad, byte_t));
            i_set_text(t, c, s);
        }
    }

    t->objs[box].ob_width = boxw;
    t->objs[box].ob_height = (short)(k * ih);
}

/*---------------------------------------------------------------------------*/

/* a box under parent with menu's items; their submenus to come (pending) */
static short i_box(MTree *t, const short parent, const OSMenu *menu, Pending *pending, uint32_t *npending, const uint32_t depth)
{
    short box = i_new(t, G_BOX, NULL, NULL);
    t->objs[box].ob_spec.index = 0x00FF1100L;
    i_add(t, parent, box);
    arrpt_foreach_const(item, menu->items, OSMenuItem)
        if (_osmenuitem_get_visible(item) == TRUE)
        {
            OSMenuItem *it = cast(item, OSMenuItem);
            short obj = -1;
            if (_osmenuitem_is_separator(item) == TRUE)
            {
                obj = i_new(t, G_STRING, _oscontrol_dup_str("-"), it);
                t->objs[obj].ob_state = OS_DISABLED;
            }
            else
            {
                char_t *clean = i_clean(_osmenuitem_get_text(item));
                OSMenu *sub = i_submenu(item);
                obj = i_new(t, G_STRING, i_concat("  ", clean, ""), it);
                bmem_free(cast(clean, byte_t));
                t->keys[obj] = i_key_text(item);
                if (_osmenuitem_get_enabled(item) == FALSE)
                    t->objs[obj].ob_state |= OS_DISABLED;
                if (_osmenuitem_get_state(item) != ekGUI_OFF)
                    t->objs[obj].ob_state |= OS_CHECKED;
                if (sub != NULL && depth < i_MAX_DEPTH)
                {
                    pending[*npending].item_obj = obj;
                    pending[*npending].menu = sub;
                    pending[*npending].depth = depth + 1;
                    *npending += 1;
                }
            }
            i_add(t, box, obj);
        }
    arrpt_end()
    i_layout_box(t, box, 80);
    return box;
}

/*---------------------------------------------------------------------------*/

/* the pending submenus' boxes, children of parent (and theirs, in turn);
 * pending[i].item_obj made the box's item to attach */
static void i_sub_boxes(MTree *t, const short parent, Pending *pending, uint32_t *npending, short *boxes)
{
    uint32_t i;
    for (i = 0; i < *npending; ++i)
    {
        /* (a box's own submenus are added to the list as it goes) */
        boxes[i] = i_box(t, parent, pending[i].menu, pending, npending, pending[i].depth);
    }
}

/*---------------------------------------------------------------------------*/

/* the submenus' boxes given to their items (menu_attach), the bar's
 * copies kept within GEM.PRG's room (max_attach) */
static void i_attach(MTree *t, const Pending *pending, const short *boxes, const uint32_t npending, const uint32_t max_attach)
{
    uint32_t i;
    for (i = 0; i < npending && t->nattached < max_attach && t->nattached < i_MAX_ATTACH; ++i)
    {
        MENU m;
        m.mn_tree = t->objs;
        m.mn_menu = boxes[i];
        m.mn_item = t->objs[boxes[i]].ob_head > 0 ? t->objs[boxes[i]].ob_head : boxes[i];
        m.mn_scroll = 0;
        m.mn_keystate = 0;
        if (menu_attach(ME_ATTACH, t->objs, pending[i].item_obj, &m) != 0)
            t->attached[t->nattached++] = pending[i].item_obj;
    }
}

/*---------------------------------------------------------------------------*/

static void i_last(MTree *t)
{
    if (t->nobjs > 0)
        t->objs[t->nobjs - 1].ob_flags |= OF_LASTOB;
}

/*---------------------------------------------------------------------------*/

/* the menu bar's tree (GEM's shape); its submenus pending attachment */
static MTree *i_build_bar(const OSMenu *menu, Pending **pending, short **boxes, uint32_t *npending)
{
    MTree *t = NULL;
    uint32_t cap = 14, i;
    int16_t sw, sh, bar_h, x = 8, ih = i_item_height();
    short root, bar, active, screen, desk_title, desk_box;
    ArrPt(OSMenuItem) *titles = arrpt_create(OSMenuItem);
    cassert_no_null(menu);

    /* the titles: NAppGUI's items with a drop-down to show */
    arrpt_foreach_const(item, menu->items, OSMenuItem)
        if (_osmenuitem_get_visible(item) == TRUE && i_submenu(item) != NULL)
        {
            arrpt_append(titles, cast(item, OSMenuItem), OSMenuItem);
            cap += 2 + i_count_items(i_submenu(item), 1);
        }
    arrpt_end()

    t = i_tree_create(cap);
    *pending = cast(bmem_malloc(cap * (uint32_t)sizeof(Pending)), Pending);
    *boxes = cast(bmem_malloc(cap * (uint32_t)sizeof(short)), short);
    *npending = 0;
    i_screen(&sw, &sh, &bar_h);

    root = i_new(t, G_IBOX, NULL, NULL);
    t->objs[root].ob_width = sw;
    t->objs[root].ob_height = sh;
    bar = i_new(t, G_BOX, NULL, NULL);
    t->objs[bar].ob_spec.index = 0x00001100L;
    t->objs[bar].ob_width = sw;
    t->objs[bar].ob_height = bar_h;
    i_add(t, root, bar);
    active = i_new(t, G_IBOX, NULL, NULL);
    t->objs[active].ob_width = sw;
    t->objs[active].ob_height = bar_h;
    i_add(t, bar, active);

    desk_title = i_new(t, G_TITLE, _oscontrol_dup_str(" Desk "), NULL);
    i_add(t, active, desk_title);
    arrpt_foreach(item, titles, OSMenuItem)
        char_t *clean = i_clean(_osmenuitem_get_text(item));
        short title = i_new(t, G_TITLE, i_concat(" ", clean, " "), item);
        bmem_free(cast(clean, byte_t));
        if (_osmenuitem_get_enabled(item) == FALSE)
            t->objs[title].ob_state |= OS_DISABLED;
        i_add(t, active, title);
    arrpt_end()

    /* the titles along the bar */
    for (i = 0; i < arrpt_size(titles, OSMenuItem) + 1; ++i)
    {
        OBJECT *o = &t->objs[desk_title + (short)i];
        o->ob_x = x;
        o->ob_y = 1;
        o->ob_width = i_width(o->ob_spec.free_string);
        o->ob_height = (short)(bar_h - 2);
        x = (int16_t)(x + o->ob_width);
    }

    screen = i_new(t, G_IBOX, NULL, NULL);
    t->objs[screen].ob_y = bar_h;
    t->objs[screen].ob_width = sw;
    t->objs[screen].ob_height = (short)(sh - bar_h);
    i_add(t, root, screen);

    /* the program's own menu, GEM.PRG's name title's: About, a line, Quit (D83) */
    desk_box = i_new(t, G_BOX, NULL, NULL);
    t->objs[desk_box].ob_spec.index = 0x00FF1100L;
    t->objs[desk_box].ob_x = t->objs[desk_title].ob_x;
    i_add(t, screen, desk_box);
    {
        short o = i_new(t, G_STRING, i_concat("  ", i_A("About this program…"), ""), NULL);
        t->about_obj = o;
        i_add(t, desk_box, o);
        o = i_new(t, G_STRING, _oscontrol_dup_str("-"), NULL);
        t->objs[o].ob_state = OS_DISABLED;
        i_add(t, desk_box, o);
        o = i_new(t, G_STRING, i_concat("  ", i_A("Quit"), ""), NULL);
        t->quit_obj = o;
        i_add(t, desk_box, o);
    }
    {
        /* the box laid out by hand: its separator across it */
        int16_t dw = (int16_t)(i_width(t->objs[t->about_obj].ob_spec.free_string) + 16), dash = i_width("-"), n, k = 0;
        short c;
        char_t *s = NULL;
        if (dw < 150)
            dw = 150;
        if (dash <= 0)
            dash = 4;
        n = (int16_t)(dw / dash);
        s = cast(bmem_malloc((uint32_t)n + 1), char_t);
        memset(s, '-', (size_t)n);
        s[n] = '\0';
        i_set_text(t, (short)(desk_box + 2), s);
        for (c = t->objs[desk_box].ob_head; c >= 0 && c != desk_box; c = t->objs[c].ob_next, ++k)
        {
            t->objs[c].ob_y = (short)(k * ih);
            t->objs[c].ob_width = dw;
            t->objs[c].ob_height = ih;
        }
        t->objs[desk_box].ob_width = dw;
        t->objs[desk_box].ob_height = (short)(k * ih);
    }

    /* each title's drop-down, under it, kept on the screen */
    i = 1;
    arrpt_foreach(item, titles, OSMenuItem)
        short box = i_box(t, screen, i_submenu(item), *pending, npending, 1);
        int16_t bx = t->objs[desk_title + (short)i].ob_x;
        if (bx + t->objs[box].ob_width > sw)
            bx = (int16_t)(sw - t->objs[box].ob_width);
        t->objs[box].ob_x = bx < 0 ? 0 : bx;
        t->objs[box].ob_y = 0;
        i += 1;
    arrpt_end()

    /* the submenus of their items: boxes after the titles' */
    i_sub_boxes(t, screen, *pending, npending, *boxes);
    i_last(t);
    arrpt_destroy(&titles, NULL, OSMenuItem);
    return t;
}

/*---------------------------------------------------------------------------*/

/* a pop-up's tree: the root, the menu's box (1), its submenus' boxes */
static MTree *i_build_popup(const OSMenu *menu, Pending **pending, short **boxes, uint32_t *npending)
{
    uint32_t cap = 2 + i_count_items(menu, 1);
    MTree *t = i_tree_create(cap);
    int16_t sw, sh, bar_h;
    short root;
    *pending = cast(bmem_malloc(cap * (uint32_t)sizeof(Pending)), Pending);
    *boxes = cast(bmem_malloc(cap * (uint32_t)sizeof(short)), short);
    *npending = 0;
    i_screen(&sw, &sh, &bar_h);
    root = i_new(t, G_IBOX, NULL, NULL);
    t->objs[root].ob_width = sw;
    t->objs[root].ob_height = sh;
    i_box(t, root, menu, *pending, npending, 1);
    i_sub_boxes(t, root, *pending, npending, *boxes);
    i_last(t);
    return t;
}

/*---------------------------------------------------------------------------*/

/* the menu (a menu bar) made the AES's menu bar, its tree made again:
 * how MENU_SHOW, or MENU_CHANGED for the bar already shown made again
 * (bare-metal edition: drawn if it is the bar on the screen, not taken from another
 * program's when this one is behind) */
static void i_show_bar(OSMenu *menu, const short how)
{
    MTree *old = NULL, *t = NULL;
    Pending *pending = NULL;
    short *boxes = NULL;
    uint32_t npending = 0, max_attach = 0;
    cassert_no_null(menu);
    old = menu->bar;
    t = i_build_bar(menu, &pending, &boxes, &npending);
    menu->bar = t;
    menu_bar(t->objs, how);

    /* another menu's bar replaced: its tree no longer needed */
    if (i_SHOWN != NULL && i_SHOWN != menu && i_SHOWN->bar != NULL)
        i_tree_destroy(&i_SHOWN->bar);
    i_SHOWN = menu;
    if (old != NULL)
        i_tree_destroy(&old);

    /* each submenu attached is another copy of the tree in GEM.PRG's */
    if (t->nobjs > 0)
    {
        uint32_t by_objs = i_COPY_OBJS / t->nobjs;
        uint32_t by_text = i_COPY_TEXT / (t->text_bytes + 1);
        max_attach = by_objs < by_text ? by_objs : by_text;
        max_attach = max_attach > 0 ? max_attach - 1 : 0;
    }

    i_attach(t, pending, boxes, npending, max_attach);
    bmem_free(cast(pending, byte_t));
    bmem_free(cast(boxes, byte_t));

    if (getenv("NAPPGUI_TRACE") != NULL)    /* Bare-metal edition: its titles, for a gate (tests/qemu/note64.py) */
    {
        /* GemX: the first title GEM.PRG's, the program's name -- its file's without its type, as libaes gives
         * it (own_title: "NetSurf" of NetSurf.prg) -- then NAppGUI's */
        char self[512], *b, *dot;
        ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
        self[n > 0 ? n : 0] = '\0';
        b = strrchr(self, '/') != NULL ? strrchr(self, '/') + 1 : self;
        if ((dot = strchr(b, '.')) != NULL)
            *dot = '\0';
        printf("NAPPGUI: menu bar \"%s\"", b);
        arrpt_foreach_const(item, menu->items, OSMenuItem)
            if (_osmenuitem_get_visible(item) == TRUE && i_submenu(item) != NULL)
                printf(" \"%s\"", _osmenuitem_get_text(item));
        arrpt_end()
        printf(menu_bar(NULL, MENU_INQUIRE) == _osgui_ap_id() ? ", shown\n" : ", another's shown\n");
        fflush(stdout);
    }
}

/*---------------------------------------------------------------------------*/

static void i_hide_bar(OSMenu *menu)
{
    cassert_no_null(menu);
    if (menu->bar != NULL)
    {
        if (i_SHOWN == menu)
        {
            menu_bar(menu->bar->objs, MENU_HIDE);
            i_SHOWN = NULL;
        }

        i_tree_destroy(&menu->bar);
    }
}

/*---------------------------------------------------------------------------*/

/* the menu bar a menu is in (or the menu, the top of its submenus) */
static OSMenu *i_root(OSMenu *menu)
{
    uint32_t depth = 0;
    while (menu->parent != NULL && depth < 64)
    {
        OSMenu *up = _osmenuitem_get_menu(menu->parent);
        if (up == NULL)
            break;
        menu = up;
        depth += 1;
    }
    return menu;
}

/*---------------------------------------------------------------------------*/

/* the menu's items changed: the bar it is in made again, if shown */
static void i_layout_changed(OSMenu *menu)
{
    OSMenu *root = i_root(menu);
    if (root == i_SHOWN && root->bar != NULL)
    {
        if (i_HOLD == TRUE)
            i_HELD_CHANGE = TRUE;
        else
            i_show_bar(root, MENU_CHANGED);
    }
}

/*---------------------------------------------------------------------------*/

void _osmenu_hold(const bool_t hold)
{
    i_HOLD = hold;
    if (hold == FALSE && i_HELD_CHANGE == TRUE)
    {
        i_HELD_CHANGE = FALSE;
        if (i_SHOWN != NULL && i_SHOWN->bar != NULL)
            i_show_bar(i_SHOWN, MENU_CHANGED);
    }
}

/*---------------------------------------------------------------------------*/

OSMenu *osmenu_create(const uint32_t flags)
{
    OSMenu *menu = heap_new0(OSMenu);
    menu->flags = flags;
    menu->items = arrpt_create(OSMenuItem);
    menu->parent = NULL;
    menu->window = NULL;
    menu->bar = NULL;
    return menu;
}

/*---------------------------------------------------------------------------*/

void osmenu_destroy(OSMenu **menu)
{
    cassert_no_null(menu);
    cassert_no_null(*menu);
    cassert((*menu)->parent == NULL);
    i_hide_bar(*menu);
    if ((*menu)->window != NULL && _oswindow_menu((*menu)->window) == *menu)
        _oswindow_store_menu((*menu)->window, NULL);
    arrpt_foreach(item, (*menu)->items, OSMenuItem)
        _osmenuitem_set_menu(item, NULL);
    arrpt_end()
    arrpt_destroy(&(*menu)->items, NULL, OSMenuItem);
    heap_delete(menu, OSMenu);
}

/*---------------------------------------------------------------------------*/

void osmenu_insert_item(OSMenu *menu, const uint32_t pos, OSMenuItem *item)
{
    cassert_no_null(menu);
    arrpt_insert(menu->items, pos, item, OSMenuItem);
    _osmenuitem_set_menu(item, menu);
    i_layout_changed(menu);
}

/*---------------------------------------------------------------------------*/

void osmenu_delete_item(OSMenu *menu, OSMenuItem *item)
{
    uint32_t pos;
    cassert_no_null(menu);
    pos = arrpt_find(menu->items, item, OSMenuItem);
    cassert(pos != UINT32_MAX);
    _osmenuitem_set_menu(item, NULL);
    if (pos != UINT32_MAX)
        arrpt_delete(menu->items, pos, NULL, OSMenuItem);
    i_layout_changed(menu);
}

/*---------------------------------------------------------------------------*/

void osmenu_launch(OSMenu *menu, OSWindow *window, const real32_t x, const real32_t y)
{
    MTree *t = NULL;
    Pending *pending = NULL;
    short *boxes = NULL;
    uint32_t npending = 0;
    OSMenuItem *chosen = NULL;
    MENU in, out;
    int16_t sx = (int16_t)x, sy = (int16_t)y;
    cassert_no_null(menu);
    cassert(menu->window == NULL);
    if (i_has_items(menu) == FALSE)
        return;

    /* x, y in the window's work area, as Windows' ClientToScreen */
    if (window != NULL)
    {
        GRECT work;
        _oswindow_work(window, &work);
        sx = (int16_t)(sx + work.g_x);
        sy = (int16_t)(sy + work.g_y);
    }

    t = i_build_popup(menu, &pending, &boxes, &npending);
    i_attach(t, pending, boxes, npending, i_MAX_ATTACH);
    bmem_free(cast(pending, byte_t));
    bmem_free(cast(boxes, byte_t));

    in.mn_tree = t->objs;
    in.mn_menu = 1;
    in.mn_item = 0;
    in.mn_scroll = 0;
    in.mn_keystate = 0;
    memset(&out, 0, sizeof(out));
    if (menu_popup(&in, sx, sy, &out) != 0 && out.mn_tree == t->objs && out.mn_item > 0 && (uint32_t)out.mn_item < t->nobjs)
        chosen = t->items[out.mn_item];

    i_tree_destroy(&t);
    if (chosen != NULL && _osmenuitem_is_separator(chosen) == FALSE)
        _osmenuitem_click(chosen);
}

/*---------------------------------------------------------------------------*/

void osmenu_hide(OSMenu *menu)
{
    /* menu_popup is modal: gone when it returns */
    unref(menu);
}

/*---------------------------------------------------------------------------*/

bool_t osmenu_is_menubar(const OSMenu *menu)
{
    cassert_no_null(menu);
    return (bool_t)(menu->window != NULL);
}

/*---------------------------------------------------------------------------*/

void _osmenu_item_changed(OSMenu *menu, OSMenuItem *item, const uint32_t what)
{
    OSMenu *root = NULL;
    cassert_no_null(menu);
    root = i_root(menu);
    if (root != i_SHOWN || root->bar == NULL)
        return;

    if (what == i_CHANGE_ENABLED || what == i_CHANGE_STATE)
    {
        MTree *t = root->bar;
        uint32_t i;
        for (i = 1; i < t->nobjs; ++i)
        {
            if (t->items[i] == item)
            {
                if (what == i_CHANGE_ENABLED)
                    menu_ienable(t->objs, (short)i, _osmenuitem_get_enabled(item) ? 1 : 0);
                else
                    menu_icheck(t->objs, (short)i, _osmenuitem_get_state(item) != ekGUI_OFF ? 1 : 0);
                break;
            }
        }
    }
    else
    {
        i_layout_changed(root);
    }
}

/*---------------------------------------------------------------------------*/

void _osmenu_attach_to_item(OSMenu *menu, OSMenuItem *item)
{
    cassert_no_null(menu);
    cassert(menu->parent == NULL);
    menu->parent = item;
}

/*---------------------------------------------------------------------------*/

void _osmenu_detach_from_item(OSMenu *menu, OSMenuItem *item)
{
    cassert_no_null(menu);
    cassert_unref(menu->parent == item, item);
    menu->parent = NULL;
}

/*---------------------------------------------------------------------------*/

static bool_t i_shortcut(OSMenu *menu, const vkey_t key, const uint32_t modifiers, const uint32_t depth)
{
    uint32_t mask = ekMKEY_SHIFT | ekMKEY_CONTROL | ekMKEY_ALT | ekMKEY_COMMAND;
    uint32_t mods = modifiers & mask;
    if (depth > i_MAX_DEPTH)
        return FALSE;
    /* Command is Control here */
    if (mods & ekMKEY_COMMAND)
        mods = (mods & ~(uint32_t)ekMKEY_COMMAND) | ekMKEY_CONTROL;
    arrpt_foreach(item, menu->items, OSMenuItem)
        if (_osmenuitem_get_visible(item) == TRUE && _osmenuitem_get_enabled(item) == TRUE && _osmenuitem_is_separator(item) == FALSE)
        {
            OSMenu *sub = _osmenuitem_get_submenu(item);
            vkey_t ikey;
            uint32_t imods;
            _osmenuitem_get_key(item, &ikey, &imods);
            imods &= mask;
            if (imods & ekMKEY_COMMAND)
                imods = (imods & ~(uint32_t)ekMKEY_COMMAND) | ekMKEY_CONTROL;
            if (ikey != ENUM_MAX(vkey_t) && ikey == key && imods == mods)
            {
                _osmenuitem_click(item);
                return TRUE;
            }

            if (sub != NULL && i_shortcut(sub, key, modifiers, depth + 1) == TRUE)
                return TRUE;
        }
    arrpt_end()
    return FALSE;
}

/*---------------------------------------------------------------------------*/

bool_t _osmenu_shortcut(OSMenu *menu, const vkey_t key, const uint32_t modifiers)
{
    if (menu == NULL || key == ENUM_MAX(vkey_t))
        return FALSE;
    return i_shortcut(menu, key, modifiers, 0);
}

/*---------------------------------------------------------------------------*/

void _osmenu_selected(OSMenu *menu, const short title, const short item)
{
    /* MN_SELECTED is for the bar shown, whichever window is on top */
    OSMenu *shown = i_SHOWN != NULL ? i_SHOWN : menu;
    OSMenuItem *chosen = NULL;
    MTree *t = NULL;
    if (shown == NULL || shown->bar == NULL)
        return;
    t = shown->bar;
    if (item > 0 && (uint32_t)item < t->nobjs)
        chosen = t->items[item];
    /* the title normal first: OnClick may make the tree again */
    if (title > 0 && (uint32_t)title < t->nobjs)
        menu_tnormal(t->objs, title, 1);
    if (item > 0 && (item == t->about_obj || item == t->quit_obj))
    {
        /* the name menu's: the window's own closer, or an alert of its title */
        if (item == t->quit_obj && shown->window != NULL)
            _oswindow_quit_request(shown->window);
        else if (item == t->about_obj)
        {
            char alert[300];
            const char_t *name = shown->window != NULL ? _oswindow_title(shown->window) : "";
            snprintf(alert, sizeof(alert), "[0][%.60s||NAppGUI 1.6.3 on GemX][ OK ]", name[0] != '\0' ? name : i_A("This program"));
            form_alert(1, alert);
        }
        return;
    }
    if (chosen != NULL && _osmenuitem_is_separator(chosen) == FALSE && t->objs[item].ob_type == G_STRING)
        _osmenuitem_click(chosen);
}

/*---------------------------------------------------------------------------*/

void _oswindow_set_menubar(OSWindow *window, OSMenu *menu)
{
    cassert_no_null(window);
    cassert_no_null(menu);
    cassert(menu->parent == NULL);
    cassert(menu->window == NULL || menu->window == window);
    menu->window = window;
    _oswindow_store_menu(window, menu);
    /* shown when the window is (oswindow.c sets it again as it opens) */
    if (_oswindow_is_open(window) == TRUE)
        i_show_bar(menu, MENU_SHOW);
}

/*---------------------------------------------------------------------------*/

void _oswindow_unset_menubar(OSWindow *window, OSMenu *menu)
{
    cassert_no_null(window);
    cassert_no_null(menu);
    cassert_unref(menu->window == window, window);
    i_hide_bar(menu);
    menu->window = NULL;
    if (_oswindow_menu(window) == menu)
        _oswindow_store_menu(window, NULL);
}
