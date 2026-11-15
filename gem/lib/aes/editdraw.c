/* OpenTOS -- the editor object drawn (G5g4, design.md D50): objc_draw's
 * G_EDIT, in AES.SLB and in GEM.PRG.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "editint.h"

/* G_EDIT's drawing (objc.c's draw_one): the lines that show, the cursor */
void aes_edit_draw(OBJECT *t, short obj, short x, short y, short w, short h)
{
    XEDITINFO *e = info_of(t, obj);
    short vh = aes_screen_handle();
    short box[4] = { x, y, (short)(x + w - 1), (short)(y + h - 1) };
    vsf_color(vh, e ? e->bcolour : WHITE);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    v_bar(vh, box);
    if (!e)
        return;
    set_font(e, vh);
    vswr_mode(vh, MD_TRANS);
    short ch = cell_h(e);
    long lines = h / ch;
    for (long k = 0; k < lines; k++) {
        long l = e->first + k;
        if (l >= count_lines(e))
            break;
        long s = line_start(e, l), end = line_end(e, s);
        char text[512];
        line_text(e, s, end, text, sizeof(text));
        size_t skip = e->xscroll > 0 && (size_t)e->xscroll < strlen(text) ? (size_t)e->xscroll : 0;
        if (e->xscroll > 0 && (size_t)e->xscroll >= strlen(text))
            continue;
        v_gtext(vh, (short)(x + 2), (short)(y + k * ch), text + skip);
    }
    vswr_mode(vh, MD_REPLACE);
    if (e->open && e->shown) {              /* the cursor: a bar after its character */
        long l = line_of(e, e->cursor);
        if (l >= e->first && l < e->first + lines) {
            long s = line_start(e, l);
            char before[512];
            line_text(e, s, e->cursor, before, sizeof(before));
            short cx = (short)(x + 2 + text_width(vh, before)), cy = (short)(y + (l - e->first) * ch);
            short bar[4] = { cx, cy, (short)(cx + 1), (short)(cy + ch - 1) };
            vsf_color(vh, e->tcolour);
            v_bar(vh, bar);
        }
    }
    vst_font(vh, 1);
}

