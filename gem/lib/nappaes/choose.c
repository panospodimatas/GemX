/* GemX -- NAPPAES.SLB's choosers: popup, combo box, up-down (G6a2,
 * design.md D57, D71).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A popup is a button showing its chosen item, which a click opens into
 * a list below it; a combo box an editable field with an arrow that opens
 * the same list; an up-down two arrows, one over the other, a click on
 * either told (and told again while it is held).  The list is NappAES's own,
 * drawn under the widget, the screen kept and given back (form_dial), its
 * rows nae_row_height() tall: a click chooses, Up and Down move, Return
 * chooses, Escape or a click elsewhere leaves it.
 */
#include <stdlib.h>
#include <string.h>
#include <osbind.h>                     /* C9b6a: the bare-metal edition's <addos.h> */
#include "nappaes_int.h"

#define ARROW_W     nae_metric(TM_ARROW_W, 18)      /* a combo's arrow; an up-down's width */
#define REPEAT_MS   100                 /* an up-down held: told again, so often */
#define FIRST_MS    400                 /* ... after this long */

short nae_row_height(void)
{
    return (short)(text_height(NULL) + 4);
}

/* ---- the list ---- */

static void list_draw(struct widget *w, short x, short y, short ww, uint32_t first, uint32_t rows, int32_t hi)
{
    short ih = nae_row_height();
    if (nae_flat()) {                        /* a menu's colours, its selection the theme's */
        bar(x, y, ww, (short)(rows * ih + 2), nae_pen(TC_MENU_FRAME));
        bar((short)(x + 1), (short)(y + 1), (short)(ww - 2), (short)(rows * ih), nae_pen(TC_MENU));
        for (uint32_t r = 0; r < rows && first + r < w->nitems; r++) {
            short ry = (short)(y + 1 + r * ih);
            int sel = (int32_t)(first + r) == hi;
            if (sel)
                bar((short)(x + 1), ry, (short)(ww - 2), ih, nae_pen(TC_SELECTION));
            text_at(w, (short)(x + 6), (short)(ry + 2), w->items[first + r],
                    nae_pen(sel ? TC_SELECTION_TEXT : TC_MENU_TEXT));
        }
        return;
    }
    bar(x, y, ww, (short)(rows * ih + 2), WHITE);
    bar(x, y, ww, 1, BLACK);
    bar(x, (short)(y + rows * ih + 1), ww, 1, BLACK);
    bar(x, y, 1, (short)(rows * ih + 2), BLACK);
    bar((short)(x + ww - 1), y, 1, (short)(rows * ih + 2), BLACK);
    for (uint32_t r = 0; r < rows && first + r < w->nitems; r++) {
        short ry = (short)(y + 1 + r * ih);
        int sel = (int32_t)(first + r) == hi;
        if (sel)
            bar((short)(x + 1), ry, (short)(ww - 2), ih, nae_pen_sel());     /* TOS4: TOS-X4's #101010 */
        text_at(w, (short)(x + 6), (short)(ry + 2), w->items[first + r], sel ? nae_pen_seltext() : BLACK);
    }
}

/* The list under (x, y): the item chosen, or -1 if none was. */
static int32_t drop_list(struct widget *w, short x, short y, short ww)
{
    if (!w->nitems)
        return -1;
    uint32_t rows = w->list_rows && w->list_rows < w->nitems ? w->list_rows : w->nitems, first = 0;
    short ih = nae_row_height(), lh = (short)(rows * ih + 2);
    int32_t hi = (int32_t)(w->selected < w->nitems ? w->selected : 0);
    if ((uint32_t)hi >= rows)
        first = (uint32_t)hi - rows + 1;
    /* the click that opened it let go first: else its button, still down,
     * is the list's first click (the dialog's answer can come before the
     * release has -- a remote viewer's, under load) */
    for (short mx, my, mb = 1, ks, k = 0; (mb & 1) && k < 100; k++) {
        graf_mkstate(&mx, &my, &mb, &ks);
        if (mb & 1)
            evnt_timer(20);
    }
    wind_update(BEG_MCTRL);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, ww, lh);
    graf_mouse(M_OFF, NULL);
    short clip[4] = { x, y, (short)(x + ww - 1), (short)(y + lh - 1) };
    vs_clip(nae_vh, 1, clip);
    list_draw(w, x, y, ww, first, rows, hi);
    vs_clip(nae_vh, 0, clip);
    graf_mouse(M_ON, NULL);
    int32_t chosen = -1;
    for (int done = 0; !done;) {
        short mx, my, mb, ks, key, clicks, msg[8];
        short which = evnt_multi(MU_BUTTON | MU_KEYBD, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 0, &mx, &my, &mb,
                                 &ks, &key, &clicks);
        int32_t was = hi;
        if (which & MU_KEYBD) {
            int c = key & 0xFF, scan = (key >> 8) & 0xFF;
            if (scan == 0x50 && hi + 1 < (int32_t)w->nitems)
                hi++;
            else if (scan == 0x48 && hi > 0)
                hi--;
            else if (c == '\r' || scan == 0x72)
                chosen = hi, done = 1;
            else if (c == 27)
                done = 1;
        }
        if (which & MU_BUTTON) {
            if (mx >= x && mx < x + ww && my > y && my < y + lh - 1)
                chosen = (int32_t)(first + (uint32_t)((my - y - 1) / ih));
            if (chosen >= (int32_t)w->nitems)
                chosen = -1;
            done = 1;
        }
        if (!done && hi != was) {
            if ((uint32_t)hi < first)
                first = (uint32_t)hi;
            else if ((uint32_t)hi >= first + rows)
                first = (uint32_t)hi - rows + 1;
            graf_mouse(M_OFF, NULL);
            vs_clip(nae_vh, 1, clip);
            list_draw(w, x, y, ww, first, rows, hi);
            vs_clip(nae_vh, 0, clip);
            graf_mouse(M_ON, NULL);
        }
    }
    /* the button let go before the dialog has the mouse again */
    for (short mx, my, mb = 1, ks; mb & 1;) {
        graf_mkstate(&mx, &my, &mb, &ks);
        if (mb & 1)
            evnt_timer(20);
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, ww, lh);
    wind_update(END_MCTRL);
    return chosen;
}

/* ---- popup ---- */

int nae_popup_create(OBJECT *tree, short obj, uint32_t flags)
{
    return widget_make(tree, obj, NAE_POPUP, flags) ? 0 : -1;
}

int nae_popup_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_POPUP)
        return -1;
    return widget_items(w, op, index, text);
}

void nae_popup_list_height(OBJECT *tree, short obj, uint32_t rows)
{
    struct widget *w = widget_of(tree, obj);
    if (w && (w->kind == NAE_POPUP || w->kind == NAE_COMBO))
        w->list_rows = rows;
}

void nae_popup_selected(OBJECT *tree, short obj, uint32_t index)
{
    struct widget *w = widget_of(tree, obj);
    if (w && w->kind == NAE_POPUP && index < w->nitems)
        w->selected = index;
}

uint32_t nae_popup_get_selected(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_POPUP ? w->selected : 0;
}

void nae_popup_bounds(OBJECT *tree, short obj, const char *text, short *ww, short *h)
{
    struct widget *w = widget_of(tree, obj);
    short widest = text ? text_width(w, text) : 0;
    for (uint32_t i = 0; w && i < w->nitems; i++) {
        short tw = text_width(w, w->items[i]);
        if (tw > widest)
            widest = tw;
    }
    *ww = (short)(widest + 12 + ARROW_W);
    *h = (short)(text_height(w) + 8);
}

/* ---- combo ---- */

int nae_combo_create(OBJECT *tree, short obj, uint32_t flags)
{
    struct widget *w = widget_make(tree, obj, NAE_COMBO, flags);
    if (!w)
        return -1;
    w->cap = 64;
    w->text = calloc(1, w->cap);
    w->selected = (uint32_t)-1;
    return w->text ? 0 : -1;
}

int nae_combo_elem(OBJECT *tree, short obj, int op, uint32_t index, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (!w || w->kind != NAE_COMBO)
        return -1;
    return widget_items(w, op, index, text);
}

static int combo_set(struct widget *w, const char *text)
{
    size_t n = strlen(text);
    if (n + 1 > w->cap) {
        char *t = realloc(w->text, n + 1);
        if (!t)
            return -1;
        w->text = t;
        w->cap = n + 1;
    }
    memcpy(w->text, text, n + 1);
    w->cursor = (int)n;
    return 0;
}

void nae_combo_text(OBJECT *tree, short obj, const char *text)
{
    struct widget *w = widget_of(tree, obj);
    if (w && w->kind == NAE_COMBO)
        combo_set(w, text ? text : "");
}

const char *nae_combo_get_text(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_COMBO ? w->text : "";
}

void nae_combo_list_height(OBJECT *tree, short obj, uint32_t rows)
{
    nae_popup_list_height(tree, obj, rows);
}

void nae_combo_selected(OBJECT *tree, short obj, uint32_t index)
{
    struct widget *w = widget_of(tree, obj);
    if (w && w->kind == NAE_COMBO && index < w->nitems) {
        w->selected = index;
        combo_set(w, w->items[index]);
    }
}

uint32_t nae_combo_get_selected(OBJECT *tree, short obj)
{
    struct widget *w = widget_of(tree, obj);
    return w && w->kind == NAE_COMBO ? w->selected : (uint32_t)-1;
}

void nae_combo_bounds(OBJECT *tree, short obj, short refwidth, short *ww, short *h)
{
    struct widget *w = widget_of(tree, obj);
    *ww = refwidth > 0 ? refwidth : (short)(text_width(w, "MMMMMMMMMM") + ARROW_W);
    *h = (short)(text_height(w) + 8);
}

/* ---- up-down ---- */

int nae_updown_create(OBJECT *tree, short obj, uint32_t flags)
{
    return widget_make(tree, obj, NAE_UPDOWN, flags) ? 0 : -1;
}

void nae_updown_bounds(short *ww, short *h)
{
    *ww = ARROW_W;
    *h = (short)(2 * nae_row_height());
}

/* ---- drawing ---- */

/* flat: rounded fields framed in the theme's button lines */
static void choose_flat(struct widget *w, short x, short y, short ww, short h)
{
    short pen = tree_disabled(w) ? nae_pen_dim() : nae_pen_ink(), th = text_height(w);
    short line = nae_pen(TC_BUTTON_FRAME), r = 3;
    bar(x, y, ww, h, nae_pen(TC_PAPER));
    switch (w->kind) {
    case NAE_POPUP:
        rframe(x, y, ww, h, r, line, nae_pen(TC_BUTTON));
        if (w->selected < w->nitems)
            text_at(w, (short)(x + 6), (short)(y + (h - th) / 2), w->items[w->selected], pen);
        triangle((short)(x + ww - ARROW_W / 2 - 1), (short)(y + h / 2), 8, 1, pen);
        break;
    case NAE_COMBO: {
        short fw = (short)(ww - ARROW_W);
        rframe(x, y, ww, h, r, w->focused ? nae_pen(TC_ACCENT) : line, nae_pen_view());
        text_at(w, (short)(x + 4), (short)(y + (h - th) / 2), w->text, pen);
        if (w->focused) {                   /* the cursor */
            char save = w->text[w->cursor];
            w->text[w->cursor] = 0;
            short cx = (short)(x + 4 + text_width(w, w->text));
            w->text[w->cursor] = save;
            bar(cx, (short)(y + 3), 1, (short)(h - 6), nae_pen_ink());
        }
        triangle((short)(x + fw + ARROW_W / 2), (short)(y + h / 2), 8, 1, pen);
        break;
    }
    case NAE_UPDOWN: {
        short hh = (short)(h / 2);
        rframe(x, y, ww, h, r, line, nae_pen(TC_BUTTON));
        bar((short)(x + 1), (short)(y + hh), (short)(ww - 2), 1, line);
        triangle((short)(x + ww / 2), (short)(y + hh / 2), 8, 0, pen);
        triangle((short)(x + ww / 2), (short)(y + hh + (h - hh) / 2), 8, 1, pen);
        break;
    }
    default:
        break;
    }
}

void choose_draw(struct widget *w, short x, short y, short ww, short h)
{
    if (nae_flat()) {
        choose_flat(w, x, y, ww, h);
        return;
    }
    short bg = background(), pen = tree_disabled(w) ? LBLACK : BLACK;
    short th = text_height(w);
    unsigned off = tree_disabled(w) ? OS_DISABLED : 0;
    switch (w->kind) {
    case NAE_POPUP:
        {                                   /* the AES's popup button (GEM's: SHADOWED, TOUCHEXIT), its item NappAES's */
            static TEDINFO te;
            te.te_ptext = "", te.te_ptmplt = "", te.te_pvalid = "", te.te_font = IBM, te.te_just = TE_LEFT;
            te.te_color = 0x1180, te.te_thickness = 0, te.te_txtlen = 1, te.te_tmplen = 1;
            nae_styled(x, y, ww, h, G_BOXTEXT, OF_TOUCHEXIT | OF_FL3DACT, OS_SHADOWED | off, (long)&te);
            if (w->selected < w->nitems)
                text_at(w, (short)(x + 5), (short)(y + (h - th) / 2), w->items[w->selected], pen);
            break;
        }
        if (nae_tos()) {                    /* TOS 4's button, GEM's arrow at its right */
            nae_tos_button(x, y, ww, h, 0);
            if (w->selected < w->nitems)
                text_at(w, (short)(x + 6), (short)(y + (h - th) / 2), w->items[w->selected], pen);
            nae_tos_arrow((short)(x + ww - ARROW_W), y, ARROW_W, h, 1, !tree_disabled(w));
            break;
        }
        if (nae_gtk()) {                    /* Fl_Choice, gtk+: a raised box, a divider, the two small arrows */
            nae_gtk_boxf(x, y, ww, h, 0, TC_BUTTON);
            nae_gtk_choice(x, y, ww, h, !tree_disabled(w));
            if (w->selected < w->nitems)
                text_at(w, (short)(x + 5), (short)(y + (h - th) / 2), w->items[w->selected], pen);
            break;
        }
        bar(x, y, ww, h, bg);
        edge3d(x, y, ww, h, 0);
        if (w->selected < w->nitems)
            text_at(w, (short)(x + 6), (short)(y + (h - th) / 2), w->items[w->selected], pen);
        triangle((short)(x + ww - ARROW_W / 2 - 1), (short)(y + h / 2), 8, 1, pen);
        break;
    case NAE_COMBO: {
        short fw = (short)(ww - ARROW_W);
        bar(x, y, fw, h, WHITE);
        if (nae_tos())
            nae_tos_sunken(x, y, fw, h);                   /* TOS-X4's entry */
        else if (nae_gtk())
            nae_gtk_boxf(x, y, fw, h, 1, TC_WINDOW);       /* Fl_Input_Choice: the input a sunken white box */
        else
            edge3d(x, y, fw, h, 1);
        text_at(w, (short)(x + 4), (short)(y + (h - th) / 2), w->text, pen);
        if (w->focused) {                   /* the cursor */
            char save = w->text[w->cursor];
            w->text[w->cursor] = 0;
            short cx = (short)(x + 4 + text_width(w, w->text));
            w->text[w->cursor] = save;
            bar(cx, (short)(y + 3), 1, (short)(h - 6), BLACK);
        }
        if (nae_tos()) {                    /* TOS-X4's combo box: one white box, its triangle at the right */
            nae_tos_popup(x, y, ww, h, ARROW_W, !tree_disabled(w));
            text_at(w, (short)(x + 4), (short)(y + (h - th) / 2), w->text, pen);
            if (w->focused) {
                char save = w->text[w->cursor];
                w->text[w->cursor] = 0;
                short cx = (short)(x + 4 + text_width(w, w->text));
                w->text[w->cursor] = save;
                bar(cx, (short)(y + 3), 1, (short)(h - 6), BLACK);
            }
            break;
        }
        if (1) {                            /* its button: the AES's arrow box (G_BOXCHAR 02h, 3D) */
            nae_styled((short)(x + fw), y, ARROW_W, h, G_BOXCHAR, OF_FL3DACT, off, (0x02L << 24) | 0x1100);
            break;
        }
        if (nae_tos()) {                    /* its button: TOS 4's, GEM's arrow */
            nae_tos_button((short)(x + fw), y, ARROW_W, h, 0);
            nae_tos_arrow((short)(x + fw), y, ARROW_W, h, 1, !tree_disabled(w));
            break;
        }
        if (nae_gtk()) {                    /* its menu button: a raised box with the arrow */
            nae_gtk_boxf((short)(x + fw), y, ARROW_W, h, 0, TC_BUTTON);
            nae_gtk_arrow((short)(x + fw), y, ARROW_W, h, 1, !tree_disabled(w));
            break;
        }
        bar((short)(x + fw), y, ARROW_W, h, bg);
        edge3d((short)(x + fw), y, ARROW_W, h, 0);
        triangle((short)(x + fw + ARROW_W / 2), (short)(y + h / 2), 8, 1, pen);
        break;
    }
    case NAE_UPDOWN: {
        short hh = (short)(h / 2);
        if (nae_tos()) {                    /* TOS-X4's spin buttons: a plus and a minus */
            nae_tos_button(x, y, ww, hh, 0);
            nae_tos_button(x, (short)(y + hh), ww, (short)(h - hh), 0);
            nae_tos_sign(x, y, ww, hh, 1, !tree_disabled(w));
            nae_tos_sign(x, (short)(y + hh), ww, (short)(h - hh), 0, !tree_disabled(w));
            break;
        }
        if (1) {                            /* the AES's two arrow boxes (G_BOXCHAR 01h, 02h, 3D) */
            nae_styled(x, y, ww, hh, G_BOXCHAR, OF_FL3DACT, off, (0x01L << 24) | 0x1100);
            nae_styled(x, (short)(y + hh), ww, (short)(h - hh), G_BOXCHAR, OF_FL3DACT, off, (0x02L << 24) | 0x1100);
            break;
        }
        if (nae_tos()) {                    /* two TOS 4 buttons, GEM's arrows */
            nae_tos_button(x, y, ww, hh, 0);
            nae_tos_button(x, (short)(y + hh), ww, (short)(h - hh), 0);
            nae_tos_arrow(x, y, ww, hh, 0, !tree_disabled(w));
            nae_tos_arrow(x, (short)(y + hh), ww, (short)(h - hh), 1, !tree_disabled(w));
            break;
        }
        if (nae_gtk()) {                    /* Fl_Spinner's two repeat buttons: raised boxes, single arrows */
            nae_gtk_boxf(x, y, ww, hh, 0, TC_BUTTON);
            nae_gtk_boxf(x, (short)(y + hh), ww, (short)(h - hh), 0, TC_BUTTON);
            nae_gtk_arrow(x, y, ww, hh, 0, !tree_disabled(w));
            nae_gtk_arrow(x, (short)(y + hh), ww, (short)(h - hh), 1, !tree_disabled(w));
            break;
        }
        bar(x, y, ww, h, bg);
        edge3d(x, y, ww, hh, 0);
        edge3d(x, (short)(y + hh), ww, (short)(h - hh), 0);
        triangle((short)(x + ww / 2), (short)(y + hh / 2), 8, 0, pen);
        triangle((short)(x + ww / 2), (short)(y + hh + (h - hh) / 2), 8, 1, pen);
        break;
    }
    default:
        break;
    }
}

/* ---- the mouse and the keys ---- */

int choose_click(struct widget *w, short mx, short my, short clicks)
{
    (void)clicks;
    short x, y;
    objc_offset(w->tree, w->obj, &x, &y);
    short ww = w->tree[w->obj].ob_width, h = w->tree[w->obj].ob_height;
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    switch (w->kind) {
    case NAE_POPUP: {
        int32_t c = drop_list(w, x, (short)(y + h), ww);
        if (c >= 0 && (uint32_t)c != w->selected) {
            w->selected = (uint32_t)c;
            nae_redraw(w->tree, w->obj);
            e.index = c;
            widget_fire(w, NAE_ONSELECT, &e);
        }
        return 1;
    }
    case NAE_COMBO:
        if (mx >= x + ww - ARROW_W) {       /* the arrow: the list */
            int32_t c = drop_list(w, x, (short)(y + h), ww);
            if (c >= 0) {
                w->selected = (uint32_t)c;
                combo_set(w, w->items[c]);
                w->changed = 0;
                nae_redraw(w->tree, w->obj);
                e.index = c;
                e.text = w->text;
                widget_fire(w, NAE_ONSELECT, &e);
            }
            return 1;
        }
        if (w->flags & NAE_EDITABLE) {       /* the field: the keys its, the cursor where clicked */
            w->focused = 1;
            int at = (int)strlen(w->text);
            for (int k = 0; k <= (int)strlen(w->text); k++) {
                char save = w->text[k];
                w->text[k] = 0;
                short tw = text_width(w, w->text);
                w->text[k] = save;
                if (x + 4 + tw >= mx) {
                    at = k;
                    break;
                }
            }
            w->cursor = at;
            nae_redraw(w->tree, w->obj);
        }
        return 1;
    case NAE_UPDOWN: {
        e.delta = my < y + h / 2 ? 1 : -1;
        widget_fire(w, NAE_ONCLICK, &e);
        /* held: told again */
        short bx, by, mb = 1, ks;
        for (int waited = 0;;) {
            evnt_timer(20);
            waited += 20;
            graf_mkstate(&bx, &by, &mb, &ks);
            if (!(mb & 1))
                break;
            if (waited >= FIRST_MS && (waited - FIRST_MS) % REPEAT_MS == 0)
                widget_fire(w, NAE_ONCLICK, &e);
        }
        return 1;
    }
    default:
        return 0;
    }
}

/* the combo's text told, if it changed since last told */
static void combo_tell(struct widget *w)
{
    if (!w->changed)
        return;
    w->changed = 0;
    NAE_EVENT e;
    memset(&e, 0, sizeof(e));
    e.index = -1;
    e.text = w->text;
    widget_fire(w, NAE_ONCHANGE, &e);
}

void choose_blur(struct widget *w)
{
    if (w->kind != NAE_COMBO || !w->focused)
        return;
    w->focused = 0;
    combo_tell(w);
    nae_redraw(w->tree, w->obj);
}

int choose_key(struct widget *w, short key)
{
    if (w->kind != NAE_COMBO || !w->focused)
        return 0;
    int c = key & 0xFF, scan = (key >> 8) & 0xFF;
    size_t n = strlen(w->text);
    if (c == '\r' || scan == 0x72) {
        combo_tell(w);
        return 1;
    }
    if (c == 8 && w->cursor > 0) {          /* Backspace */
        memmove(w->text + w->cursor - 1, w->text + w->cursor, n - (size_t)w->cursor + 1);
        w->cursor--;
        w->changed = 1;
    } else if (c == 127 || (!c && scan == 0x53)) {  /* Delete */
        if ((size_t)w->cursor < n) {
            memmove(w->text + w->cursor, w->text + w->cursor + 1, n - (size_t)w->cursor);
            w->changed = 1;
        }
    } else if (!c && scan == 0x4B) {
        if (w->cursor > 0)
            w->cursor--;
    } else if (!c && scan == 0x4D) {
        if ((size_t)w->cursor < n)
            w->cursor++;
    } else if (!c && scan == 0x47) {
        w->cursor = 0;
    } else if (!c && scan == 0x4F) {
        w->cursor = (int)n;
    } else if (c >= 0x20 && c != 127) {
        /* the filter first: the text as it would be */
        char *would = malloc(n + 2);
        if (!would)
            return 1;
        memcpy(would, w->text, (size_t)w->cursor);
        would[w->cursor] = (char)c;
        memcpy(would + w->cursor + 1, w->text + w->cursor, n - (size_t)w->cursor + 1);
        NAE_EVENT e;
        memset(&e, 0, sizeof(e));
        e.index = -1;
        e.key = key;
        e.text = would;
        int veto = 0;
        if (w->on[NAE_ONFILTER].fn) {
            e.event = NAE_ONFILTER;
            e.obj = w->obj;
            veto = w->on[NAE_ONFILTER].fn(w->tree, &e, w->on[NAE_ONFILTER].data);
        }
        int at = w->cursor;
        if (!veto && !combo_set(w, would)) {
            w->cursor = at + 1;             /* after what was typed */
            w->changed = 1;
        }
        free(would);
    } else {
        return 0;                           /* Tab, the arrows up and down: the dialog's */
    }
    nae_redraw(w->tree, w->obj);
    return 1;
}

void choose_free(struct widget *w)
{
    free(w->text);
}
