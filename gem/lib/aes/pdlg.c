/* GemX -- AES.SLB's print dialog: MagiC's pdlg_* (design.md D117).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A window dialog (wdlg.c) over the printers VDI.SLB knows
 * (v_create_driver_info: "Print to PDF", always and first -- the default unless the machine's
 * PRINTERS.INF names one of its printers, D47 -- then PRINTERS.INF's):
 * the printer, a popup; the PDF file's name and a button to choose it
 * (the file selector), for "Print to PDF" alone; then, in the print dialog
 * (PDLG_PRINT), which pages -- all, or from and to -- and how many
 * copies; the paper, a popup of the printer's; portrait or landscape;
 * colour or grey (grey alone for a printer without colour); the quality,
 * a popup of the printer's resolutions; one side or two (a printer that
 * prints both).  OK ("Print" in the print dialog) writes what was chosen
 * into the program's PRN_SETTINGS, which v_opnprn opens the printer by.
 * The document's name goes into the settings too (mac_settings, GemX's
 * use of it): the print job's title.
 *
 * pdlg_open shows it in the program's own loop (pdlg_evnt), pdlg_do alone.
 * A program's sub-dialogs (pdlg_add_sub_dialogs) are kept and their
 * init_dlg and reset_dlg called, not shown: one page of settings here.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "objacc.h"

#define PRN_DUPLEX      0x10000L            /* PRN_ENTRY's printer_capabilities: prints both sides (GemX's) */
#define MAXITEMS        16

enum {
    N_BOX, N_PRN_L, N_PRN, N_FILE_L, N_FILE, N_FILE_B,
    N_PAGES_L, N_PGRP, N_ALL, N_RANGE, N_FROM, N_TO_L, N_TO,
    N_COPIES_L, N_COPIES,
    N_PAPER_L, N_PAPER,
    N_ORIENT_L, N_OGRP, N_PORT, N_LAND,
    N_COLOR_L, N_CGRP, N_COLOR, N_GREY,
    N_DPI_L, N_DPI, N_SIDES_L, N_SIDES,
    N_CANCEL, N_OK, N_COUNT
};

struct _prn_dialog {
    short dialog_flags, option_flags;
    DRV_INFO *di;                           /* the printers */
    PDLG_SUB *subs;
    PRN_SETTINGS cur, *out;                 /* being chosen; the program's */
    char doc[120];
    OBJECT t[N_COUNT];
    TEDINFO te[8];
    char prn_s[40], file_s[128], file_show[48], paper_s[36], dpi_s[16], sides_s[32];
    char from_s[8], to_s[8], copies_s[8];
    DIALOG *d;
    short button;                           /* what ended it, 0 not yet */
};

static const char *const SIDES[3] = { "One side", "Both, long edge", "Both, short edge" };

/* ---- the printers -------------------------------------------------------------------- */

static PRN_ENTRY *printer(PRN_DIALOG *pd, long id)
{
    for (PRN_ENTRY *e = pd->di ? pd->di->printers : NULL; e; e = e->next)
        if (e->printer_id == id)
            return e;
    return NULL;
}

static PRN_ENTRY *current(PRN_DIALOG *pd)
{
    PRN_ENTRY *e = printer(pd, pd->cur.printer_id);
    if (!e && pd->di)
        e = pd->di->printers;
    return e;
}

static MEDIA_SIZE *paper(PRN_ENTRY *e, long id)
{
    for (MEDIA_SIZE *m = e ? e->papers : NULL; m; m = m->next)
        if (m->size_id == id)
            return m;
    return NULL;
}

static int has_color(PRN_ENTRY *e)
{
    for (PRN_MODE *m = e ? e->modes : NULL; m; m = m->next)
        if (m->color_capabilities & 0xFF00)
            return 1;
    return 0;
}

/* the settings made to fit the printer: its paper, a resolution it has, grey if it has no colour */
static void fit(PRN_DIALOG *pd)
{
    PRN_ENTRY *e = current(pd);
    if (!e)
        return;
    pd->cur.printer_id = e->printer_id;
    pd->cur.driver_id = e->driver_id;
    if (e->printer_id) {
        snprintf(pd->cur.device, sizeof(pd->cur.device), "%s", e->name);
    } else if (!strchr(pd->cur.device, '/')) {    /* a PDF file named after the document, in ~/Documents */
        char base[100];
        const char *d = pd->doc, *sl = strrchr(d, '/');
        const char *bs = sl ? sl + 1 : d;
        size_t bn = strlen(bs) < sizeof(base) - 1 ? strlen(bs) : sizeof(base) - 1;
        memcpy(base, bs, bn);
        base[bn] = 0;
        char *dot = strrchr(base, '.');
        if (dot && dot != base)
            *dot = 0;
        for (char *q = base; *q; q++)
            if (strchr("/:*?\"<>|", *q))
                *q = '_';
        const char *home = getenv("HOME");          /* the person's Documents (N9d) */
        snprintf(pd->cur.device, sizeof(pd->cur.device), "%s/Documents/%s.pdf", home && *home ? home : "",
                 base[0] ? base : "Print");
    }
    if (!paper(e, pd->cur.size_id) && e->papers)
        pd->cur.size_id = e->papers->size_id;
    PRN_MODE *m = e->modes;
    for (PRN_MODE *k = e->modes; k; k = k->next)
        if (k->hdpi == pd->cur.mode_hdpi)
            m = k;
    if (m) {
        pd->cur.mode_id = m->mode_id;
        pd->cur.mode_hdpi = m->hdpi, pd->cur.mode_vdpi = m->vdpi;
    }
    if (!has_color(e))
        pd->cur.color_mode = CC_256_GREY;
    else if (!pd->cur.color_mode)
        pd->cur.color_mode = CC_16M_COLOR;
    if (!(e->printer_capabilities & PRN_DUPLEX))
        pd->cur.prn_sides = 0;
}

/* ---- the tree ---------------------------------------------------------------------------- */

static void set_hidden(OBJECT *t, short obj, int hide)
{
    if (hide)
        t[obj].ob_flags |= OF_HIDETREE;
    else
        t[obj].ob_flags &= (unsigned short)~OF_HIDETREE;
}

static void set_off(OBJECT *t, short obj, int off)
{
    if (off)
        t[obj].ob_state |= OS_DISABLED;
    else
        t[obj].ob_state &= (unsigned short)~OS_DISABLED;
}

static void set_sel(OBJECT *t, short obj, int sel)
{
    if (sel)
        t[obj].ob_state |= OS_SELECTED;
    else
        t[obj].ob_state &= (unsigned short)~OS_SELECTED;
}

/* the file's name as it fits: its end */
static void show_file(PRN_DIALOG *pd)
{
    const char *f = pd->cur.device;
    size_t n = strlen(f), room = sizeof(pd->file_show) - 1;
    if (n > room - 6)
        snprintf(pd->file_show, sizeof(pd->file_show), "...%s", f + n - (room - 6));
    else
        snprintf(pd->file_show, sizeof(pd->file_show), "%s", f);
}

/* the settings into the objects */
static void show(PRN_DIALOG *pd)
{
    OBJECT *t = pd->t;
    PRN_ENTRY *e = current(pd);
    snprintf(pd->prn_s, sizeof(pd->prn_s), " %s", e ? (e->printer_id ? e->name : A_("Print to PDF")) : A_("No printer"));
    int file = e && !e->printer_id;
    set_hidden(t, N_FILE_L, !file);
    set_hidden(t, N_FILE, !file);
    set_hidden(t, N_FILE_B, !file);
    show_file(pd);
    int all = pd->cur.first_page <= PG_MIN_PAGE && pd->cur.last_page >= PG_MAX_PAGE;
    set_sel(t, N_ALL, all);
    set_sel(t, N_RANGE, !all);
    if (all) {
        pd->from_s[0] = pd->to_s[0] = 0;
    } else {
        snprintf(pd->from_s, sizeof(pd->from_s), "%d", pd->cur.first_page);
        snprintf(pd->to_s, sizeof(pd->to_s), "%d", pd->cur.last_page);
    }
    snprintf(pd->copies_s, sizeof(pd->copies_s), "%d", pd->cur.no_copies > 0 ? pd->cur.no_copies : 1);
    int print = (pd->option_flags & PDLG_PRINT) != 0;
    for (short o = N_PAGES_L; o <= N_TO; o++)
        set_hidden(t, o, !print);
    set_hidden(t, N_COPIES_L, !print && !(pd->option_flags & PDLG_ALWAYS_COPIES));
    set_hidden(t, N_COPIES, !print && !(pd->option_flags & PDLG_ALWAYS_COPIES));
    MEDIA_SIZE *m = paper(e, pd->cur.size_id);
    snprintf(pd->paper_s, sizeof(pd->paper_s), " %s", m ? m->name : "A4");
    set_sel(t, N_PORT, pd->cur.orientation != PG_LANDSCAPE);
    set_sel(t, N_LAND, pd->cur.orientation == PG_LANDSCAPE);
    int color = (pd->cur.color_mode & 0xFF00) != 0;
    set_sel(t, N_COLOR, color);
    set_sel(t, N_GREY, !color);
    set_off(t, N_COLOR, !has_color(e));
    snprintf(pd->dpi_s, sizeof(pd->dpi_s), " %d dpi", pd->cur.mode_hdpi);
    long sides = pd->cur.prn_sides >= 0 && pd->cur.prn_sides <= 2 ? pd->cur.prn_sides : 0;
    snprintf(pd->sides_s, sizeof(pd->sides_s), " %s", A_(SIDES[sides]));
    set_off(t, N_SIDES, !e || !(e->printer_capabilities & PRN_DUPLEX));
    t[N_OK].ob_spec.free_string = print ? (char *)A_("Print") : (char *)A_("OK");
}

/* the objects into the settings */
static void take(PRN_DIALOG *pd)
{
    OBJECT *t = pd->t;
    if (pd->option_flags & PDLG_PRINT) {
        if (t[N_RANGE].ob_state & OS_SELECTED) {
            int a = atoi(pd->from_s), b = atoi(pd->to_s);
            pd->cur.first_page = (short)(a >= PG_MIN_PAGE ? a : PG_MIN_PAGE);
            pd->cur.last_page = (short)(b >= pd->cur.first_page ? b : pd->cur.first_page);
        } else {
            pd->cur.first_page = PG_MIN_PAGE, pd->cur.last_page = PG_MAX_PAGE;
        }
    }
    int c = atoi(pd->copies_s);
    pd->cur.no_copies = (short)(c >= 1 && c <= 999 ? c : 1);
    pd->cur.orientation = (t[N_LAND].ob_state & OS_SELECTED) ? PG_LANDSCAPE : PG_PORTRAIT;
    pd->cur.color_mode = (t[N_COLOR].ob_state & OS_SELECTED) && !(t[N_COLOR].ob_state & OS_DISABLED)
                             ? CC_16M_COLOR : CC_256_GREY;
    snprintf(pd->cur.mac_settings.inside, sizeof(pd->cur.mac_settings.inside), "%s", pd->doc);
}

static void field(PRN_DIALOG *pd, int k, char *text, const char *tmpl, const char *valid)
{
    pd->te[k] = (TEDINFO){ text, (char *)tmpl, (char *)valid, IBM, 0, TE_LEFT, 0x1180, 0, 1,
                           (short)(strlen(valid) + 1), (short)(strlen(tmpl) + 1) };
}

static void build(PRN_DIALOG *pd)
{
    OBJECT *t = pd->t;
    const short W = 448, H = 264, LX = 8, CX = 116, R = 24;
#define RADIO (OF_SELECTABLE | OF_RBUTTON)
#define MX (OS_WHITEBAK | 0xFF00)
#define POPUP(o, te_i, text, x, y, w, nx)                                                                  \
    pd->te[te_i] = (TEDINFO){ text, "", "", IBM, 0, TE_LEFT, 0x1180, 0, 1, 1, 1 };                       \
    t[o] = (OBJECT){ nx, -1, -1, G_BOXTEXT, OF_TOUCHEXIT, OS_SHADOWED, { .tedinfo = &pd->te[te_i] }, x, y, w, 20 }
    t[N_BOX] = (OBJECT){ -1, N_PRN_L, N_OK, G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, W, H };
    t[N_PRN_L] = (OBJECT){ N_PRN, -1, -1, G_STRING, 0, 0, { .free_string = A_("Printer:") }, LX, 10, 100, 16 };
    POPUP(N_PRN, 0, pd->prn_s, CX, 8, 320, N_FILE_L);
    t[N_FILE_L] = (OBJECT){ N_FILE, -1, -1, G_STRING, 0, 0, { .free_string = A_("File:") }, LX, 10 + R, 100, 16 };
    pd->te[1] = (TEDINFO){ pd->file_show, "", "", IBM, 0, TE_LEFT, 0x1180, 0, 1, 1, 1 };
    t[N_FILE] = (OBJECT){ N_FILE_B, -1, -1, G_TEXT, 0, 0, { .tedinfo = &pd->te[1] }, CX, 10 + R, 232, 16 };
    t[N_FILE_B] = (OBJECT){ N_PAGES_L, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, { .free_string = A_("Choose...") },
                            CX + 236, 8 + R, 84, 20 };
    t[N_PAGES_L] = (OBJECT){ N_PGRP, -1, -1, G_STRING, 0, 0, { .free_string = A_("Pages:") }, LX, 12 + 2 * R + 6, 100, 16 };
    t[N_PGRP] = (OBJECT){ N_COPIES_L, N_ALL, N_TO, G_IBOX, 0, 0, { .index = 0 }, CX, 2 * R + 14, 320, 20 };
    t[N_ALL] = (OBJECT){ N_RANGE, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("All") }, 0, 0, 64, 20 };
    t[N_RANGE] = (OBJECT){ N_FROM, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("From") }, 72, 0, 72, 20 };
    field(pd, 2, pd->from_s, "____", "9999");
    t[N_FROM] = (OBJECT){ N_TO_L, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &pd->te[2] }, 148, 2, 48, 16 };
    t[N_TO_L] = (OBJECT){ N_TO, -1, -1, G_STRING, 0, 0, { .free_string = A_("to") }, 204, 2, 24, 16 };
    field(pd, 3, pd->to_s, "____", "9999");
    t[N_TO] = (OBJECT){ N_PGRP, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &pd->te[3] }, 232, 2, 48, 16 };
    t[N_COPIES_L] = (OBJECT){ N_COPIES, -1, -1, G_STRING, 0, 0, { .free_string = A_("Copies:") }, LX, 3 * R + 16, 100, 16 };
    field(pd, 4, pd->copies_s, "___", "999");
    t[N_COPIES] = (OBJECT){ N_PAPER_L, -1, -1, G_FTEXT, OF_EDITABLE, 0, { .tedinfo = &pd->te[4] }, CX, 3 * R + 16, 40, 16 };
    const short Y2 = 4 * R + 24;            /* the paper's part */
    t[N_PAPER_L] = (OBJECT){ N_PAPER, -1, -1, G_STRING, 0, 0, { .free_string = A_("Paper:") }, LX, Y2 + 2, 100, 16 };
    POPUP(N_PAPER, 5, pd->paper_s, CX, Y2, 160, N_ORIENT_L);
    t[N_ORIENT_L] = (OBJECT){ N_OGRP, -1, -1, G_STRING, 0, 0, { .free_string = A_("Orientation:") }, LX, Y2 + R + 2, 100,
                              16 };
    t[N_OGRP] = (OBJECT){ N_COLOR_L, N_PORT, N_LAND, G_IBOX, 0, 0, { .index = 0 }, CX, Y2 + R, 320, 20 };
    t[N_PORT] = (OBJECT){ N_LAND, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("Portrait") }, 0, 0, 104, 20 };
    t[N_LAND] = (OBJECT){ N_OGRP, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("Landscape") }, 112, 0, 120, 20 };
    t[N_COLOR_L] = (OBJECT){ N_CGRP, -1, -1, G_STRING, 0, 0, { .free_string = A_("Colour:") }, LX, Y2 + 2 * R + 2, 100,
                             16 };
    t[N_CGRP] = (OBJECT){ N_DPI_L, N_COLOR, N_GREY, G_IBOX, 0, 0, { .index = 0 }, CX, Y2 + 2 * R, 320, 20 };
    t[N_COLOR] = (OBJECT){ N_GREY, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("Colour") }, 0, 0, 104, 20 };
    t[N_GREY] = (OBJECT){ N_CGRP, -1, -1, G_BUTTON, RADIO, MX, { .free_string = A_("Grey") }, 112, 0, 120, 20 };
    t[N_DPI_L] = (OBJECT){ N_DPI, -1, -1, G_STRING, 0, 0, { .free_string = A_("Quality:") }, LX, Y2 + 3 * R + 2, 100,
                           16 };
    POPUP(N_DPI, 6, pd->dpi_s, CX, Y2 + 3 * R, 104, N_SIDES_L);
    t[N_SIDES_L] = (OBJECT){ N_SIDES, -1, -1, G_STRING, 0, 0, { .free_string = A_("Sides:") }, CX + 116, Y2 + 3 * R + 2,
                             56, 16 };
    POPUP(N_SIDES, 7, pd->sides_s, CX + 172, Y2 + 3 * R, 148, N_CANCEL);
    t[N_CANCEL] = (OBJECT){ N_OK, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, { .free_string = A_("Cancel") },
                            W - 192, H - 30, 84, 20 };
    t[N_OK] = (OBJECT){ N_BOX, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                        { .free_string = A_("Print") }, W - 96, H - 30, 84, 20 };
#undef POPUP
#undef MX
#undef RADIO
}

/* ---- the popups ------------------------------------------------------------------------ */

/* a popup of n strings under the object at; the one chosen, -1 none */
static int popup(PRN_DIALOG *pd, short at, const char *const *items, int n, int sel)
{
    OBJECT p[MAXITEMS + 1];
    char text[MAXITEMS][40];
    short w = pd->t[at].ob_width;
    if (n > MAXITEMS)
        n = MAXITEMS;
    if (n <= 0)
        return -1;
    p[0] = (OBJECT){ -1, 1, (short)n, G_BOX, 0, OS_SHADOWED, { .index = 0x00FF1100L }, 0, 0, w, (short)(n * 18) };
    for (int k = 0; k < n; k++) {
        snprintf(text[k], sizeof(text[k]), "    %s", items[k]);     /* room for the check mark */
        p[k + 1] = (OBJECT){ (short)(k + 1 < n ? k + 2 : 0), -1, -1, G_STRING, OF_SELECTABLE, k == sel ? OS_CHECKED : 0,
                             { .free_string = text[k] }, 0, (short)(k * 18), w, 18 };
    }
    p[n].ob_flags |= OF_LASTOB;
    short x, y;
    aes_objc_offset(pd->t, at, &x, &y);
    short got = aes_form_popup(p, x, (short)(y + pd->t[at].ob_height));
    return got > 0 ? got - 1 : -1;
}

static void choose_printer(PRN_DIALOG *pd)
{
    const char *names[MAXITEMS];
    long ids[MAXITEMS];
    int n = 0, sel = -1;
    for (PRN_ENTRY *e = pd->di ? pd->di->printers : NULL; e && n < MAXITEMS; e = e->next) {
        if (e->printer_id == pd->cur.printer_id)
            sel = n;
        ids[n] = e->printer_id;
        names[n++] = e->printer_id ? e->name : A_("Print to PDF");
    }
    int k = popup(pd, N_PRN, names, n, sel);
    if (k < 0 || ids[k] == pd->cur.printer_id)
        return;
    PRN_ENTRY *was = current(pd), *e = printer(pd, ids[k]);
    pd->cur.printer_id = ids[k];
    if (!ids[k])
        pd->cur.device[0] = 0;
    for (PDLG_SUB *s = pd->subs; s; s = s->next)       /* the program's sub-dialogs told */
        if (s->reset_dlg && was != e)
            s->reset_dlg(&pd->cur, s);
    fit(pd);
}

static void choose_paper(PRN_DIALOG *pd)
{
    const char *names[MAXITEMS];
    long ids[MAXITEMS];
    int n = 0, sel = -1;
    for (MEDIA_SIZE *m = current(pd) ? current(pd)->papers : NULL; m && n < MAXITEMS; m = m->next) {
        if (m->size_id == pd->cur.size_id)
            sel = n;
        ids[n] = m->size_id;
        names[n++] = m->name;
    }
    int k = popup(pd, N_PAPER, names, n, sel);
    if (k >= 0)
        pd->cur.size_id = ids[k];
}

static void choose_dpi(PRN_DIALOG *pd)
{
    const char *names[MAXITEMS];
    PRN_MODE *modes[MAXITEMS];
    int n = 0, sel = -1;
    for (PRN_MODE *m = current(pd) ? current(pd)->modes : NULL; m && n < MAXITEMS; m = m->next) {
        if (m->hdpi == pd->cur.mode_hdpi)
            sel = n;
        modes[n] = m;
        names[n++] = m->name;
    }
    int k = popup(pd, N_DPI, names, n, sel);
    if (k >= 0) {
        pd->cur.mode_id = modes[k]->mode_id;
        pd->cur.mode_hdpi = modes[k]->hdpi, pd->cur.mode_vdpi = modes[k]->vdpi;
    }
}

static void choose_sides(PRN_DIALOG *pd)
{
    const char *names[3] = { A_(SIDES[0]), A_(SIDES[1]), A_(SIDES[2]) };
    int k = popup(pd, N_SIDES, names, 3, (int)pd->cur.prn_sides);
    if (k >= 0)
        pd->cur.prn_sides = k;
}

/* the PDF file: the file selector, its folder and name */
static void choose_file(PRN_DIALOG *pd)
{
    char path[256], file[128];
    snprintf(path, sizeof(path), "%s", pd->cur.device);
    char *slash = strrchr(path, '/');
    if (slash) {
        snprintf(file, sizeof(file), "%s", slash + 1);
        strcpy(slash + 1, "*.pdf");
    } else {
        const char *home = getenv("HOME");
        snprintf(path, sizeof(path), "%s/Documents/*.pdf", home && *home ? home : "");
        snprintf(file, sizeof(file), "Print.pdf");
    }
    short button = 0;
    if (!aes_fsel_exinput(path, file, &button, A_("Print to a PDF file")) || !button || !file[0])
        return;
    slash = strrchr(path, '/');
    if (slash)
        slash[1] = 0;
    if (!strchr(file, '.'))
        strncat(file, ".pdf", sizeof(file) - strlen(file) - 1);
    char full[400];
    snprintf(full, sizeof(full), "%s%s", path, file);
    size_t n = strlen(full) < sizeof(pd->cur.device) - 1 ? strlen(full) : sizeof(pd->cur.device) - 1;
    memcpy(pd->cur.device, full, n);
    pd->cur.device[n] = 0;
}

/* ---- the dialog ------------------------------------------------------------------------------ */

static void redraw(PRN_DIALOG *pd)
{
    show(pd);
    if (pd->d)
        aes_wdlg_redraw(pd->d, NULL, N_BOX, MAX_DEPTH);
}

static short handler(DIALOG *d, EVNT *ev, short obj, short clicks, void *data)
{
    (void)ev, (void)clicks, (void)data;
    PRN_DIALOG *pd = wdlg_get_udata(d);
    if (obj == HNDL_CLSD) {
        pd->button = PDLG_CANCEL;
        return 0;
    }
    if (obj == HNDL_EDCH) {                 /* a page typed: pages from-to */
        short cur = 0;
        wdlg_get_edit(d, &cur);
        if ((cur == N_FROM || cur == N_TO) && !(pd->t[N_RANGE].ob_state & OS_SELECTED)) {
            set_sel(pd->t, N_ALL, 0);
            set_sel(pd->t, N_RANGE, 1);
            aes_wdlg_redraw(d, NULL, N_PGRP, MAX_DEPTH);
        }
        return 1;
    }
    if (obj < 0)
        return 1;
    switch (obj) {
    case N_OK:
        take(pd);
        pd->button = PDLG_OK;
        return 0;
    case N_CANCEL:
        pd->button = PDLG_CANCEL;
        return 0;
    case N_PRN:
        take(pd);
        choose_printer(pd);
        redraw(pd);
        break;
    case N_PAPER:
        take(pd);
        choose_paper(pd);
        redraw(pd);
        break;
    case N_DPI:
        take(pd);
        choose_dpi(pd);
        redraw(pd);
        break;
    case N_SIDES:
        if (!(pd->t[N_SIDES].ob_state & OS_DISABLED)) {
            take(pd);
            choose_sides(pd);
            redraw(pd);
        }
        break;
    case N_FILE_B:
        set_sel(pd->t, N_FILE_B, 0);
        take(pd);
        choose_file(pd);
        redraw(pd);
        break;
    }
    return 1;
}

PRN_DIALOG *aes_pdlg_create(short dialog_flags)
{
    PRN_DIALOG *pd = calloc(1, sizeof(*pd));
    if (!pd)
        return NULL;
    pd->dialog_flags = dialog_flags;
    pd->di = v_create_driver_info(aes_screen_handle(), 21);
    return pd;
}

short aes_pdlg_delete(PRN_DIALOG *pd)
{
    if (!pd)
        return 0;
    if (pd->d)
        aes_pdlg_close(pd, NULL, NULL);
    v_delete_driver_info(aes_screen_handle(), pd->di);
    free(pd);
    return 1;
}

short aes_pdlg_open(PRN_DIALOG *pd, PRN_SETTINGS *s, const char *doc, short option_flags, short x, short y)
{
    if (!pd || pd->d || !s)
        return 0;
    pd->out = s;
    pd->option_flags = option_flags;
    snprintf(pd->doc, sizeof(pd->doc), "%s", doc ? doc : "");
    if (s->magic != PRN_SETTINGS_MAGIC)
        v_read_default_settings(aes_screen_handle(), s);
    pd->cur = *s;
    pd->button = 0;
    fit(pd);
    for (PDLG_SUB *sub = pd->subs; sub; sub = sub->next)
        if (sub->init_dlg)
            sub->init_dlg(&pd->cur, sub);
    build(pd);
    show(pd);
    pd->d = aes_wdlg_create(handler, pd->t, pd, 0, NULL, 0);
    if (!pd->d)
        return 0;
    return aes_wdlg_open(pd->d, option_flags & PDLG_PRINT ? A_("Print") : A_("Page setup"), NAME | MOVER | CLOSER,
                         x, y, 0, NULL);
}

short aes_pdlg_close(PRN_DIALOG *pd, short *x, short *y)
{
    if (!pd || !pd->d)
        return 0;
    aes_wdlg_close(pd->d, x, y);
    aes_wdlg_delete(pd->d);
    pd->d = NULL;
    return 1;
}

short aes_pdlg_update(PRN_DIALOG *pd, const char *doc)
{
    if (!pd)
        return 0;
    snprintf(pd->doc, sizeof(pd->doc), "%s", doc ? doc : "");
    return 1;
}

/* pdlg_set's: 0 add_printers, 1 remove_printers, 3 add_sub_dialogs, 4 remove_sub_dialogs, 6 free_settings,
 * 7 dflt_settings, 8 validate_settings, 9 use_settings, 10 save_default_settings */
short aes_pdlg_set(short what, PRN_DIALOG *pd, void *p)
{
    PRN_SETTINGS *s = p;
    switch (what) {
    case 0:                                 /* the program's own printers: not here (VDI.SLB's) */
    case 1:
        return pd != NULL;
    case 3:
        if (!pd)
            return 0;
        pd->subs = p;
        return 1;
    case 4:
        if (!pd)
            return 0;
        pd->subs = NULL;
        return 1;
    case 6:
        free(s);
        return 1;
    case 7:
        return s ? v_read_default_settings(aes_screen_handle(), s) : 0;
    case 8:                                 /* made to fit the printers */
        if (!pd || !s)
            return 0;
        if (s->magic != PRN_SETTINGS_MAGIC)
            v_read_default_settings(aes_screen_handle(), s);
        pd->cur = *s;
        fit(pd);
        *s = pd->cur;
        return 1;
    case 9:
        return pd && s;
    case 10:
        return s ? v_write_default_settings(aes_screen_handle(), s) : 0;
    }
    return 0;
}

PRN_SETTINGS *aes_pdlg_new_settings(PRN_DIALOG *pd)
{
    PRN_SETTINGS *s = malloc(sizeof(*s));
    if (!s)
        return NULL;
    v_read_default_settings(aes_screen_handle(), s);
    if (pd) {
        pd->cur = *s;
        fit(pd);
        *s = pd->cur;
    }
    return s;
}

/* the dialog's events: 0 once a button ended it (button out; OK: the settings written) */
short aes_pdlg_evnt(PRN_DIALOG *pd, PRN_SETTINGS *s, EVNT *ev, short *button)
{
    if (!pd || !pd->d)
        return 0;
    if (aes_wdlg_evnt(pd->d, ev))
        return 1;
    if (pd->button == PDLG_OK) {
        if (s)
            *s = pd->cur;
        else if (pd->out)
            *pd->out = pd->cur;
    }
    if (button)
        *button = pd->button ? pd->button : PDLG_CANCEL;
    return 0;
}

short aes_pdlg_do(PRN_DIALOG *pd, PRN_SETTINGS *s, const char *doc, short option_flags)
{
    if (!aes_pdlg_open(pd, s, doc, option_flags, -1, -1))
        return PDLG_CANCEL;
    short button = PDLG_CANCEL;
    for (;;) {
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ev.msg, 0,
                               &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
        if (!aes_pdlg_evnt(pd, s, &ev, &button))
            break;
    }
    aes_pdlg_close(pd, NULL, NULL);
    return button;
}
