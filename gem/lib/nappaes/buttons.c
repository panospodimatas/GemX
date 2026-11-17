/* OpenTOS -- NAPPAES.SLB: buttons (design.md D84).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * One kind, NAE_BUTTON, every button NAppGUI has: a push button (the AES's
 * own G_BUTTON, drawn in place by objc_draw, so its look is the theme's:
 * Classic's 3D, FlatLaf's flat), a check box (two or three states), a
 * radio button, and the toolbar's flat and toggle buttons, with a label
 * and an image beside it.  Their grounds, edges, ticks and discs are the
 * theme's tokens: in a 3D theme (the gem and Classic) a sunken box, a
 * lit and shaded edge; in a flat one (FlatLaf, Adwaita) a rounded box in
 * the accent.
 *
 * A press is followed as GEM's form_button does: pressed while the mouse
 * is over it, a click only if let go there; a click turns a check box's
 * state (a three-state one off, on, mixed), puts a radio button on, and
 * tells NAE_ONCLICK, whose index is the state.  Space clicks the one with
 * the focus.  An image is premultiplied ARGB32, as cairo has it; composed
 * over what is on the screen under it.
 */
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "nappaes_int.h"

#define CHECK_SIZE      13              /* a check box's box, a radio button's disc */
#define CHECK_SEP       5
#define IMAGE_SEP       4
#define PUSH_INSET      3               /* the frame GEM draws outside a G_BUTTON: 1 + EXIT + DEFAULT */

struct button {
    int type;                           /* NAE_BTN_ */
    int state;                          /* 0 off, 1 on, 2 mixed */
    int pressed, hover, focused, is_default;
    char *text;                         /* its label, without mnemonic marks */
    uint32_t *img;                      /* premultiplied ARGB32, tight rows; NULL none */
    short img_w, img_h;
    int img_pos;                        /* NAE_POS_ */
    short hpad, vpad;                   /* -1: the default */
    OBJECT tmp[2];                      /* a push button: the AES's G_IBOX and G_BUTTON, drawn in place */
};

static struct button *btn_of(struct widget *w)
{
    return w && w->kind == NAE_BUTTON ? (struct button *)w->btn : NULL;
}

/* a label less its mnemonic marks: '&' marks the next character, "&&" is one '&' */
static char *plain(const char *text)
{
    char *p = strdup(text ? text : "");
    if (!p)
        return NULL;
    const char *s = text ? text : "";
    char *d = p;
    while (*s) {
        if (*s == '&') {
            s++;
            if (!*s)
                break;
        }
        *d++ = *s++;
    }
    *d = 0;
    return p;
}

int nae_button_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_BUTTON, flags);
    if (!w)
        return -1;
    struct button *b = calloc(1, sizeof(*b));
    if (!b) {
        nae_destroy(tree, obj);
        return -1;
    }
    b->type = (int)(flags & 0xFF);
    b->is_default = (flags & NAE_BTN_DEFAULT) != 0 && b->type == NAE_BTN_PUSH;
    b->text = strdup("");
    b->hpad = b->vpad = -1;
    w->btn = b;
    return 0;
}

void button_free(struct widget *w)
{
    struct button *b = btn_of(w);
    if (!b)
        return;
    free(b->text);
    free(b->img);
    free(b);
    w->btn = NULL;
}

void nae_button_text(OBJECT *tree, short obj, const char *text)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (!b)
        return;
    char *p = plain(text);
    if (!p)
        return;
    free(b->text);
    b->text = p;
}

void nae_button_image(OBJECT *tree, short obj, const uint32_t *argb, short w, short h, int stride_bytes, int position)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (!b)
        return;
    free(b->img);
    b->img = NULL;
    b->img_w = b->img_h = 0;
    b->img_pos = position;
    if (!argb || w <= 0 || h <= 0)
        return;
    b->img = malloc((size_t)w * (size_t)h * 4);
    if (!b->img)
        return;
    for (int y = 0; y < h; y++)
        memcpy(b->img + (size_t)y * (size_t)w, (const char *)argb + (size_t)y * (size_t)stride_bytes, (size_t)w * 4);
    b->img_w = w;
    b->img_h = h;
}

void nae_button_image_pos(OBJECT *tree, short obj, int position)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (b)
        b->img_pos = position;
}

void nae_button_padding(OBJECT *tree, short obj, short hpad, short vpad)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (b) {
        b->hpad = hpad;
        b->vpad = vpad;
    }
}

void nae_button_state(OBJECT *tree, short obj, int state)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (!b)
        return;
    if (b->type == NAE_BTN_PUSH || b->type == NAE_BTN_FLAT)
        return;
    if (b->type != NAE_BTN_CHECK3)
        state = state == 0 ? 0 : 1;
    b->state = state;
}

int nae_button_get_state(OBJECT *tree, short obj)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (!b)
        return 0;
    return b->type == NAE_BTN_PUSH || b->type == NAE_BTN_FLAT ? 1 : b->state;
}

void nae_button_focus(OBJECT *tree, short obj, int focused)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (b)
        b->focused = focused != 0;
}

void nae_button_hover(OBJECT *tree, short obj, int hover)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (b)
        b->hover = hover != 0;
}

void nae_button_default(OBJECT *tree, short obj, int is_default)
{
    struct button *b = btn_of(widget_of(tree, obj));
    if (b)
        b->is_default = is_default != 0 && b->type == NAE_BTN_PUSH;
}

/* a click as by hand: its state turned as its kind's, NAE_ONCLICK told with the state */
int nae_button_click(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    struct button *b = btn_of(w);
    if (!b || tree_disabled(w))
        return 0;
    switch (b->type) {
    case NAE_BTN_CHECK:
    case NAE_BTN_FLATGLE:
        b->state = b->state == 0 ? 1 : 0;
        break;
    case NAE_BTN_CHECK3:
        b->state = b->state == 0 ? 1 : b->state == 1 ? 2 : 0;
        break;
    case NAE_BTN_RADIO:
        b->state = 1;
        break;
    default:
        break;
    }
    if (b->type != NAE_BTN_PUSH && b->type != NAE_BTN_FLAT)
        nae_redraw(tree, obj);
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = nae_button_get_state(tree, obj);
    widget_fire(w, NAE_ONCLICK, &e);
    return 1;
}

/* ---- sizes ---- */

/* a flat button's content: the image and the label together */
static void flat_content(short iw, short ih, short sep, int pos, short tw, short th, short *cw, short *ch)
{
    if (iw > 0 && tw > 0 && pos != NAE_POS_NONE) {
        if (pos == NAE_POS_LEFT || pos == NAE_POS_RIGHT) {
            *cw = (short)(iw + sep + tw);
            *ch = ih > th ? ih : th;
        } else {
            *cw = iw > tw ? iw : tw;
            *ch = (short)(ih + sep + th);
        }
    } else if (iw > 0) {
        *cw = iw;
        *ch = ih;
    } else {
        *cw = tw;
        *ch = th;
    }
}

void nae_button_bounds(int type, const char *text, short imgw, short imgh, int imgpos, short hpad, short vpad,
                       short *width, short *height)
{
    look_open();
    char *p = plain(text);
    short tw = p && *p ? text_width(NULL, p) : 0, th = tw ? text_height(NULL) : 0;
    short lh = text_height(NULL);
    free(p);
    if (type == NAE_BTN_PUSH) {
        short ow = text_width(NULL, "O");
        short w = tw, h;
        if (imgw > 0)
            w = (short)(w + (tw > 0 ? imgw + IMAGE_SEP : imgw));
        w = (short)(w + (hpad < 0 ? 3 * ow : (hpad < ow ? ow : hpad)));
        if (!th)
            th = lh;
        h = imgh > th ? imgh : th;
        h = (short)(h + (vpad < 0 ? 4 : vpad));
        *width = (short)(w + 2 * PUSH_INSET);
        *height = (short)(h + 2 * PUSH_INSET);
    } else if (type == NAE_BTN_CHECK || type == NAE_BTN_CHECK3 || type == NAE_BTN_RADIO) {
        *width = (short)(CHECK_SIZE + (tw > 0 ? CHECK_SEP + tw + 2 : 0));
        *height = (short)((lh > CHECK_SIZE ? lh : CHECK_SIZE) + 2);
    } else {
        short cw = 0, ch = 0;
        if (imgpos == NAE_POS_NONE)
            tw = th = 0;                /* a label is drawn with an image position only */
        flat_content(imgw, imgh, imgw > 0 ? IMAGE_SEP : 0, imgpos, tw, th, &cw, &ch);
        *width = (short)(cw + (hpad < 0 ? (imgw * 1 + 1) / 2 : hpad));
        *height = (short)(ch + (vpad < 0 ? (imgh * 1 + 1) / 2 : vpad));
    }
}

/* ---- drawing ---- */

/* the image at x, y, composed over the pixels under it (read back from the screen), clipped */
static void draw_image(const struct button *b, short x, short y, int enabled, const short *clip)
{
    short w = b->img_w, h = b->img_h;
    short x0 = x > clip[0] ? x : clip[0], y0 = y > clip[1] ? y : clip[1];
    short x1 = (short)(x + w - 1 < clip[2] ? x + w - 1 : clip[2]), y1 = (short)(y + h - 1 < clip[3] ? y + h - 1 : clip[3]);
    if (w <= 0 || h <= 0 || x0 > x1 || y0 > y1)
        return;
    short cw = (short)(x1 - x0 + 1), ch = (short)(y1 - y0 + 1);
    /* a row of the memory form is fd_wdwidth's 16 pixels a word, not cw:
     * the VDI copies whole rows of that length */
    size_t stride = (size_t)((cw + 15) / 16) * 16;
    uint32_t *px = malloc(stride * (size_t)ch * 4);
    if (!px)
        return;
    MFDB mem = { px, cw, ch, (short)((cw + 15) / 16), 0, 32, 0, 0, 0 }, scr = { 0 };
    short pxy[8] = { x0, y0, x1, y1, 0, 0, (short)(cw - 1), (short)(ch - 1) };
    graf_mouse(M_OFF, NULL);
    vro_cpyfm(nae_vh, S_ONLY, pxy, &scr, &mem);
    unsigned fade = enabled ? 255 : 90;
    for (short j = 0; j < ch; j++)
        for (short i = 0; i < cw; i++) {
            uint32_t s = b->img[(size_t)(y0 - y + j) * (size_t)w + (size_t)(x0 - x + i)];
            unsigned a = (s >> 24) * fade / 255;
            if (!a)
                continue;
            uint32_t d = px[(size_t)j * stride + (size_t)i];
            unsigned sr = (s >> 16 & 0xFF) * fade / 255, sg = (s >> 8 & 0xFF) * fade / 255, sb = (s & 0xFF) * fade / 255;
            unsigned r = sr + (d >> 16 & 0xFF) * (255 - a) / 255, g = sg + (d >> 8 & 0xFF) * (255 - a) / 255,
                     bl = sb + (d & 0xFF) * (255 - a) / 255;
            px[(size_t)j * stride + (size_t)i] = (r > 255 ? 255u : r) << 16 | (g > 255 ? 255u : g) << 8 | (bl > 255 ? 255u : bl);
        }
    short back[8] = { 0, 0, (short)(cw - 1), (short)(ch - 1), x0, y0, x1, y1 };
    vro_cpyfm(nae_vh, S_ONLY, back, &mem, &scr);
    graf_mouse(M_ON, NULL);
    free(px);
}

/* a disc of diameter d at x, y, row by row */
static void disc(short x, short y, short d, short pen)
{
    int r2 = d * d;                                 /* (2r)^2 */
    for (short i = 0; i < d; i++) {
        int dy = 2 * i + 1 - d;                     /* the row's middle from the centre, in half pixels */
        int hw2 = r2 - dy * dy;                     /* (2 * half width)^2 */
        short hw = 0;
        while ((hw + 1) * (hw + 1) <= hw2)
            hw++;                                   /* 2 * half width, to the pixel */
        short x0 = (short)((d - hw + 1) / 2), x1 = (short)((d + hw + 1) / 2);
        bar((short)(x + x0), (short)(y + i), (short)(x1 - x0), 1, pen);
    }
}

/* a line two pixels thick (a tick's strokes) */
static void thick_line(short x0, short y0, short x1, short y1, short pen)
{
    short dx = (short)(x1 - x0), dy = (short)(y1 - y0);
    short n = (short)((dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy));
    for (short k = 0; k <= n; k++) {
        short px = (short)(x0 + (n ? (dx * k + (dx >= 0 ? n / 2 : -n / 2)) / n : 0));
        short py = (short)(y0 + (n ? (dy * k + (dy >= 0 ? n / 2 : -n / 2)) / n : 0));
        bar(px, py, 2, 2, pen);
    }
}

static void focus_frame(short x, short y, short w, short h, short pen)
{
    bar(x, y, w, 1, pen);
    bar(x, (short)(y + h - 1), w, 1, pen);
    bar(x, y, 1, h, pen);
    bar((short)(x + w - 1), y, 1, h, pen);
}

static void draw_push(struct widget *w, struct button *b, short x, short y, short ww, short h, const short *clip)
{
    int enabled = !tree_disabled(w);
    OBJECT *t = b->tmp;
    memset(t, 0, sizeof(b->tmp));
    t[0].ob_next = NIL;
    t[0].ob_head = t[0].ob_tail = 1;
    t[0].ob_type = G_IBOX;
    t[0].ob_x = x;
    t[0].ob_y = y;
    t[0].ob_width = ww;
    t[0].ob_height = h;
    t[1].ob_next = 0;
    t[1].ob_head = t[1].ob_tail = NIL;
    t[1].ob_type = G_BUTTON;
    t[1].ob_flags = (unsigned short)(OF_SELECTABLE | OF_EXIT | OF_LASTOB | (b->is_default ? OF_DEFAULT : 0));
    t[1].ob_state = (unsigned short)((b->pressed ? OS_SELECTED : 0) | (enabled ? 0 : OS_DISABLED));
    t[1].ob_spec.free_string = b->img ? "" : b->text;
    t[1].ob_x = PUSH_INSET;
    t[1].ob_y = PUSH_INSET;
    t[1].ob_width = (short)(ww - 2 * PUSH_INSET);
    t[1].ob_height = (short)(h - 2 * PUSH_INSET);
    objc_draw(t, 0, MAX_DEPTH, clip[0], clip[1], (short)(clip[2] - clip[0] + 1), (short)(clip[3] - clip[1] + 1));
    short bx = (short)(x + PUSH_INSET), by = (short)(y + PUSH_INSET), bw = t[1].ob_width, bh = t[1].ob_height;
    if (b->img) {                                   /* the image, the label beside it, centred */
        short tw = *b->text ? text_width(w, b->text) : 0, cw = (short)(tw > 0 ? b->img_w + IMAGE_SEP + tw : b->img_w);
        short x0 = (short)(bx + (bw - cw) / 2);
        draw_image(b, x0, (short)(by + (bh - b->img_h) / 2), enabled, clip);
        if (tw > 0)
            text_at(w, (short)(x0 + b->img_w + IMAGE_SEP), (short)(by + (bh - text_height(w)) / 2), b->text,
                    enabled ? nae_pen_ink() : nae_pen_dim());
    }
    if (b->focused && enabled && bw > 6 && bh > 6)
        focus_frame((short)(bx + 2), (short)(by + 2), (short)(bw - 4), (short)(bh - 4), nae_pen_ink());
}

static void draw_check(struct widget *w, struct button *b, short x, short y, short ww, short h)
{
    int enabled = !tree_disabled(w), radio = b->type == NAE_BTN_RADIO, on = b->state != 0;
    short ink = enabled ? nae_pen_ink() : nae_pen_dim();
    short bx = x, by = (short)(y + (h - CHECK_SIZE) / 2);
    short ground = b->pressed && enabled ? background() : nae_pen_view();
    if (1) {                                        /* the AES's mark (MagiC's check and radio style), D93 */
        unsigned st = (b->state ? OS_SELECTED : 0) | (b->state == 2 ? OS_CROSSED : 0) | (enabled ? 0 : OS_DISABLED);
        nae_styled(bx, by, CHECK_SIZE, CHECK_SIZE, G_BUTTON, radio ? OF_RBUTTON : 0, st | OS_WHITEBAK | (0xFFu << 8),
                   (long)"");
        (void)ground;
    } else if (nae_flat()) {
        short line = LOOK_PEN(TC_SCROLL_LINE), accent = LOOK_PEN(TC_ACCENT), tick = LOOK_PEN(TC_SELECTED_TEXT);
        if (!enabled)
            line = accent = nae_pen_dim();
        if (radio) {
            disc(bx, by, CHECK_SIZE, on ? accent : line);
            disc((short)(bx + 1), (short)(by + 1), (short)(CHECK_SIZE - 2), on ? accent : ground);
            if (on)
                disc((short)(bx + 4), (short)(by + 4), (short)(CHECK_SIZE - 8), tick);
        } else {
            rframe(bx, by, CHECK_SIZE, CHECK_SIZE, 3, on ? accent : line, on ? accent : ground);
            if (b->state == 1) {
                thick_line((short)(bx + 3), (short)(by + 6), (short)(bx + 5), (short)(by + 8), tick);
                thick_line((short)(bx + 5), (short)(by + 8), (short)(bx + 9), (short)(by + 3), tick);
            } else if (b->state == 2) {
                bar((short)(bx + 3), (short)(by + CHECK_SIZE / 2 - 1), (short)(CHECK_SIZE - 6), 2, tick);
            }
        }
    } else if (nae_tos()) {                         /* TOS4: TOS-X4's check box (an X) and radio */
        if (radio)
            nae_tos_radio(bx, by, CHECK_SIZE, on, enabled);
        else
            nae_tos_check(bx, by, CHECK_SIZE, b->state, enabled);
    } else {                                        /* GEM's 3D: a sunken box, its edges the theme's lit and shaded */
        if (radio && nae_gtk()) {                   /* FLTK's gtk+ round box */
            nae_gtk_round(bx, by, CHECK_SIZE, 1, TC_WINDOW);
            if (on)
                disc((short)(bx + 4), (short)(by + 4), (short)(CHECK_SIZE - 8), ink);
        } else if (radio) {
            disc(bx, by, CHECK_SIZE, LOOK_PEN(TC_DARK));
            disc((short)(bx + 1), (short)(by + 1), (short)(CHECK_SIZE - 2), ground);
            if (on)
                disc((short)(bx + 4), (short)(by + 4), (short)(CHECK_SIZE - 8), ink);
        } else {
            bar(bx, by, CHECK_SIZE, CHECK_SIZE, ground);
            edge3d_on(bx, by, CHECK_SIZE, CHECK_SIZE, 1, TC_WINDOW);
            if (b->state == 1) {
                thick_line((short)(bx + 3), (short)(by + 6), (short)(bx + 5), (short)(by + 8), ink);
                thick_line((short)(bx + 5), (short)(by + 8), (short)(bx + 9), (short)(by + 3), ink);
            } else if (b->state == 2) {
                bar((short)(bx + 3), (short)(by + CHECK_SIZE / 2 - 1), (short)(CHECK_SIZE - 6), 2, ink);
            }
        }
    }
    if (*b->text) {
        short tx = (short)(x + CHECK_SIZE + CHECK_SEP), ty = (short)(y + (h - text_height(w)) / 2);
        text_at(w, tx, ty, b->text, ink);
        if (b->focused && enabled)
            focus_frame((short)(tx - 2), ty, (short)(text_width(w, b->text) + 4), text_height(w), ink);
    }
    (void)ww;
}

static void draw_flat(struct widget *w, struct button *b, short x, short y, short ww, short h, const short *clip)
{
    int enabled = !tree_disabled(w);
    int down = b->pressed || (b->type == NAE_BTN_FLATGLE && b->state == 1);
    int with_text = *b->text && b->img_pos != NAE_POS_NONE;
    if (down || (b->hover && enabled)) {
        if (nae_flat()) {
            rbar(x, y, ww, h, 3, down ? LOOK_PEN(TC_SCROLL_THUMB) : LOOK_PEN(TC_SCROLL_TROUGH));
        } else {
            bar(x, y, ww, h, background());
            edge3d(x, y, ww, h, down);
        }
    }
    short tw = with_text ? text_width(w, b->text) : 0, th = with_text ? text_height(w) : 0;
    short cw = 0, ch = 0;
    flat_content(b->img_w, b->img_h, b->img ? IMAGE_SEP : 0, b->img_pos, tw, th, &cw, &ch);
    short ox = (short)((ww - cw) / 2), oy = (short)((h - ch) / 2), ix = ox, iy = oy, tx = ox, ty = oy;
    switch (b->img_pos) {
    case NAE_POS_LEFT:
        iy = (short)(oy + (ch - b->img_h) / 2), tx = (short)(ox + b->img_w + IMAGE_SEP), ty = (short)(oy + (ch - th) / 2);
        break;
    case NAE_POS_RIGHT:
        ix = (short)(ox + tw + IMAGE_SEP), iy = (short)(oy + (ch - b->img_h) / 2), ty = (short)(oy + (ch - th) / 2);
        break;
    case NAE_POS_TOP:
        ix = (short)(ox + (cw - b->img_w) / 2), tx = (short)(ox + (cw - tw) / 2), ty = (short)(oy + b->img_h + IMAGE_SEP);
        break;
    case NAE_POS_BOTTOM:
        ix = (short)(ox + (cw - b->img_w) / 2), iy = (short)(oy + th + IMAGE_SEP), tx = (short)(ox + (cw - tw) / 2);
        break;
    default:
        ix = (short)(ox + (cw - b->img_w) / 2), iy = (short)(oy + (ch - b->img_h) / 2);
        break;
    }
    if (b->img)
        draw_image(b, (short)(x + ix), (short)(y + iy), enabled, clip);
    if (with_text && tw > 0)
        text_at(w, (short)(x + tx), (short)(y + ty), b->text, enabled ? nae_pen_ink() : nae_pen_dim());
    if (b->focused && enabled && ww > 6 && h > 6)
        focus_frame((short)(x + 2), (short)(y + 2), (short)(ww - 4), (short)(h - 4), nae_pen_ink());
}

void button_draw(struct widget *w, short x, short y, short ww, short h, const short *clip)
{
    struct button *b = btn_of(w);
    if (!b) {
        bar(x, y, ww, h, background());
        return;
    }
    if (b->type == NAE_BTN_PUSH)
        draw_push(w, b, x, y, ww, h, clip);
    else if (b->type == NAE_BTN_CHECK || b->type == NAE_BTN_CHECK3 || b->type == NAE_BTN_RADIO)
        draw_check(w, b, x, y, ww, h);
    else
        draw_flat(w, b, x, y, ww, h, clip);
}

/* ---- the mouse and the keys ---- */

/* a press on the button: followed while held, pressed while the mouse is over it, a click if let go there */
int button_click_at(struct widget *w, short mx, short my)
{
    struct button *b = btn_of(w);
    if (!b)
        return 0;
    short x, y;
    objc_offset(w->tree, w->obj, &x, &y);
    short ww = w->tree[w->obj].ob_width, h = w->tree[w->obj].ob_height;
    short bx = mx, by = my, button = 1, ks;
    int inside = 1;
    b->pressed = 1;
    nae_redraw(w->tree, w->obj);
    while (button & 1) {
        int now = bx >= x && by >= y && bx < x + ww && by < y + h;
        if (now != inside) {
            inside = now;
            b->pressed = now;
            nae_redraw(w->tree, w->obj);
        }
        evnt_timer(10);
        graf_mkstate(&bx, &by, &button, &ks);
    }
    inside = b->pressed;
    b->pressed = 0;
    nae_redraw(w->tree, w->obj);
    if (inside)
        nae_button_click(w->tree, w->obj);
    return 1;
}

int button_key(struct widget *w, short key)
{
    if (!btn_of(w))
        return 0;
    if ((key & 0xFF) == ' ' || ((key >> 8) & 0xFF) == 0x39) {
        nae_button_click(w->tree, w->obj);
        return 1;
    }
    return 0;
}
