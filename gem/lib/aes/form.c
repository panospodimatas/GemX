/* GemX -- AES.SLB's forms: dialogs and alerts, in the program
 * (G5d, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * form_do runs a dialog the program has drawn: the mouse's clicks through
 * form_button, the keys through form_keybd, the text cursor in the
 * editable field, until an exit object.  form_dial's FMD_START keeps
 * what is under the dialog and FMD_FINISH puts it back; FMD_FINISH with
 * nothing kept asks GEM.PRG to draw the area again, as GEM's own does (the
 * desktop, the frames, each window's owner a WM_REDRAW); form_alert and form_error build
 * an alert's tree, centre it, run it and put the screen back.  The
 * alerts' icons are GemX's own drawings.  MagiC's form_popup shows a
 * tree where it is asked and waits for a click; form_xerr is form_error
 * with a file's name.
 *
 * A program's tree is read and written only through the accessors
 * (objacc.h); an alert's tree is the AES's own, native.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"

#define FMD_START       0
#define FMD_GROW        1
#define FMD_SHRINK      2
#define FMD_FINISH      3

/* ---- form_center ---------------------------------------------------------------------- */

/* The tree's root in the screen's middle; its rectangle, with the room
 * an outline (3) or a shadow takes. */
short aes_form_center(OBJECT *t, short *x, short *y, short *w, short *h)
{
    int sw = aes_screen_width(), sh = aes_screen_height();
    GRECT r;
    ob_rect(t, ROOT, &r);
    r.g_x = (short)((sw - r.g_w) / 2);
    r.g_y = (short)((sh - r.g_h) / 2);
    set_xy(t, ROOT, r.g_x, r.g_y);
    int m = ob_state(t, ROOT) & OS_OUTLINED ? 3 : 0;
    *x = (short)(r.g_x - m), *y = (short)(r.g_y - m);
    *w = (short)(r.g_w + 2 * m), *h = (short)(r.g_h + 2 * m);
    if (ob_state(t, ROOT) & OS_SHADOWED)
        *w = (short)(*w + 3), *h = (short)(*h + 3);
    return 1;
}

/* ---- form_dial: what is under it kept ----------------------------------------------- */

static struct {
    void *pixels;
    short x, y, w, h;
} kept[4];
static int nkept;

void aes_screen_keep(short x, short y, short w, short h)
{
    if (nkept == 4 || w <= 0 || h <= 0)
        return;
    short vh = aes_screen_handle();
    short wpl = (short)((w + 15) / 16);     /* a row is wpl * 2 * 32 bytes: 16 pixels a step */
    MFDB mem = { calloc((size_t)wpl * 64 * h, 1), w, h, wpl, 0, 32, 0, 0, 0 }, scr = { 0 };
    if (!mem.fd_addr)
        return;
    short p[8] = { x, y, (short)(x + w - 1), (short)(y + h - 1), 0, 0, (short)(w - 1), (short)(h - 1) };
    v_hide_c(vh);
    vro_cpyfm(vh, S_ONLY, p, &scr, &mem);
    v_show_c(vh, 1);
    kept[nkept].pixels = mem.fd_addr;
    kept[nkept].x = x, kept[nkept].y = y, kept[nkept].w = w, kept[nkept].h = h;
    nkept++;
}

void aes_screen_back(void)
{
    if (!nkept)
        return;
    nkept--;
    short vh = aes_screen_handle();
    short x = kept[nkept].x, y = kept[nkept].y, w = kept[nkept].w, h = kept[nkept].h;
    MFDB mem = { kept[nkept].pixels, w, h, (short)((w + 15) / 16), 0, 32, 0, 0, 0 }, scr = { 0 };
    short p[8] = { 0, 0, (short)(w - 1), (short)(h - 1), x, y, (short)(x + w - 1), (short)(y + h - 1) };
    v_hide_c(vh);
    vro_cpyfm(vh, S_ONLY, p, &mem, &scr);
    v_show_c(vh, 1);
    free(kept[nkept].pixels);
}

/* GemX (2026-11-22): FMD_FINISH also asks GEM.PRG to have the area redrawn -- the windows' owners a WM_REDRAW --
 * though what was under it is put back, as TOS's form_dial does: a GEM68 program waits for it (Timeworks Publisher
 * after its file selector, evnt_mesag for the redraw before it loads the document) */
static int tos_redraws;

short ot_form_redraws(short on)
{
    tos_redraws = on != 0;
    return 1;
}

short aes_form_dial(short flag, short lx, short ly, short lw, short lh, short x, short y, short w, short h)
{
    switch (flag) {
    case FMD_START:
        aes_screen_keep((short)(x - 3), (short)(y - 3), (short)(w + 6), (short)(h + 6));   /* an outline's room too */
        break;
    case FMD_GROW:                          /* the boxes drawn moving, from the little to the big */
        aes_graf_growbox(lx, ly, lw, lh, x, y, w, h);
        break;
    case FMD_SHRINK:
        aes_graf_shrinkbox(lx, ly, lw, lh, x, y, w, h);
        break;
    case FMD_FINISH:
        if (!nkept) {                       /* nothing kept: drawn again, as GEM's FMD_FINISH */
            short in[4] = { x, y, w, h };
            aes_server(51, in, 4, NULL, 0);
        } else {
            aes_screen_back();
            if (tos_redraws) {              /* (and told, as TOS's: an outline's room too) */
                short in[4] = { (short)(x - 3), (short)(y - 3), (short)(w + 6), (short)(h + 6) };
                aes_server(51, in, 4, NULL, 0);
            }
        }
        break;
    }
    return 1;
}

/* ---- the objects' tree: walked ------------------------------------------------------- */

static int usable_field(OBJECT *t, short i)
{
    return (ob_flags(t, i) & OF_EDITABLE) && !(ob_flags(t, i) & OF_HIDETREE) &&
           !(ob_state(t, i) & OS_DISABLED);
}

/* the next editable object after obj (dir 1) or before it (-1), wrapping */
static short next_editable(OBJECT *t, short obj, int dir)
{
    int n = ob_last(t) + 1;
    for (int k = 1; k <= n; k++) {
        short i = (short)(((obj < 0 ? 0 : obj) + dir * k + n * 2) % n);
        if (usable_field(t, i))
            return i;
    }
    return obj;
}

static short default_object(OBJECT *t)
{
    for (short i = 0;; i++) {
        if ((ob_flags(t, i) & OF_DEFAULT) && !(ob_state(t, i) & OS_DISABLED))
            return i;
        if (ob_flags(t, i) & OF_LASTOB)
            return NIL;
    }
}

static void redraw(OBJECT *t, short obj)
{
    short x, y;
    GRECT r;
    aes_objc_offset(t, obj, &x, &y);
    ob_rect(t, obj, &r);
    aes_objc_draw(t, obj, MAX_DEPTH, (short)(x - 3), (short)(y - 3), (short)(r.g_w + 6), (short)(r.g_h + 6));
}

/* ---- form_keybd, form_button ----------------------------------------------------------- */

/* A key in a dialog: Tab and Down to the next editable field, Shift-Tab
 * and Up to the one before, Return the default object (0: the dialog
 * ends, next the default); else the key back for the field. */
short aes_form_keybd(OBJECT *t, short obj, short next, short key, short *next_obj, short *key_out)
{
    (void)next;
    int c = key & 0xFF, scan = (key >> 8) & 0xFF;
    *next_obj = obj;
    *key_out = key;
    if (c == 9 || scan == 0x50) {
        *next_obj = next_editable(t, obj, 1);
        *key_out = 0;
    } else if (scan == 0x48) {
        *next_obj = next_editable(t, obj, -1);
        *key_out = 0;
    } else if (c == '\r' || scan == 0x72) {     /* Return, Enter */
        short d = default_object(t);
        if (d != NIL) {
            set_state(t, d, ob_state(t, d) | OS_SELECTED);
            redraw(t, d);
            *next_obj = d;
            *key_out = 0;
            return 0;
        }
    }
    return 1;
}

/* A click on obj: selectable ones selected (a radio button its group's
 * one), an exit or touch-exit object ending the dialog (0, next the
 * object), an editable field taking the cursor. */
short aes_form_button(OBJECT *t, short obj, short clicks, short *next_obj)
{
    (void)clicks;
    *next_obj = 0;
    if (obj < 0)
        return 1;
    unsigned fl = ob_flags(t, obj);
    if (ob_state(t, obj) & OS_DISABLED)
        return 1;
    if (fl & OF_SELECTABLE) {
        if (fl & OF_RBUTTON) {
            short p = ob_parent(t, obj);
            for (short c = p == NIL ? NIL : ob_head(t, p); c != NIL && c != p; c = ob_next(t, c))
                if (c != obj && (ob_flags(t, c) & OF_RBUTTON) && (ob_state(t, c) & OS_SELECTED)) {
                    set_state(t, c, ob_state(t, c) & ~(unsigned)OS_SELECTED);
                    redraw(t, c);
                }
            set_state(t, obj, ob_state(t, obj) | OS_SELECTED);
        } else {
            set_state(t, obj, ob_state(t, obj) ^ OS_SELECTED);
        }
        redraw(t, obj);
    }
    if (fl & (OF_EXIT | OF_TOUCHEXIT)) {
        *next_obj = obj;
        return 0;
    }
    if (fl & OF_EDITABLE)
        *next_obj = obj;
    return 1;
}

/* ---- form_do ------------------------------------------------------------------------- */

/* C9b6a: the screen and the mouse the dialog's while form_do runs, as TOS's
 * fm_do takes them (the bare-metal edition's fm_own): a dialog is drawn on the screen, in
 * no window, so a press where another program's window or the desktop is
 * would be that one's, and its window would be drawn over the dialog.
 * wind_update nests: a program holding them already holds them still. */
static void form_own(int on)
{
    wind_update(on ? BEG_UPDATE : END_MCTRL);
    wind_update(on ? BEG_MCTRL : END_UPDATE);
}

static short form_do_owned(OBJECT *t, short start);

short aes_form_do(OBJECT *t, short start)
{
    form_own(1);
    short r = form_do_owned(t, start);
    form_own(0);
    return r;
}

static short form_do_owned(OBJECT *t, short start)
{
    short edit = start > 0 ? start : next_editable(t, 0, 1);
    if (edit >= 0 && !(ob_flags(t, edit) & OF_EDITABLE))
        edit = NIL;
    short idx = 0;
    if (edit != NIL)
        aes_objc_edit(t, edit, 0, &idx, ED_INIT);
    for (;;) {
        short mx, my, mb, ks, key, clicks, msg[8];
        short which = evnt_multi(MU_KEYBD | MU_BUTTON, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, msg, 0, &mx, &my,
                                 &mb, &ks, &key, &clicks);
        short next = edit, out = 0;
        int going = 1;
        /* A key and a click can come in one answer: the key first, then
         * the click -- neither dropped. */
        if (which & MU_KEYBD) {
            going = aes_form_keybd(t, edit, edit, key, &next, &out);
            /* N9e: a character with no byte and no key of GEM's (a VNC viewer's Greek letter): its Unicode
             * alone, word 0 -- the field's all the same */
            if (going && edit != NIL && (out || (!key && ot_key_unicode() >= 0x20)))
                aes_objc_edit(t, edit, out, &idx, ED_CHAR);
        }
        if (going && (which & MU_BUTTON)) {
            short obj = aes_objc_find(t, ROOT, MAX_DEPTH, mx, my);
            if (obj != NIL) {               /* outside the dialog: nothing (a bell on the ST) */
                going = aes_form_button(t, obj, clicks, &next);
                if (!going) {
                    if (edit != NIL)
                        aes_objc_edit(t, edit, 0, &idx, ED_END);
                    return (short)(next | (clicks > 1 ? 0x8000 : 0));
                }
            }
        }
        if (!going) {
            if (edit != NIL)
                aes_objc_edit(t, edit, 0, &idx, ED_END);
            return next;
        }
        if (next != edit && next != 0 && next != NIL && (ob_flags(t, next) & OF_EDITABLE)) {
            if (edit != NIL)
                aes_objc_edit(t, edit, 0, &idx, ED_END);
            edit = next;
            aes_objc_edit(t, edit, 0, &idx, ED_INIT);
        }
    }
}

/* ---- form_alert ------------------------------------------------------------------------ */

/* The alerts' icons, 32x32: a note (!), a question (?), a stop sign. */
static unsigned short icons[3][64];

static void make_icons(void)
{
    static int made;
    if (made)
        return;
    made = 1;
    for (int y = 0; y < 32; y++) {
        uint32_t ring = 0, mark = 0, oct = 0;
        int dy = y - 16;
        for (int x = 0; x < 32; x++) {
            int dx = x - 16, d2 = dx * dx + dy * dy;
            if (d2 <= 225 && d2 >= 156)
                ring |= 0x80000000u >> x;
            if (abs(dx) + abs(dy) <= 21 && (abs(dx) <= 14 && abs(dy) <= 14) &&
                (abs(dx) + abs(dy) >= 18 || abs(dx) >= 12 || abs(dy) >= 12))
                oct |= 0x80000000u >> x;
        }
        if ((y >= 7 && y < 17) || (y >= 21 && y <= 24))          /* ! */
            mark = 0x00018000u;
        icons[0][2 * y] = (unsigned short)((ring | mark) >> 16), icons[0][2 * y + 1] = (unsigned short)(ring | mark);
        uint32_t q = 0;                                           /* ? */
        if (y == 8 || y == 9)
            q = 0x0007E000u;
        else if (y >= 10 && y <= 13)
            q = 0x00180800u;
        else if (y == 14 || y == 15)
            q = 0x00001800u;
        else if (y == 16 || y == 17)
            q = 0x00018000u;
        else if (y >= 21 && y <= 23)
            q = 0x00018000u;
        icons[1][2 * y] = (unsigned short)((ring | q) >> 16), icons[1][2 * y + 1] = (unsigned short)(ring | q);
        uint32_t bar = y >= 14 && y <= 17 ? 0x07FFFFE0u : 0;     /* a stop sign's bar */
        icons[2][2 * y] = (unsigned short)((oct & ~bar) >> 16), icons[2][2 * y + 1] = (unsigned short)(oct & ~bar);
    }
}

#define ALERT_LINES     5
#define ALERT_BUTTONS   3
#define ALERT_LINE_B    160             /* C9b5d: a line's bytes -- UTF-8, Greek's two a letter, Arabic's too */
#define ALERT_BUTTON_B  64

/* "[icon][line|line][button|button]" into its parts: the icon, n lines, m buttons */
static int parse_alert(const char *s, int *icon, char lines[ALERT_LINES][ALERT_LINE_B], int *nl,
                       char buttons[ALERT_BUTTONS][ALERT_BUTTON_B], int *nb)
{
    const char *p = strchr(s, '[');
    if (!p)
        return 0;
    *icon = atoi(p + 1);
    p = strchr(p + 1, '[');
    if (!p)
        return 0;
    *nl = 0;
    for (const char *q = p + 1; *nl < ALERT_LINES;) {
        const char *e = q + strcspn(q, "|]");
        snprintf(lines[*nl], ALERT_LINE_B, "%.*s", (int)(e - q), q);
        (*nl)++;
        if (*e != '|')
            break;
        q = e + 1;
    }
    p = strchr(p + 1, ']');
    p = p ? strchr(p, '[') : NULL;
    if (!p)
        return 0;
    *nb = 0;
    for (const char *q = p + 1; *nb < ALERT_BUTTONS;) {
        const char *e = q + strcspn(q, "|]");
        snprintf(buttons[*nb], ALERT_BUTTON_B, "%.*s", (int)(e - q), q);
        (*nb)++;
        if (*e != '|')
            break;
        q = e + 1;
    }
    return 1;
}

short aes_form_alert(short defbut, const char *text)
{
    int icon, nl, nb;
    static char lines[ALERT_LINES][ALERT_LINE_B], buttons[ALERT_BUTTONS][ALERT_BUTTON_B];
    if (!parse_alert(text, &icon, lines, &nl, buttons, &nb))
        return 0;
    make_icons();
    static OBJECT t[1 + 1 + ALERT_LINES + ALERT_BUTTONS];
    static BITBLK ib;
    int ch = 16, longest = 0, bw = 0;           /* widths in pixels, the system font's (D53) */
    for (int k = 0; k < nl; k++)
        if (aes_text_width(lines[k]) > longest)
            longest = aes_text_width(lines[k]);
    for (int k = 0; k < nb; k++)
        if (aes_text_width(buttons[k]) > bw)
            bw = aes_text_width(buttons[k]);
    bw += 16;
    int textx = icon >= 1 && icon <= 3 ? 56 : 16;
    int w = textx + longest + 16, bwall = nb * bw + (nb - 1) * 16 + 32;
    if (w < bwall)
        w = bwall;
    int h = 16 + (nl > 2 ? nl : 2) * ch + 16 + ch + 16;
    int n = 0;
    /* the AES's own tree, native: built field by field */
    t[n] = (OBJECT){ -1, 1, 0, G_BOX, 0, OS_OUTLINED, { .index = (1L << 16) | 0x1100 }, 0, 0, (short)w, (short)h };
    n++;
    int first = n;
    if (icon >= 1 && icon <= 3) {
        ib = (BITBLK){ (short *)icons[icon - 1], 4, 32, 0, 0, BLACK };
        t[n] = (OBJECT){ (short)(n + 1), -1, -1, G_IMAGE, 0, 0, { .bitblk = &ib }, 16, 16, 32, 32 };
        n++;
    }
    for (int k = 0; k < nl; k++, n++)
        t[n] = (OBJECT){ (short)(n + 1), -1, -1, G_STRING, 0, 0, { .free_string = lines[k] }, (short)textx,
                         (short)(16 + k * ch), (short)longest, (short)ch };
    int bx = (w - (nb * bw + (nb - 1) * 16)) / 2, firstbut = n;
    for (int k = 0; k < nb; k++, n++)
        t[n] = (OBJECT){ (short)(n + 1), -1, -1, G_BUTTON,
                         (unsigned short)(OF_SELECTABLE | OF_EXIT | (k + 1 == defbut ? OF_DEFAULT : 0)), 0,
                         { .free_string = buttons[k] }, (short)(bx + k * (bw + 16)), (short)(h - 16 - ch),
                         (short)bw, (short)ch };
    t[n - 1].ob_next = 0;
    t[n - 1].ob_flags |= OF_LASTOB;
    t[0].ob_head = (short)first;
    t[0].ob_tail = (short)(n - 1);
    short x, y, ww, hh;
    aes_form_center(t, &x, &y, &ww, &hh);
    if (getenv("GEMTRACE")) {                   /* C9b5d: where its buttons are, for the gates */
        for (int k = 0; k < nb; k++)
            printf("AES: alert button %d \"%s\" at %d,%d %dx%d\n", k + 1, buttons[k], x + t[firstbut + k].ob_x,
                   y + t[firstbut + k].ob_y, t[firstbut + k].ob_width, t[firstbut + k].ob_height);
        fflush(stdout);
    }
    /* system-modal, as MultiTOS's: the screen and the mouse -- and with the
     * mouse the keys (GEM.PRG gives BEG_MCTRL's holder both) -- the alert's
     * while it is up, whosever window is on top (G6b4: a Return lost to
     * another program's window) */
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    aes_alert_mouse(1);
    aes_form_dial(FMD_START, 0, 0, 0, 0, x, y, ww, hh);
    aes_objc_draw(t, ROOT, MAX_DEPTH, (short)(x - 3), (short)(y - 3), (short)(ww + 6), (short)(hh + 6));
    short r = (short)(aes_form_do(t, 0) & 0x7FFF);
    aes_form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, ww, hh);
    aes_alert_mouse(0);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    return r >= firstbut && r < firstbut + nb ? (short)(r - firstbut + 1) : 0;
}

/* ---- form_error, form_xerr ---------------------------------------------------------------- */

static const struct {
    short code;
    const char *text;
} errors[] = {
    { 2, "This file was not found." },
    { 3, "This folder was not found." },
    { 4, "Too many files are open." },
    { 5, "The file may not be|written or reached." },
    { 8, "There is not enough|memory for this." },
    { 10, "The environment is wrong." },
    { 11, "This is not a program|this system can run." },
    { 15, "There is no such drive." },
    { 16, "The current folder|cannot be removed." },
    { 18, "There are no more files." },
};

short aes_form_xerr(short code, const char *file)
{
    const char *text = A_("An error happened|in GEMDOS.");      /* GEMDOS, GemX's DOS */
    for (unsigned k = 0; k < sizeof(errors) / sizeof(errors[0]); k++)
        if (errors[k].code == code)
            text = A_(errors[k].text);
    char alert[200];
    if (file && *file)
        snprintf(alert, sizeof(alert), "[1][%s|%.30s][%s]", text, file, A_("Cancel"));
    else
        snprintf(alert, sizeof(alert), A_("[1][%s|(GEMDOS error %d)][Cancel]"), text, code);
    return aes_form_alert(1, alert);
}

short aes_form_error(short code)
{
    return aes_form_xerr(code, NULL);
}

/* ---- form_popup (MagiC) ---------------------------------------------------------------- */

/* tree shown with its root at (x, y) -- 0 0: where the mouse is -- what is
 * under it kept; the selectable object clicked, -1 for none.  The screen and
 * the mouse its while it is up, as TOS's: a click anywhere else, on another
 * program's window too, is the popup's (-1), not that window's */
short aes_form_popup(OBJECT *t, short x, short y)
{
    if (!x && !y) {
        short mb, ks;
        graf_mkstate(&x, &y, &mb, &ks);
    }
    GRECT r;
    set_xy(t, ROOT, x, y);
    ob_rect(t, ROOT, &r);
    wind_update(BEG_UPDATE);
    wind_update(BEG_MCTRL);
    aes_form_dial(FMD_START, 0, 0, 0, 0, x, y, r.g_w, r.g_h);
    aes_objc_draw(t, ROOT, MAX_DEPTH, (short)(x - 3), (short)(y - 3), (short)(r.g_w + 6), (short)(r.g_h + 6));
    short mx, my, eb, ks;
    evnt_button(1, 1, 1, &mx, &my, &eb, &ks);
    short obj = aes_objc_find(t, ROOT, MAX_DEPTH, mx, my);
    evnt_button(1, 1, 0, &mx, &my, &eb, &ks);   /* let go */
    aes_form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, r.g_w, r.g_h);
    wind_update(END_MCTRL);
    wind_update(END_UPDATE);
    return obj > 0 && (ob_flags(t, obj) & OF_SELECTABLE) && !(ob_state(t, obj) & OS_DISABLED) ? obj : -1;
}
