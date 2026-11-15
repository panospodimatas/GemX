/* OpenTOS -- AES.SLB's colour selector, ot_color_do (D93): one for every library -- CF-Lib's colour popup
 * (do_colorpop), NAppGUI's colour window (oscomwin_color) and any program.  Every colour the screen has: GEM's 16
 * pens (the VDI's others are the theme's, look.c), then -- for a colour, not a pen -- the 216 of the 6x6x6 cube and
 * a ramp of 18 greys, the caller's own colours in a row, and any colour by its red, green and blue (0-255); a
 * preview of the one chosen.  A swatch clicked is chosen (twice: taken); OK takes the fields' colour.  By form_do,
 * centred, as the file selector is.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"
#include "boxdraw.h"

#define NPENS           16                  /* GEM's pens: the VDI's others the theme's */
#define NCUBE           216                 /* the 6x6x6 cube */
#define NGREY           18
#define MAXPENS         (NPENS + NCUBE + NGREY)   /* the swatches */
#define MAXEXTRA        16

enum { CS_BOX, CS_TITLE, CS_PEN0 };         /* then the pens, the extras, and the rest after them */

static OBJECT t[3 + MAXPENS + MAXEXTRA + 12];
static USERBLK ub[MAXPENS + MAXEXTRA + 1];
static long rgb_of[MAXPENS + MAXEXTRA];     /* each swatch's colour, 0xRRGGBB */
static long cur_rgb;
static short cur_pen = -1;
static TEDINFO ted[3];
static char ftext[3][4], ftmpl[] = "___", fvalid[] = "999";
static char title[80];
static short npen, nsw, nextra, o_extra, o_lab[3], o_field[3], o_preview, o_none, o_ok, o_cancel, nobj;

/* a swatch (its index) or the preview (-1), its colour through the scratch pen; the one chosen framed thick */
static short draw_swatch(PARMBLK *pb)
{
    short vh = aes_screen_handle();
    long i = pb->pb_parm;
    long c = i >= 0 ? rgb_of[i] : cur_rgb;
    short rgb[3] = { box_level((unsigned char)(c >> 16)), box_level((unsigned char)(c >> 8)), box_level((unsigned char)c) };
    short clip[4] = { pb->pb_xc, pb->pb_yc, (short)(pb->pb_xc + pb->pb_wc - 1), (short)(pb->pb_yc + pb->pb_hc - 1) };
    vs_clip(vh, 1, clip);
    vs_color(vh, BOX_SCRATCH_PEN, rgb);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    vswr_mode(vh, MD_REPLACE);
    vsf_color(vh, BOX_SCRATCH_PEN);
    short p[4] = { pb->pb_x, pb->pb_y, (short)(pb->pb_x + pb->pb_w - 1), (short)(pb->pb_y + pb->pb_h - 1) };
    vr_recfl(vh, p);
    int chosen = i >= 0 && i < npen ? i == cur_pen : i < 0 ? 0 : rgb_of[i] == cur_rgb && cur_pen < 0;
    if (i >= 0 && i < nsw && i >= npen && rgb_of[i] == cur_rgb && cur_pen < 0)
        chosen = 1;
    short thick = (short)(chosen ? 2 : 1);
    vsf_color(vh, BLACK);
    for (short k = 0; k < thick; k++) {
        short e[4][4] = { { p[0], (short)(p[1] + k), p[2], (short)(p[1] + k) },
                          { p[0], (short)(p[3] - k), p[2], (short)(p[3] - k) },
                          { (short)(p[0] + k), p[1], (short)(p[0] + k), p[3] },
                          { (short)(p[2] - k), p[1], (short)(p[2] - k), p[3] } };
        for (int s = 0; s < 4; s++)
            vr_recfl(vh, e[s]);
    }
    return 0;
}

static short add(unsigned short type, unsigned short flags, short x, short y, short w, short h, long spec)
{
    short i = nobj++;
    t[i] = (OBJECT){ CS_BOX, -1, -1, type, flags, 0, { .index = spec }, x, y, w, h };
    if (i > 0) {
        if (t[CS_BOX].ob_head < 0)
            t[CS_BOX].ob_head = i;
        else
            t[t[CS_BOX].ob_tail].ob_next = i;
        t[CS_BOX].ob_tail = i;
    }
    return i;
}

static void fields_of(long c)
{
    for (int k = 0; k < 3; k++)
        snprintf(ftext[k], sizeof(ftext[k]), "%ld", (c >> (16 - 8 * k)) & 0xFF);
}

static long fields_rgb(void)
{
    long c = 0;
    for (int k = 0; k < 3; k++) {
        long v = 0;
        for (const char *s = ftext[k]; *s >= '0' && *s <= '9'; s++)
            v = v * 10 + (*s - '0');
        c = (c << 8) | (v > 255 ? 255 : v);
    }
    return c;
}

static void draw(short obj)
{
    short x, y;
    aes_objc_offset(t, obj, &x, &y);
    aes_objc_draw(t, CS_BOX, MAX_DEPTH, (short)(x - 2), (short)(y - 2), (short)(t[obj].ob_width + 4),
                  (short)(t[obj].ob_height + 4));
}

static void build(int pens_only, int with_none, int fields_editable)
{
    const short cw = 8, ch = 16;
    short cols = (short)(nsw > NPENS ? 18 : 8), step = (short)(nsw > NPENS ? 14 : 24), sw = (short)(step - 2);
    short gw = (short)(cols * step);
    short W = (short)(gw + 4 * cw < 36 * cw ? 36 * cw : gw + 4 * cw), x0 = (short)((W - gw) / 2);
    nobj = 0;
    add(G_BOX, 0, 0, 0, W, 0, (1L << 16) | 0x1100);
    t[CS_BOX].ob_next = -1, t[CS_BOX].ob_state = OS_OUTLINED;
    add(G_STRING, 0, (short)(2 * cw), (short)(ch / 2), (short)(W - 4 * cw), ch, (long)title);
    short y = (short)(2 * ch), row = 0, col = 0;
    for (short k = 0; k < nsw; k++) {
        if (k == npen || k == npen + NCUBE)             /* the cube, the greys: each on a row of its own */
            row = (short)(row + (col ? 1 : 0)), col = 0;
        ub[k] = (USERBLK){ draw_swatch, k };
        add(G_USERDEF, OF_TOUCHEXIT, (short)(x0 + col * step), (short)(y + row * step + (k >= npen ? 4 : 0)), sw, sw,
            (long)&ub[k]);
        if (++col == cols)
            row++, col = 0;
    }
    y = (short)(y + (row + (col ? 1 : 0)) * step + 4 + ch / 2);
    o_extra = nobj;
    for (short k = 0; k < nextra; k++) {
        ub[nsw + k] = (USERBLK){ draw_swatch, nsw + k };
        add(G_USERDEF, OF_TOUCHEXIT, (short)(x0 + (k % 8) * 24), (short)(y + (k / 8) * 24), 21, 21,
            (long)&ub[nsw + k]);
    }
    if (nextra)
        y = (short)(y + ((nextra + 7) / 8) * 24 + ch / 2);
    static const char *const lab[3] = { "R:", "G:", "B:" };
    short fx = (short)(2 * cw);
    for (int k = 0; k < 3; k++) {
        o_lab[k] = add(G_STRING, 0, fx, y, (short)(3 * cw), ch, (long)lab[k]);
        ted[k] = (TEDINFO){ ftext[k], ftmpl, fvalid, IBM, 0, TE_LEFT, 0x1180, 0, 0, 4, 4 };
        o_field[k] = add(G_FTEXT, (unsigned short)(fields_editable ? OF_EDITABLE : 0), (short)(fx + 3 * cw), y,
                         (short)(3 * cw), ch, (long)&ted[k]);
        fx = (short)(fx + 8 * cw);
    }
    ub[MAXPENS + MAXEXTRA] = (USERBLK){ draw_swatch, -1 };
    o_preview = add(G_USERDEF, 0, (short)(W - 8 * cw), (short)(y - ch / 2), (short)(6 * cw), (short)(2 * ch),
                    (long)&ub[MAXPENS + MAXEXTRA]);
    y = (short)(y + 2 * ch);
    o_none = -1;
    if (with_none)
        o_none = add(G_BUTTON, OF_SELECTABLE | OF_EXIT, (short)(2 * cw), y, (short)(12 * cw), ch,
                     (long)A_("No colour"));
    o_ok = add(G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT, (short)(W - 22 * cw), y, (short)(9 * cw), ch,
               (long)A_("OK"));
    o_cancel = add(G_BUTTON, OF_SELECTABLE | OF_EXIT, (short)(W - 11 * cw), y, (short)(9 * cw), ch,
                   (long)A_("Cancel"));
    t[o_cancel].ob_flags |= OF_LASTOB;
    t[CS_BOX].ob_height = (short)(y + 2 * ch);
    (void)pens_only;
}

/* the colour selector: *pen (OT_COLOR_PEN: a pen chosen, -2 "no colour" with OT_COLOR_NONE) or *rgb (0xRRGGBB) in
 * and out; extra the caller's own colours (0xRRGGBB, up to 16), npens the pens offered (0: all the screen has);
 * 1 if one was chosen, 0 cancelled */
short ot_color_do(const char *title_, short flags, short *pen, long *rgb, const long *extra, short nextra_,
                  short npens)
{
    short vh = aes_screen_handle(), out[57];
    int pens_only = (flags & OT_COLOR_PEN) != 0;
    vq_extnd(vh, 0, out);
    npen = out[13] > 0 && out[13] < NPENS ? out[13] : NPENS;
    if (npens > 0 && npens < npen)
        npen = npens;
    nsw = (short)(pens_only ? npen : npen + NCUBE + NGREY);
    nextra = (short)(pens_only ? 0 : nextra_ < 0 ? 0 : nextra_ > MAXEXTRA ? MAXEXTRA : nextra_);
    for (short k = 0; k < npen; k++) {
        short c[3];
        vq_color(vh, k, 1, c);
        rgb_of[k] = (long)(c[0] * 255 / 1000) << 16 | (long)(c[1] * 255 / 1000) << 8 | (c[2] * 255 / 1000);
    }
    if (!pens_only) {
        static const unsigned char lv[6] = { 0x00, 0x33, 0x66, 0x99, 0xCC, 0xFF };
        for (short k = 0; k < NCUBE; k++)
            rgb_of[npen + k] = (long)lv[k / 36] << 16 | (long)lv[(k / 6) % 6] << 8 | lv[k % 6];
        for (short k = 0; k < NGREY; k++) {
            long v = 8 + k * 14;
            rgb_of[npen + NCUBE + k] = v << 16 | v << 8 | v;
        }
    }
    for (short k = 0; k < nextra; k++)
        rgb_of[nsw + k] = extra[k] & 0xFFFFFF;
    snprintf(title, sizeof(title), "%s", title_ && *title_ ? title_ : A_("Colour"));
    cur_pen = pens_only && pen ? *pen : -1;
    cur_rgb = cur_pen >= 0 && cur_pen < npen ? rgb_of[cur_pen] : rgb ? *rgb & 0xFFFFFF : 0;
    fields_of(cur_rgb);
    build(pens_only, (flags & OT_COLOR_NONE) != 0, !pens_only);

    short x, y, w, h, chosen = 0;
    aes_form_center(t, &x, &y, &w, &h);
    aes_form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    aes_objc_draw(t, ROOT, MAX_DEPTH, (short)(x - 3), (short)(y - 3), (short)(w + 6), (short)(h + 6));
    for (;;) {
        short r = aes_form_do(t, pens_only ? 0 : o_field[0]);
        int twice = (r & 0x8000) != 0;
        r &= 0x7FFF;
        if (r >= CS_PEN0 && r < CS_PEN0 + nsw + nextra) {      /* a swatch: chosen; twice, taken */
            short i = (short)(r - CS_PEN0);
            cur_pen = i < npen ? i : -1;
            cur_rgb = rgb_of[i];
            fields_of(cur_rgb);
            draw(CS_BOX);
            if (twice) {
                chosen = 1;
                break;
            }
        } else if (r == o_ok) {
            if (!pens_only)
                cur_rgb = fields_rgb(), cur_pen = -1;
            chosen = 1;
            break;
        } else if (r == o_none && o_none >= 0) {
            cur_pen = -2;
            chosen = 1;
            break;
        } else if (r == o_cancel || r < 0) {
            break;
        }
    }
    for (short k = 0; k < nobj; k++)
        t[k].ob_state &= (unsigned short)~OS_SELECTED;
    aes_form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    if (chosen) {
        if (pen)
            *pen = cur_pen;
        if (rgb)
            *rgb = cur_pen >= 0 ? rgb_of[cur_pen] : cur_rgb;
    }
    return chosen;
}
