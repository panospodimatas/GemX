/* GemX -- the Desktop: the appearance, the language and the keyboard, Settings (from desktop.c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include "desktop_i.h"
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

OBJECT dlg[64];
int ndlg;

/* an object put in the dialog, the last of its parent's children */
short dl_add(short parent, unsigned short type, unsigned short flags, unsigned short state, OBSPEC spec,
                    short x, short y, short w, short h)
{
    short i = (short)ndlg++;
    dlg[i] = (OBJECT){ -1, -1, -1, type, flags, state, spec, x, y, w, h };
    if (parent >= 0) {
        if (dlg[parent].ob_head < 0)
            dlg[parent].ob_head = i;
        else
            dlg[dlg[parent].ob_tail].ob_next = i;
        dlg[parent].ob_tail = i;
        dlg[i].ob_next = parent;
    }
    return i;
}

/* the desktop's colours (the user's, 2026-11-11): the theme's own, or one of these, each with its labels' colour so
 * they stay readable -- muted ST green TOS4's own */
#define DESK_COLS       7
static const struct { const char *name, *bg, *fg; } desk_cols[DESK_COLS] = {
    { N_("Theme's default"), "", "" },
    { N_("Muted ST green"), "#3c7d4e", "#ffffff" },
    { N_("Teal"), "#00737e", "#000000" },
    { N_("Slate blue"), "#3a5a8c", "#ffffff" },
    { N_("Steel grey"), "#5f6f7a", "#ffffff" },
    { N_("Midnight navy"), "#2f3e5c", "#ffffff" },
    { N_("Classic ST green"), "#20a020", "#000000" },
};

/* B14b: the editor's and terminal's font and colour scheme in Appearance -- the schemes (theme_colors_list's, "theme"
 * the theme's own look), the one shown in the preview, the font chosen (THEME.INF's mono-font) */
#define COLORS_MAX      10
static char scheme_names[COLORS_MAX][32], scheme_labels[COLORS_MAX][32], mono_label[80];
static const char *preview_scheme = "";
static USERBLK preview_ub;

/* a font's VDI id by its family, its regular face's (0: none, the selector's first) */
static long mono_id(FNT_DIALOG *fd, const char *family)
{
    long best = 0;
    short n = (short)(1 + vst_load_fonts(vh, 0));
    for (short k = 1; k <= n && *family; k++) {
        char name[33] = "", full[80] = "", fam[80] = "", sty[80] = "";
        short id = vqt_name(vh, k, name);
        if (id <= 0 || !fnts_get_name(fd, id, full, fam, sty) || strcasecmp(fam, family))
            continue;
        if (!best || !strcasecmp(sty, "Regular"))
            best = id;
    }
    return best;
}

/* the font selector, fixed-pitch fonts only (FNTS_MONO; AESXCL's TFontDialog with AX_FDFIXEDPITCHONLY, B14a's):
 * font, "Fira Code 10" (parse_font's FAMILY [STYLE] POINTS), in and out; 1 when chosen */
static int mono_dialog(char *font, size_t n)
{
    FNT_DIALOG *fd = fnts_create(vh, 0, FNTS_MONO, FNTS_3D, "0O 1lI {}[] -> != => fi", NULL);
    if (!fd)
        return 0;
    char fam[64] = "";
    const char *sp = strrchr(font, ' ');
    int pts = sp ? atoi(sp + 1) : 10;
    snprintf(fam, sizeof(fam), "%.*s", sp ? (int)(sp - font) : (int)strlen(font), font);
    long id = mono_id(fd, fam), pt = (long)(pts > 0 ? pts : 10) << 16, ratio = 1L << 16, id2 = id, pt2 = pt, r2 = ratio;
    short check = 0;
    if (T)
        T->fonts_shown++;
    int ok = fnts_do(fd, FNTS_SNAME | FNTS_SSTYLE | FNTS_SSIZE, id, pt, ratio, &check, &id2, &pt2, &r2) == FNTS_OK;
    if (ok) {
        char full[80] = "", family[80] = "", style[80] = "";
        ok = fnts_get_name(fd, id2, full, family, style) && family[0];
        if (ok)
            snprintf(font, n, "%s%s%s %d", family, *style && strcasecmp(style, "Regular") ? " " : "",
                     strcasecmp(style, "Regular") ? style : "", (int)((pt2 + 0x8000) >> 16));
    }
    fnts_delete(fd, vh);
    return ok;
}

/* the preview: a few lines of C on the scheme's editor colours, a prompt and the sixteen on its terminal's, in the
 * font chosen -- on pens of the Desktop's own workstation (16-47), a truecolor screen's alone */
static short draw_preview(PARMBLK *pb)
{
    struct theme_colors c;
    short wo[57], d, clip[4] = { pb->pb_xc, pb->pb_yc, (short)(pb->pb_xc + pb->pb_wc - 1),
                                 (short)(pb->pb_yc + pb->pb_hc - 1) };
    vq_extnd(vh, 1, wo);
    const int own = wo[4] > 8;
    theme_colors_resolve(look(), preview_scheme, &c);
    struct theme_rgba pens[13] = { c.ground, c.margin, c.margin_ink, c.caretline, c.ink, c.preprocessor, c.comment,
                                   c.keyword, c.string, c.number, c.term_ground, c.term_ink, c.term_cursor };
    for (int k = 0; own && k < 29; k++) {
        struct theme_rgba v = k < 13 ? pens[k] : c.term[k - 13];
        short rgb[3] = { (short)((v.r * 1000 + 127) / 255), (short)((v.g * 1000 + 127) / 255),
                         (short)((v.b * 1000 + 127) / 255) };
        vs_color(vh, (short)(16 + k), rgb);
    }
#define PEN(k) ((short)(own ? 16 + (k) : ((k) == 0 || (k) == 10 ? WHITE : BLACK)))
    vs_clip(vh, 1, clip);
    vswr_mode(vh, MD_REPLACE);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    const short x = pb->pb_x, y = pb->pb_y, w = pb->pb_w, eh = (short)(pb->pb_h * 6 / 10);
    short r[4] = { x, y, (short)(x + w - 1), (short)(y + eh - 1) };
    vsf_color(vh, PEN(0));
    vr_recfl(vh, r);
    short m[4] = { x, y, (short)(x + 23), (short)(y + eh - 1) };
    vsf_color(vh, PEN(1));
    vr_recfl(vh, m);
    short cl[4] = { (short)(x + 24), (short)(y + 4 + 16), (short)(x + w - 1), (short)(y + 4 + 32 - 1) };
    vsf_color(vh, PEN(3));
    vr_recfl(vh, cl);
    /* the font chosen (at 10 points, the preview's lines), if the VDI has it; else the system font */
    short f = 1, n = (short)(1 + vst_load_fonts(vh, 0));
    char fam[64];
    snprintf(fam, sizeof(fam), "%s", mono_label);
    char *sp = strrchr(fam, ' ');
    if (sp)
        *sp = 0;
    for (short k = 2; k <= n; k++) {
        char name[33] = "";
        short id = vqt_name(vh, k, name);
        if (!strncasecmp(name, fam, strlen(fam)) && !strstr(name + strlen(fam), "Bold") &&
            !strstr(name + strlen(fam), "Italic")) {
            f = id;
            break;
        }
    }
    vst_font(vh, f);
    vst_point(vh, 10, &d, &d, &d, &d);
    vst_alignment(vh, 0, 5, &d, &d);
    vswr_mode(vh, MD_TRANS);
    /* the lines, token by token: each its pen */
    static const struct { short line, pen; const char *s; } toks[] = {
        { 0, 5, "#include <stdio.h>" }, { 1, 6, "/* colours */" }, { 2, 7, "int " }, { 2, 4, "main(void) {" },
        { 3, 7, "  return " }, { 3, 8, "\"hi\"" }, { 3, 4, ", " }, { 3, 9, "42" }, { 3, 4, ";" }, { 4, 4, "}" },
    };
    short tx = 0, last = -1;
    for (size_t k = 0; k < sizeof(toks) / sizeof(toks[0]); k++) {
        if (toks[k].line != last) {
            char num[4];
            snprintf(num, sizeof(num), "%d", toks[k].line + 1);
            vst_color(vh, PEN(2));
            v_gtext(vh, (short)(x + 6), (short)(y + 4 + toks[k].line * 16), num);
            tx = (short)(x + 30), last = toks[k].line;
        }
        short ext[8];
        vst_color(vh, PEN(toks[k].pen));
        v_gtext(vh, tx, (short)(y + 4 + toks[k].line * 16), toks[k].s);
        vqt_extent(vh, toks[k].s, ext);
        tx = (short)(tx + ext[2] - ext[0]);
    }
    /* the terminal: a prompt, the cursor, the sixteen */
    vswr_mode(vh, MD_REPLACE);
    short tr[4] = { x, (short)(y + eh), (short)(x + w - 1), (short)(y + pb->pb_h - 1) };
    vsf_color(vh, PEN(10));
    vr_recfl(vh, tr);
    vswr_mode(vh, MD_TRANS);
    vst_color(vh, PEN(11));
    v_gtext(vh, (short)(x + 6), (short)(y + eh + 4), "$ ls");
    short ext[8];
    vqt_extent(vh, "$ ls ", ext);
    short cu[4] = { (short)(x + 6 + ext[2] - ext[0]), (short)(y + eh + 4), (short)(x + 6 + ext[2] - ext[0] + 7),
                    (short)(y + eh + 4 + 15) };
    vswr_mode(vh, MD_REPLACE);
    vsf_color(vh, PEN(12));
    vr_recfl(vh, cu);
    for (int k = 0; k < 16; k++) {
        short sx = (short)(x + 6 + (k % 8) * 18), sy = (short)(y + eh + 24 + (k / 8) * 14);
        short sq[4] = { sx, sy, (short)(sx + 15), (short)(sy + 11) };
        vsf_color(vh, own ? (short)(29 + k) : (k & 1 ? BLACK : WHITE));
        vr_recfl(vh, sq);
    }
#undef PEN
    vst_font(vh, 1);                        /* as the Desktop's drawing expects them (desktop.c's labels) */
    vst_alignment(vh, 0, 0, &d, &d);
    vswr_mode(vh, MD_REPLACE);
    vs_clip(vh, 0, clip);
    return 0;
}

/* Options/Appearance: the themes (theme_list's, a variant chosen through
 * its theme), light or dark; OK saves the choice in ~/.config/gemx/THEME.INF and
 * asks GEM.PRG to read it again -- every program is told (AP_THEME) and
 * the screen drawn again */
void appearance(void)
{
    static struct theme_entry list[APPEAR_MAX];
    char *title = _("Appearance"), *s_theme = _("Theme"), *s_scheme = _("Light or dark"), *s_light = _("Light"),
         *s_dark = _("Dark"), *s_cancel = _("Cancel"), *s_ok = _("OK");
    int n = theme_list(theme_dir(), list, APPEAR_MAX);
    char cur[64], sch[64], acc[64];
    theme_chosen(cur, sch, acc, sizeof(cur));
    /* the accents (G7d): the theme's own, or one of GNOME's */
    static const char *const accents[10] = { "", "blue", "teal", "green", "yellow", "orange", "red", "pink",
                                             "purple", "slate" };
    const char *accent_words[10] = { _("Default"), _("Blue"), _("Teal"), _("Green"), _("Yellow"), _("Orange"),
                                     _("Red"), _("Pink"), _("Purple"), _("Slate") };
    /* the text size of GTK's programs (D19, N8d): THEME.INF's font, Noto Sans at it */
    static const char *const sizes[4] = { "9", "10", "11", "12" };
    char fnow[128];
    theme_chosen_font(fnow, sizeof(fnow));
    const char *fpt = strrchr(fnow, ' ');
    fpt = fpt ? fpt + 1 : "10";
    char dbg[32], dfg[32];
    theme_desktop_from(theme_user_file(), dbg, dfg, sizeof(dbg));
    int dnow = 0;                                   /* the theme's own unless one of them was chosen */
    for (int k = 1; k < DESK_COLS; k++)
        if (*dbg && !strcasecmp(dbg, desk_cols[k].bg))
            dnow = k;
    /* B14b: the editor's and terminal's font and colours, a column of their own on the right */
    char mono[128], cnow[64];
    theme_chosen_mono(mono, sizeof(mono), cnow, sizeof(cnow));
    const char *mono_was = mono;
    if (!*mono)                                     /* none chosen: the theme's font.mono */
        snprintf(mono_label, sizeof(mono_label), "%s %d", look()->font[TF_MONO].family, look()->font[TF_MONO].points);
    else
        snprintf(mono_label, sizeof(mono_label), "%s", mono);
    int ns = theme_colors_list(scheme_names, COLORS_MAX), snow = 0;
    for (int k = 0; k < ns; k++) {
        if (!strcmp(scheme_names[k], "theme"))
            snprintf(scheme_labels[k], sizeof(scheme_labels[k]), "%s", _("Theme's own"));
        else
            theme_colors_label(scheme_names[k], scheme_labels[k], sizeof(scheme_labels[k]));
        if (*cnow && !strcasecmp(cnow, scheme_names[k]))
            snow = k;
    }
    preview_scheme = scheme_names[snow];
    const short RX = 356, srows = (short)((ns + 1) / 2), py = (short)(114 + srows * 26 + 8), ph = 140;
    short w = 680, h = (short)(150 + n * 26 + 22 + 3 * 26 + 8 + 52 + 22 + 4 * 26 + 6), x, y, bw, bh;
    if (h < py + ph + 52)
        h = (short)(py + ph + 52);
    ndlg = 0;
    short root = dl_add(-1, G_BOX, 0, OS_OUTLINED, (OBSPEC){ .index = (1L << 16) | 0x1100 }, 0, 0, w, h);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = title }, 16, 10, 120, 18);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = s_theme }, 16, 36, 120, 18);
    short themes = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 24, 58, 200, (short)(n * 26));
    short tb[APPEAR_MAX];
    for (int k = 0; k < n; k++)
        tb[k] = dl_add(themes, G_BUTTON, OF_SELECTABLE | OF_RBUTTON,
                       !strcasecmp(list[k].name, cur) ? OS_SELECTED : 0,
                       (OBSPEC){ .free_string = list[k].label }, 0, (short)(k * 26), 160, 22);
    short sy = (short)(62 + n * 26);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = s_scheme }, 16, sy, 160, 18);
    int dark = !strcasecmp(sch, "dark");
    short schemes = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 24, (short)(sy + 22), 200, 24);
    short bl = dl_add(schemes, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, dark ? 0 : OS_SELECTED,
                      (OBSPEC){ .free_string = s_light }, 0, 0, 76, 22);
    short bd = dl_add(schemes, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, dark ? OS_SELECTED : 0,
                      (OBSPEC){ .free_string = s_dark }, 88, 0, 76, 22);
    short ay = (short)(sy + 52);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = _("Accent") }, 16, ay, 160, 18);
    short ag = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 24, (short)(ay + 22), 300, 3 * 26);
    short ab[10];
    for (int k = 0; k < 10; k++)
        ab[k] = dl_add(ag, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, !strcasecmp(acc, accents[k]) ? OS_SELECTED : 0,
                       (OBSPEC){ .free_string = (char *)accent_words[k] }, (short)((k % 4) * 76),
                       (short)((k / 4) * 26), 72, 22);
    short fy = (short)(ay + 22 + 3 * 26 + 6);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = _("Text size") }, 16, fy, 160, 18);
    short fg = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 24, (short)(fy + 22), 300, 24);
    short fb[4];
    for (int k = 0; k < 4; k++)
        fb[k] = dl_add(fg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, !strcmp(fpt, sizes[k]) ? OS_SELECTED : 0,
                       (OBSPEC){ .free_string = (char *)sizes[k] }, (short)(k * 76), 0, 72, 22);
    short dy = (short)(fy + 22 + 24 + 6);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = _("Desktop colour") }, 16, dy, 160, 18);
    short dg = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 24, (short)(dy + 22), 300, 4 * 26);
    short db[DESK_COLS];
    for (int k = 0; k < DESK_COLS; k++)
        db[k] = dl_add(dg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON, k == dnow ? OS_SELECTED : 0,
                       (OBSPEC){ .free_string = _(desk_cols[k].name) }, (short)((k % 2) * 152), (short)((k / 2) * 26),
                       148, 22);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = _("Editor and terminal font") }, RX, 36, 300, 18);
    short bf = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = mono_label },
                      (short)(RX + 8), 58, 300, 22);
    dl_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = _("Colours") }, RX, 92, 160, 18);
    short cg = dl_add(root, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, (short)(RX + 8), 114, 300, (short)(srows * 26));
    short cb[COLORS_MAX];
    for (int k = 0; k < ns; k++)                    /* (touch exit: the preview follows the one clicked) */
        cb[k] = dl_add(cg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, k == snow ? OS_SELECTED : 0,
                       (OBSPEC){ .free_string = scheme_labels[k] }, (short)((k % 2) * 152), (short)((k / 2) * 26),
                       148, 22);
    preview_ub = (USERBLK){ draw_preview, 0 };
    short pv = dl_add(root, G_USERDEF, 0, 0, (OBSPEC){ .userblk = &preview_ub }, (short)(RX + 8), py, 300, ph);
    short bc = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_cancel },
                      (short)(w - 200), (short)(h - 38), 80, 24);
    short bo = dl_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                      (OBSPEC){ .free_string = s_ok }, (short)(w - 104), (short)(h - 38), 88, 24);
    (void)bc;
    form_center(dlg, &x, &y, &bw, &bh);
    /* the screen the dialog's until it ends, as dialog_do's (deskopt.c): between its form_do's too -- the font
     * selector's window closed, the programs' windows under it are drawn again, and would be over the dialog
     * (drawn on the screen, in no window).  The mouse not held: the selector's window has to have it. */
    wind_update(BEG_UPDATE);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, bw, bh);
    objc_draw(dlg, 0, 8, x, y, bw, bh);
    if (T) {                                        /* where they are, for its gate's viewer */
        short ox, oy;
        T->appear_n = n < 8 ? n : 8;
        for (int k = 0; k < T->appear_n; k++) {
            objc_offset(dlg, tb[k], &ox, &oy);
            T->appear_btn[k] = (struct desk_rect){ ox, oy, 160, 22 };
            snprintf(T->appear_name[k], sizeof(T->appear_name[k]), "%s", list[k].label);
        }
        objc_offset(dlg, bl, &ox, &oy);
        T->appear_light = (struct desk_rect){ ox, oy, 76, 22 };
        objc_offset(dlg, bd, &ox, &oy);
        T->appear_dark = (struct desk_rect){ ox, oy, 76, 22 };
        objc_offset(dlg, bo, &ox, &oy);
        T->appear_ok = (struct desk_rect){ ox, oy, 88, 24 };
        for (int k = 0; k < 10; k++) {
            objc_offset(dlg, ab[k], &ox, &oy);
            T->accent_btn[k] = (struct desk_rect){ ox, oy, 72, 22 };
            snprintf(T->accent_name[k], sizeof(T->accent_name[k]), "%s", accents[k]);
        }
        objc_offset(dlg, bf, &ox, &oy);            /* B14b's: the font's button, the schemes' */
        T->appear_font = (struct desk_rect){ ox, oy, 300, 22 };
        T->colors_n = ns;
        for (int k = 0; k < ns; k++) {
            objc_offset(dlg, cb[k], &ox, &oy);
            T->colors_btn[k] = (struct desk_rect){ ox, oy, 148, 22 };
            snprintf(T->colors_name[k], sizeof(T->colors_name[k]), "%s", scheme_names[k]);
        }
        /* and printed, as the other dialogs' places (deskopt.c's): where to click */
        objc_offset(dlg, bf, &ox, &oy);
        printf("DESKTOP: appearance: font \"%s\" at %d,%d\n", mono_label, ox + 150, oy + 11);
        for (int k = 0; k < ns; k++) {
            objc_offset(dlg, cb[k], &ox, &oy);
            printf("DESKTOP: appearance: colors %s at %d,%d\n", scheme_names[k], ox + 12, oy + 11);
        }
        objc_offset(dlg, pv, &ox, &oy);
        printf("DESKTOP: appearance: preview at %d,%d %dx%d\n", ox, oy, dlg[pv].ob_width, dlg[pv].ob_height);
        objc_offset(dlg, bo, &ox, &oy);
        printf("DESKTOP: appearance: OK at %d,%d\n", ox + 44, oy + 12);
        fflush(stdout);
        T->appearance++;
    }
    short exit;
    int mono_new = 0;
    for (;;) {
        exit = (short)(form_do(dlg, 0) & 0x7FFF);
        if (exit == bf) {                           /* the font selector, the dialog drawn again after it */
            dlg[bf].ob_state &= (unsigned short)~OS_SELECTED;
            if (mono_dialog(mono_label, sizeof(mono_label)))
                mono_new = 1;
            if (T) {
                printf("DESKTOP: appearance: the font %s%s\n", mono_label, mono_new ? "" : " (as it was)");
                fflush(stdout);
            }
            objc_draw(dlg, 0, 8, x, y, bw, bh);
            continue;
        }
        int k = 0;
        while (k < ns && exit != cb[k])
            k++;
        if (k == ns)
            break;
        preview_scheme = scheme_names[k];           /* a scheme clicked: the preview its */
        objc_draw(dlg, pv, 0, x, y, bw, bh);
        if (T) {
            printf("DESKTOP: appearance: preview %s\n", preview_scheme);
            fflush(stdout);
        }
    }
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, bw, bh);
    wind_update(END_UPDATE);
    if (exit != bo)
        return;
    int k = 0;
    while (k < n && !(dlg[tb[k]].ob_state & OS_SELECTED))
        k++;
    if (k == n)
        return;
    int want_dark = (dlg[bd].ob_state & OS_SELECTED) != 0, a = 0;
    while (a < 10 && !(dlg[ab[a]].ob_state & OS_SELECTED))
        a++;
    const char *acc_new = a < 10 ? accents[a] : acc;
    int z = 0;
    while (z < 4 && !(dlg[fb[z]].ob_state & OS_SELECTED))
        z++;
    char font[64];
    snprintf(font, sizeof(font), "Noto Sans %s", z < 4 ? sizes[z] : fpt);
    int dc = 0;
    while (dc < DESK_COLS && !(dlg[db[dc]].ob_state & OS_SELECTED))
        dc++;
    if (dc == DESK_COLS)
        dc = dnow;
    int si = 0;
    while (si < ns && !(dlg[cb[si]].ob_state & OS_SELECTED))
        si++;
    const char *colors_new = si < ns ? scheme_names[si] : cnow;
    if (theme_save_choice(list[k].name, want_dark ? "dark" : "light", acc_new) == 0 && theme_save_font(font) == 0 &&
        theme_save_desktop(desk_cols[dc].bg, desk_cols[dc].fg) == 0 &&
        theme_save_mono(mono_new ? mono_label : mono_was, colors_new) == 0)
        ot_theme_changed();
    printf("DESKTOP: appearance %s, %s%s%s, %s, desktop %s, mono %s, colors %s\n", list[k].name,
           want_dark ? "dark" : "light", acc_new[0] ? ", " : "", acc_new, font, dc ? desk_cols[dc].bg : "the theme's",
           mono_new ? mono_label : *mono_was ? mono_was : "the theme's", colors_new);
    fflush(stdout);
    if (T)
        T->appear_done++;
}

/* ---- the language and the keyboard (G7d, D75) ------------------------------------ */

#define LANGS_MAX       8
#define KBDS_MAX        40                  /* the layouts there are: the bare-metal edition's 22, GemX's 16 */
#define KBD_ROWS        7                   /* the person's, at most (C9b5c) */

/* the languages the system speaks: English, and each with a catalogue,
 * named in itself */
static const struct { const char *ll, *name, *lang; } langs_known[] = {
    { "en", "English", "en_GB.UTF-8" }, { "el", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC",
                                          "el_GR.UTF-8" },
    { "de", "Deutsch", "de_DE.UTF-8" }, { "fr", "Fran\xC3\xA7" "ais", "fr_FR.UTF-8" },
};

static int lang_present(const char *ll)
{
    char p[64];
    if (!strcmp(ll, "en"))
        return 1;
    snprintf(p, sizeof(p), "/System/GEM/libexec/Desktop.axf/LOCALE/%s/LC_MESSAGES/desktop.mo", ll);  /* N8d */
    return !access(p, F_OK);
}

/* the layouts there are: the bare-metal edition's own, by its names (bios/keyb_LL.h, gemsys.c's; it read
 * /System/GEM/share/keymaps/'s .KBD files) -- the person adds theirs from them (C9b5c) */
static int keyboards(char names[][9], int max)
{
    static const char *const gemx[] = { "US", "UK", "DE", "SG", "FR", "SF", "GR", "ES", "IT", "PT", "NL",
                                          "SE", "NO", "DK", "FI", "PL", "CZ", "HU", "RO", "RU", "TR", "SA",
                                          /* GemX's own (tools/genkbd.py, 2026-11-22) */
                                          "BE", "CF", "LA", "IS", "EE", "LV", "LT", "SK", "HR", "AL", "UA", "BY",
                                          "BG", "RS", "MK", "IL" };
    int n = 0;
    for (size_t k = 0; k < sizeof(gemx) / sizeof(gemx[0]) && n < max; k++)
        snprintf(names[n++], 9, "%s", gemx[k]);
    return n;
}
#define SET_W           680                 /* 576 before: a 32-character field is drawn as wide as its template */
#define SET_H           410                 /* N11d: 330 before, the Network page's Wi-Fi rows and SSH */
#define SET_LIST_W      150

OBJECT st[SET_OBJS];
static int nst;
DIALOG *set_dlg;
static short set_x = -1, set_y = -1;            /* where it was: opened there again */
static int set_cur = SC_LOCALE;                 /* the category shown */
static short st_cat[SC_N], st_page[SC_N], st_head, st_locale, st_sample[3], st_cps[3], st_try, st_close,
             st_appear;
static short st_dyes[3], st_dno[3];             /* Desktop (C9b5d): the Desktop's confirmations, Yes and No */
static short st_dck[5], st_byes, st_bno;        /* N7j: the double-click speed 0-4, the cursor's blink */
static short st_web[2] = { -1, -1 };            /* N12b3 (D20): the web browser, NetsurfWPE or NetSurf */
static short st_tz;                             /* the machine's time zone (admind's TIMEZONE, X11d0) */
static TEDINFO st_tz_ted;
static char st_tz_s[128];
/* Keyboard (D104, C9b5c): the person's layouts, the one chosen in force; Add... (a popup of the others),
 * Remove, arrows to order them */
static short st_mine[KBD_ROWS], st_kadd, st_krm, st_kup, st_kdn;
static TEDINFO st_mine_ted[KBD_ROWS];
static char st_mine_s[KBD_ROWS][44];
static int kmine[KBD_ROWS], nkmine;             /* indices of st_kn */
static TEDINFO st_cat_ted[SC_N], st_pop_ted[1], st_try_ted;
static char st_locale_s[96], st_sample_s[3][128], st_cps_s[3][96], st_head_s[96];
char st_try_text[33], st_try_tmpl[33], st_try_valid[33];
static char st_kn[KBDS_MAX][9], st_kname[KBDS_MAX][40];
static int st_nk, st_nl, st_li[LANGS_MAX];
/* Network, Screen, Sound, Printers (D108): what the system has, and the few choices it takes */
static short st_name, st_nameset, st_scrmode;
static TEDINFO st_name_ted, st_scr_ted;
static char st_name_text[16], st_name_tmpl[16], st_name_valid[16];
static short st_wifi, st_wkey, st_wifiset;        /* N10: the Wi-Fi network and its password */
static short st_sshon, st_sshoff;               /* N11d: SSH, on or off (NETWORK.INF's ssh, INIT's at the start) */
static TEDINFO st_wifi_ted, st_wkey_ted;
static char st_wifi_text[33], st_wifi_tmpl[33], st_wifi_valid[33], st_wkey_text[33], st_wkey_tmpl[33],
    st_wkey_valid[33];
static char st_net_s[5][96], st_srv_s[3][128], st_scr_now_s[96], st_scr_mode_s[96], st_snd_s[3][160];
static const char *scr_modes[32];               /* [0] none chosen; the display's modes (scr_list) */
static int NSCR_MODES;
#define NETWORK_INF     "/etc/network.inf"          /* GemX: the machine's (the Settings overlay), INIT reads it */
#define SCREEN_INF      pref_path("SCREEN.INF")
#define WEB_INF         pref_path("WEB.INF")       /* N12b3 (D20): the web browser, openurl's */
#define WEB_WPE         "/System/bin/netsurf-wpe"
#define WEB_NS          "/Applications/NetSurf.axf/NetSurf.prg"     /* (AESXCL's, apps/netsurf) */

/* The locales, as a phone lists them: each language with its region, in its own words -- the UTF-8 locale
 * (LANG, "el_GR.UTF-8"); C9b5c: the region's formats -- the date's and time's as the bare-metal edition's _IDT has them
 * (include/biosdefs.h: 1000h 24 hours, 100h the day first, 200h the year first, the low byte the
 * separator), a number's decimal mark and thousands' separator, money's sign and where it goes (0 before,
 * 1 before with a blank, 2 after with a blank) -- and its usual keyboard, the bare-metal edition's name for it.  Its
 * 8-bit sets, GemX's PC code page and the Atari programs', are gemsys_codepages' (D33) */
static const struct locale locales[] = {
    { "en_US", "English (United States)", 0x002F, ".", ",", "$", 0, "US" },
    { "en_GB", "English (United Kingdom)", 0x112F, ".", ",", "\xC2\xA3", 0, "UK" },
    { "en_IE", "English (Ireland)", 0x112F, ".", ",", "\xE2\x82\xAC", 0, "UK" },
    { "en_CA", "English (Canada)", 0x022D, ".", ",", "$", 0, "US" },
    { "en_AU", "English (Australia)", 0x012F, ".", ",", "$", 0, "US" },
    { "en_NZ", "English (New Zealand)", 0x012F, ".", ",", "$", 0, "US" },
    { "el_GR", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC (\xCE\x95\xCE\xBB\xCE\xBB\xCE\xAC\xCE\xB4\xCE\xB1)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "GR" },
    { "el_CY", "\xCE\x95\xCE\xBB\xCE\xBB\xCE\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC (\xCE\x9A\xCF\x8D\xCF\x80\xCF\x81\xCE\xBF\xCF\x82)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "GR" },
    { "de_DE", "Deutsch (Deutschland)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "DE" },
    { "de_AT", "Deutsch (\xC3\x96sterreich)", 0x112E, ",", " ", "\xE2\x82\xAC", 1, "DE" },
    { "de_CH", "Deutsch (Schweiz)", 0x112E, ".", "\xE2\x80\x99", "CHF", 1, "SG" },
    { "fr_FR", "Fran\xC3\xA7" "ais (France)", 0x112F, ",", " ", "\xE2\x82\xAC", 2, "FR" },
    { "fr_BE", "Fran\xC3\xA7" "ais (Belgique)", 0x112F, ",", " ", "\xE2\x82\xAC", 2, "BE" },
    { "fr_CH", "Fran\xC3\xA7" "ais (Suisse)", 0x112E, ".", "\xE2\x80\x99", "CHF", 1, "SF" },
    { "fr_CA", "Fran\xC3\xA7" "ais (Canada)", 0x122D, ",", " ", "$", 2, "CF" },
    { "nl_NL", "Nederlands (Nederland)", 0x112D, ",", ".", "\xE2\x82\xAC", 1, "NL" },
    { "nl_BE", "Nederlands (Belgi\xC3\xAB)", 0x112F, ",", ".", "\xE2\x82\xAC", 1, "BE" },
    { "es_ES", "Espa\xC3\xB1ol (Espa\xC3\xB1" "a)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "ES" },
    { "es_MX", "Espa\xC3\xB1ol (M\xC3\xA9xico)", 0x112F, ".", ",", "$", 0, "LA" },
    { "es_US", "Espa\xC3\xB1ol (Estados Unidos)", 0x002F, ".", ",", "$", 0, "LA" },
    { "es_AR", "Espa\xC3\xB1ol (Argentina)", 0x112F, ",", ".", "$", 1, "LA" },
    { "es_BO", "Espa\xC3\xB1ol (Bolivia)", 0x112F, ",", ".", "Bs", 1, "LA" },
    { "es_CL", "Espa\xC3\xB1ol (Chile)", 0x112D, ",", ".", "$", 1, "LA" },
    { "es_CO", "Espa\xC3\xB1ol (Colombia)", 0x112F, ",", ".", "$", 1, "LA" },
    { "es_CR", "Espa\xC3\xB1ol (Costa Rica)", 0x112F, ",", " ", "\xE2\x82\xA1", 0, "LA" },
    { "es_CU", "Espa\xC3\xB1ol (Cuba)", 0x112F, ",", ".", "$", 1, "LA" },
    { "es_DO", "Espa\xC3\xB1ol (Rep\xC3\xBA" "blica Dominicana)", 0x112F, ".", ",", "RD$", 0, "LA" },
    { "es_EC", "Espa\xC3\xB1ol (Ecuador)", 0x112F, ",", ".", "$", 1, "LA" },
    { "es_SV", "Espa\xC3\xB1ol (El Salvador)", 0x112F, ".", ",", "$", 0, "LA" },
    { "es_GT", "Espa\xC3\xB1ol (Guatemala)", 0x112F, ".", ",", "Q", 0, "LA" },
    { "es_HN", "Espa\xC3\xB1ol (Honduras)", 0x112F, ".", ",", "L", 0, "LA" },
    { "es_NI", "Espa\xC3\xB1ol (Nicaragua)", 0x112F, ".", ",", "C$", 0, "LA" },
    { "es_PA", "Espa\xC3\xB1ol (Panam\xC3\xA1)", 0x112F, ".", ",", "B/.", 0, "LA" },
    { "es_PY", "Espa\xC3\xB1ol (Paraguay)", 0x112F, ",", ".", "Gs.", 1, "LA" },
    { "es_PE", "Espa\xC3\xB1ol (Per\xC3\xBA)", 0x112F, ".", ",", "S/", 1, "LA" },
    { "es_PR", "Espa\xC3\xB1ol (Puerto Rico)", 0x012F, ".", ",", "$", 0, "LA" },
    { "es_UY", "Espa\xC3\xB1ol (Uruguay)", 0x112F, ",", ".", "$", 1, "LA" },
    { "es_VE", "Espa\xC3\xB1ol (Venezuela)", 0x112F, ",", ".", "Bs.S", 1, "LA" },
    { "ca_ES", "Catal\xC3\xA0 (Espanya)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "ES" },
    { "ca_AD", "Catal\xC3\xA0 (Andorra)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "ES" },
    { "eu_ES", "Euskara (Espainia)", 0x122F, ",", ".", "\xE2\x82\xAC", 2, "ES" },
    { "gl_ES", "Galego (Espa\xC3\xB1" "a)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "ES" },
    { "it_IT", "Italiano (Italia)", 0x112F, ",", ".", "\xE2\x82\xAC", 2, "IT" },
    { "it_CH", "Italiano (Svizzera)", 0x112E, ".", "\xE2\x80\x99", "CHF", 1, "SG" },
    { "pt_PT", "Portugu\xC3\xAAs (Portugal)", 0x112F, ",", " ", "\xE2\x82\xAC", 2, "PT" },
    { "pt_BR", "Portugu\xC3\xAAs (Brasil)", 0x112F, ",", ".", "R$", 1, "PT" },
    { "da_DK", "Dansk (Danmark)", 0x112E, ",", ".", "kr.", 2, "DK" },
    { "sv_SE", "Svenska (Sverige)", 0x122D, ",", " ", "kr", 2, "SE" },
    { "sv_FI", "Svenska (Finland)", 0x112E, ",", " ", "\xE2\x82\xAC", 2, "FI" },
    { "no_NO", "Norsk bokm\xC3\xA5l (Norge)", 0x112E, ",", " ", "kr", 1, "NO" },
    { "fi_FI", "Suomi (Suomi)", 0x112E, ",", " ", "\xE2\x82\xAC", 2, "FI" },
    { "is_IS", "\xC3\x8Dslenska (\xC3\x8Dsland)", 0x112E, ",", ".", "kr.", 2, "IS" },
    { "ga_IE", "Gaeilge (\xC3\x89ire)", 0x112F, ".", ",", "\xE2\x82\xAC", 0, "UK" },
    { "cy_GB", "Cymraeg (Y Deyrnas Unedig)", 0x112F, ".", ",", "\xC2\xA3", 0, "UK" },
    { "lb_LU", "L\xC3\xABtzebuergesch (L\xC3\xABtzebuerg)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "SF" },
    { "mt_MT", "Malti (Malta)", 0x112F, ".", ",", "\xE2\x82\xAC", 0, "UK" },
    { "et_EE", "Eesti (Eesti)", 0x112E, ",", " ", "\xE2\x82\xAC", 2, "EE" },
    { "lv_LV", "Latvie\xC5\xA1u (Latvija)", 0x112E, ",", " ", "\xE2\x82\xAC", 2, "LV" },
    { "lt_LT", "Lietuvi\xC5\xB3 (Lietuva)", 0x122D, ",", " ", "\xE2\x82\xAC", 2, "LT" },
    { "cs_CZ", "\xC4\x8C" "e\xC5\xA1tina (\xC4\x8C" "esko)", 0x112E, ",", " ", "K\xC4\x8D", 2, "CZ" },
    { "sk_SK", "Sloven\xC4\x8Dina (Slovensko)", 0x112E, ",", " ", "\xE2\x82\xAC", 2, "SK" },
    { "pl_PL", "Polski (Polska)", 0x112E, ",", " ", "z\xC5\x82", 2, "PL" },
    { "csb_PL", "Kasz\xC3\xAB" "bsczi (P\xC3\xB2lsk\xC3\xB4)", 0x112E, ",", " ", "z\xC5\x82", 2, "PL" },
    { "szl_PL", "\xC5\x9Al\xC5\x8Dnsk\xC5\x8F g\xC5\x8F" "dka (Polska)", 0x112E, ",", " ", "z\xC5\x82", 2, "PL" },
    { "hsb_DE", "Hornjoserb\xC5\xA1\xC4\x87ina (N\xC4\x9Bmska)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "DE" },
    { "dsb_DE", "Dolnoserb\xC5\xA1\xC4\x87ina (Nimska)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "DE" },
    { "hu_HU", "Magyar (Magyarorsz\xC3\xA1g)", 0x122E, ",", " ", "Ft", 2, "HU" },
    { "ro_RO", "Rom\xC3\xA2n\xC4\x83 (Rom\xC3\xA2nia)", 0x112E, ",", ".", "lei", 2, "RO" },
    { "sl_SI", "Sloven\xC5\xA1\xC4\x8Dina (Slovenija)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "HR" },
    { "hr_HR", "Hrvatski (Hrvatska)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "HR" },
    { "bs_BA", "Bosanski (Bosna i Hercegovina)", 0x112E, ",", ".", "KM", 2, "HR" },
    { "cnr_ME", "Crnogorski (Crna Gora)", 0x112E, ",", ".", "\xE2\x82\xAC", 2, "HR" },
    { "sr_RS", "\xD0\xA1\xD1\x80\xD0\xBF\xD1\x81\xD0\xBA\xD0\xB8 (\xD0\xA1\xD1\x80\xD0\xB1\xD0\xB8\xD1\x98\xD0\xB0)", 0x112E, ",", ".", "\xD0\xB4\xD0\xB8\xD0\xBD.", 2, "RS" },
    { "mk_MK", "\xD0\x9C\xD0\xB0\xD0\xBA\xD0\xB5\xD0\xB4\xD0\xBE\xD0\xBD\xD1\x81\xD0\xBA\xD0\xB8 (\xD0\xA1\xD0\xB5\xD0\xB2\xD0\xB5\xD1\x80\xD0\xBD\xD0\xB0 \xD0\x9C\xD0\xB0\xD0\xBA\xD0\xB5\xD0\xB4\xD0\xBE\xD0\xBD\xD0\xB8\xD1\x98\xD0\xB0)", 0x112E, ",", ".", "\xD0\xB4\xD0\xB5\xD0\xBD", 2, "MK" },
    { "bg_BG", "\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD1\x81\xD0\xBA\xD0\xB8 (\xD0\x91\xD1\x8A\xD0\xBB\xD0\xB3\xD0\xB0\xD1\x80\xD0\xB8\xD1\x8F)", 0x112E, ",", " ", "\xD0\xBB\xD0\xB2.", 2, "BG" },
    { "sq_AL", "Shqip (Shqip\xC3\xABri)", 0x112E, ",", " ", "Lek\xC3\xAB", 2, "AL" },
    { "ru_RU", "\xD0\xA0\xD1\x83\xD1\x81\xD1\x81\xD0\xBA\xD0\xB8\xD0\xB9 (\xD0\xA0\xD0\xBE\xD1\x81\xD1\x81\xD0\xB8\xD1\x8F)", 0x112E, ",", " ", "\xE2\x82\xBD", 2, "RU" },
    { "uk_UA", "\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD1\x81\xD1\x8C\xD0\xBA\xD0\xB0 (\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD0\xB0)", 0x112E, ",", " ", "\xE2\x82\xB4", 2, "UA" },
    { "rue_UA", "\xD0\xA0\xD1\x83\xD1\x81\xD0\xB8\xD0\xBD\xD1\x8C\xD1\x81\xD0\xBA\xD1\x8B\xD0\xB9 (\xD0\xA3\xD0\xBA\xD1\x80\xD0\xB0\xD1\x97\xD0\xBD\xD0\xB0)", 0x112E, ",", " ", "\xE2\x82\xB4", 2, "UA" },
    { "be_BY", "\xD0\x91\xD0\xB5\xD0\xBB\xD0\xB0\xD1\x80\xD1\x83\xD1\x81\xD0\xBA\xD0\xB0\xD1\x8F (\xD0\x91\xD0\xB5\xD0\xBB\xD0\xB0\xD1\x80\xD1\x83\xD1\x81\xD1\x8C)", 0x112E, ",", " ", "Br", 2, "BY" },
    { "tr_TR", "T\xC3\xBCrk\xC3\xA7" "e (T\xC3\xBCrkiye)", 0x112E, ",", ".", "\xE2\x82\xBA", 0, "TR" },
    { "he_IL", "\xD7\xA2\xD7\x91\xD7\xA8\xD7\x99\xD7\xAA (\xD7\x99\xD7\xA9\xD7\xA8\xD7\x90\xD7\x9C)", 0x112E, ".", ",", "\xE2\x82\xAA", 2, "IL" },
    { "ar_SA", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xB3\xD8\xB9\xD9\x88\xD8\xAF\xD9\x8A\xD8\xA9)", 0x112F, ".", ",", "\xD8\xB1.\xD8\xB3", 2, "SA" },
    { "ar_AE", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xA5\xD9\x85\xD8\xA7\xD8\xB1\xD8\xA7\xD8\xAA)", 0x112F, ".", ",", "\xD8\xAF.\xD8\xA5", 2, "SA" },
    { "ar_BH", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xA8\xD8\xAD\xD8\xB1\xD9\x8A\xD9\x86)", 0x112F, ".", ",", "\xD8\xAF.\xD8\xA8", 2, "SA" },
    { "ar_DZ", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xAC\xD8\xB2\xD8\xA7\xD8\xA6\xD8\xB1)", 0x112F, ",", ".", "\xD8\xAF.\xD8\xAC", 2, "SA" },
    { "ar_EG", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD9\x85\xD8\xB5\xD8\xB1)", 0x112F, ".", ",", "\xD8\xAC.\xD9\x85", 2, "SA" },
    { "ar_IQ", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA7\xD9\x82)", 0x112F, ".", ",", "\xD8\xAF.\xD8\xB9", 2, "SA" },
    { "ar_JO", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xA3\xD8\xB1\xD8\xAF\xD9\x86)", 0x112F, ".", ",", "\xD8\xAF.\xD8\xA3", 2, "SA" },
    { "ar_KW", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD9\x83\xD9\x88\xD9\x8A\xD8\xAA)", 0x112F, ".", ",", "\xD8\xAF.\xD9\x83", 2, "SA" },
    { "ar_LB", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD9\x84\xD8\xA8\xD9\x86\xD8\xA7\xD9\x86)", 0x112F, ".", ",", "\xD9\x84.\xD9\x84", 2, "SA" },
    { "ar_LY", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD9\x84\xD9\x8A\xD8\xA8\xD9\x8A\xD8\xA7)", 0x112F, ",", ".", "\xD8\xAF.\xD9\x84", 2, "SA" },
    { "ar_MA", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD9\x85\xD8\xBA\xD8\xB1\xD8\xA8)", 0x112F, ",", ".", "\xD8\xAF.\xD9\x85", 2, "SA" },
    { "ar_OM", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xB9\xD9\x8F\xD9\x85\xD8\xA7\xD9\x86)", 0x112F, ".", ",", "\xD8\xB1.\xD8\xB9", 2, "SA" },
    { "ar_QA", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD9\x82\xD8\xB7\xD8\xB1)", 0x112F, ".", ",", "\xD8\xB1.\xD9\x82", 2, "SA" },
    { "ar_SD", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD8\xB3\xD9\x88\xD8\xAF\xD8\xA7\xD9\x86)", 0x112F, ".", ",", "\xD8\xAC.\xD8\xB3", 2, "SA" },
    { "ar_SY", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xB3\xD9\x88\xD8\xB1\xD9\x8A\xD8\xA7)", 0x112F, ".", ",", "\xD9\x84.\xD8\xB3", 2, "SA" },
    { "ar_TN", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xAA\xD9\x88\xD9\x86\xD8\xB3)", 0x112F, ",", ".", "\xD8\xAF.\xD8\xAA", 2, "SA" },
    { "ar_YE", "\xD8\xA7\xD9\x84\xD8\xB9\xD8\xB1\xD8\xA8\xD9\x8A\xD8\xA9 (\xD8\xA7\xD9\x84\xD9\x8A\xD9\x85\xD9\x86)", 0x112F, ".", ",", "\xD8\xB1.\xD9\x8A", 2, "SA" },
};
#define NLOCALES        (int)(sizeof(locales) / sizeof(locales[0]))

/* the code pages' and the Atari sets' names gemsys gives in English, for desktop.po (D33) */
static const char *const set_words[] __attribute__((unused)) = {
    N_("United States"), N_("Western Europe"), N_("Greek"), N_("Russian"), N_("Central Europe"), N_("Turkish"),
    N_("Arabic"), N_("Latin 2"), N_("Baltic"), N_("South Europe"), N_("Cyrillic"), N_("Icelandic"), N_("Hebrew"),
    N_("Ukrainian"), N_("Belarusian"),
};

/* a locale's entry: by its name ("el_GR", "hsb_DE"), LANG's too ("el_GR.UTF-8") */
const struct locale *locale_of(const char *loc)
{
    size_t n = strcspn(loc, ".@");
    for (int k = 0; k < NLOCALES; k++)
        if (strlen(locales[k].loc) == n && !strncmp(locales[k].loc, loc, n))
            return &locales[k];
    return NULL;
}

/* ~/.config/gemx/LANG.INF's choices: read, and written whole */
struct desk_choice
    choice;                                     /* country: the bare-metal edition's, read and kept, not used */

static int choice_entry(void *c, const char *section, const char *k, const char *v, int line)
{
    (void)c;
    (void)section;
    (void)line;
    if (!k)
        return 0;
    if (!strcmp(k, "language"))
        snprintf(choice.language, sizeof(choice.language), "%.3s", v);
    else if (!strcmp(k, "locale"))
        snprintf(choice.locale, sizeof(choice.locale), "%.*s", (int)strcspn(v, ".@ "), v);
    else if (!strcmp(k, "ataricp"))
        snprintf(choice.ataricp, sizeof(choice.ataricp), "%.2s", v);
    else if (!strcmp(k, "keyboards"))
        snprintf(choice.keyboards, sizeof(choice.keyboards), "%.79s", v);
    else if (!strcmp(k, "keyboard"))
        snprintf(choice.keyboard, sizeof(choice.keyboard), "%.8s", v);
    else if (!strcmp(k, "country"))
        choice.country = (unsigned)atoi(v);
    else if (!strcmp(k, "codepage"))
        choice.codepage = (unsigned)atoi(v);
    return 0;
}

void choice_read(void)
{
    memset(&choice, 0, sizeof(choice));
    ot_inf_load(pref_path("LANG.INF"), choice_entry, NULL);
}

static void choice_write(void)
{
    FILE *f = fopen(pref_path("LANG.INF"), "w");
    if (!f)
        return;
    fprintf(f, "# the language and locale, keyboard, region and code pages chosen in the Desktop (D75, D103)\n");
    if (choice.language[0])
        fprintf(f, "language = %s\n", choice.language);
    if (choice.locale[0])
        fprintf(f, "locale = %s\n", choice.locale);
    if (choice.keyboards[0])
        fprintf(f, "keyboards = %s\n", choice.keyboards);
    if (choice.keyboard[0])
        fprintf(f, "keyboard = %s\n", choice.keyboard);
    if (choice.country)
        fprintf(f, "country = %u\n", choice.country);
    if (choice.codepage)
        fprintf(f, "codepage = %u\n", choice.codepage);
    if (choice.ataricp[0])
        fprintf(f, "ataricp = %s\n", choice.ataricp);
    fclose(f);
}

/* an object put in the settings' tree, the last of its parent's children */
static short st_add(short parent, unsigned short type, unsigned short flags, unsigned short state, OBSPEC spec,
                    short x, short y, short w, short h)
{
    short i = (short)nst++;
    st[i] = (OBJECT){ -1, -1, -1, type, flags, state, spec, x, y, w, h };
    if (parent >= 0) {
        if (st[parent].ob_head < 0)
            st[parent].ob_head = i;
        else
            st[st[parent].ob_tail].ob_next = i;
        st[parent].ob_tail = i;
        st[i].ob_next = parent;
    }
    return i;
}

void ted(TEDINFO *t, char *s, short color, short just)
{
    *t = (TEDINFO){ s, (char *)"", (char *)"", 3, 0, just, color, 0, 0, (short)(strlen(s) + 1), 1 };
}

/* the region's formats: a date and a time as the bare-metal edition's _IDT has them (C9b5a: its were DOS's 38h), a
 * number and a sum of money as the locale writes them (C9b5c) */
static void sample(unsigned code)
{
    (void)code;
    long v = 0;
    const struct locale *l = locale_of(choice.locale);
    st_sample_s[0][0] = st_sample_s[1][0] = st_sample_s[2][0] = 0;
    if (l) {
        char num[32];
        snprintf(num, sizeof(num), "1%s234%s56", l->grp, l->dec);
        snprintf(st_sample_s[1], sizeof(st_sample_s[1]), "%s  %s", _("Number:"), num);
        if (l->curpos >= 2)
            snprintf(st_sample_s[2], sizeof(st_sample_s[2]), "%s  %s %s", _("Money:"), num, l->cur);
        else
            snprintf(st_sample_s[2], sizeof(st_sample_s[2]), "%s  %s%s%s", _("Money:"), l->cur, l->curpos ? " " : "",
                     num);
    }
    if (Ssystem(S_GETCOOKIE, 0x5F494454L, &v))      /* '_IDT' */
        return;
    char ds = (char)(v & 0xFF) ? (char)(v & 0xFF) : '/';
    int date = (int)(v >> 8) & 3, clock24 = (v >> 12) & 1;      /* 0 MDY, 1 DMY, 2 YMD, 3 YDM */
    int d = 14, m = 10, y = 2026;
    char dt[24], tm[24];
    if (date == 0)
        snprintf(dt, sizeof(dt), "%02d%c%02d%c%04d", m, ds, d, ds, y);
    else if (date == 2)
        snprintf(dt, sizeof(dt), "%04d%c%02d%c%02d", y, ds, m, ds, d);
    else if (date == 3)
        snprintf(dt, sizeof(dt), "%04d%c%02d%c%02d", y, ds, d, ds, m);
    else
        snprintf(dt, sizeof(dt), "%02d%c%02d%c%04d", d, ds, m, ds, y);
    snprintf(tm, sizeof(tm), clock24 ? "16:42" : "4:42 pm");
    snprintf(st_sample_s[0], sizeof(st_sample_s[0]), "%s  %s   %s", _("Date and time:"), dt, tm);
}

/* a layout's name, in its own language as a phone shows it ("Deutsch (QWERTZ)"); one not known: its short
 * name (C9b5c: all of the bare-metal edition's; the table gemsys's, GEM.PRG's keyboard menu shares it) */
static void kbd_name(const char *kn, char *out, size_t n)
{
    snprintf(out, n, "%.39s", gemsys_keyb_long_name(kn));
}

/* the locale now: its name and formats, its 8-bit sets -- GemX's PC code page, the Atari programs' (D33) */
static void locale_texts(void)
{
    const struct locale *l = locale_of(choice.locale);
    unsigned pc;
    const char *atari;
    int own = gemsys_codepages(choice.locale, &pc, &atari);
    snprintf(st_locale_s, sizeof(st_locale_s), "%s", l ? l->name : choice.locale);
    snprintf(st_cps_s[0], sizeof(st_cps_s[0]), "PC  %u  %s", pc, _(gemsys_pc_page_name(pc)));
    snprintf(st_cps_s[1], sizeof(st_cps_s[1]), "Atari  %s  %s", atari,     /* the ST's standing in: said (D33) */
             own ? _(gemsys_atari_set_name(atari)) : _("Atari ST (no Atari set for this language)"));
    snprintf(st_cps_s[2], sizeof(st_cps_s[2]), "%s", _("Text and file names: UTF-8"));
    sample(choice.country);
}

/* obj's area drawn again from the root: the paper under it first -- a page is an invisible box, its strings
 * drawn without their ground, so what they said before would show through */
static void set_redraw(short obj)
{
    GRECT r, w;
    wind_get(wdlg_get_handle(set_dlg), WF_WORKXYWH, &w.g_x, &w.g_y, &w.g_w, &w.g_h);
    objc_offset(st, obj, &r.g_x, &r.g_y);
    r.g_w = st[obj].ob_width, r.g_h = st[obj].ob_height;
    if (obj == ROOT || !isect(w, r, &r))
        r = w;
    wdlg_redraw(set_dlg, &r, ROOT, 8);
}

/* the category k's page shown, the others hidden */
static void set_show(int k)
{
    set_cur = k;
    for (int j = 0; j < SC_N; j++) {
        if (j == k)
            st[st_page[j]].ob_flags &= (unsigned short)~OF_HIDETREE;
        else
            st[st_page[j]].ob_flags |= OF_HIDETREE;
        if (j == k)
            st[st_cat[j]].ob_state |= OS_SELECTED;
        else
            st[st_cat[j]].ob_state &= (unsigned short)~OS_SELECTED;
    }
    snprintf(st_head_s, sizeof(st_head_s), "%s", st_cat_ted[k].te_ptext);
}

/* the gate's view (G7's LANGTEST): where each control is, what is chosen */
static void set_note(void)
{
    if (!T)
        return;
    short ox, oy;
    for (int k = 0; k < SC_N; k++) {
        objc_offset(st, st_cat[k], &ox, &oy);
        T->set_cat[k] = (struct desk_rect){ ox, oy, st[st_cat[k]].ob_width, st[st_cat[k]].ob_height };
    }
    objc_offset(st, st_locale, &ox, &oy);
    T->set_locale = (struct desk_rect){ ox, oy, st[st_locale].ob_width, st[st_locale].ob_height };
    T->set_avail_n = 0;                             /* C9b5c: Add's popup in their place */
    T->set_mine_n = nkmine < 12 ? nkmine : 12;
    for (int k = 0; k < T->set_mine_n; k++) {
        objc_offset(st, st_mine[k], &ox, &oy);
        T->set_mine[k] = (struct desk_rect){ ox, oy, st[st_mine[k]].ob_width, st[st_mine[k]].ob_height };
        snprintf(T->set_mine_name[k], sizeof(T->set_mine_name[k]), "%.8s", st_kn[kmine[k]]);
    }
    const short kb[4] = { st_kadd, st_krm, st_kup, st_kdn };
    for (int k = 0; k < 4; k++) {
        objc_offset(st, kb[k], &ox, &oy);
        T->set_kbtn[k] = (struct desk_rect){ ox, oy, st[kb[k]].ob_width, st[kb[k]].ob_height };
    }
    size_t at = 0;                                  /* the person's list as the window shows it */
    T->set_keyboards[0] = 0;
    for (int j = 0; j < nkmine && at + 10 < sizeof(T->set_keyboards); j++)
        at += (size_t)snprintf(T->set_keyboards + at, sizeof(T->set_keyboards) - at, "%s%s", j ? "," : "",
                               st_kn[kmine[j]]);
    objc_offset(st, st_try, &ox, &oy);
    T->set_try = (struct desk_rect){ ox, oy, st[st_try].ob_width, st[st_try].ob_height };
    objc_offset(st, st_close, &ox, &oy);
    T->set_close = (struct desk_rect){ ox, oy, st[st_close].ob_width, st[st_close].ob_height };
    const short d108[3] = { st_name, st_nameset, st_scrmode };
    struct desk_rect *r108[3] = { &T->set_name, &T->set_nameset, &T->set_scrmode };
    for (int k = 0; k < 3; k++) {
        objc_offset(st, d108[k], &ox, &oy);
        *r108[k] = (struct desk_rect){ ox, oy, st[d108[k]].ob_width, st[d108[k]].ob_height };
    }
    T->set_page = set_cur;
    snprintf(T->set_sample, sizeof(T->set_sample), "%.128s|%.128s|%.128s", st_sample_s[0], st_sample_s[1], st_sample_s[2]);
    snprintf(T->set_cps, sizeof(T->set_cps), "%.60s|%.60s|%.60s", st_cps_s[0], st_cps_s[1], st_cps_s[2]);
    snprintf(T->set_try_text, sizeof(T->set_try_text), "%s", st_try_text);
}

/* a popup of n names under the object o: the one chosen, or -1 */
static int set_popup(short o, const char *const *names, int n, int cur)
{
    static OBJECT pop[40];
    if (n > 38)
        n = 38;
    short w = st[o].ob_width, ih = 16;
    pop[0] = (OBJECT){ -1, 1, (short)n, G_BOX, 0, 0, { .index = 0xFF1100L }, 0, 0, w, (short)(n * ih) };
    static char lines[38][96];                  /* (a name in Cyrillic or Arabic: two bytes a letter) */
    for (int k = 0; k < n; k++) {
        snprintf(lines[k], sizeof(lines[k]), "  %s", names[k]);
        pop[1 + k] = (OBJECT){ (short)(k + 1 < n ? k + 2 : 0), -1, -1, G_STRING,
                               (unsigned short)(OF_SELECTABLE | (k + 1 == n ? OF_LASTOB : 0)),
                               (unsigned short)(k == cur ? OS_CHECKED : 0), { .free_string = lines[k] }, 0,
                               (short)(k * ih), w, ih };
    }
    short ox, oy;
    objc_offset(st, o, &ox, &oy);
    short py = (short)(oy + st[o].ob_height), ph = (short)(n * ih);      /* under the button, on the screen */
    if (py + ph > sh - 4)
        py = (short)(sh - 4 - ph);
    if (py < 20)
        py = 20;
    if (T) {                                    /* where its names are, for the gate's viewer */
        T->set_pop = (struct desk_rect){ ox, py, w, ph };
        T->set_pop_n = n;
        T->set_pop_shown++;
        printf("DESKTOP: popup at %d,%d %dx%d, %d rows of %d\n", ox, py, w, ph, n, ih);   /* desk64.py's */
        for (int k = 0; k < n; k++)
            printf("DESKTOP: popup row %d: %s\n", k, names[k]);
        fflush(stdout);
    }
    short r = form_popup(pop, ox, py);
    return r >= 1 && r <= n ? r - 1 : -1;
}

/* set_popup with pages of 31 and "More..." when there are more than 32 names: the name chosen's index, -1 none */
static int paged_popup(short o, const char *const *names, int n, int cur)
{
    const char *page[32];
    for (int at = 0; at < n;) {
        int more = n - at > 32, rows = more ? 31 : n - at;
        for (int k = 0; k < rows; k++)
            page[k] = names[at + k];
        if (more)
            page[rows] = _("More\xE2\x80\xA6");
        int c = set_popup(o, page, rows + more, cur >= at && cur < at + rows ? cur - at : -1);
        if (c < 0)
            return -1;
        if (c < rows)
            return at + c;
        at += rows;                             /* "More...": the next page */
    }
    return -1;
}

/* the locale (D33, 2026-11-22: 47 languages, 99 locales): the language, then its country when it has more than
 * one -- a locale's index, -1 none chosen */
static int locale_choose(void)
{
    static char lname[NLOCALES][48];
    const char *names[NLOCALES];
    int first[NLOCALES], nl = 0, cur = 0;
    for (int k = 0; k < NLOCALES; k++) {        /* the table is grouped by language: each group's first */
        size_t ll = strcspn(locales[k].loc, "_");
        if (k && !strncmp(locales[k - 1].loc, locales[k].loc, ll) && locales[k - 1].loc[ll] == '_')
            continue;
        size_t w = strcspn(locales[k].name, "(");      /* its name without its country: "Deutsch" */
        while (w && locales[k].name[w - 1] == ' ')
            w--;
        snprintf(lname[nl], sizeof(lname[nl]), "%.*s", (int)w, locales[k].name);
        names[nl] = lname[nl];
        if (!strncmp(choice.locale, locales[k].loc, ll) && choice.locale[ll] == '_')
            cur = nl;
        first[nl++] = k;
    }
    int g = paged_popup(st_locale, names, nl, cur);
    if (g < 0)
        return -1;
    int a = first[g], b = g + 1 < nl ? first[g + 1] : NLOCALES;
    if (b - a == 1)
        return a;
    const char *cn[NLOCALES];
    int cc = 0;
    for (int k = a; k < b; k++) {
        cn[k - a] = locales[k].name;
        if (!strcmp(locales[k].loc, choice.locale))
            cc = k - a;
    }
    int c = paged_popup(st_locale, cn, b - a, cc);
    return c < 0 ? -1 : a + c;
}

/* the list's rows from kmine[]: the person's layouts, the one in force selected (C9b5c) */
static void kbd_lists(void)
{
    for (int r = 0; r < KBD_ROWS; r++) {
        snprintf(st_mine_s[r], sizeof(st_mine_s[r]), " %s", r < nkmine ? st_kname[kmine[r]] : "");
        st_mine_ted[r].te_txtlen = (short)(strlen(st_mine_s[r]) + 1);
        if (r < nkmine)
            st[st_mine[r]].ob_flags &= (unsigned short)~OF_HIDETREE;
        else
            st[st_mine[r]].ob_flags |= OF_HIDETREE;
        if (r < nkmine && !strcmp(st_kn[kmine[r]], choice.keyboard))
            st[st_mine[r]].ob_state |= OS_SELECTED;
        else
            st[st_mine[r]].ob_state &= (unsigned short)~OS_SELECTED;
    }
}

/* the person's row obj is, -1 none */
static int kbd_row(short obj)
{
    for (int r = 0; r < nkmine; r++)
        if (obj == st_mine[r])
            return r;
    return -1;
}

/* the person's list into LANG.INF, and the one chosen (choice.keyboard) in force at once: the bare-metal edition's _AKP,
 * every program's keys (C9b5c) */
static void kbd_apply(void)
{
    char list[80] = "";
    size_t at = 0;
    for (int j = 0; j < nkmine && at + 10 < sizeof(list); j++)
        at += (size_t)snprintf(list + at, sizeof(list) - at, "%s%s", j ? "," : "", st_kn[kmine[j]]);
    long rc = gemsys_keyb_set(choice.keyboard);
    snprintf(choice.keyboards, sizeof(choice.keyboards), "%s", list);
    choice_write();
    char now[9] = "";
    gemsys_keyb_name(now);                      /* read back: what every program now sees */
    printf("DESKTOP: settings: keyboards %s, in force %s (%ld), _AKP says %s\n", list, choice.keyboard, rc, now);
    fflush(stdout);
}

static void tell_programs(const char *name, const char *value)
{
    char env[64];
    snprintf(env, sizeof(env), "%s=%s", name, value);
    shel_write(SWM_ENVIRON, ENVIRON_CHANGE, 0, env, NULL);
    setenv(name, value, 1);
}

/* a "key = value" of a little file of the person's: value into out, "" if none */
struct inf_want {
    const char *key;
    char *out;
    size_t n;
};

static int inf_found(void *c, const char *section, const char *k, const char *v, int line)
{
    struct inf_want *w = c;

    (void)section;
    (void)line;
    if (!k || strcasecmp(k, w->key))
        return 0;
    snprintf(w->out, w->n, "%s", v);
    return 1;                           /* the first is the one */
}

static void inf_get(const char *path, const char *key, char *out, size_t n)
{
    struct inf_want w = { key, out, n };

    out[0] = 0;
    ot_inf_load(path, inf_found, &w);
}

/* Network: the bare-metal edition's kernel has its address by DHCP; the interface's details, the servers, are C9d's */
/* N10: a key of a "key = value" file set (value "" takes it out), the other lines kept */
static void inf_set(const char *path, const char *key, const char *value, const char *head)
{
    char lines[48][200];
    int n = 0, done = 0;
    FILE *f = fopen(path, "r");
    while (f && n < 48 && fgets(lines[n], sizeof(lines[0]), f)) {
        const char *k = lines[n];
        while (*k == ' ' || *k == '\t')
            k++;
        size_t kl = strlen(key);
        if (!strncasecmp(k, key, kl) && (k[kl] == ' ' || k[kl] == '\t' || k[kl] == '=')) {
            if (done || !*value)
                continue;                           /* its old line gone */
            snprintf(lines[n], sizeof(lines[0]), "%s = %s\n", key, value);
            done = 1;
        }
        n++;
    }
    if (f)
        fclose(f);
    if (!n && head)
        snprintf(lines[n++], sizeof(lines[0]), "%s\n", head);
    if (!done && *value && n < 48)
        snprintf(lines[n++], sizeof(lines[0]), "%s = %s\n", key, value);
    f = fopen(path, "w");
    if (!f) {
        /* N11c (D22): the machine's, root's -- written by admind, asked of an admin */
        char text[48 * 200], action[64];
        size_t tl = 0;
        for (int k = 0; k < n; k++) {
            size_t l = strlen(lines[k]);
            memcpy(text + tl, lines[k], l);
            tl += l;
        }
        const char *base = strrchr(path, '/');
        snprintf(action, sizeof(action), "WRITE %s", base ? base + 1 : path);
        admin_do(_("to change the machine's network settings"), action, text, tl, NULL, 0);
        return;
    }
    for (int k = 0; k < n; k++)
        fputs(lines[k], f);
    fclose(f);
    chmod(path, 0600);                              /* a Wi-Fi password in it: INIT's (root's) alone */
}

/* the network now (N10): each interface's IPv4 address, how it came (NETWORK.INF's), the Wi-Fi network */
static void net_texts(void)
{
    char how[64] = "", wifi[64] = "";
    for (int k = 0; k < 5; k++)
        st_net_s[k][0] = 0;
    for (int k = 0; k < 3; k++)
        st_srv_s[k][0] = 0;
    inf_get(NETWORK_INF, "address", how, sizeof(how));
    inf_get(NETWORK_INF, "wifi", wifi, sizeof(wifi));
    struct ifaddrs *ia;
    int line = 0;
    if (getifaddrs(&ia) == 0) {
        for (struct ifaddrs *a = ia; a && line < 3; a = a->ifa_next) {
            if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET || (a->ifa_flags & IFF_LOOPBACK))
                continue;
            char ip[INET_ADDRSTRLEN] = "", mask[INET_ADDRSTRLEN] = "";
            inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)a->ifa_addr)->sin_addr, ip, sizeof(ip));
            if (a->ifa_netmask)
                inet_ntop(AF_INET, &((struct sockaddr_in *)(void *)a->ifa_netmask)->sin_addr, mask, sizeof(mask));
            snprintf(st_net_s[line++], sizeof(st_net_s[0]), "%s: %s, %s %s", a->ifa_name, ip, _("mask"), mask);
        }
        freeifaddrs(ia);
    }
    if (!line)
        snprintf(st_net_s[line++], sizeof(st_net_s[0]), "%s", _("No address: no network connected."));
    snprintf(st_net_s[line++], sizeof(st_net_s[0]), "%s", !how[0] || !strcasecmp(how, "dhcp") ?
             _("The address by DHCP, when it starts.") : _("A fixed address (NETWORK.INF), when it starts."));
    if (wifi[0])
        snprintf(st_net_s[line++], sizeof(st_net_s[0]), "%s %s", _("Wi-Fi network:"), wifi);
}

/* the modes Settings offers: the display's own (the kernel's list of each connected output's, as GEM.PRG's
 * display_kms.c chooses among them), 800x600 the least (the user, 2026-11-23), smallest first; a few common
 * ones when the kernel says none */
static int scr_cmp(const void *a, const void *b)
{
    unsigned aw, ah, bw, bh;
    sscanf(*(const char *const *)a, "%u x %u", &aw, &ah);
    sscanf(*(const char *const *)b, "%u x %u", &bw, &bh);
    return aw * ah != bw * bh ? (aw * ah < bw * bh ? -1 : 1) : (aw != bw ? (aw < bw ? -1 : 1) : 0);
}

static void scr_list(void)
{
    static char names[31][16];
    if (NSCR_MODES)
        return;
    int n = 0;
    char path[320], l[32];
    for (int c = 0; c < 8 && !n; c++) {         /* the first card with a connected output, as GEM.PRG's */
        char card[16];
        snprintf(card, sizeof(card), "card%d-", c);
        DIR *d = opendir("/sys/class/drm");
        struct dirent *e;
        while (d && (e = readdir(d))) {
            if (strncmp(e->d_name, card, strlen(card)))
                continue;
            snprintf(path, sizeof(path), "/sys/class/drm/%s/status", e->d_name);
            FILE *f = fopen(path, "r");
            int on = f && fgets(l, sizeof(l), f) && !strncmp(l, "connected", 9);
            if (f)
                fclose(f);
            if (!on)
                continue;
            snprintf(path, sizeof(path), "/sys/class/drm/%s/modes", e->d_name);
            f = fopen(path, "r");
            while (f && n < 31 && fgets(l, sizeof(l), f)) {
                unsigned w, h;
                char rest = 0;
                if (sscanf(l, "%ux%u%c", &w, &h, &rest) < 2 || (rest && rest != '\n') || w < 800 || h < 600)
                    continue;               /* (an interlaced mode's "1920x1080i": not GEM.PRG's) */
                snprintf(names[n], sizeof(names[n]), "%u x %u", w, h);
                int dup = 0;
                for (int j = 1; j <= n; j++)
                    dup |= !strcmp(scr_modes[j], names[n]);
                if (!dup) {
                    scr_modes[n + 1] = names[n];
                    n++;
                }
            }
            if (f)
                fclose(f);
        }
        if (d)
            closedir(d);
    }
    if (!n) {
        static const char *const common[] = { "800 x 600", "1024 x 768", "1280 x 1024", "1920 x 1080" };
        for (; n < 4; n++)
            scr_modes[n + 1] = common[n];
    }
    qsort(scr_modes + 1, (size_t)n, sizeof(scr_modes[0]), scr_cmp);
    NSCR_MODES = n + 1;
}

/* Screen: the mode now (the VDI's), the one chosen for GEM's next start (SCREEN.INF) */
static int scr_choice(void)
{
    char m[32];
    unsigned w = 0, h = 0;
    scr_list();
    inf_get(SCREEN_INF, "mode", m, sizeof(m));
    if (sscanf(m, "%ux%u", &w, &h) == 2)
        for (int k = 1; k < NSCR_MODES; k++) {
            unsigned a = 0, b = 0;
            sscanf(scr_modes[k], "%u x %u", &a, &b);
            if (a == w && b == h)
                return k;
        }
    return 0;
}

static void screen_texts(void)
{
    snprintf(st_scr_now_s, sizeof(st_scr_now_s), "%d x %d, %s", sw, sh, _("32-bit colour"));
    int k = scr_choice();
    snprintf(st_scr_mode_s, sizeof(st_scr_mode_s), "%s", k ? scr_modes[k] : _("As GEM's ASSIGN.SYS says"));
}

/* Sound (D108; N9c, X5j): ALSA's default device, whose dmix mixes every program's sound itself
 * (lib/tos/sound.c) -- the bare-metal edition's SOUND.PRG is gone */
static void sound_texts(void)
{
    char dev[64];
    unsigned rate = 0, ch = 0;
    st_snd_s[1][0] = st_snd_s[2][0] = 0;
    if (snd_output(dev, sizeof(dev), &rate, &ch) != 0) {
        snprintf(st_snd_s[0], sizeof(st_snd_s[0]), "%s", _("No sound device on this machine."));
        return;
    }
    snprintf(st_snd_s[0], sizeof(st_snd_s[0]), "%s", _("The system mixes every program's sound."));
    snprintf(st_snd_s[1], sizeof(st_snd_s[1]), "%s: %s", _("Output"), dev);
    snprintf(st_snd_s[2], sizeof(st_snd_s[2]), "%u Hz, %u %s", rate, ch, _("channels"));
}
/* The machine's time zone: /etc/localtime is a link to admind's /var/db/gem/localtime, a link to a zone in
 * /System/share/zoneinfo (none: UTC).  The zones offered are the tz database's own (zone.tab: one a region
 * of a country, its links to older names left out), by region, then city */
#define ZONEINFO        "/System/share/zoneinfo/"
#define TZ_LINK         "/var/db/gem/localtime"
#define TZ_MAX          480

/* the zone now, "Europe/Athens"; "UTC" when none is set */
static void tz_current(char *out, size_t n)
{
    char l[PBUF];
    ssize_t r = readlink(TZ_LINK, l, sizeof(l) - 1);
    if (r > 0) {
        l[r] = 0;
        if (!strncmp(l, ZONEINFO, strlen(ZONEINFO))) {
            snprintf(out, n, "%s", l + strlen(ZONEINFO));
            return;
        }
    }
    snprintf(out, n, "UTC");
}

/* a zone's name as a person reads it: "America/Argentina/Buenos_Aires" -> "Buenos Aires (Argentina)" when
 * region is given (its region's popup), else "America/Argentina/Buenos Aires" */
static void tz_shown(char *out, size_t n, const char *zone, int region)
{
    const char *s = zone;
    char mid[48] = "";
    if (region && strchr(zone, '/')) {
        s = strchr(zone, '/') + 1;
        const char *sub = strchr(s, '/');
        if (sub) {
            snprintf(mid, sizeof(mid), "%.*s", (int)(sub - s), s);
            s = sub + 1;
        }
    }
    size_t k = 0;
    for (; *s && k + 1 < n; s++)
        out[k++] = *s == '_' ? ' ' : *s;
    out[k] = 0;
    for (char *p = mid; *p; p++)
        if (*p == '_')
            *p = ' ';
    if (mid[0] && k + strlen(mid) + 4 < n)
        snprintf(out + k, n - k, " (%s)", mid);
}

/* the box's words: the zone, its time now and its abbreviation ("Europe/Athens   16:42 EET, UTC+02:00") */
static void tz_texts(void)
{
    char zone[96], shown[96], path[160], when[64] = "";
    tz_current(zone, sizeof(zone));
    tz_shown(shown, sizeof(shown), zone, 0);
    snprintf(path, sizeof(path), ZONEINFO "%s", zone);
    time_t now = time(NULL);
    struct tm tm;
    setenv("TZ", access(path, R_OK) ? "UTC0" : path, 1);    /* that zone's rules, read from its file */
    tzset();
    if (localtime_r(&now, &tm)) {
        long off = tm.tm_gmtoff;
        char sign = off < 0 ? '-' : '+';
        off = off < 0 ? -off : off;
        size_t l = strftime(when, sizeof(when), "%H:%M %Z", &tm);
        snprintf(when + l, sizeof(when) - l, ", UTC%c%02ld:%02ld", sign, off / 3600, off / 60 % 60);
    }
    unsetenv("TZ");                                 /* the Desktop's own time /etc/localtime's again, read anew */
    tzset();
    snprintf(st_tz_s, sizeof(st_tz_s), "%s   %s", shown, when);
}

/* the zones of zone.tab, sorted; regions the parts before their first '/' */
static int tz_cmp(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int tz_zones(char *zones[], int max)
{
    FILE *f = fopen(ZONEINFO "zone.tab", "r");
    char line[256];
    int n = 0;
    while (f && n < max && fgets(line, sizeof(line), f)) {
        if (line[0] == '#')
            continue;
        char *cc = strtok(line, "\t\n"), *coord = strtok(NULL, "\t\n"), *z = strtok(NULL, "\t\n");
        if (cc && coord && z && strchr(z, '/'))
            zones[n++] = strdup(z);
    }
    if (f)
        fclose(f);
    qsort(zones, (size_t)n, sizeof(zones[0]), tz_cmp);
    return n;
}

/* Region, then its zones (pages of 31 and "More..." when there are more): the zone chosen sent to admind, an
 * admin's password asked; 1 changed */
static int tz_choose(void)
{
    static char *zones[TZ_MAX];
    static int nz;
    if (!nz)
        nz = tz_zones(zones, TZ_MAX);
    const char *regions[24];
    int nr = 0;
    for (int k = 0; k < nz && nr < 23; k++) {
        size_t l = (size_t)(strchr(zones[k], '/') - zones[k]);
        if (!nr || strncmp(regions[nr - 1], zones[k], l) || regions[nr - 1][l])
            regions[nr++] = strndup(zones[k], l);
    }
    regions[nr++] = "UTC";
    char zone[96];
    tz_current(zone, sizeof(zone));
    int cur = nr - 1;
    for (int k = 0; k < nr - 1; k++)
        if (!strncmp(zone, regions[k], strlen(regions[k])) && zone[strlen(regions[k])] == '/')
            cur = k;
    int r = set_popup(st_tz, regions, nr, cur);
    const char *chosen = NULL;
    if (r == nr - 1)
        chosen = "UTC";
    else if (r >= 0) {
        int first = 0, last = 0;                    /* the region's zones: [first, last) */
        while (first < nz && !(strncmp(zones[first], regions[r], strlen(regions[r])) == 0 &&
                               zones[first][strlen(regions[r])] == '/'))
            first++;
        for (last = first; last < nz && strncmp(zones[last], regions[r], strlen(regions[r])) == 0 &&
                           zones[last][strlen(regions[r])] == '/'; last++)
            ;
        static char shown[32][48];
        const char *names[32];
        int at = first;
        while (!chosen) {
            int n = 0, more = last - at > 32;
            int page = more ? 31 : last - at;
            int pick = -1;
            for (int k = 0; k < page; k++) {
                tz_shown(shown[k], sizeof(shown[k]), zones[at + k], 1);
                names[n] = shown[k];
                if (!strcmp(zones[at + k], zone))
                    pick = n;
                n++;
            }
            if (more)
                names[n++] = _("More\xE2\x80\xA6");
            int c = set_popup(st_tz, names, n, pick);
            if (c < 0)
                break;
            if (more && c == n - 1) {
                at += page;                         /* the next page */
                continue;
            }
            chosen = zones[at + c];
        }
    }
    for (int k = 0; k < nr - 1; k++)
        free((void *)regions[k]);
    if (!chosen)
        return 0;
    char data[100];
    snprintf(data, sizeof(data), "%s\n", chosen);
    int rc = admin_do(_("to change the machine's time zone"), "WRITE TIMEZONE", data, strlen(data), NULL, 0);
    printf("DESKTOP: settings: time zone %s (%d)\n", chosen, rc);
    fflush(stdout);
    return rc == 0;
}

      /* lib/aes: the system font's, Noto Sans 10pt */
#include "printers.inc"
#include "queue.inc"
#include "users.inc"         /* N11c: the people of the machine */

static void sys_texts(void)
{
    net_texts();
    screen_texts();
    sound_texts();
    prn_texts();
}

/* the machine's name: HOSTNAME for the programs started from now on (gethostname's), and NETWORK.INF for
 * GEM's next start (C9b5a: no DOS call) */
/* N10: the Wi-Fi network and its password, for INIT at the next start */
static void wifi_apply(void)
{
    char ssid[33], key[33];
    snprintf(ssid, sizeof(ssid), "%s", st_wifi_text);
    snprintf(key, sizeof(key), "%s", st_wkey_text);
    for (size_t n = strlen(ssid); n && ssid[n - 1] == ' ';)
        ssid[--n] = 0;
    for (size_t n = strlen(key); n && key[n - 1] == ' ';)
        key[--n] = 0;
    const char *head = "# the network, chosen in the Desktop's Settings: INIT reads it at the start (N10)";
    inf_set(NETWORK_INF, "wifi", ssid, head);
    inf_set(NETWORK_INF, "wifi_key", ssid[0] ? key : "", head);
    printf("DESKTOP: settings: Wi-Fi \"%s\"%s\n", ssid, key[0] ? ", a password" : "");
    fflush(stdout);
    net_texts();
}

static void name_apply(void)
{
    char name[16];
    snprintf(name, sizeof(name), "%s", st_name_text);
    size_t n = strlen(name);
    while (n && name[n - 1] == ' ')
        name[--n] = 0;
    if (n)
        tell_programs("HOSTNAME", name);
    inf_set(NETWORK_INF, "name", name, "# the network, chosen in the Desktop's Settings: INIT reads it at the start (N10)");
    printf("DESKTOP: settings: machine name \"%s\"\n", name);
    fflush(stdout);
}

static short settings_handler(DIALOG *d, EVNT *e, short obj, short clicks, void *data)
{
    (void)d, (void)e, (void)clicks, (void)data;
    if (obj == HNDL_CLSD)
        return 0;
    if (obj < 0)
        return 1;
    for (int k = 0; k < SC_N; k++)
        if (obj == st_cat[k]) {
            sys_texts();                        /* the network, the sound: as they are now */
            tz_texts();                         /* the time now */
            st_tz_ted.te_txtlen = (short)(strlen(st_tz_s) + 1);
            set_show(k);
            set_note();
            set_redraw(ROOT);
            printf("DESKTOP: settings: %d shown\n", k);     /* as settings_page says (desk64.py, C9f3) */
            fflush(stdout);
            return 1;
        }
    if (obj == st_close)
        return 0;
    if (prn_click(obj))
        return 1;
    if (usr_click(obj))
        return 1;
    for (int r = 0; r < 3; r++)
        if (obj == st_dyes[r] || obj == st_dno[r]) {        /* Desktop: a confirmation, kept at once (C9b5d) */
            int on = obj == st_dyes[r];
            *(r == 0 ? &prefs.confcpy : r == 1 ? &prefs.confdel : &prefs.confovwr) = on;
            deskinf_write();
            printf("DESKTOP: settings: confirm copies %s, deletes %s, overwrites %s\n", prefs.confcpy ? "yes" : "no",
                   prefs.confdel ? "yes" : "no", prefs.confovwr ? "yes" : "no");
            fflush(stdout);
            if (T)
                T->set_done++;
            return 1;
        }
    for (int k = 0; k < 5; k++)
        if (obj == st_dck[k] || (k == 0 && (obj == st_byes || obj == st_bno))) {   /* N7j: the mouse, the cursor */
            int sp = 0, blink = obj == st_byes || (obj != st_bno && (st[st_byes].ob_state & OS_SELECTED));
            while (sp < 5 && !(st[st_dck[sp]].ob_state & OS_SELECTED))
                sp++;
            if (obj == st_dck[k])
                sp = k;
            theme_save_input(sp < 5 ? sp : 3, blink);
            evnt_dclick((short)(sp < 5 ? sp : 3), 1);        /* GEM's at once: GEM.PRG's, shared */
            short msg[8] = { AP_INPUT, (short)gl_apid, 0, 0, 0, 0, 0, 0 };
            shel_write(SHW_BROADCAST, 0, 0, (char *)msg, NULL);     /* every program told: GTK's follow */
            printf("DESKTOP: settings: double click speed %d (%d ms), cursor blink %s\n", sp, THEME_DCLICK_MS(sp),
                   blink ? "on" : "off");
            fflush(stdout);
            if (T)
                T->set_done++;
            return 1;
        }
    if (obj >= 0 && (obj == st_web[0] || obj == st_web[1])) {   /* N12b3 (D20): the browser links open in */
        const char *b = obj == st_web[0] ? "netsurfwpe" : "netsurf";
        inf_set(WEB_INF, "browser", b,
                "# the web browser, chosen in the Desktop's Settings: links open in it (/System/GEM/libexec/openurl)");
        printf("DESKTOP: settings: web browser %s\n", b);
        fflush(stdout);
        if (T)
            T->set_done++;
        return 1;
    }
    if (obj == st_sshon || obj == st_sshoff) {      /* N11d: SSH on or off, admind's write, INIT's at the start */
        int on = obj == st_sshon;
        inf_set(NETWORK_INF, "ssh", on ? "on" : "off",
                "# the network, chosen in the Desktop's Settings: INIT reads it at the start (N10)");
        printf("DESKTOP: settings: SSH %s\n", on ? "on" : "off");
        fflush(stdout);
        set_redraw(st_page[SC_NETWORK]);
        return 1;
    }
    if (obj == st_wifiset) {                        /* N10 */
        st[st_wifiset].ob_state &= (unsigned short)~OS_SELECTED;
        wifi_apply();
        set_redraw(st_page[SC_NETWORK]);
        return 1;
    }
    if (obj == st_nameset) {
        st[st_nameset].ob_state &= (unsigned short)~OS_SELECTED;
        name_apply();
        set_redraw(st_page[SC_NETWORK]);
        if (T)
            T->set_done++;
        return 1;
    }
    if (obj == st_scrmode) {
        const char *names[32];
        scr_list();
        names[0] = _("As GEM's ASSIGN.SYS says");
        for (int k = 1; k < NSCR_MODES; k++)
            names[k] = scr_modes[k];
        int k = set_popup(st_scrmode, names, NSCR_MODES, scr_choice());
        if (k >= 0) {
            FILE *f = fopen(SCREEN_INF, "w");
            unsigned w = 0, h = 0;
            if (k)
                sscanf(scr_modes[k], "%u x %u", &w, &h);
            if (f) {
                fprintf(f, "# the screen's mode at GEM's next start, chosen in the Desktop's Settings (D108)\n");
                if (k)
                    fprintf(f, "mode = %ux%u\n", w, h);
                fclose(f);
            }
            printf("DESKTOP: settings: screen %s at GEM's next start\n", k ? scr_modes[k] : "as ASSIGN.SYS says");
            fflush(stdout);
            screen_texts();
            set_redraw(st_page[SC_SCREEN]);
            if (T)
                T->set_done++;
        }
        return 1;
    }
    if (obj == st_tz) {
        tz_choose();
        tz_texts();
        st_tz_ted.te_txtlen = (short)(strlen(st_tz_s) + 1);
        printf("DESKTOP: settings: the time zone box: %s\n", st_tz_s);
        fflush(stdout);
        set_redraw(st_page[SC_LOCALE]);
        if (T)
            T->set_done++;
        return 1;
    }
    if (obj == st_appear) {
        st[st_appear].ob_state &= (unsigned short)~OS_SELECTED;
        set_redraw(st_appear);
        appearance();
        return 1;
    }
    if (obj == st_locale) {
        int k = locale_choose();
        if (k >= 0) {
            const struct locale *l = &locales[k];
            char lang[16], cps[8];
            unsigned pc;
            const char *atari;
            gemsys_codepages(l->loc, &pc, &atari);  /* its 8-bit sets: GemX's PC code page, the Atari programs' (D33) */
            snprintf(choice.locale, sizeof(choice.locale), "%s", l->loc);
            snprintf(choice.language, sizeof(choice.language), "%.*s", (int)strcspn(l->loc, "_"), l->loc);
            snprintf(choice.ataricp, sizeof(choice.ataricp), "%s", atari);
            choice.codepage = pc;
            snprintf(cps, sizeof(cps), "%u", pc);
            if (!strstr(choice.keyboards, l->kbd) && strlen(choice.keyboards) + 4 < sizeof(choice.keyboards)) {
                size_t kl = strlen(choice.keyboards);  /* its keyboard among the person's, not in force (C9b5c) */
                snprintf(choice.keyboards + kl, sizeof(choice.keyboards) - kl, "%s%s", kl ? "," : "", l->kbd);
            }
            choice_write();
            gemsys_idt_set(l->idt);                 /* its date and time format: the bare-metal edition's _IDT (C9b5c) */
            snprintf(lang, sizeof(lang), "%s.UTF-8", l->loc);            /* always UTF-8 (D20) */
            tell_programs("LANG", lang);
            tell_programs("CODEPAGE", cps);                             /* GemX's 8-bit set */
            tell_programs("ATARICP", atari);                            /* the Atari programs' */
            ot_lang_changed();                  /* every program told, this one too: AP_LANG (D105) */
            printf("DESKTOP: settings: locale %s, the PC code page %u, the ST's set %s\n", lang, pc, atari);
            fflush(stdout);
        }
    } else if (obj == st_kadd || obj == st_krm || obj == st_kup || obj == st_kdn || kbd_row(obj) >= 0) {
        int m = -1;                                 /* the one in force: the selected row */
        for (int r = 0; r < nkmine; r++)
            if (!strcmp(st_kn[kmine[r]], choice.keyboard))
                m = r;
        int row = kbd_row(obj);
        if (row >= 0) {                             /* a row chosen: in force (C9b5c) */
            snprintf(choice.keyboard, sizeof(choice.keyboard), "%s", st_kn[kmine[row]]);
        } else if (obj == st_kadd) {                /* Add...: a popup of the others there are */
            st[st_kadd].ob_state &= (unsigned short)~OS_SELECTED;
            const char *names[KBDS_MAX];
            int which[KBDS_MAX], n = 0;
            for (int k = 0; k < st_nk; k++) {
                int in = 0;
                for (int j = 0; j < nkmine; j++)
                    in |= kmine[j] == k;
                if (!in)
                    which[n] = k, names[n++] = st_kname[k];
            }
            int a = nkmine < KBD_ROWS && n ? paged_popup(st_kadd, names, n, -1) : -1;
            if (a < 0) {
                set_redraw(st_page[SC_KEYBOARD]);
                return 1;
            }
            kmine[nkmine++] = which[a];
        } else if (obj == st_krm && m >= 0 && nkmine > 0) {     /* Remove: the one in force; the first then */
            st[st_krm].ob_state &= (unsigned short)~OS_SELECTED;
            for (int j = m; j + 1 < nkmine; j++)
                kmine[j] = kmine[j + 1];
            nkmine--;
            if (!nkmine) {                          /* none left: US back, at the top, in force */
                for (int k = 0; k < st_nk && !nkmine; k++)
                    if (!strcmp(st_kn[k], "US"))
                        kmine[nkmine++] = k;
                printf("DESKTOP: no keyboard left: US again\n");
                fflush(stdout);
            }
            if (nkmine)
                snprintf(choice.keyboard, sizeof(choice.keyboard), "%s", st_kn[kmine[0]]);
        } else if (obj == st_kup && m > 0) {
            int t = kmine[m];
            kmine[m] = kmine[m - 1], kmine[m - 1] = t;
        } else if (obj == st_kdn && m >= 0 && m + 1 < nkmine) {
            int t = kmine[m];
            kmine[m] = kmine[m + 1], kmine[m + 1] = t;
        } else {
            st[obj].ob_state &= (unsigned short)~OS_SELECTED;
            set_redraw(st_page[SC_KEYBOARD]);
            return 1;
        }
        kbd_lists();
        kbd_apply();
        set_note();
        set_redraw(st_page[SC_KEYBOARD]);
        if (T)
            T->set_done++;
        return 1;
    } else {
        return 1;                               /* a row chosen in a list */
    }
    locale_texts();
    set_note();
    set_redraw(st_page[SC_LOCALE]);
    if (T)
        T->set_done++;
    return 1;
}

void settings_close(void)
{
    short x, y;
    if (!set_dlg)
        return;
    wdlg_close(set_dlg, &x, &y);
    set_x = x, set_y = y;
    wdlg_delete(set_dlg);
    set_dlg = NULL;
    if (T)
        T->set_open = 0;
    admin_forget();                                 /* N11c: the admin's password asked for this Settings alone */
    printf("DESKTOP: settings closed\n");
    fflush(stdout);
}

/* Settings' window topped, if it is open (the dock's Desktop) */
void settings_top(void)
{
    if (set_dlg)
        wind_set(wdlg_get_handle(set_dlg), WF_TOP, 0, 0, 0, 0);
}

/* GEM/Settings, Options/Settings: the window opened (topped if it is) */
void settings(void)
{
    if (set_dlg) {
        wind_set(wdlg_get_handle(set_dlg), WF_TOP, 0, 0, 0, 0);
        return;
    }
    static const char *const cat_words[SC_N] = { N_("Network"), N_("Screen"), N_("Sound"), N_("Appearance"),
                                                 N_("Locale"), N_("Keyboard"), N_("Printers"), N_("Desktop"),
                                                 N_("Users") };
    static char cat_s[SC_N][96];             /* UTF-8: Greek's two bytes a letter */
    choice_read();
    if (!choice.language[0]) {
        const char *l = getenv("LANG");
        snprintf(choice.language, sizeof(choice.language), "%.*s", l && l[0] && strcmp(l, "C") ? (int)strcspn(l, "_.@") : 2,
                 l && l[0] && strcmp(l, "C") ? l : "en");
    }
    if (!choice.keyboard[0])
        gemsys_keyb_name(choice.keyboard);          /* the bare-metal edition's, its _AKP cookie's */
    if (!choice.locale[0]) {
        const char *l = getenv("LANG");
        snprintf(choice.locale, sizeof(choice.locale), "%.*s", l && strchr(l, '_') ? (int)strcspn(l, ".@") : 5,
                 l && strchr(l, '_') ? l : "en_GB");
        if (!locale_of(choice.locale))
            for (int k = 0; k < NLOCALES; k++)
                if (!strncmp(locales[k].loc, choice.language, strlen(choice.language)) &&
                    locales[k].loc[strlen(choice.language)] == '_') {
                    snprintf(choice.locale, sizeof(choice.locale), "%s", locales[k].loc);
                    break;
                }
    }
    {                                           /* the locale's 8-bit sets, always (D33) */
        unsigned pc;
        const char *a;
        gemsys_codepages(choice.locale, &pc, &a);
        snprintf(choice.ataricp, sizeof(choice.ataricp), "%.2s", a);
        choice.codepage = pc;
    }
    st_nl = 0;
    for (size_t k = 0; k < sizeof(langs_known) / sizeof(langs_known[0]) && st_nl < LANGS_MAX; k++)
        if (lang_present(langs_known[k].ll))
            st_li[st_nl++] = (int)k;
    st_nk = keyboards(st_kn, KBDS_MAX);
    locale_texts();

    nst = 0;
    short root = st_add(-1, G_BOX, 0, 0, (OBSPEC){ .index = 0x1100 }, 0, 0, SET_W, SET_H);     /* the paper */
    /* the categories: a white list at the left */
    short list = st_add(root, G_BOX, 0, 0, (OBSPEC){ .index = (1L << 16) | 0x1170 }, 8, 8, SET_LIST_W,
                        (short)(SET_H - 16));                   /* white in a black frame */
    for (int k = 0; k < SC_N; k++) {
        snprintf(cat_s[k], sizeof(cat_s[k]), " %s", _(cat_words[k]));
        ted(&st_cat_ted[k], cat_s[k], 0x01F0, 0);
        st_cat[k] = st_add(list, G_BOXTEXT, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, 0,
                           (OBSPEC){ .tedinfo = &st_cat_ted[k] }, 1, (short)(1 + k * 24), SET_LIST_W - 2, 24);
    }
    /* the pages, at the right, one shown */
    short px = SET_LIST_W + 24, pw = SET_W - px - 12;
    st_head = st_add(root, G_STRING, 0, 0, (OBSPEC){ .free_string = st_head_s }, px, 10, pw, 18);
    for (int k = 0; k < SC_N; k++)
        st_page[k] = st_add(root, G_IBOX, OF_HIDETREE, 0, (OBSPEC){ .index = 0 }, px, 36, pw, SET_H - 84);
    sys_texts();
    /* Network (D108): the connection, the machine's name (C9b5a: the details and the servers are C9d's) */
    static char s_conn[96], s_name[96], s_set[48], s_srv[160];
    snprintf(s_conn, sizeof(s_conn), "%s", _("Connection"));
    snprintf(s_name, sizeof(s_name), "%s", _("The machine's name"));
    snprintf(s_set, sizeof(s_set), "%s", _("Set"));
    s_srv[0] = 0;
    short np = st_page[SC_NETWORK];
    st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_conn }, 0, 2, pw, 18);
    for (int k = 0; k < 5; k++)
        st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = st_net_s[k] }, 16, (short)(22 + k * 18), (short)(pw - 16), 18);
    st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_name }, 0, 118, pw, 18);
    {
        char cur[16] = "";
        if (getenv("HOSTNAME"))
            snprintf(cur, sizeof(cur), "%s", getenv("HOSTNAME"));
        size_t n = strlen(cur);
        while (n && cur[n - 1] == ' ')
            cur[--n] = 0;
        if (!n)
            inf_get(NETWORK_INF, "name", cur, sizeof(cur));
        memset(st_name_text, 0, sizeof(st_name_text));
        snprintf(st_name_text, sizeof(st_name_text), "%.15s", cur);
        memset(st_name_tmpl, '_', 15);
        st_name_tmpl[15] = 0;
        memset(st_name_valid, 'X', 15);
        st_name_valid[15] = 0;
        st_name_ted = (TEDINFO){ st_name_text, st_name_tmpl, st_name_valid, 3, 0, 0, 0x1180, 0, 1, 16, 16 };
    }
    st_name = st_add(np, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_name_ted }, 16, 140, 160, 20);
    st_nameset = st_add(np, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_set }, 188, 138, 72, 24);
    /* N10: the Wi-Fi network and its password, INIT's at the next start (NETWORK.INF) */
    static char s_wifi[128], s_wnote[128];
    snprintf(s_wifi, sizeof(s_wifi), "%s", _("Wi-Fi: the network and its password"));
    snprintf(s_wnote, sizeof(s_wnote), "%s", _("Used when the machine starts again."));
    (void)s_srv;
    st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_wifi }, 0, 172, pw, 18);
    {
        char cur[33] = "", key[33] = "";
        inf_get(NETWORK_INF, "wifi", cur, sizeof(cur));
        inf_get(NETWORK_INF, "wifi_key", key, sizeof(key));
        memset(st_wifi_text, 0, sizeof(st_wifi_text));
        memset(st_wkey_text, 0, sizeof(st_wkey_text));
        snprintf(st_wifi_text, sizeof(st_wifi_text), "%.32s", cur);
        snprintf(st_wkey_text, sizeof(st_wkey_text), "%.32s", key);
        memset(st_wifi_tmpl, '_', 32);
        st_wifi_tmpl[32] = 0;
        memset(st_wifi_valid, 'X', 32);
        st_wifi_valid[32] = 0;
        memcpy(st_wkey_tmpl, st_wifi_tmpl, sizeof(st_wkey_tmpl));
        memcpy(st_wkey_valid, st_wifi_valid, sizeof(st_wkey_valid));
        st_wifi_ted = (TEDINFO){ st_wifi_text, st_wifi_tmpl, st_wifi_valid, 3, 0, 0, 0x1180, 0, 1, 33, 33 };
        st_wkey_ted = (TEDINFO){ st_wkey_text, st_wkey_tmpl, st_wkey_valid, 3, 0, 0, 0x1180, 0, 1, 33, 33 };
    }
    /* each on a row of its own: a field is drawn as wide as its 32 characters' template, not its object */
    st_wifi = st_add(np, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_wifi_ted }, 16, 194, 370, 20);
    st_wkey = st_add(np, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_wkey_ted }, 16, 218, 370, 20);
    st_wifiset = st_add(np, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_set }, 400, 216, 72, 24);
    st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_wnote }, 16, 246, (short)(pw - 16), 18);
    /* N11d: remote login, SSH -- off unless an admin turns it on (admind writes NETWORK.INF; INIT starts sshd and
     * opens the firewall's port at the next start) */
    static char s_ssh[96], s_on[32], s_off[32];
    snprintf(s_ssh, sizeof(s_ssh), "%s", _("Remote login (SSH)"));
    snprintf(s_on, sizeof(s_on), "%s", _("On"));
    snprintf(s_off, sizeof(s_off), "%s", _("Off"));
    {
        char cur[8] = "";
        inf_get(NETWORK_INF, "ssh", cur, sizeof(cur));
        int on = !strcasecmp(cur, "on") || !strcasecmp(cur, "yes");
        st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_ssh }, 0, 280, 190, 18);
        short sg = st_add(np, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 196, 276, 176, 26);
        st_sshon = st_add(sg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, on ? OS_SELECTED : 0,
                          (OBSPEC){ .free_string = s_on }, 0, 2, 80, 22);
        st_sshoff = st_add(sg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, on ? 0 : OS_SELECTED,
                           (OBSPEC){ .free_string = s_off }, 92, 2, 80, 22);
    }
    st_add(np, G_STRING, 0, 0, (OBSPEC){ .free_string = s_wnote }, 16, 306, (short)(pw - 16), 18);
    /* Screen (D108): the mode now, the one for GEM's next start (~/.config/gemx/SCREEN.INF, GEMVDI.PRG's) */
    static char s_now[64], s_next[96], s_scr_note[192], s_scr_drv[192];
    snprintf(s_now, sizeof(s_now), "%s", _("Now"));
    snprintf(s_next, sizeof(s_next), "%s", _("At GEM's next start"));
    snprintf(s_scr_drv, sizeof(s_scr_drv), "%s", _("The firmware's framebuffer, GemX's GEM screen."));
    snprintf(s_scr_note, sizeof(s_scr_note), "%s", _("GEMVDI.PRG sets it when GEM starts again."));
    short sp = st_page[SC_SCREEN];
    st_add(sp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_now }, 0, 2, pw, 18);
    st_add(sp, G_STRING, 0, 0, (OBSPEC){ .free_string = st_scr_now_s }, 16, 22, (short)(pw - 16), 18);
    st_add(sp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_scr_drv }, 16, 40, (short)(pw - 16), 18);
    st_add(sp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_next }, 0, 72, pw, 18);
    ted(&st_scr_ted, st_scr_mode_s, 0x1180, 0);
    st_scrmode = st_add(sp, G_BOXTEXT, OF_TOUCHEXIT, OS_SHADOWED, (OBSPEC){ .tedinfo = &st_scr_ted }, 16, 94,
                        (short)(pw - 32), 22);
    st_add(sp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_scr_note }, 16, 126, (short)(pw - 16), 18);
    /* Sound (D108): the server and its output, as its shared block says */
    static char s_server[96];
    snprintf(s_server, sizeof(s_server), "%s", _("The sound server"));
    short dp = st_page[SC_SOUND];
    st_add(dp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_server }, 0, 2, pw, 18);
    for (int k = 0; k < 3; k++)
        st_add(dp, G_STRING, 0, 0, (OBSPEC){ .free_string = st_snd_s[k] }, 16, (short)(22 + k * 18), (short)(pw - 16), 18);
    /* Printers (D117): the printers, finding and adding one, the queue (printers.inc) */
    prn_page(st_page[SC_PRINTERS], pw);
    /* Users (N11c, D22): the people, an admin's changes (users.inc) */
    usr_page(st_page[SC_USERS], pw);
    /* Appearance: the dialog there is, for now */
    static char appear_txt[192], appear_btn[96];
    snprintf(appear_txt, sizeof(appear_txt), "%s", _("The theme, light or dark, and the accent."));
    snprintf(appear_btn, sizeof(appear_btn), "%s", _("Appearance\xE2\x80\xA6"));
    st_add(st_page[SC_APPEAR], G_STRING, 0, 0, (OBSPEC){ .free_string = appear_txt }, 0, 8, pw, 18);
    st_appear = st_add(st_page[SC_APPEAR], G_BUTTON, OF_SELECTABLE | OF_EXIT, 0,
                       (OBSPEC){ .free_string = appear_btn }, 0, 40, 160, 24);
    /* Locale: the language and region, as a phone lists them; what follows from it */
    static char s_locale[128], s_formats[96], s_cps[160], s_note[192];
    snprintf(s_locale, sizeof(s_locale), "%s", _("Language and region"));
    snprintf(s_formats, sizeof(s_formats), "%s", _("Formats"));
    snprintf(s_cps, sizeof(s_cps), "%s", _("Code pages"));
    snprintf(s_note, sizeof(s_note), "%s", _("Programs started from now on use these."));
    short lp = st_page[SC_LOCALE];
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_locale }, 0, 2, pw, 18);
    ted(&st_pop_ted[0], st_locale_s, 0x1180, 0);
    st_locale = st_add(lp, G_BOXTEXT, OF_TOUCHEXIT, OS_SHADOWED, (OBSPEC){ .tedinfo = &st_pop_ted[0] }, 16, 24,
                       (short)(pw - 32), 22);
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_formats }, 0, 58, pw, 18);
    for (int k = 0; k < 3; k++)
        st_sample[k] = st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = st_sample_s[k] }, 16,
                              (short)(78 + k * 18), (short)(pw - 16), 18);
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_cps }, 0, 140, pw, 18);
    for (int k = 0; k < 3; k++)
        st_cps[k] = st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = st_cps_s[k] }, 16, (short)(160 + k * 18),
                           (short)(pw - 16), 18);
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_note }, 0, 222, pw, 18);
    /* the machine's time zone: an admin's (admind's TIMEZONE), every program's from its start */
    static char s_tz[96], s_tznote[192];
    snprintf(s_tz, sizeof(s_tz), "%s", _("Time zone"));
    snprintf(s_tznote, sizeof(s_tznote), "%s", _("The machine's, for everyone: an admin's password is asked."));
    tz_texts();
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_tz }, 0, 254, pw, 18);
    ted(&st_tz_ted, st_tz_s, 0x1180, 0);
    st_tz = st_add(lp, G_BOXTEXT, OF_TOUCHEXIT, OS_SHADOWED, (OBSPEC){ .tedinfo = &st_tz_ted }, 16, 276,
                   (short)(pw - 32), 22);
    st_add(lp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_tznote }, 16, 304, (short)(pw - 16), 18);
    /* Keyboard (D104, C9b5c): the person's layouts, the one chosen in force; Add..., Remove, arrows */
    static char s_have[96], s_add[64], s_rm[64], s_force[192], s_dual[192], s_try[96];
    snprintf(s_have, sizeof(s_have), "%s", _("Keyboards"));
    snprintf(s_add, sizeof(s_add), "%s", _("Add\xE2\x80\xA6"));
    snprintf(s_rm, sizeof(s_rm), "%s", _("Remove"));
    snprintf(s_force, sizeof(s_force), "%s", _("The one chosen is in force, for every program."));
    /* Ctrl+Shift (bios/ikbd.c, GEM.PRG): the person's next layout; with one, a two-alphabet layout's other half */
    snprintf(s_dual, sizeof(s_dual), "%s", _("Ctrl+Shift: the next keyboard."));
    snprintf(s_try, sizeof(s_try), "%s", _("Try it:"));
    for (int k = 0; k < st_nk; k++)
        kbd_name(st_kn[k], st_kname[k], sizeof(st_kname[k]));
    {                                               /* the person's: LANG.INF's, and the one in force */
        char now[9] = "", list[96] = "";
        gemsys_keyb_name(now);                      /* as Ctrl+Shift or the bar's menu left it */
        if (now[0])
            snprintf(choice.keyboard, sizeof(choice.keyboard), "%s", now);
        snprintf(list, sizeof(list), "%s,%s", choice.keyboards, choice.keyboard);
        nkmine = 0;
        for (char *s = list; *s && nkmine < KBD_ROWS;) {
            char nm[16];
            size_t m = 0;
            while (*s && *s != ',' && m + 1 < sizeof(nm))
                nm[m++] = *s++;
            nm[m] = 0;
            if (*s == ',')
                s++;
            int seen = 0;
            for (int j = 0; j < nkmine; j++)
                seen |= !strcasecmp(st_kn[kmine[j]], nm);
            for (int k = 0; k < st_nk && !seen && nkmine < KBD_ROWS; k++)
                if (!strcasecmp(st_kn[k], nm))
                    kmine[nkmine++] = k;
        }
        if (!nkmine)
            kmine[nkmine++] = 0;                    /* US */
    }
    short kp = st_page[SC_KEYBOARD], lw = 220, rows = (short)(KBD_ROWS * 20 + 2);
    st_add(kp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_have }, 16, 2, lw, 18);
    short lm = st_add(kp, G_BOX, 0, 0, (OBSPEC){ .index = (1L << 16) | 0x1170 }, 16, 22, lw, rows);
    for (int r = 0; r < KBD_ROWS; r++) {
        ted(&st_mine_ted[r], st_mine_s[r], 0x01F0, 0);
        st_mine[r] = st_add(lm, G_BOXTEXT, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, 0,
                            (OBSPEC){ .tedinfo = &st_mine_ted[r] }, 1, (short)(1 + r * 20), (short)(lw - 2), 20);
    }
    short bx = (short)(16 + lw + 12), bw = (short)(pw - bx - 8);
    st_kadd = st_add(kp, G_BUTTON, OF_SELECTABLE | OF_TOUCHEXIT, 0, (OBSPEC){ .free_string = s_add }, bx, 22, bw, 24);
    st_krm = st_add(kp, G_BUTTON, OF_SELECTABLE | OF_TOUCHEXIT, 0, (OBSPEC){ .free_string = s_rm }, bx, 52, bw, 24);
    /* GEM's arrows (G_BOXCHAR 01h, 02h: up, down), the theme's way -- TOS4's hollow ones: the chosen one moved */
    st_kup = st_add(kp, G_BOXCHAR, OF_TOUCHEXIT | OF_FL3DACT, 0, (OBSPEC){ .index = (0x01L << 24) | (1L << 16) | 0x1100 },
                    bx, 86, 32, 22);
    st_kdn = st_add(kp, G_BOXCHAR, OF_TOUCHEXIT | OF_FL3DACT, 0, (OBSPEC){ .index = (0x02L << 24) | (1L << 16) | 0x1100 },
                    (short)(bx + 40), 86, 32, 22);
    kbd_lists();
    short ty = (short)(22 + rows + 6);
    st_add(kp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_force }, 0, ty, pw, 18);
    st_add(kp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_dual }, 0, (short)(ty + 18), pw, 18);
    ty = (short)(ty + 10);
    st_add(kp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_try }, 0, (short)(ty + 32), 80, 18);
    memset(st_try_text, 0, sizeof(st_try_text));
    memset(st_try_tmpl, '_', 32);
    st_try_tmpl[32] = 0;
    memset(st_try_valid, 'X', 32);
    st_try_valid[32] = 0;
    st_try_ted = (TEDINFO){ st_try_text, st_try_tmpl, st_try_valid, 3, 0, 0, 0x1180, 0, 1, 33, 33 };
    st_try = st_add(kp, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_try_ted }, 88, (short)(ty + 30),
                    (short)(pw - 96), 20);
    /* Desktop (C9b5d): the Desktop's preferences -- confirm copies, deletes, overwrites (DESKTOP.INF's #E) */
    static char s_conf[3][96], s_yes[32], s_no[32];
    static const char *const conf_words[3] = { N_("Confirm copies:"), N_("Confirm deletes:"), N_("Confirm overwrites:") };
    snprintf(s_yes, sizeof(s_yes), "%s", _("Yes"));
    snprintf(s_no, sizeof(s_no), "%s", _("No"));
    short dkp = st_page[SC_DESKTOP];
    for (int r = 0; r < 3; r++) {
        const int on = r == 0 ? prefs.confcpy : r == 1 ? prefs.confdel : prefs.confovwr;
        snprintf(s_conf[r], sizeof(s_conf[r]), "%s", _(conf_words[r]));
        st_add(dkp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_conf[r] }, 0, (short)(6 + r * 34), 200, 18);
        short grp = st_add(dkp, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 200, (short)(r * 34), 176, 26);
        st_dyes[r] = st_add(grp, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, on ? OS_SELECTED : 0,
                            (OBSPEC){ .free_string = s_yes }, 0, 2, 80, 22);
        st_dno[r] = st_add(grp, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, on ? 0 : OS_SELECTED,
                           (OBSPEC){ .free_string = s_no }, 92, 2, 80, 22);
    }
    /* N7j (D19): the double-click speed (evnt_dclick's 0-4, slow to fast) and the text cursor's blink */
    static char s_dck[96], s_blink[96];
    static const char *const speeds[5] = { "1", "2", "3", "4", "5" };
    int dnow = theme_input_choice("dclick", 3), bnow = theme_input_choice("blink", 1);
    snprintf(s_dck, sizeof(s_dck), "%s", _("Double-click speed:"));
    snprintf(s_blink, sizeof(s_blink), "%s", _("Cursor blinks:"));
    st_add(dkp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_dck }, 0, (short)(6 + 3 * 34 + 10), 200, 18);
    short dg = st_add(dkp, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 200, (short)(3 * 34 + 10), 240, 26);
    for (int k = 0; k < 5; k++)
        st_dck[k] = st_add(dg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, k == dnow ? OS_SELECTED : 0,
                           (OBSPEC){ .free_string = (char *)speeds[k] }, (short)(k * 46), 2, 40, 22);
    st_add(dkp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_blink }, 0, (short)(6 + 4 * 34 + 10), 200, 18);
    short bg = st_add(dkp, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 200, (short)(4 * 34 + 10), 176, 26);
    st_byes = st_add(bg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, bnow ? OS_SELECTED : 0,
                     (OBSPEC){ .free_string = s_yes }, 0, 2, 80, 22);
    st_bno = st_add(bg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, bnow ? 0 : OS_SELECTED,
                    (OBSPEC){ .free_string = s_no }, 92, 2, 80, 22);
    /* N12b3 (D20): the web browser links open in -- NetsurfWPE (WPE WebKit) or NetSurf (its own engine), the ones
     * installed; WEB.INF's, /System/GEM/libexec/openurl's (GTK's and the AESXCL programs' links go there) */
    static char s_web[96], s_wpe[] = "NetsurfWPE", s_ns[] = "NetSurf";
    int have[2] = { !access(WEB_WPE, X_OK), !access(WEB_NS, X_OK) };
    st_web[0] = st_web[1] = -1;
    if (have[0] || have[1]) {
        char cur[32] = "";
        inf_get(WEB_INF, "browser", cur, sizeof(cur));
        int pick = !strcmp(cur, "netsurf") && have[1] ? 1 : !strcmp(cur, "netsurfwpe") && have[0] ? 0 : have[0] ? 0 : 1;
        snprintf(s_web, sizeof(s_web), "%s", _("Web browser:"));
        st_add(dkp, G_STRING, 0, 0, (OBSPEC){ .free_string = s_web }, 0, (short)(6 + 5 * 34 + 10), 200, 18);
        short wg = st_add(dkp, G_IBOX, 0, 0, (OBSPEC){ .index = 0 }, 200, (short)(5 * 34 + 10), 240, 26);
        for (int k = 0, x = 0; k < 2; k++)
            if (have[k]) {
                st_web[k] = st_add(wg, G_BUTTON, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, k == pick ? OS_SELECTED : 0,
                                   (OBSPEC){ .free_string = k ? s_ns : s_wpe }, (short)x, 2, 110, 22);
                x += 118;
            }
    }
    /* Close */
    static char s_close[64];
    snprintf(s_close, sizeof(s_close), "%s", _("Close"));
    st_close = st_add(root, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                      (OBSPEC){ .free_string = s_close }, (short)(SET_W - 104), (short)(SET_H - 36), 88, 24);
    set_show(set_cur);
    set_dlg = wdlg_create(settings_handler, st, NULL, 0, NULL, 0);
    static char title[48];
    snprintf(title, sizeof(title), " %s ", _("Settings"));
    if (!set_dlg || !wdlg_open(set_dlg, title, NAME | CLOSER | MOVER, set_x, set_y, 0, NULL)) {
        if (set_dlg)
            wdlg_delete(set_dlg);
        set_dlg = NULL;
        return;
    }
    set_note();
    if (T) {
        T->set_open = 1;
        T->set_shown++;
        printf("DESKTOP: settings: the locale box at %d,%d %dx%d\n", T->set_locale.x, T->set_locale.y,
               T->set_locale.w, T->set_locale.h);  /* desk64.py's (C9b5b) */
        printf("DESKTOP: settings: the categories at %d,%d %dx%d, Close at %d,%d\n", T->set_cat[0].x,
               T->set_cat[0].y, T->set_cat[0].w, T->set_cat[0].h, T->set_close.x, T->set_close.y);
        printf("DESKTOP: settings: the keyboards' first row at %d,%d %dx%d, Add at %d,%d, the field at %d,%d\n",
               T->set_mine[0].x, T->set_mine[0].y, T->set_mine[0].w, T->set_mine[0].h, T->set_kbtn[0].x,
               T->set_kbtn[0].y, T->set_try.x, T->set_try.y);   /* C9b5c */
        printf("DESKTOP: settings: the keyboards' Remove at %d,%d %dx%d\n", T->set_kbtn[1].x, T->set_kbtn[1].y,
               T->set_kbtn[1].w, T->set_kbtn[1].h);     /* desk64.py's: every layout removed, US back */
        for (int r = 0; r < 3; r++) {               /* C9b5d: the Desktop page's Yes and No */
            short yx, yy, nx, ny;
            objc_offset(st, st_dyes[r], &yx, &yy);
            objc_offset(st, st_dno[r], &nx, &ny);
            printf("DESKTOP: settings: confirm %d's Yes at %d,%d, No at %d,%d\n", r, yx, yy, nx, ny);
        }
        short qx, qy;                               /* C9f3: the Printers page's Print queue... */
        objc_offset(st, st_prn_queue, &qx, &qy);
        printf("DESKTOP: settings: Print queue at %d,%d %dx%d\n", qx, qy, st[st_prn_queue].ob_width,
               st[st_prn_queue].ob_height);
        objc_offset(st, st_tz, &qx, &qy);           /* the Locale page's time zone */
        printf("DESKTOP: settings: the time zone at %d,%d %dx%d: %s (%d objects)\n", qx, qy, st[st_tz].ob_width,
               st[st_tz].ob_height, st_tz_s, nst);
        objc_offset(st, st_scrmode, &qx, &qy);      /* the Screen page's mode (desk0's) */
        printf("DESKTOP: settings: the screen mode at %d,%d %dx%d: %s\n", qx, qy, st[st_scrmode].ob_width,
               st[st_scrmode].ob_height, st_scr_mode_s);
        fflush(stdout);
    }
    printf("DESKTOP: settings: %s, %s, the PC code page %u, the ST's set %s, keyboard %s; code pages: %s | %s | %s\n",
           cat_words[set_cur], choice.locale, choice.codepage, choice.ataricp, choice.keyboard, st_cps_s[0],
           st_cps_s[1], st_cps_s[2]);
    fflush(stdout);
}

/* Options > Set preferences, Change resolution: Settings at its Desktop or Screen page (C9b5d) */
void settings_page(int k)
{
    set_cur = k;
    if (!set_dlg) {
        settings();
        return;
    }
    set_show(k);
    set_note();
    set_redraw(ROOT);
    wind_set(wdlg_get_handle(set_dlg), WF_TOP, 0, 0, 0, 0);
    printf("DESKTOP: settings: %d shown\n", k);
    fflush(stdout);
}
