/* OpenTOS -- NAPPAES.SLB's inside: a widget's state, the look (G6a, design.md
 * D57, D71).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef NappAES_INT_H
#define NappAES_INT_H

#include <stddef.h>
#include <vdi.h>
#include "nappaes.h"

#define NIL             (-1)
#define LISTENERS       14
#define NAE_COLUMNS      8               /* a list's columns at most */
#define NAE_TREE_ROWS    256             /* a tree's rows shown at most */

struct tree_node {
    int32_t parent;                     /* -1: a root */
    int open;
    char *text;
};

struct widget {
    USERBLK ub;                         /* the object's ob_spec: ub_parm this */
    int kind;
    OBJECT *tree;
    short obj;
    uint32_t flags;
    struct {
        NAE_LISTENER fn;
        void *data;
    } on[LISTENERS];
    char *tooltip;
    short font, points;
    float position;                     /* progress (< 0 undetermined), slider */
    unsigned busy_step;                 /* progress, undetermined: where its block is */
    uint32_t ticks;                     /* slider */
    int ticks_lt;
    char **items;                       /* tabs, popup, combo */
    uint32_t nitems, selected;
    short *pages;                       /* tabs: each tab's page object, or NIL */
    uint32_t list_rows;                 /* popup, combo: rows the list shows (0: all) */
    char *text;                         /* combo: its text */
    size_t cap;
    int cursor, focused, changed;       /* combo: where typing goes; has the keys; since told */
    short content_w, content_h;         /* view, list, tree: what scrolls */
    short scroll_x, scroll_y;
    int32_t sel_row;                    /* list: the row chosen; tree: the node */
    char *col_title[NAE_COLUMNS];        /* list */
    short col_w[NAE_COLUMNS];
    uint32_t ncols, nrows;
    char **cells;                       /* rows x NAE_COLUMNS */
    struct tree_node *nodes;            /* tree */
    uint32_t nnodes, nshown;
    int32_t shown[NAE_TREE_ROWS];        /* the rows shown: each node's id, its depth */
    short shown_depth[NAE_TREE_ROWS];
    void *btn;                          /* button: its state (buttons.c) */
};

/* nappaes.c: the look */
int    nae_metric(int tm, int dflt);          /* a theme's size (theme.h's TM_), or the widget's own */
extern short nae_vh;                     /* NappAES's own workstation */
void   look_open(void);
void   text_font(const struct widget *w);
short  text_width(const struct widget *w, const char *s);
short  text_height(const struct widget *w);
void   bar(short x, short y, short w, short h, short pen);
void   edge3d(short x, short y, short w, short h, int pressed);
int    nae_tos(void);                           /* box-style 2: the OpenTOS theme's (tosbox.h) */
void   nae_tos_button(short x, short y, short w, short h, int pressed);         /* TOS 4's button, outlined */
void   nae_tos_arrow(short x, short y, short w, short h, int o, int enabled);   /* GEM's hollow arrow */
void   nae_tos_check(short x, short y, short d, int state, int enabled);
void   nae_tos_radio(short x, short y, short d, int on, int enabled);
void   nae_tos_sunken(short x, short y, short w, short h);                       /* a field's edge: #202020 */
void   nae_tos_raised(short x, short y, short w, short h);
void   nae_tos_progress(short x, short y, short w, short h, int from, int to, int vertical);
void   nae_tos_trough(short x, short y, short w, short h);
void   nae_tos_bar_box(short x, short y, short w, short h, int pressed, int arrow);
void   nae_tos_frame(short x, short y, short w, short h);                        /* one black pixel round */
void   nae_tos_group(short x, short y, short w, short h);                        /* a group's frame: #828282 */
void   nae_tos_highlight(short x, short y, short w, short h);                    /* a slider's part: green */
void   nae_tos_header(short x, short y, short w, short h);                       /* a list's column header */
void   nae_tos_slider(short x, short y, short w, short h, short c, int vertical, int enabled);
void   nae_tos_sign(short x, short y, short w, short h, int plus, int enabled);  /* a spin button's - or + */
void   nae_tos_popup(short x, short y, short w, short h, short aw, int enabled);  /* a combo box's frame */
int    nae_gtk(void);                           /* box-style 1: the gtk+ boxes (gtkbox.h) */
void   nae_gtk_round(short x, short y, short d, int pressed, int tok);
void   nae_gtk_boxf(short x, short y, short w, short h, int pressed, int tok);
void   nae_gtk_arrow(short x, short y, short w, short h, int o, int enabled);
void   nae_gtk_choice(short x, short y, short w, short h, int enabled);
void   nae_gtk_progress(short x, short y, short w, short h, int from, int to);
void   nae_gtk_thin(short x, short y, short w, short h, int pressed, int fill);
void   edge3d_on(short x, short y, short w, short h, int pressed, int tok);
void   nae_gtk_grippers(short x, short y, short w, short h);
void   text_at(const struct widget *w, short x, short y, const char *s, short pen);
void   triangle(short x, short y, short size, int down, short pen);
void   triangle_right(short x, short y, short size, short pen);
short  background(void);
int    tree_disabled(const struct widget *w);

/* nappaes.c: the state */
struct widget *widget_of(OBJECT *tree, short obj);
struct widget *widget_make(OBJECT *tree, short obj, int kind, uint32_t flags);
void   widget_fire(struct widget *w, int event, NAE_EVENT *e);
int    widget_items(struct widget *w, int op, uint32_t index, const char *text);

/* choose.c: popup, combo, up-down */
void   choose_draw(struct widget *w, short x, short y, short ww, short h);
int    choose_click(struct widget *w, short mx, short my, short clicks);
int    choose_key(struct widget *w, short key);
void   choose_blur(struct widget *w);   /* the focus gone elsewhere */
void   choose_free(struct widget *w);

/* buttons.c */
void   button_draw(struct widget *w, short x, short y, short ww, short h, const short *clip);
int    button_click_at(struct widget *w, short mx, short my);
int    button_key(struct widget *w, short key);
void   button_free(struct widget *w);

/* views.c: view, list, tree */
void   views_draw(struct widget *w, short x, short y, short ww, short h);
int    views_click(struct widget *w, short mx, short my, short clicks);
int    views_key(struct widget *w, short key, short kstate);
void   views_blur(struct widget *w);
void   views_free(struct widget *w);


/* ---- the theme (G6c, D73) ---- */
#include "look.h"

void nae_styled(short x, short y, short w, short h, unsigned type, unsigned flags, unsigned state, long spec);

/* flat (FlatLaf, Adwaita), or GEM's 3D (the gem and Classic themes), which
 * draw as G6a's widgets did, their edges the theme's lit and shaded */
int   nae_flat(void);
short nae_pen(int tok);                  /* the theme's colour (theme.h's TC_) */
short nae_pen_sel(void);                 /* a selection: BLUE, or the theme's */
short nae_pen_seltext(void);
short nae_pen_ink(void);                 /* text: BLACK, or the theme's ink */
short nae_pen_view(void);                /* a field's, a list's ground: WHITE, or the window's */
short nae_pen_dim(void);                 /* disabled text: LBLACK, or the theme's */
void  rbar(short x, short y, short w, short h, int r, short pen);  /* corners rounded by r */
void  rframe(short x, short y, short w, short h, int r, short line, short ground);

#endif
