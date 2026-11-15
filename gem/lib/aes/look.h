/* OpenTOS -- the look: the appearance theme (lib/theme, D73) as GEM.PRG
 * and every program's AES draw it (G6c).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG chooses the theme (theme_get: THEMES\current, ~/.config/gembsd/THEME.INF,
 * OT_THEME; or its own /THEME:name) and names it in its shared memory,
 * the file and the accent; each program's AES reads the same file, so the
 * server's frames and menus and a program's dialogs cannot disagree.  The
 * theme's colours are put on the VDI's pens THEME_SLOT_BASE up (200-252)
 * of the process's palette; drawing names them with LOOK_PEN.  GEM's own
 * WHITE and BLACK in a program's objects are the theme's paper and ink
 * (look_pen) -- or, drawing the menu bar and its drop-downs, the menu's.
 */
#ifndef LOOK_H
#define LOOK_H

#include "theme.h"

#define LOOK_PEN(tok)   THEME_SLOT(tok)

/* what is being drawn, for GEM's WHITE and BLACK */
enum { LOOK_OBJECTS, LOOK_MENU_BAR, LOOK_MENU };

const struct theme *look(void);             /* the theme in force, read on first use */
void look_reload(void);                     /* read again: AP_THEME (G6c2) */
void look_pens(short vh);                   /* its colours on vh's process's pens */
short look_pen(short gem_pen);              /* GEM's WHITE paper, BLACK ink; others themselves */
int look_metric(int m);                     /* a theme_metric's pixels */
void look_context(int what);                /* LOOK_*: until set again */
int look_in(void);                          /* the context */

/* where the theme comes from: GEM.PRG's choice (gem/gem.c), or the one
 * GEM.PRG named in its shared memory (lib/aes/aes.c); NULL, "": theme_get's */
const char *look_source(char *accent, unsigned n);

#endif
