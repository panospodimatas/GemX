/* GemX -- the editor object drawn (G5g4, design.md D50): objc_draw's
 * G_EDIT, in AES.SLB and in GEM.PRG.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * AESXCL's additions (A2): a field's frame and ground (EDIT_X_FRAME: the
 * system's own where there is one, aes_native_edit, else the theme's), the
 * selection in the theme's selected colours, one line scrolled by pixels,
 * the password character, read-only and disabled text.
 */
#include "editint.h"
#include "look.h"

#ifdef AESXCL_GDI
int aes_native_edit(short x, short y, short w, short h, int focused, int disabled, int readonly, short *in);
#endif

static void fill(short vh, short x, short y, short w, short h, short pen)
{
    if (w <= 0 || h <= 0)
        return;
    short p[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    vsf_color(vh, pen);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    v_bar(vh, p);
}

/* the field's frame and ground (EDIT_X_FRAME): the inside left in in[] */
static void field(short vh, const XEDITINFO *e, short x, short y, short w, short h, short *in)
{
    int dis = (e->mode & EDIT_X_DISABLED) != 0, ro = (e->mode & EDIT_X_READONLY) != 0;
#ifdef AESXCL_GDI
    if (aes_native_edit(x, y, w, h, e->open, dis, ro, in))
        return;
#endif
    short line = LOOK_PEN(e->open && !dis ? TC_ACCENT : TC_SCROLL_LINE);
    fill(vh, x, y, w, h, line);
    fill(vh, (short)(x + 1), (short)(y + 1), (short)(w - 2), (short)(h - 2),
         LOOK_PEN(dis || ro ? TC_PAPER : TC_WINDOW));
    text_area(e, x, y, w, h, in);
}

/* one line's text from s to end at (tx, ty), the selection's part in the selected colours */
static void line_out(short vh, const XEDITINFO *e, long s, long end, short tx, short ty, short lh, short ink,
                     short *in)
{
    char text[1024];
    line_text(e, s, end, text, sizeof(text));
    vst_color(vh, ink);
    vswr_mode(vh, MD_TRANS);
    v_gtext(vh, tx, ty, text);
    long b = e->bsel > s ? e->bsel : s, f = e->esel < end ? e->esel : end;
    int nl = e->esel > end && e->bsel <= end && end < e->txtlen;     /* the line's end selected too */
    if ((b < f || nl) && e->open) {         /* (the selection shown while it has the cursor, as the system's edits) */
        short x0 = (short)(tx + width_to(e, vh, s, b)), x1 = (short)(tx + width_to(e, vh, s, f));
        if (nl)
            x1 = (short)(x1 + 6);
        fill(vh, x0, ty, (short)(x1 - x0), lh, LOOK_PEN(TC_SELECTED));
        if (b < f) {
            line_text(e, b, f, text, sizeof(text));
            vst_color(vh, LOOK_PEN(TC_SELECTED_TEXT));
            vswr_mode(vh, MD_TRANS);
            v_gtext(vh, x0, ty, text);
        }
    }
    (void)in;
}

/* G_EDIT's drawing (objc.c's draw_one): the lines that show, the cursor */
void aes_edit_draw(OBJECT *t, short obj, short x, short y, short w, short h)
{
    XEDITINFO *e = info_of(t, obj);
    short vh = aes_screen_handle();
    short in[4] = { x, y, w, h };
    if (e && (e->mode & EDIT_X_FRAME))
        field(vh, e, x, y, w, h, in);
    else
        fill(vh, x, y, w, h, e ? e->bcolour : WHITE);
    if (!e)
        return;
    /* the text clipped to the inside, within the AES's clip */
    short cx, cy, cw, chh;
    aes_objc_clip(&cx, &cy, &cw, &chh);
    short x0 = in[0] > cx ? in[0] : cx, y0 = in[1] > cy ? in[1] : cy;
    short x1 = (short)(in[0] + in[2] < cx + cw ? in[0] + in[2] : cx + cw);
    short y1 = (short)(in[1] + in[3] < cy + chh ? in[1] + in[3] : cy + chh);
    if (x1 <= x0 || y1 <= y0)
        return;
    short clip[4] = { x0, y0, (short)(x1 - 1), (short)(y1 - 1) };
    vs_clip(vh, 1, clip);
    set_font(e, vh);
    sel_of((XEDITINFO *)e);
    int framed = (e->mode & EDIT_X_FRAME) != 0;
    short ink = framed ? ((e->mode & EDIT_X_DISABLED) ? LOOK_PEN(TC_MENU_DISABLED) : e->tcolour != BLACK ? e->tcolour
                                                                      : LOOK_PEN(TC_INK)) : e->tcolour;
    if (framed && e->bcolour != WHITE && !(e->mode & EDIT_X_DISABLED))  /* its own ground (A6b) */
        fill(vh, in[0], in[1], in[2], in[3], e->bcolour);
    if (e->txtlen == 0 && !e->open && e->hint && *e->hint) {      /* its TextHint (A6b) */
        short ty = (e->mode & EDIT_X_SINGLE) ? (short)(in[1] + (in[3] - cell_h(e)) / 2) : in[1];
        vst_color(vh, LOOK_PEN(TC_MENU_DISABLED));
        vswr_mode(vh, MD_TRANS);
        v_gtext(vh, (short)(in[0] + ((e->mode & EDIT_X_SINGLE) ? 1 : 2)), ty, e->hint);
    }
    short ch = cell_h(e);
    int caret = e->open && e->shown && !(e->mode & (EDIT_X_DISABLED));
    if (e->mode & EDIT_X_SINGLE) {
        short tx = (short)(in[0] + 1 - e->xpix + align_dx(e, vh, in[2])), ty = (short)(in[1] + (in[3] - ch) / 2);
        line_out(vh, e, 0, e->txtlen, tx, ty, ch, ink, in);
        if (caret) {
            short px = (short)(tx + width_to(e, vh, 0, e->cursor));
            fill(vh, px, ty, 1, ch, ink);
        }
    } else {
        long lines = in[3] / ch;
        for (long k = 0; k < lines; k++) {
            long l = e->first + k;
            if (l >= count_lines(e))
                break;
            long s = line_start(e, l), end = line_end(e, s);
            short tx = (short)(in[0] + 2), ty = (short)(in[1] + k * ch);
            if (e->xscroll > 0) {           /* the first columns not shown */
                long p = s;
                for (int n = 0; n < e->xscroll && p < end; n++)
                    do
                        p++;
                    while (p < end && ((unsigned char)e->buf[p] & 0xC0) == 0x80);
                tx = (short)(tx - width_to(e, vh, s, p));
            }
            line_out(vh, e, s, end, tx, ty, ch, ink, in);
        }
        if (caret) {                        /* the cursor: a bar after its character */
            long l = line_of(e, e->cursor);
            if (l >= e->first && l < e->first + lines) {
                long s = line_start(e, l);
                short px = (short)(in[0] + 2 + width_to(e, vh, s, e->cursor)), py = (short)(in[1] + (l - e->first) * ch);
                fill(vh, px, py, framed ? 1 : 2, ch, framed ? ink : e->tcolour);
            }
        }
    }
    vswr_mode(vh, MD_REPLACE);
    vst_font(vh, 1);
    /* the AES's clip again, for what it draws after */
    short oc[4] = { cx, cy, (short)(cx + cw - 1), (short)(cy + chh - 1) };
    vs_clip(vh, 1, oc);
}
