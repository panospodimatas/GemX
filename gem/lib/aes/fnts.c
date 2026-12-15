/* GemX -- AES.SLB's font selector: MagiC's fnts_* (G5g3, design.md D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A window dialog (wdlg.c) of the program's VDI workstation's fonts: their
 * families in one list box, the chosen family's styles -- Regular, Bold,
 * Italic, Bold Italic: each a VDI font of its own, "Family Style" (D99) --
 * in another, the sizes in a third, a sample of the text the
 * program gives drawn in the font and size chosen, OK, Cancel and Set (and
 * the program's own button).  fnts_create reads the workstation's fonts
 * (vst_load_fonts, vqt_name) and keeps those font_flags ask for;
 * fnts_open shows it at a font, a size and a width ratio, fnts_evnt runs
 * it in the program's loop, fnts_do alone.  A size is a fix31 -- points
 * times 65536 -- as is the ratio (1.0 0x10000); a font is its VDI id.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"

#define MAXFONTS        96
#define FLINES          6                   /* families shown at once */
#define YLINES          6                   /* styles shown at once */
#define SLINES          6                   /* sizes shown at once */

static const short sizes[] = { 6, 7, 8, 9, 10, 11, 12, 14, 16, 18, 20, 24, 28, 32, 36, 48, 72 };
#define NSIZES          ((short)(sizeof(sizes) / sizeof(sizes[0])))

enum {
    N_BOX, N_TITLE, N_YTITLE, N_STITLE, N_FLIST, N_F0, N_FL = N_F0 + FLINES - 1, N_FUP, N_FTRACK, N_FTHUMB, N_FDOWN,
    N_YLIST, N_Y0, N_YL = N_Y0 + YLINES - 1, N_YUP, N_YTRACK, N_YTHUMB, N_YDOWN,
    N_SLIST, N_S0, N_SL = N_S0 + SLINES - 1, N_SUP, N_STRACK, N_STHUMB, N_SDOWN,
    N_SAMPLE, N_OPT, N_SET, N_CANCEL, N_OK, N_COUNT
};

struct _fnt_dialog {
    short vh, font_flags, dialog_flags, button_flags;
    short nfonts;
    struct {
        long id;
        char name[33], family[50], style[50];
        short mono, outline, fam;           /* fam: its family's index */
        int rank;                           /* its style's place in it: width, weight, slant */
    } f[MAXFONTS];
    short nfam, fam_first[MAXFONTS];        /* each family's first font */
    short cur_fam;                          /* the family shown in the styles' list */
    char sample[64], opt[24];
    OBJECT t[N_COUNT];
    char fline[FLINES][52], yline[YLINES][52], sline[SLINES][12];
    USERBLK ub;
    LBOX_ITEM fitems[MAXFONTS], yitems[MAXFONTS], sitems[NSIZES];
    DIALOG *d;
    LIST_BOX *fl, *yl, *sl;
    long id, pt, ratio;
    short button, check;                    /* what ended it, 0 not yet */
};

/* ---- the fonts ------------------------------------------------------------------------- */

static int find_font(FNT_DIALOG *fd, long id)
{
    for (int k = 0; k < fd->nfonts; k++)
        if (fd->f[k].id == id)
            return k;
    return -1;
}

FNT_DIALOG *aes_fnts_create(short vh, short no_fonts, short font_flags, short dialog_flags, const char *sample,
                            const char *opt_button)
{
    FNT_DIALOG *fd = calloc(1, sizeof(*fd));
    if (!fd)
        return NULL;
    fd->vh = vh, fd->font_flags = font_flags, fd->dialog_flags = dialog_flags;
    snprintf(fd->sample, sizeof(fd->sample), "%s", sample ? sample : "The quick brown fox");
    snprintf(fd->opt, sizeof(fd->opt), "%s", opt_button ? opt_button : "");
    short n = (short)(1 + (no_fonts ? no_fonts : vst_load_fonts(vh, 0)));
    for (short k = 1; k <= n && fd->nfonts < MAXFONTS; k++) {
        char name[33] = "";
        short id = vqt_name(vh, k, name);
        if (id <= 0 || !name[0])
            continue;
        /* its family and style as the font has them -- Thin, Light, Medium, SemiBold, Condensed ... (D99) --
         * and whether it is monospaced, else (a .FNT) an i as wide as a W */
        char xfam[50] = "", xsty[50] = "";
        short wt = 400, wd = 5, it = 0, mono = -1, outline = 1;
        vqt_xname(vh, k, xfam, xsty, &wt, &wd, &it, &mono);
        if (mono < 0) {
            short cw, ch, bw, bh, wi, wW, l, r;
            vst_font(vh, id);
            vst_point(vh, 12, &cw, &ch, &bw, &bh);
            vqt_width(vh, 'i', &wi, &l, &r);
            vqt_width(vh, 'W', &wW, &l, &r);
            mono = wi == wW;
        }
        if ((font_flags & (FNTS_MONO | FNTS_PROP)) && !((font_flags & FNTS_MONO) && mono) &&
            !((font_flags & FNTS_PROP) && !mono))
            continue;
        fd->f[fd->nfonts].id = id;
        name[32] = 0;
        strcpy(fd->f[fd->nfonts].name, name);
        fd->f[fd->nfonts].mono = mono, fd->f[fd->nfonts].outline = outline;
        memcpy(fd->f[fd->nfonts].family, xfam, sizeof(xfam));
        memcpy(fd->f[fd->nfonts].style, xsty, sizeof(xsty));
        if (!fd->f[fd->nfonts].family[0])
            snprintf(fd->f[fd->nfonts].family, sizeof(fd->f[0].family), "%s", name);
        if (!fd->f[fd->nfonts].style[0])
            snprintf(fd->f[fd->nfonts].style, sizeof(fd->f[0].style), "Regular");
        fd->f[fd->nfonts].rank = (wd == 5 ? 0 : wd) * 2000 + wt * 2 + it;   /* normal width first */
        fd->nfonts++;
    }
    vst_font(vh, 1);
    /* the families, in the order they come */
    for (short k = 0; k < fd->nfonts; k++) {
        short j = 0;
        while (j < fd->nfam && strcmp(fd->f[fd->fam_first[j]].family, fd->f[k].family))
            j++;
        if (j == fd->nfam)
            fd->fam_first[fd->nfam++] = k;
        fd->f[k].fam = j;
    }
    /* each family's fonts together, by width, weight and slant -- Thin to Black, each upright before its italic:
     * the order of the styles' list and fnts_get_style */
    for (short k = 1; k < fd->nfonts; k++)
        for (short j = k; j > 0 && (fd->f[j - 1].fam > fd->f[j].fam ||
                                    (fd->f[j - 1].fam == fd->f[j].fam && fd->f[j - 1].rank > fd->f[j].rank)); j--) {
            typeof(fd->f[0]) t = fd->f[j];
            fd->f[j] = fd->f[j - 1], fd->f[j - 1] = t;
        }
    for (short k = fd->nfonts - 1; k >= 0; k--)
        fd->fam_first[fd->f[k].fam] = k;
    return fd;
}

short aes_fnts_delete(FNT_DIALOG *fd, short vh)
{
    (void)vh;
    if (!fd)
        return 0;
    if (fd->d)
        aes_fnts_close(fd, NULL, NULL);
    free(fd);
    return 1;
}

short aes_fnts_get(short what, FNT_DIALOG *fd, long id, short index, char *a, char *b, char *c, long *lout,
                   short *s1, short *s2)
{
    int k = fd ? find_font(fd, id) : -1;
    if (k < 0)
        return 0;
    switch (what) {
    case 0: {                               /* fnts_get_no_styles: its family's fonts (D99) */
        short n = 0;
        for (short j = 0; j < fd->nfonts; j++)
            n += fd->f[j].fam == fd->f[k].fam;
        return n;
    }
    case 1: {                               /* fnts_get_style(index): its family's index-th font's id (1 the first) */
        short n = 0;
        *lout = 0;
        for (short j = 0; j < fd->nfonts; j++)
            if (fd->f[j].fam == fd->f[k].fam && ++n == index) {
                *lout = fd->f[j].id;
                break;
            }
        return 1;
    }
    case 2:                                 /* fnts_get_name(full, family, style) */
        if (a)
            strcpy(a, fd->f[k].name);
        if (b)
            strcpy(b, fd->f[k].family);
        if (c)
            strcpy(c, fd->f[k].style);
        return 1;
    case 3:                                 /* fnts_get_info(mono, outline) */
        if (s1)
            *s1 = fd->f[k].mono;
        if (s2)
            *s2 = fd->f[k].outline;
        return 1;
    default:
        return 0;
    }
}

/* ---- the dialog ---------------------------------------------------------------------------- */

static short set_font(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, short obj, void *ud, GRECT *r, short first)
{
    (void)b, (void)r, (void)first;
    FNT_DIALOG *fd = ud;
    snprintf(t[obj].ob_spec.free_string, 52, " %s", it ? fd->f[it->data1].family : "");
    return obj;
}

static short set_style(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, short obj, void *ud, GRECT *r, short first)
{
    (void)b, (void)r, (void)first;
    FNT_DIALOG *fd = ud;
    snprintf(t[obj].ob_spec.free_string, 52, " %s", it ? fd->f[it->data1].style : "");
    return obj;
}

/* the styles' list: the family fam's fonts, the one whose style is `want` (else the first) selected */
static void styles_of(FNT_DIALOG *fd, short fam, const char *want)
{
    short n = 0, pick = -1;
    for (short j = 0; j < fd->nfonts; j++)
        if (fd->f[j].fam == fam) {
            if (pick < 0 || (want && !strcmp(fd->f[j].style, want)))
                pick = j;
            fd->yitems[n] = (LBOX_ITEM){ NULL, 0, j, NULL, NULL };
            if (n)
                fd->yitems[n - 1].next = &fd->yitems[n];
            n++;
        }
    for (short i = 0; i < n; i++)
        fd->yitems[i].selected = fd->yitems[i].data1 == pick;
    fd->cur_fam = fam;
    if (pick >= 0)
        fd->id = fd->f[pick].id;
}

static short set_size(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, short obj, void *ud, GRECT *r, short first)
{
    (void)b, (void)r, (void)first, (void)ud;
    if (it)
        snprintf(t[obj].ob_spec.free_string, 12, " %d", it->data1);
    else
        t[obj].ob_spec.free_string[0] = 0;
    return obj;
}

/* GEMTRACE (the gates'): where the lists' rows are and what they show, and where OK is -- the gates click them as
 * the alerts' buttons (form.c) */
static void trace_rows(OBJECT *t, short first, int lines, const char *what)
{
    for (int k = 0; k < lines; k++) {
        const char *s = t[first + k].ob_spec.free_string;
        while (*s == ' ')
            s++;
        if (!*s)
            continue;
        short x, y;
        aes_objc_offset(t, (short)(first + k), &x, &y);
        printf("AES: fonts %s row %d \"%s\" at %d,%d\n", what, k, s, x + 24, y + 8);
    }
}

static void trace(FNT_DIALOG *fd, int all)
{
    if (!getenv("GEMTRACE") || !fd->d)
        return;
    if (all)
        trace_rows(fd->t, N_F0, FLINES, "family");
    trace_rows(fd->t, N_Y0, YLINES, "style");
    if (all) {
        trace_rows(fd->t, N_S0, SLINES, "size");
        short x, y;
        aes_objc_offset(fd->t, N_OK, &x, &y);
        printf("AES: fonts OK at %d,%d\n", x + fd->t[N_OK].ob_width / 2, y + fd->t[N_OK].ob_height / 2);
    }
    fflush(stdout);
}

static void redraw_sample(FNT_DIALOG *fd)
{
    if (fd->d)
        aes_wdlg_redraw(fd->d, NULL, N_SAMPLE, 0);
}

static void slct_font(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, void *ud, short obj, short last)
{
    (void)b, (void)t, (void)obj, (void)last;
    FNT_DIALOG *fd = ud;
    int k = find_font(fd, fd->id);
    styles_of(fd, fd->f[it->data1].fam, k >= 0 ? fd->f[k].style : NULL);   /* the same style, if it has it */
    if (fd->yl) {
        aes_lbox_set(1, fd->yl, 0, fd->yitems);
        aes_lbox_update(fd->yl, NULL);
    }
    trace(fd, 0);                           /* (the styles' rows now the family's) */
    redraw_sample(fd);
}

static void slct_style(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, void *ud, short obj, short last)
{
    (void)b, (void)t, (void)obj, (void)last;
    FNT_DIALOG *fd = ud;
    fd->id = fd->f[it->data1].id;
    redraw_sample(fd);
}

static void slct_size(LIST_BOX *b, OBJECT *t, LBOX_ITEM *it, void *ud, short obj, short last)
{
    (void)b, (void)t, (void)obj, (void)last;
    FNT_DIALOG *fd = ud;
    fd->pt = (long)it->data1 << 16;
    redraw_sample(fd);
}

/* the sample: the text in the font and size chosen, clipped to its box */
static short draw_sample(PARMBLK *pb)
{
    FNT_DIALOG *fd = (FNT_DIALOG *)pb->pb_parm;
    short vh = aes_screen_handle();
    short clip[4] = { pb->pb_xc, pb->pb_yc, (short)(pb->pb_xc + pb->pb_wc - 1), (short)(pb->pb_yc + pb->pb_hc - 1) };
    vs_clip(vh, 1, clip);
    short box[4] = { pb->pb_x, pb->pb_y, (short)(pb->pb_x + pb->pb_w - 1), (short)(pb->pb_y + pb->pb_h - 1) };
    vsf_color(vh, WHITE);
    vsf_interior(vh, FIS_SOLID);
    vswr_mode(vh, MD_REPLACE);
    v_bar(vh, box);
    short cw, ch, bw, bh, ha, va;
    vst_font(vh, (short)(fd->id ? fd->id : 1));
    vst_point(vh, (short)(fd->pt >> 16 ? fd->pt >> 16 : 10), &cw, &ch, &bw, &bh);
    vst_color(vh, BLACK);
    vst_effects(vh, 0);
    vst_alignment(vh, 0, 5, &ha, &va);
    vswr_mode(vh, MD_TRANS);
    v_gtext(vh, (short)(pb->pb_x + 4), (short)(pb->pb_y + 4), fd->sample);
    vswr_mode(vh, MD_REPLACE);
    vst_font(vh, 1);
    vs_clip(vh, 0, clip);
    return 0;
}

static short handler(DIALOG *d, EVNT *ev, short obj, short clicks, void *data)
{
    (void)ev, (void)clicks, (void)data;
    FNT_DIALOG *fd = wdlg_get_udata(d);
    if (obj == HNDL_CLSD) {
        fd->button = FNTS_CANCEL;
        return 0;
    }
    if (obj < 0)
        return 1;
    switch (obj) {
    case N_OK:
        fd->button = FNTS_OK;
        return 0;
    case N_CANCEL:
        fd->button = FNTS_CANCEL;
        return 0;
    case N_SET:
        fd->button = FNTS_SET;
        return 0;
    case N_OPT:
        fd->button = FNTS_OPT;
        return 0;
    }
    if (fd->fl)
        aes_lbox_do(fd->fl, (short)(obj | (clicks > 1 ? 0x8000 : 0)));
    if (fd->yl)
        aes_lbox_do(fd->yl, (short)(obj | (clicks > 1 ? 0x8000 : 0)));
    if (fd->sl)
        aes_lbox_do(fd->sl, (short)(obj | (clicks > 1 ? 0x8000 : 0)));
    return 1;
}

static void build(FNT_DIALOG *fd)
{
    OBJECT *t = fd->t;
    const int W = 480, H = 240, FX = 8, FW = 176, YX = FX + FW + 24, YW = 152, SX = YX + YW + 24, SW = 64;
    t[N_BOX] = (OBJECT){ -1, N_TITLE, N_OK, G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, W, H };
    t[N_TITLE] = (OBJECT){ N_YTITLE, -1, -1, G_STRING, 0, 0, { .free_string = A_("Font") }, FX, 4, 64, 16 };
    t[N_YTITLE] = (OBJECT){ N_STITLE, -1, -1, G_STRING, 0, 0, { .free_string = A_("Style") }, YX, 4, 64, 16 };
    t[N_STITLE] = (OBJECT){ N_FLIST, -1, -1, G_STRING, 0, 0, { .free_string = A_("Size") }, SX, 4, 48, 16 };
#define LIST(L, L0, LN, UP, TRACK, THUMB, DOWN, NEXT, X, WD, LINES, TEXT)                                         \
    t[L] = (OBJECT){ UP, L0, LN, G_BOX, 0, 0, { .index = (1L << 16) | 0x1170 }, X, 24, WD, LINES * 16 };          \
    for (int k = 0; k < LINES; k++)                                                                               \
        t[L0 + k] = (OBJECT){ (short)(k + 1 < LINES ? L0 + k + 1 : L), -1, -1, G_STRING, OF_TOUCHEXIT, 0,         \
                              { .free_string = TEXT[k] }, 0, (short)(k * 16), WD, 16 };                            \
    t[UP] = (OBJECT){ TRACK, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = (0x01L << 24) | (1L << 16) | 0x1180 }, \
                      X + WD, 24, 16, 16 };                                                                        \
    t[TRACK] = (OBJECT){ DOWN, THUMB, THUMB, G_BOX, OF_TOUCHEXIT, 0, { .index = (1L << 16) | 0x1111 },            \
                         X + WD, 40, 16, (LINES - 2) * 16 };                                                       \
    t[THUMB] = (OBJECT){ TRACK, -1, -1, G_BOX, OF_TOUCHEXIT | OF_FL3DACT, 0, { .index = (1L << 16) | 0x1170 },     \
                         0, 0, 16, 16 };                                                                           \
    t[DOWN] = (OBJECT){ NEXT, -1, -1, G_BOXCHAR, OF_TOUCHEXIT, 0, { .index = (0x02L << 24) | (1L << 16) | 0x1180 },\
                        X + WD, 24 + (LINES - 1) * 16, 16, 16 }
    LIST(N_FLIST, N_F0, N_FL, N_FUP, N_FTRACK, N_FTHUMB, N_FDOWN, N_YLIST, FX, FW, FLINES, fd->fline);
    LIST(N_YLIST, N_Y0, N_YL, N_YUP, N_YTRACK, N_YTHUMB, N_YDOWN, N_SLIST, YX, YW, YLINES, fd->yline);
    LIST(N_SLIST, N_S0, N_SL, N_SUP, N_STRACK, N_STHUMB, N_SDOWN, N_SAMPLE, SX, SW, SLINES, fd->sline);
#undef LIST
    fd->ub = (USERBLK){ draw_sample, (long)(uintptr_t)fd };
    t[N_SAMPLE] = (OBJECT){ N_OPT, -1, -1, G_USERDEF, 0, 0, { .userblk = &fd->ub }, 8, 132, W - 16, 64 };
    t[N_OPT] = (OBJECT){ N_SET, -1, -1, G_BUTTON, (unsigned short)(OF_SELECTABLE | OF_EXIT | (fd->opt[0] ? 0 : OF_HIDETREE)), 0,
                         { .free_string = fd->opt }, 8, 212, 88, 16 };
    t[N_SET] = (OBJECT){ N_CANCEL, -1, -1, G_BUTTON,
                         (unsigned short)(OF_SELECTABLE | OF_EXIT | ((fd->button_flags & FNTS_BSET) ? 0 : OF_HIDETREE)), 0,
                         { .free_string = A_("Set") }, W - 288, 212, 80, 16 };
    t[N_CANCEL] = (OBJECT){ N_OK, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, { .free_string = A_("Cancel") }, W - 192, 212, 80, 16 };
    t[N_OK] = (OBJECT){ N_BOX, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                        { .free_string = A_("OK") }, W - 96, 212, 80, 16 };
}

short aes_fnts_open(FNT_DIALOG *fd, short button_flags, short x, short y, long id, long pt, long ratio)
{
    if (!fd || fd->d)
        return 0;
    fd->button_flags = button_flags;
    fd->id = id, fd->pt = pt, fd->ratio = ratio, fd->button = 0, fd->check = 0;
    build(fd);
    int at = find_font(fd, id);
    short fam = at >= 0 ? fd->f[at].fam : 0;
    for (short j = 0; j < fd->nfam; j++)
        fd->fitems[j] = (LBOX_ITEM){ j + 1 < fd->nfam ? &fd->fitems[j + 1] : NULL, j == fam, fd->fam_first[j], NULL,
                                     NULL };
    if (fd->nfam)
        styles_of(fd, fam, at >= 0 ? fd->f[at].style : NULL);
    fd->id = id ? (at >= 0 ? id : fd->id) : fd->id;
    for (short k = 0; k < NSIZES; k++)
        fd->sitems[k] = (LBOX_ITEM){ k + 1 < NSIZES ? &fd->sitems[k + 1] : NULL, (long)sizes[k] << 16 == pt, sizes[k],
                                     NULL, NULL };
    fd->d = aes_wdlg_create(handler, fd->t, fd, 0, NULL, 0);
    if (!fd->d)
        return 0;
    short fctrl[5] = { N_FLIST, N_FUP, N_FDOWN, N_FTRACK, N_FTHUMB }, fobjs[FLINES];
    short yctrl[5] = { N_YLIST, N_YUP, N_YDOWN, N_YTRACK, N_YTHUMB }, yobjs[YLINES];
    for (int k = 0; k < YLINES; k++)
        yobjs[k] = (short)(N_Y0 + k);
    short sctrl[5] = { N_SLIST, N_SUP, N_SDOWN, N_STRACK, N_STHUMB }, sobjs[SLINES];
    for (int k = 0; k < FLINES; k++)
        fobjs[k] = (short)(N_F0 + k);
    for (int k = 0; k < SLINES; k++)
        sobjs[k] = (short)(N_S0 + k);
    fd->fl = aes_lbox_create(fd->t, slct_font, set_font, fd->nfam ? fd->fitems : NULL, FLINES, 0, fctrl, fobjs,
                             LBOX_VERT | LBOX_SNGL, 0, fd, fd->d, 0, 0, 0, 0);
    fd->yl = aes_lbox_create(fd->t, slct_style, set_style, fd->nfam ? fd->yitems : NULL, YLINES, 0, yctrl, yobjs,
                             LBOX_VERT | LBOX_SNGL, 0, fd, fd->d, 0, 0, 0, 0);
    fd->sl = aes_lbox_create(fd->t, slct_size, set_size, fd->sitems, SLINES, 0, sctrl, sobjs, LBOX_VERT | LBOX_SNGL, 0,
                             fd, fd->d, 0, 0, 0, 0);
    short h = aes_wdlg_open(fd->d, A_("Fonts"), NAME | MOVER | CLOSER, x, y, 0, NULL);
    if (h > 0)
        trace(fd, 1);
    return h;
}

short aes_fnts_close(FNT_DIALOG *fd, short *x, short *y)
{
    if (!fd || !fd->d)
        return 0;
    aes_wdlg_close(fd->d, x, y);
    aes_lbox_delete(fd->fl);
    aes_lbox_delete(fd->yl);
    aes_lbox_delete(fd->sl);
    aes_wdlg_delete(fd->d);
    fd->d = NULL, fd->fl = fd->yl = fd->sl = NULL;
    return 1;
}

short aes_fnts_update(FNT_DIALOG *fd, short button_flags, long id, long pt, long ratio)
{
    if (!fd)
        return 0;
    fd->button_flags = button_flags, fd->id = id, fd->pt = pt, fd->ratio = ratio;
    redraw_sample(fd);
    return 1;
}

/* the dialog's events: 0 once a button ended it (button, the font, the size, the ratio out) */
short aes_fnts_evnt(FNT_DIALOG *fd, EVNT *ev, short *button, short *check, long *id, long *pt, long *ratio)
{
    if (!fd || !fd->d)
        return 0;
    if (aes_wdlg_evnt(fd->d, ev))
        return 1;
    if (button)
        *button = fd->button;
    if (check)
        *check = fd->check;
    if (id)
        *id = fd->id;
    if (pt)
        *pt = fd->pt;
    if (ratio)
        *ratio = fd->ratio;
    return 0;
}

short aes_fnts_do(FNT_DIALOG *fd, short button_flags, long id_in, long pt_in, long ratio_in, short *check, long *id,
                  long *pt, long *ratio)
{
    if (!aes_fnts_open(fd, button_flags, -1, -1, id_in, pt_in, ratio_in))
        return 0;
    short button = FNTS_CANCEL;
    for (;;) {
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ev.msg, 0,
                               &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
        if (!aes_fnts_evnt(fd, &ev, &button, check, id, pt, ratio))
            break;
    }
    aes_fnts_close(fd, NULL, NULL);
    return button;
}
