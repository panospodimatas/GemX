/* OpenTOS -- AES.SLB's accessors to a tree of objects (G5c, G5d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The object library and the forms read and write a program's tree only
 * through these (design.md §7, D50): OpenTOS's native objects here; M11's
 * 16-bit trees in an emulated program's memory will have their own behind
 * the same names.  A tree the AES builds itself (an alert's) is native.
 */
#ifndef OBJACC_H
#define OBJACC_H

#include <aes.h>

static inline short ob_next(OBJECT *t, int i) { return t[i].ob_next; }
static inline short ob_head(OBJECT *t, int i) { return t[i].ob_head; }
static inline short ob_tail(OBJECT *t, int i) { return t[i].ob_tail; }
static inline unsigned ob_type(OBJECT *t, int i) { return t[i].ob_type & 0xFF; }
static inline unsigned ob_flags(OBJECT *t, int i) { return t[i].ob_flags; }
static inline unsigned ob_state(OBJECT *t, int i) { return t[i].ob_state; }
static inline void set_state(OBJECT *t, int i, unsigned s) { t[i].ob_state = (unsigned short)s; }

/* ob_spec, through OF_INDIRECT's pointer when it has one */
static inline OBSPEC ob_spec(OBJECT *t, int i)
{
    if (t[i].ob_flags & OF_INDIRECT)
        return *(OBSPEC *)t[i].ob_spec.indirect;
    return t[i].ob_spec;
}

static inline void ob_rect(OBJECT *t, int i, GRECT *r)
{
    r->g_x = t[i].ob_x, r->g_y = t[i].ob_y, r->g_w = t[i].ob_width, r->g_h = t[i].ob_height;
}

static inline void set_xy(OBJECT *t, int i, short x, short y)
{
    t[i].ob_x = x, t[i].ob_y = y;
}

/* The parent: the last sibling's ob_next is it. */
static inline short ob_parent(OBJECT *t, short obj)
{
    if (obj <= ROOT)
        return NIL;
    short i = obj;
    for (int guard = 0; guard < 10000; guard++) {
        short n = ob_next(t, i);
        if (n == NIL)
            return NIL;
        if (ob_tail(t, n) == i)
            return n;
        i = n;
    }
    return NIL;
}

/* The tree's last object's index (OF_LASTOB's), its size less one. */
static inline short ob_last(OBJECT *t)
{
    short n = 0;
    while (!(ob_flags(t, n) & OF_LASTOB) && n < 10000)
        n++;
    return n;
}

#endif
