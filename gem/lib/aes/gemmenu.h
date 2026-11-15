/* OpenTOS -- a program's menu, flattened for GEM.PRG (G5f, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * menu_bar puts the program's menu tree in a named shared memory of its
 * own, GEM_MENU with its slot's number: each object's words, and its text
 * where a pointer was -- the server cannot read a program's memory -- then
 * the submenus menu_attach gave its items, the same way.  GEM.PRG builds a
 * native tree of it, its own pointers into the copy, and draws it with the
 * object library.  seq rises with each change (menu_icheck, menu_ienable,
 * menu_text, menu_tnormal, menu_attach), which the program then tells the
 * server of.
 */
#ifndef GEMMENU_H
#define GEMMENU_H

#include <stdint.h>

#define GEM_MENU        "GEM MENU %02d"
#define GEM_MENU_SIZE   (64 * 1024)
#define GEM_MENU_MAGIC  0x4D454E55u          /* "MENU" */
#define GEM_MENU_SUBS   32                  /* submenus attached, at most */

struct gem_mobj {
    int16_t next, head, tail;
    uint16_t type, flags, state;
    int32_t spec;                           /* a box's word (its character, frame, colours) */
    int16_t x, y, w, h;
    uint32_t text;                          /* the text's offset in the copy, 0 none */
};

struct gem_msub {                           /* a submenu: an item of the menu (or of another submenu) and its tree */
    int16_t at;                             /* the item's object in the copy */
    int16_t root;                           /* the submenu's box, in the copy */
    int16_t start;                          /* menu_istart's: the item it opens at */
    int16_t scroll;
};

struct gem_menu {
    uint32_t magic, seq;
    uint32_t n;                             /* objects: the menu's, then the submenus' */
    uint32_t nsub;
    struct gem_msub sub[GEM_MENU_SUBS];
    struct gem_mobj o[];                    /* then the texts */
};

#endif
