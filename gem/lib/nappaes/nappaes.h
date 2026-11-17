/* OpenTOS -- NAPPAES.SLB: the widgets GEM's AES lacks (G6a, design.md D57,
 * D71).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -lnappaes (and -laes -lvdi).  A widget is an object of a tree
 * that NappAES has made one: ad_*_create(tree, obj, flags) -- the object's
 * place and size are its own (ob_x, ob_y, ob_width, ob_height), its
 * DISABLED and HIDETREE its enabled and visible -- or a resource's
 * stand-in marked by its type's high byte (NAE_KIND), made one by
 * nae_rsrc_fix(tree).  Drawn by objc_draw, as any object; its mouse and
 * keys through nae_form_do (a dialog under form_do's rules) or nae_evnt (a
 * window dialog's own loop calls it first, as edit_evnt).  Each kind
 * does what NAppGUI's osgui asks of its kind (D64).
 */
#ifndef NappAES_H
#define NappAES_H

#include <aes.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The kinds: an object's ob_type's high byte. */
#define NAE_PROGRESS     0x81            /* a progress bar */
#define NAE_SLIDER       0x82            /* a slider: its knob dragged, or a scale */
#define NAE_TABS         0x83            /* tabs, one chosen */
#define NAE_POPUP        0x84            /* a button that pops up a list, one chosen */
#define NAE_COMBO        0x85            /* an editable field with a list to pick from */
#define NAE_UPDOWN       0x86            /* a spin box's two arrows */
#define NAE_VIEW         0x87            /* drawn by the program, every event its */
#define NAE_LIST         0x88            /* a list of rows in columns */
#define NAE_TREE         0x89            /* a tree of rows, opened and closed */
#define NAE_BUTTON       0x8A            /* a push, check, radio or flat button (D84) */
#define NAE_KIND(t)      (((t) >> 8) & 0xFF)

/* Contents (osgui's ctrl_op_t). */
#define NAE_ADD          0
#define NAE_INSERT       1
#define NAE_SET          2
#define NAE_DELETE       3

/* Flags (create). */
#define NAE_VERTICAL     0x0001          /* slider, progress: up and down */
#define NAE_TICKS        0x0002          /* slider: marks along it */
#define NAE_UNDETERMINED 0x0004          /* progress: no position, a busy bar */
#define NAE_EDITABLE     0x0008          /* combo: its text typed into */
#define NAE_BORDER       0x0010          /* view, list, tree: a frame round it */
#define NAE_SCROLL       0x0020          /* view, list, tree: scroll bars */

/* Events (nae_on). */
#define NAE_ONSELECT     1               /* tabs, popup, combo, list, tree: index */
#define NAE_ONMOVED      2               /* slider: position; view: the mouse moved */
#define NAE_ONCHANGE     3               /* combo: its text changed (Return, or focus left) */
#define NAE_ONFILTER     4               /* combo: a key typed, text before it is taken */
#define NAE_ONCLICK      5               /* up-down: up 1, down -1; view: a click */
#define NAE_ONDRAW       6               /* view: x, y the content's 0,0 on the screen (scrolled), w, h the
                                          * area shown; vh its workstation, clipped to it */
#define NAE_ONDOWN       7               /* view: a button pressed */
#define NAE_ONUP         8               /* view: let go */
#define NAE_ONDRAG       9               /* view: moved with a button held */
#define NAE_ONWHEEL      10              /* view: the wheel, delta */
#define NAE_ONKEYDOWN    11              /* view: a key (GEM's code), its shift state */
#define NAE_ONFOCUS      12              /* view: the focus had (1) or lost (0) */
#define NAE_ONOPEN       13              /* tree: row index opened (delta 1) or closed (0) */

typedef struct {
    int     event;                      /* NAE_ON... */
    short   obj;                        /* the widget's object */
    int32_t index;                      /* the row, the tab, the item chosen; -1 none */
    float   position;                   /* slider: 0..1 */
    short   x, y, w, h;                 /* view: the mouse's, inside it; ONDRAW the content's place, the area shown */
    short   button, clicks, kstate;     /* view: the mouse button, clicks, shift keys */
    short   key;                        /* view: GEM's key code (scan << 8 | char) */
    short   delta;                      /* wheel: up < 0 < down; up-down: +1, -1 */
    short   vh;                         /* ONDRAW: the workstation to draw with, clipped */
    const char *text;                   /* combo: its text; ONFILTER: what it would be */
} NAE_EVENT;

/* What a listener says back: ONFILTER 0 the key taken, 1 left out. */
typedef int (*NAE_LISTENER)(OBJECT *tree, const NAE_EVENT *e, void *data);

/* ---- every kind ---- */
int   nae_rsrc_fix(OBJECT *tree);                      /* the stand-ins made widgets -> how many */
int   nae_on(OBJECT *tree, short obj, int event, NAE_LISTENER fn, void *data);
int   nae_tooltip(OBJECT *tree, short obj, const char *text);
int   nae_font(OBJECT *tree, short obj, short font_id, short points);
int   nae_enabled(OBJECT *tree, short obj, int enabled);     /* DISABLED, redrawn */
int   nae_visible(OBJECT *tree, short obj, int visible);     /* HIDETREE */
void  nae_destroy(OBJECT *tree, short obj);            /* the widget's state freed, a G_BOX again */
void  nae_redraw(OBJECT *tree, short obj);             /* objc_draw'n where the tree is */

/* ---- dialogs ---- */
short nae_form_do(OBJECT *tree, short start);          /* form_do, the widgets too */
int   nae_evnt(OBJECT *tree, EVNT *ev);                /* a window dialog's: 1 something taken */

/* ---- progress ---- */
int   nae_progress_create(OBJECT *tree, short obj, uint32_t flags);
void  nae_progress_position(OBJECT *tree, short obj, float position);   /* 0..1, < 0 undetermined */
short nae_progress_thickness(short size);              /* its height (width if vertical): 0 small .. 2 large */

/* ---- slider ---- */
int   nae_slider_create(OBJECT *tree, short obj, uint32_t flags);
void  nae_slider_position(OBJECT *tree, short obj, float position);     /* 0..1 */
float nae_slider_get_position(OBJECT *tree, short obj);
void  nae_slider_tickmarks(OBJECT *tree, short obj, uint32_t n, int left_top);
void  nae_slider_bounds(short length, short knob, short *w, short *h);

/* ---- tabs ---- */
int   nae_tabs_create(OBJECT *tree, short obj, uint32_t flags);
int   nae_tabs_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text);
void  nae_tabs_selected(OBJECT *tree, short obj, uint32_t index);
uint32_t nae_tabs_get_selected(OBJECT *tree, short obj);
void  nae_tabs_bounds(OBJECT *tree, short obj, short length, short *w, short *h);
int   nae_tabs_page(OBJECT *tree, short obj, uint32_t index, short page);  /* shown while chosen */
int   nae_tabs_rect(OBJECT *tree, short obj, uint32_t index, short *x, short *y, short *w, short *h);


/* ---- popup ---- */
int   nae_popup_create(OBJECT *tree, short obj, uint32_t flags);
int   nae_popup_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text);
void  nae_popup_list_height(OBJECT *tree, short obj, uint32_t rows);
void  nae_popup_selected(OBJECT *tree, short obj, uint32_t index);
uint32_t nae_popup_get_selected(OBJECT *tree, short obj);
void  nae_popup_bounds(OBJECT *tree, short obj, const char *text, short *w, short *h);

/* ---- combo ---- */
int   nae_combo_create(OBJECT *tree, short obj, uint32_t flags);
int   nae_combo_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text);
void  nae_combo_text(OBJECT *tree, short obj, const char *text);
const char *nae_combo_get_text(OBJECT *tree, short obj);
void  nae_combo_list_height(OBJECT *tree, short obj, uint32_t rows);
void  nae_combo_selected(OBJECT *tree, short obj, uint32_t index);
uint32_t nae_combo_get_selected(OBJECT *tree, short obj);
void  nae_combo_bounds(OBJECT *tree, short obj, short refwidth, short *w, short *h);

/* ---- up-down ---- */
int   nae_updown_create(OBJECT *tree, short obj, uint32_t flags);
void  nae_updown_bounds(short *w, short *h);

/* ---- view ---- */
int   nae_view_create(OBJECT *tree, short obj, uint32_t flags);
void  nae_view_scroll(OBJECT *tree, short obj, short x, short y);       /* the content's offset */
void  nae_view_scroll_get(OBJECT *tree, short obj, short *x, short *y);
void  nae_view_content_size(OBJECT *tree, short obj, short w, short h); /* what scrolls */
void  nae_view_need_display(OBJECT *tree, short obj);                  /* drawn again */

/* ---- list of columns ---- */
int   nae_list_create(OBJECT *tree, short obj, uint32_t flags);
int   nae_list_column(OBJECT *tree, short obj, int op, uint32_t index, const char *title, short width);
int   nae_list_row(OBJECT *tree, short obj, int op, uint32_t index, const char *const *cells);
void  nae_list_selected(OBJECT *tree, short obj, int32_t row);
int32_t nae_list_get_selected(OBJECT *tree, short obj);
short nae_list_header_height(void);                     /* its header, in pixels */

/* ---- tree ---- */
int   nae_tree_create(OBJECT *tree, short obj, uint32_t flags);
int32_t nae_tree_add(OBJECT *tree, short obj, int32_t parent, const char *text);   /* -> the row's id */
void  nae_tree_open(OBJECT *tree, short obj, int32_t id, int open);
void  nae_tree_selected(OBJECT *tree, short obj, int32_t id);
int32_t nae_tree_get_selected(OBJECT *tree, short obj);
int   nae_tree_row_rect(OBJECT *tree, short obj, int32_t id, short *x, short *y, short *w, short *h);

/* ---- button: NAppGUI's every button (buttons.c, D84) ---- */
/* the types, in nae_button_create's flags' low byte */
#define NAE_BTN_PUSH     0               /* the AES's G_BUTTON, in the theme's look */
#define NAE_BTN_CHECK    1               /* a check box: off, on */
#define NAE_BTN_CHECK3   2               /* a check box: off, on, mixed */
#define NAE_BTN_RADIO    3               /* a radio button: on when clicked */
#define NAE_BTN_FLAT     4               /* a toolbar's button: a ground when pressed or the mouse is over it */
#define NAE_BTN_FLATGLE  5               /* the same, staying down: off, on */
#define NAE_BTN_DEFAULT  0x100           /* a push button: the window's default one (a thicker frame) */
/* where a flat button's image lies by its label */
#define NAE_POS_NONE     0
#define NAE_POS_LEFT     1
#define NAE_POS_RIGHT    2
#define NAE_POS_TOP      3
#define NAE_POS_BOTTOM   4

int   nae_button_create(OBJECT *tree, short obj, uint32_t flags);
void  nae_button_text(OBJECT *tree, short obj, const char *text);       /* '&' marks the mnemonic: removed */
/* an image, premultiplied ARGB32 as cairo has it, copied; NULL none */
void  nae_button_image(OBJECT *tree, short obj, const uint32_t *argb, short w, short h, int stride_bytes, int position);
void  nae_button_image_pos(OBJECT *tree, short obj, int position);
void  nae_button_padding(OBJECT *tree, short obj, short hpad, short vpad);     /* -1: the default */
void  nae_button_state(OBJECT *tree, short obj, int state);              /* 0 off, 1 on, 2 mixed */
int   nae_button_get_state(OBJECT *tree, short obj);
void  nae_button_focus(OBJECT *tree, short obj, int focused);
void  nae_button_hover(OBJECT *tree, short obj, int hover);
void  nae_button_default(OBJECT *tree, short obj, int is_default);
int   nae_button_click(OBJECT *tree, short obj);                         /* as by hand: NAE_ONCLICK, index the state */
void  nae_button_bounds(int type, const char *text, short imgw, short imgh, int imgpos, short hpad, short vpad,
                        short *width, short *height);                     /* its natural size */

/* ---- a control's scroll bar (scrollbar.c, D84) ---- */
/* the parts of a bar of w by h: [0] the first arrow, [1] the track, [2] the knob, [3] the last arrow, each
 * as its start and length along the bar; pos is the knob's place, 0 to max - page */
void  nae_scrollbar_parts(short w, short h, int vertical, uint32_t pos, uint32_t max, uint32_t page, short parts[4][2]);
/* drawn at x, y, clipped to clip (x1, y1, x2, y2); pressed 1: the first arrow's, 2: the last's */
void  nae_scrollbar_draw(short x, short y, short w, short h, int vertical, uint32_t pos, uint32_t max, uint32_t page,
                         int pressed, const short *clip);

/* a field's frame, one pixel just inside x, y, w, h (scrollbar.c, D84): sunken in a 3D theme (the ink when focused),
 * the theme's line in a flat one (the accent when focused) */
void  nae_field_frame(short x, short y, short w, short h, int focused, int enabled, const short *clip);

/* a group box's frame, etched in a 3D theme (scrollbar.c, D84), and a separator line across x, y, w, h */
void  nae_group_frame(short x, short y, short w, short h, const short *clip);
void  nae_line_draw(short x, short y, short w, short h, int vertical, const short *clip);

/* ---- the text editor of edit boxes and text views (edit.c, D84) ---- */
#define NAE_ALIGN_LEFT    1
#define NAE_ALIGN_CENTER  2
#define NAE_ALIGN_RIGHT   3
#define NAE_FBOLD         1              /* a font style's bold */
#define NAE_CLIP_COPY     1
#define NAE_CLIP_CUT      2
#define NAE_CLIP_PASTE    3

/* what is the control's: where it is, its tree placed, a redraw, the rows or the scroll changed, a drag */
typedef struct nae_edit_host {
    void (*screen)(void *ctx, short *x, short *y);          /* the control's place on the screen */
    void (*place)(void *ctx);                               /* its tree placed there */
    void (*redraw)(void *ctx);
    void (*changed)(void *ctx);                             /* the rows or the scroll changed */
    void (*track)(int (*drag)(void *data, short x, short y), void *data);   /* the button held: drag(data, x, y) until it returns 0 */
} NaeEditHost;

typedef struct nae_edit_t NaeEdit;

/* tree: the control's two objects, 0 its box (placed by host->place), 1 the editor (made here) */
NaeEdit *nae_edit_create(OBJECT *tree, const int multi, const NaeEditHost *host, void *ctx);
void     nae_edit_destroy(NaeEdit **buf);
void     nae_edit_area(NaeEdit *buf, short x, short y, short width, short height);
void     nae_edit_font(NaeEdit *buf, const char *family, float size, uint32_t style);
/* colours as 0xAARRGGBB, an alpha of 0 the default */
void     nae_edit_colors(NaeEdit *buf, uint32_t text, uint32_t back);
uint32_t nae_edit_back_color(const NaeEdit *buf);
void     nae_edit_passmode(NaeEdit *buf, int passmode);
void     nae_edit_wrap(NaeEdit *buf, int wrap);
void     nae_edit_align(NaeEdit *buf, int align);
short    nae_edit_line_height(const NaeEdit *buf);
void     nae_edit_set_text(NaeEdit *buf, const char *text);
void     nae_edit_append(NaeEdit *buf, const char *text);
void     nae_edit_insert(NaeEdit *buf, const char *text, uint32_t *from, uint32_t *to);
void     nae_edit_replace(NaeEdit *buf, uint32_t from, uint32_t to, const char *text);
const char *nae_edit_text(const NaeEdit *buf);
uint32_t nae_edit_nchars(const NaeEdit *buf);
uint32_t nae_edit_char_pos(const NaeEdit *buf, uint32_t byte);
void     nae_edit_select(NaeEdit *buf, int32_t start, int32_t end);
void     nae_edit_selection(const NaeEdit *buf, uint32_t *start, uint32_t *end);
uint32_t nae_edit_caret(const NaeEdit *buf);
void     nae_edit_set_caret(NaeEdit *buf, uint32_t cpos);
uint32_t nae_edit_rows(const NaeEdit *buf);
uint32_t nae_edit_visible_rows(const NaeEdit *buf);
uint32_t nae_edit_first(const NaeEdit *buf);
void     nae_edit_set_first(NaeEdit *buf, uint32_t first);
int      nae_edit_scroll(NaeEdit *buf, int32_t rows);
void     nae_edit_show_caret(NaeEdit *buf);
/* a key: whether it was the editor's; *changed the text changed (ins_from, ins_to what a key put in) */
int      nae_edit_key(NaeEdit *buf, const EVNT *ev, int editable, int *changed, uint32_t *ins_from, uint32_t *ins_to);
int      nae_edit_clipboard(NaeEdit *buf, int clipboard, int editable, uint32_t *ins_from, uint32_t *ins_to);
void     nae_edit_press(NaeEdit *buf, const EVNT *ev);
void     nae_edit_draw(NaeEdit *buf, const GRECT *clip, int caret, int selection, int enabled);

/* ---- the choosers' lists ---- */
short nae_row_height(void);                            /* a list's row, in pixels */

#ifdef __cplusplus
}
#endif

#endif
