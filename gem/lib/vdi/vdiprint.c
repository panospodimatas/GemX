/* GemX -- VDI.SLB's printers: devices 21-30 (design.md D117).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A printer's workstation draws as the screen's does -- vdi.c's lines,
 * fills and markers, vditext.c's text, cairo all of it -- but on a page:
 * a cairo recording surface the size of the paper at the printer's
 * resolution, (0, 0) its top left corner.  A page ends at v_clrwk,
 * v_form_adv or v_output_window (if anything was drawn on it), the last
 * at v_clswk; v_updwk does nothing, v_clear_disp_list forgets the page.
 * An ended page is played into the job's output:
 *   PDF        cairo's PDF surface, scaled to points: vectors and the
 *              fonts' own outlines, for a printer that takes PDF and for
 *              "Print to PDF";
 *   PWG raster the page in bands of 64 lines at the resolution, white
 *              under it, a landscape page turned a quarter to the left,
 *              each line PWG 5102.4's run-length code -- the raster every
 *              IPP Everywhere printer takes, which PRINTD.PRG turns into
 *              Apple's URF, PCL or ESC/P for the printers that want those.
 * A job is two files in /var/spool/gem (NetBSD edition, N9d; the bare-metal edition's
 * C:\USER\SPOOL): Jnnnnn.PDF or .PWG, its data, and
 * Jnnnnn.JOB, a few lines saying where it goes and how (written last, so
 * a .JOB's data is whole), then a byte in /var/spool/gem/PRINTD.FIFO --
 * PRINTD.PRG's, which sends it; with no PRINTD reading it, PRINTD.PRG is
 * started.  "Print to PDF" writes its file and nothing else.
 *
 * "Print to PDF" is a printer of GemX's own (D47, 2026-12-01): always there, always first in the print
 * dialog's list, never removed, and the default printer -- device 21 -- unless PRINTERS.INF's "default"
 * names one of the machine's.  Its file: the one the print dialog names (~/Documents and the document's
 * name, pdlg.c), else -- a program printing without the dialog, an Atari program on device 21 --
 * ~/Documents/<program> <date> <time>.pdf, a new one each time.
 *
 * /var/db/gem/printers/PRINTERS.INF keeps the printers (the machine's, the one user's to change): the default's name and the
 * last settings asked for (v_read_default_settings), then a [section] a
 * printer, its address (uri), what it takes and what it can.  Device 21
 * is the default printer (Print to PDF unless one is named), 22-30 the
 * first to the ninth of the machine's.  v_opnprn opens one by
 * PRN_SETTINGS (printer_id 0 the PDF file named by device, n the nth
 * printer, its name in device), the print dialog's (lib/aes/pdlg.c);
 * v_create_driver_info tells that dialog the printers, their resolutions
 * and papers, as NVDI's drivers did.
 */
#include <cairo.h>
#include <cairo-pdf.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <unistd.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <gemxsys.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <vdi.h>
#include "vdi_int.h"

#define PRINT_DIR       "/var/db/gem/printers"
#define PRINTERS_INF    PRINT_DIR "/PRINTERS.INF"
#define SPOOL_DIR       "/var/spool/gem"      /* N11b */
#define PRINTD_FIFO     SPOOL_DIR "/PRINTD.FIFO"
#define PRINTD_PRG      "/System/GEM/libexec/PRINTD.PRG"
#define BAND            64

/* ---- papers ---------------------------------------------------------------------- */

struct paper {
    short id;
    const char *pwg, *name;
    double w, h;                    /* millimetres, portrait */
};

static const struct paper papers[] = {
    { PAGE_A4, "iso_a4_210x297mm", "A4", 210, 297 },
    { PAGE_LETTER, "na_letter_8.5x11in", "Letter", 215.9, 279.4 },
    { PAGE_A3, "iso_a3_297x420mm", "A3", 297, 420 },
    { PAGE_A5, "iso_a5_148x210mm", "A5", 148, 210 },
    { PAGE_A6, "iso_a6_105x148mm", "A6", 105, 148 },
    { PAGE_B5, "iso_b5_176x250mm", "B5", 176, 250 },
    { PAGE_LEGAL, "na_legal_8.5x14in", "Legal", 215.9, 355.6 },
    { PAGE_HALF, "na_invoice_5.5x8.5in", "Statement", 139.7, 215.9 },
    { PAGE_DOUBLE, "na_ledger_11x17in", "Tabloid", 279.4, 431.8 },
    { PAGE_4X6, "na_index-4x6_4x6in", "4x6 in", 101.6, 152.4 },
};
#define NPAPERS ((int)(sizeof(papers) / sizeof(papers[0])))

static const struct paper *paper_id(long id)
{
    for (int k = 0; k < NPAPERS; k++)
        if (papers[k].id == id)
            return &papers[k];
    return NULL;
}

static const struct paper *paper_pwg(const char *pwg)
{
    for (int k = 0; pwg && k < NPAPERS; k++)
        if (!strcmp(papers[k].pwg, pwg))
            return &papers[k];
    return NULL;
}

/* where Letter is the paper: the Americas' English and Spanish, as the locale says */
static const struct paper *paper_local(void)
{
    const char *l = getenv("LC_PAPER");
    if (!l || !*l)
        l = getenv("LANG");
    if (l && (strstr(l, "_US") || strstr(l, "_CA") || strstr(l, "_MX") || strstr(l, "_CL") || strstr(l, "_PH")))
        return paper_id(PAGE_LETTER);
    return paper_id(PAGE_A4);
}

/* ---- /var/db/gem/printers/PRINTERS.INF ------------------------------------------------------------ */

struct prn_defaults {
    char printer[64], paper[40];
    short orientation, dpi, color, sides, copies;
};

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r' || s[n - 1] == '\n'))
        s[--n] = 0;
    return s;
}

static void copy(char *d, size_t room, const char *s)
{
    size_t n = strlen(s);
    if (n >= room)
        n = room - 1;
    memcpy(d, s, n);
    d[n] = 0;
}

struct load_ctx {
    VDI_PRINTER *list;
    int max, n;
    VDI_PRINTER *p;                     /* the section's printer, NULL past the devices */
    char dname[64];
    struct prn_defaults *d;
};

/* one entry of PRINTERS.INF: before the first [printer] the defaults, in one a printer's */
static int load_entry(void *c, const char *section, const char *k, const char *val, int line)
{
    struct load_ctx *x = c;
    struct prn_defaults *d = x->d;
    char v[512];

    (void)line;
    if (!k) {                           /* [name]: a printer */
        x->p = NULL;                    /* more than the devices: left out */
        if (x->n < x->max) {
            x->p = &x->list[x->n++];
            memset(x->p, 0, sizeof(*x->p));
            copy(x->p->name, sizeof(x->p->name), section);
        }
        return 0;
    }
    copy(v, sizeof(v), val);
    if (!section[0]) {                  /* before the first printer: the defaults */
        if (!strcmp(k, "default"))
            copy(x->dname, sizeof(x->dname), v);
        else if (!strcmp(k, "paper"))
            copy(d->paper, sizeof(d->paper), v);
        else if (!strcmp(k, "orientation"))
            d->orientation = !strcmp(v, "landscape") ? PG_LANDSCAPE : PG_PORTRAIT;
        else if (!strcmp(k, "dpi"))
            d->dpi = (short)atoi(v);
        else if (!strcmp(k, "color"))
            d->color = (short)(atoi(v) ? 1 : 2);        /* 0: as the printer can */
        else if (!strcmp(k, "sides"))
            d->sides = (short)atoi(v);
        else if (!strcmp(k, "copies"))
            d->copies = (short)(atoi(v) > 0 ? atoi(v) : 1);
        else if (!strcmp(k, "printer"))
            copy(d->printer, sizeof(d->printer), v);
        return 0;
    }
    VDI_PRINTER *p = x->p;
    if (!p)
        return 0;
    if (!strcmp(k, "uri"))
        copy(p->uri, sizeof(p->uri), v);
    else if (!strcmp(k, "make"))
        copy(p->make, sizeof(p->make), v);
    else if (!strcmp(k, "pdl"))
        copy(p->pdl, sizeof(p->pdl), v);
    else if (!strcmp(k, "color"))
        p->color = (short)atoi(v);
    else if (!strcmp(k, "duplex"))
        p->duplex = (short)atoi(v);
    else if (!strcmp(k, "raw_text"))
        p->raw_text = (short)atoi(v);
    else if (!strcmp(k, "media_default"))
        copy(p->media_default, sizeof(p->media_default), v);
    else if (!strcmp(k, "dpi")) {
        int m = 0;
        for (char *t = strtok(v, " ,"); t && m < 3; t = strtok(NULL, " ,"))
            if (atoi(t) >= 72)
                p->dpi[m++] = (short)atoi(t);
    } else if (!strcmp(k, "media")) {
        int m = 0;
        for (char *t = strtok(v, " ,"); t && m < VDI_PRN_MEDIA; t = strtok(NULL, " ,"))
            copy(p->media[m++], sizeof(p->media[0]), t);
    }
    return 0;
}

/* the printers and the defaults (<gemxsys.h>'s .INF reader); how many */
static int load(VDI_PRINTER *list, int max, int *deflt, struct prn_defaults *d)
{
    struct load_ctx x = { list, max, 0, NULL, "", d };

    memset(d, 0, sizeof(*d));
    d->copies = 1;
    *deflt = -1;                            /* Print to PDF, unless "default" names a printer */
    if (ot_inf_load(PRINTERS_INF, load_entry, &x) == -1)
        return 0;
    for (int i = 0; i < x.n; i++)
        if (!strcmp(list[i].name, x.dname))
            *deflt = i;
    return x.n;
}

/* the printers file's text into f */
static void write_printers(FILE *f, const VDI_PRINTER *list, int n, int deflt, const struct prn_defaults *d)
{
    fprintf(f, "; the printers (D117, N9d): Settings and PRINTD.PRG write it\n");
    if (n > 0 && deflt >= 0 && deflt < n)
        fprintf(f, "default = %s\n", list[deflt].name);
    if (d->printer[0])
        fprintf(f, "printer = %s\n", d->printer);
    if (d->paper[0])
        fprintf(f, "paper = %s\n", d->paper);
    if (d->orientation)
        fprintf(f, "orientation = %s\n", d->orientation == PG_LANDSCAPE ? "landscape" : "portrait");
    if (d->dpi)
        fprintf(f, "dpi = %d\n", d->dpi);
    if (d->color)
        fprintf(f, "color = %d\n", d->color == 1);
    if (d->sides)
        fprintf(f, "sides = %d\n", d->sides);
    if (d->copies > 1)
        fprintf(f, "copies = %d\n", d->copies);
    for (int i = 0; i < n; i++) {
        const VDI_PRINTER *p = &list[i];
        fprintf(f, "\n[%s]\nuri = %s\n", p->name, p->uri);
        if (p->make[0])
            fprintf(f, "make = %s\n", p->make);
        if (p->pdl[0])
            fprintf(f, "pdl = %s\n", p->pdl);
        if (p->dpi[0]) {
            fprintf(f, "dpi =");
            for (int m = 0; m < 4 && p->dpi[m]; m++)
                fprintf(f, " %d", p->dpi[m]);
            fprintf(f, "\n");
        }
        fprintf(f, "color = %d\nduplex = %d\n", p->color, p->duplex);
        if (p->raw_text)
            fprintf(f, "raw_text = 1\n");
        if (p->media[0][0]) {
            fprintf(f, "media =");
            for (int m = 0; m < VDI_PRN_MEDIA && p->media[m][0]; m++)
                fprintf(f, " %s", p->media[m]);
            fprintf(f, "\n");
        }
        if (p->media_default[0])
            fprintf(f, "media_default = %s\n", p->media_default);
    }
}

static int save(const VDI_PRINTER *list, int n, int deflt, const struct prn_defaults *d)
{
    mkdir(PRINT_DIR, 0755);
    FILE *f = fopen(PRINTERS_INF ".NEW", "w");
    if (!f)
        return 0;                                   /* N11c: the machine's, root's -- vs_printers_text's way */
    write_printers(f, list, n, deflt, d);
    int bad = ferror(f);
    if (fclose(f) || bad)
        return 0;
    remove(PRINTERS_INF);
    return rename(PRINTERS_INF ".NEW", PRINTERS_INF) == 0;
}

short vq_printers(VDI_PRINTER *list, short max, short *deflt)
{
    VDI_PRINTER all[VDI_PRINTERS];
    struct prn_defaults d;
    int df, n = load(all, VDI_PRINTERS, &df, &d);
    if (n > max)
        n = max;
    if (list)
        memcpy(list, all, (size_t)n * sizeof(*list));
    if (deflt)
        *deflt = (short)df;
    return (short)n;
}

/* N11c, D22: the printers file vs_printers would write, as text into buf (size bytes): its length, or -1
 * (too long) -- the Desktop sends it to admind, the admin helper, where PRINTERS.INF is root's */
long vs_printers_text(const VDI_PRINTER *list, short n, short deflt, char *buf, long size)
{
    VDI_PRINTER old[VDI_PRINTERS];
    struct prn_defaults d;
    int df;
    load(old, VDI_PRINTERS, &df, &d);
    if (n > VDI_PRINTERS)
        n = VDI_PRINTERS;
    FILE *f = fmemopen(buf, (size_t)size, "w");
    if (!f)
        return -1;
    write_printers(f, list, n, deflt, &d);
    long len = ftell(f);
    int bad = ferror(f) || len >= size - 1;
    fclose(f);
    return bad ? -1 : len;
}

short vs_printers(const VDI_PRINTER *list, short n, short deflt)
{
    VDI_PRINTER old[VDI_PRINTERS];
    struct prn_defaults d;
    int df;
    load(old, VDI_PRINTERS, &df, &d);
    if (n > VDI_PRINTERS)
        n = VDI_PRINTERS;
    return (short)save(list, n, deflt, &d);
}

/* ---- the settings ------------------------------------------------------------------ */

static int has_word(const char *words, const char *w)
{
    size_t l = strlen(w);
    for (const char *s = words; s && (s = strstr(s, w)); s += l)
        if ((s == words || s[-1] == ' ') && (s[l] == 0 || s[l] == ' '))
            return 1;
    return 0;
}

/* PRN_SETTINGS as the defaults say: the default printer (deflt -1: Print to PDF) */
static void settings_of(PRN_SETTINGS *s, const VDI_PRINTER *list, int n, int deflt, const struct prn_defaults *d)
{
    memset(s, 0, sizeof(*s));
    s->magic = PRN_SETTINGS_MAGIC;
    s->length = sizeof(*s);
    s->format = 1;
    s->page_flags = PG_EVEN_PAGES | PG_ODD_PAGES;
    s->first_page = PG_MIN_PAGE;
    s->last_page = PG_MAX_PAGE;
    s->no_copies = d->copies > 0 ? d->copies : 1;
    s->orientation = d->orientation ? d->orientation : PG_PORTRAIT;
    s->scale = 0x10000;
    s->driver_id = 21;
    int i = -1;
    for (int k = 0; k < n; k++)
        if (!strcmp(list[k].name, d->printer))
            i = k;
    if (i < 0 && !d->printer[0] && n)
        i = deflt;                          /* never asked: the default printer */
    if (i >= 0) {
        s->printer_id = i + 1;
        copy(s->device, sizeof(s->device), list[i].name);
    } else {
        s->printer_id = 0;                  /* Print to PDF */
    }
    const VDI_PRINTER *p = i >= 0 ? &list[i] : NULL;
    const struct paper *pa = paper_pwg(d->paper);
    if (!pa && p)
        pa = paper_pwg(p->media_default);
    if (!pa)
        pa = paper_local();
    s->size_id = pa->id;
    s->mode_hdpi = s->mode_vdpi = d->dpi ? d->dpi : p && p->dpi[0] ? p->dpi[0] : 300;
    int color = d->color ? d->color == 1 : !p || p->color;
    s->color_mode = color ? CC_16M_COLOR : CC_256_GREY;
    s->prn_sides = d->sides;
}

short v_read_default_settings(short handle, PRN_SETTINGS *s)
{
    (void)handle;
    VDI_PRINTER list[VDI_PRINTERS];
    struct prn_defaults d;
    int deflt, n = load(list, VDI_PRINTERS, &deflt, &d);
    if (!s)
        return 0;
    settings_of(s, list, n, deflt, &d);
    return 1;
}

short v_write_default_settings(short handle, PRN_SETTINGS *s)
{
    (void)handle;
    VDI_PRINTER list[VDI_PRINTERS];
    struct prn_defaults d;
    int deflt, n = load(list, VDI_PRINTERS, &deflt, &d);
    if (!s)
        return 0;
    copy(d.printer, sizeof(d.printer), s->printer_id ? s->device : "PDF");
    const struct paper *pa = paper_id(s->size_id);
    copy(d.paper, sizeof(d.paper), pa ? pa->pwg : "");
    d.orientation = s->orientation;
    d.dpi = s->mode_hdpi;
    d.color = (short)(s->color_mode & 0xFF00 ? 1 : 2);
    d.sides = (short)s->prn_sides;
    d.copies = s->no_copies;
    return (short)save(list, n, deflt, &d);
}

/* ---- the driver's information (NVDI's): the printers, for the print dialog ------------ */

static void *chain(void **head, void *item)
{
    void **at = head;
    while (*at)
        at = (void **)*at;                  /* each kind's first member is its next */
    *at = item;
    return item;
}

static PRN_ENTRY *entry(DRV_INFO *di, long id, const char *name, const VDI_PRINTER *p)
{
    PRN_ENTRY *e = calloc(1, sizeof(*e));
    if (!e)
        return NULL;
    e->length = sizeof(*e);
    e->format = 1;
    e->driver_id = 21;
    e->printer_id = id;
    e->printer_capabilities = 0x0200;       /* PC_COPIES */
    if (p && p->duplex)
        e->printer_capabilities |= 0x10000L;    /* GemX's: it prints both sides (pdlg.c) */
    copy(e->name, sizeof(e->name), name);
    short dflt[2] = { 300, 600 };
    const short *dpi = p && p->dpi[0] ? p->dpi : dflt;
    for (int m = 0; m < (p && p->dpi[0] ? 4 : 2) && dpi[m]; m++) {
        PRN_MODE *md = calloc(1, sizeof(*md));
        if (!md)
            break;
        md->mode_id = m;
        md->hdpi = md->vdpi = dpi[m];
        md->mode_capabilities = 0x0001 | 0x0002;     /* MC_PORTRAIT | MC_LANDSCAPE */
        md->color_capabilities = !p || p->color ? CC_16M_COLOR | CC_256_GREY : CC_256_GREY;
        snprintf(md->name, sizeof(md->name), "%d dpi", dpi[m]);
        chain((void **)&e->modes, md);
    }
    for (int k = 0; k < NPAPERS; k++) {
        int has = !p || !p->media[0][0];
        for (int m = 0; !has && m < VDI_PRN_MEDIA && p->media[m][0]; m++)
            has = !strcmp(p->media[m], papers[k].pwg);
        if (!has)
            continue;
        MEDIA_SIZE *ms = calloc(1, sizeof(*ms));
        if (!ms)
            break;
        ms->size_id = papers[k].id;
        copy(ms->name, sizeof(ms->name), papers[k].name);
        chain((void **)&e->papers, ms);
    }
    chain((void **)&di->printers, e);
    return e;
}

DRV_INFO *v_create_driver_info(short handle, short driver_id)
{
    (void)handle;
    if (driver_id < 21 || driver_id > 30)
        return NULL;
    DRV_INFO *di = calloc(1, sizeof(*di));
    if (!di)
        return NULL;
    di->magic = 0x70647276L;                /* 'pdrv' */
    di->length = sizeof(*di);
    di->format = 1;
    di->driver_id = 21;
    copy(di->device, sizeof(di->device), "GemX");
    VDI_PRINTER list[VDI_PRINTERS];
    struct prn_defaults d;
    int deflt, n = load(list, VDI_PRINTERS, &deflt, &d);
    entry(di, 0, VDI_PRINT_TO_PDF, NULL);   /* always there, the first (D47) */
    for (int i = 0; i < n; i++)
        entry(di, i + 1, list[i].name, &list[i]);
    return di;
}

short v_delete_driver_info(short handle, DRV_INFO *di)
{
    (void)handle;
    if (!di)
        return 0;
    for (PRN_ENTRY *e = di->printers, *en; e; e = en) {
        en = e->next;
        for (PRN_MODE *m = e->modes, *mn; m; m = mn) {
            mn = m->next;
            free(m);
        }
        for (MEDIA_SIZE *m = e->papers, *mn; m; m = mn) {
            mn = m->next;
            free(m);
        }
        free(e);
    }
    free(di);
    return 1;
}

/* ---- the job ------------------------------------------------------------------------ */

enum { OUT_PDF, OUT_PWG };

static int (*prn_ask)(char *path, unsigned long room);  /* vdi_prn_ask's (below) */

struct prn_job {
    int fmt, to_file;
    FILE *f;                            /* the data */
    char data[512], job[96];            /* their files; to_file: data is the PDF file */
    unsigned num;
    int W, H, dpi, landscape, gray;
    const struct paper *paper;
    cairo_surface_t *rec, *pdf;
    int pages, drawn;
    int discard;                        /* to_file with no page: nothing written, no file made */
    int ask;                            /* Print to PDF with no name: the save dialog first (vdi_prn_ask) */
    short copies, sides;
    char printer[64], uri[256], title[120];
    short pens[PENS][3];
};

static cairo_status_t pdf_write(void *closure, const unsigned char *data, unsigned int length)
{
    struct prn_job *j = closure;
    if (!j->f && j->discard)
        return CAIRO_STATUS_SUCCESS;
    if (!j->f && !(j->f = fopen(j->data, "wb")))   /* the PDF file's: made at its first page */
        return CAIRO_STATUS_WRITE_ERROR;
    return fwrite(data, 1, length, j->f) == length ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
}

/* a fresh page: cr's state as a new one has it, its clip the workstation's */
static void new_page(struct ws *w)
{
    struct prn_job *j = w->prn;
    if (w->cr)
        cairo_destroy(w->cr);
    if (j->rec)
        cairo_surface_destroy(j->rec);
    cairo_rectangle_t r = { 0, 0, j->W, j->H };
    j->rec = cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA, &r);
    w->cr = cairo_create(j->rec);
    cairo_set_antialias(w->cr, CAIRO_ANTIALIAS_NONE);
    vdi_clip_set(w);
    j->drawn = 0;
}

static void be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

/* PWG 5102.4's page header: CUPS's v2, its 1796 bytes, big-endian */
static void pwg_header(struct prn_job *j, int wp, int hp)
{
    uint8_t h[1796];
    memset(h, 0, sizeof(h));
    strcpy((char *)h, "PwgRaster");
    be32(h + 272, j->sides != 0);                       /* Duplex */
    be32(h + 276, (uint32_t)j->dpi);                    /* HWResolution */
    be32(h + 280, (uint32_t)j->dpi);
    be32(h + 340, 1);                                   /* NumCopies: the job's */
    be32(h + 352, (uint32_t)lround(j->paper->w / 25.4 * 72));     /* PageSize, points */
    be32(h + 356, (uint32_t)lround(j->paper->h / 25.4 * 72));
    be32(h + 368, j->sides == 2);                       /* Tumble: short edge */
    be32(h + 372, (uint32_t)wp);                        /* cupsWidth */
    be32(h + 376, (uint32_t)hp);                        /* cupsHeight */
    be32(h + 384, 8);                                   /* cupsBitsPerColor */
    be32(h + 388, j->gray ? 8 : 24);                    /* cupsBitsPerPixel */
    be32(h + 392, (uint32_t)(wp * (j->gray ? 1 : 3)));  /* cupsBytesPerLine */
    be32(h + 400, j->gray ? 18 : 19);                   /* cupsColorSpace: sGray, sRGB */
    be32(h + 420, j->gray ? 1 : 3);                     /* cupsNumColors */
    be32(h + 452 + 4 * 1, 1);                           /* CrossFeedTransform */
    be32(h + 452 + 4 * 2, 1);                           /* FeedTransform */
    be32(h + 452 + 4 * 5, (uint32_t)wp);                /* ImageBoxRight */
    be32(h + 452 + 4 * 6, (uint32_t)hp);                /* ImageBoxBottom */
    strcpy((char *)h + 1668, "perceptual");             /* RenderingIntent */
    strcpy((char *)h + 1732, j->paper->pwg);            /* PageSizeName */
    fwrite(h, 1, sizeof(h), j->f);
}

/* a line of pixels (bpp bytes each), as PWG codes it: its repeat, then
 * runs -- n-1 then a pixel n times (n 1-128), 257-n then n pixels as they
 * are (n 2-128) */
static void pwg_line(FILE *f, const uint8_t *px, int n, int bpp, int repeat)
{
    putc(repeat - 1, f);
    for (int i = 0; i < n;) {
        int r = 1;
        while (i + r < n && r < 128 && !memcmp(px + (size_t)(i + r) * bpp, px + (size_t)i * bpp, (size_t)bpp))
            r++;
        if (r >= 2) {
            putc(r - 1, f);
            fwrite(px + (size_t)i * bpp, 1, (size_t)bpp, f);
            i += r;
            continue;
        }
        int l = 1;
        while (i + l < n && l < 128 &&
               !(i + l + 1 < n && !memcmp(px + (size_t)(i + l) * bpp, px + (size_t)(i + l + 1) * bpp, (size_t)bpp)))
            l++;
        putc(l == 1 ? 0 : 257 - l, f);
        fwrite(px + (size_t)i * bpp, 1, (size_t)(l * bpp), f);
        i += l;
    }
}

static void pwg_page(struct prn_job *j)
{
    int wp = j->landscape ? j->H : j->W, hp = j->landscape ? j->W : j->H, bpp = j->gray ? 1 : 3;
    pwg_header(j, wp, hp);
    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, wp, BAND);
    uint8_t *line = malloc((size_t)wp * 3 * 2);
    if (cairo_surface_status(img) || !line) {
        cairo_surface_destroy(img);
        free(line);
        return;
    }
    uint8_t *cur = line, *prev = line + (size_t)wp * 3;
    int pending = 0;                        /* lines like prev, not yet written */
    for (int y0 = 0; y0 < hp; y0 += BAND) {
        cairo_t *cr = cairo_create(img);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_paint(cr);
        cairo_translate(cr, 0, -y0);
        if (j->landscape) {                 /* (u, v) to (v, W - u): the page's top at the paper's left */
            cairo_translate(cr, 0, j->W);
            cairo_rotate(cr, -M_PI / 2);
        }
        cairo_set_source_surface(cr, j->rec, 0, 0);
        cairo_paint(cr);
        cairo_destroy(cr);
        cairo_surface_flush(img);
        const uint8_t *data = cairo_image_surface_get_data(img);
        int stride = cairo_image_surface_get_stride(img);
        for (int y = 0; y < BAND && y0 + y < hp; y++) {
            const uint32_t *px = (const uint32_t *)(data + (size_t)y * stride);
            for (int x = 0; x < wp; x++) {
                uint32_t v = px[x];
                unsigned r = v >> 16 & 255, g = v >> 8 & 255, b = v & 255;
                if (bpp == 1)
                    cur[x] = (uint8_t)((r * 2126 + g * 7152 + b * 722 + 5000) / 10000);
                else
                    cur[3 * x] = (uint8_t)r, cur[3 * x + 1] = (uint8_t)g, cur[3 * x + 2] = (uint8_t)b;
            }
            if (pending && pending < 256 && !memcmp(cur, prev, (size_t)wp * bpp)) {
                pending++;
                continue;
            }
            if (pending)
                pwg_line(j->f, prev, wp, bpp, pending);
            uint8_t *t = prev;
            prev = cur, cur = t;
            pending = 1;
        }
    }
    if (pending)
        pwg_line(j->f, prev, wp, bpp, pending);
    free(line);
    cairo_surface_destroy(img);
}

/* the page drawn into the job's output, and a fresh one */
static void page_out(struct ws *w)
{
    struct prn_job *j = w->prn;
    if (!j->drawn)
        return;
    if (j->ask) {                           /* the first page of Print to PDF with no name: where it goes asked */
        j->ask = 0;
        if (!prn_ask(j->data, sizeof(j->data)))
            j->discard = 1;                 /* cancelled: nothing written, no file made */
    }
    if (j->discard && j->to_file) {         /* (the pages after a cancel dropped too) */
        new_page(w);
        return;
    }
    cairo_surface_flush(j->rec);
    if (j->fmt == OUT_PDF) {
        cairo_t *cr = cairo_create(j->pdf);
        cairo_scale(cr, 72.0 / j->dpi, 72.0 / j->dpi);
        cairo_set_source_surface(cr, j->rec, 0, 0);
        cairo_paint(cr);
        cairo_show_page(cr);
        cairo_destroy(cr);
    } else {
        pwg_page(j);
    }
    j->pages++;
    new_page(w);
}

/* PRINTD.PRG told of a job -- a byte in its FIFO; none reading it (the open refused, ENXIO), it is
 * started, and sends the queue at once */
static void printd_wake(void)
{
    int fd = open(PRINTD_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) {
        char c = 1;
        (void)!write(fd, &c, 1);
        close(fd);
        return;
    }
    extern char **environ;
    char *argv[] = { (char *)PRINTD_PRG, NULL };
    pid_t pid;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);    /* its lines in PRINTD.LOG */
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn(&pid, PRINTD_PRG, &fa, NULL, argv, environ);
    posix_spawn_file_actions_destroy(&fa);
}

/* the queue's next number: one past the counter the queue's NEXT keeps */
static FILE *spool_file(struct prn_job *j, const char *ext)
{
    mkdir(PRINT_DIR, 0755);
    mkdir(SPOOL_DIR, 0755);
    unsigned n = 1;
    FILE *c = fopen(SPOOL_DIR "/NEXT", "r");
    if (c) {
        if (fscanf(c, "%u", &n) != 1 || !n)
            n = 1;
        fclose(c);
    }
    for (int tries = 0; tries < 1000; tries++, n = n % 99999 + 1) {
        snprintf(j->data, sizeof(j->data), SPOOL_DIR "/J%05u.%s", n, ext);
        snprintf(j->job, sizeof(j->job), SPOOL_DIR "/J%05u.JOB", n);
        FILE *t = fopen(j->job, "r");
        if (!t)
            t = fopen(j->data, "r");
        if (t) {
            fclose(t);
            continue;
        }
        FILE *f = fopen(j->data, "wb");
        if (!f)
            continue;
        j->num = n;
        c = fopen(SPOOL_DIR "/NEXT", "w");
        if (c) {
            fprintf(c, "%u\n", n % 99999 + 1);
            fclose(c);
        }
        return f;
    }
    return NULL;
}

/* GEM's facts of a printer's workstation */
static void prn_work_out(struct prn_job *j, short *o)
{
    memset(o, 0, 57 * sizeof(short));
    o[0] = (short)(j->W - 1);
    o[1] = (short)(j->H - 1);
    o[2] = 0;
    o[3] = o[4] = (short)lround(25400.0 / j->dpi);     /* a pixel's micrometres */
    o[6] = 7;
    o[8] = 6;
    o[10] = 1;
    o[11] = 24;
    o[12] = 12;
    o[13] = PENS;
    o[14] = 10;
    for (int i = 0; i < 10; i++) {
        o[15 + i] = (short)(i + 1);
        o[25 + i] = i == 0 || i == 2 || i == 3 || i == 4 || i == 6 || i == 8 ? 3 : 0;
    }
    o[25 + 9] = 2;
    o[35] = !j->gray;
    o[36] = 1;
    o[37] = 1;
    o[38] = 1;
    o[44] = 0;                              /* output only */
    o[45] = 5, o[46] = 4, o[47] = 7, o[48] = 13;
    o[49] = 1, o[51] = 63, o[53] = 1, o[54] = 1, o[55] = 63, o[56] = 63;
}

/* GEM68's (2026-11-22): device 21 opened with no printer set up.  Since D47 (2026-12-01) device 21 always opens --
 * Print to PDF when no printer is the default -- for every program; kept for GEM68, which still asks */
void vdi_prn_pdf_default(int on)
{
    (void)on;
}

/* the name a file printed without the print dialog takes its words from: the program's (GEM68 gives the Atari
 * program's, "PAPYRUS"), else the process's */
static char prn_program[64];

void vdi_prn_name(const char *program)
{
    copy(prn_program, sizeof(prn_program), program ? program : "");
}

/* the save dialog a program without a print dialog gets for Print to PDF (GEM68's, GEM86's: an Atari or PC GEM
 * program printing on device 21): asked at the job's first page, the name made up as its start (pdf_name), changed
 * or kept; 0 cancels, the job's pages then dropped and no file made (the user's, 2026-12-01) */
static int (*prn_ask)(char *path, unsigned long room);

void vdi_prn_ask(int (*ask)(char *path, unsigned long room))
{
    prn_ask = ask;
}

/* ~/Documents/<program> <date> <time>.pdf, one not there yet (" 2", " 3" ... after it if it is) */
static void pdf_name(char *out, size_t room)
{
    const char *home = getenv("HOME"), *prog = prn_program;
    char base[64];
    if (!prog[0]) {
        extern char *program_invocation_short_name;
        prog = program_invocation_short_name && *program_invocation_short_name ? program_invocation_short_name : "GEM";
    }
    copy(base, sizeof(base), prog);
    char *dot = strrchr(base, '.');           /* no .PRG, .prg */
    if (dot && dot != base)
        *dot = 0;
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char when[32];
    strftime(when, sizeof(when), "%Y-%m-%d %H%M", &tm);   /* (no dots: a name the file selector's 30 characters keep) */
    for (int k = 1; k < 100; k++) {
        if (k == 1)
            snprintf(out, room, "%s/Documents/%s %s.pdf", home && *home ? home : "", base, when);
        else
            snprintf(out, room, "%s/Documents/%s %s %d.pdf", home && *home ? home : "", base, when, k);
        if (access(out, F_OK))
            return;
    }
}

short vdi_prn_open(short device, const short *in, short *io, const PRN_SETTINGS *s)
{
    VDI_PRINTER list[VDI_PRINTERS];
    struct prn_defaults d;
    int deflt, n = load(list, VDI_PRINTERS, &deflt, &d);
    PRN_SETTINGS def;
    if (!s) {                               /* v_opnwk: the device's printer, the last settings */
        if (device > 21 && device - 22 >= n)
            return 0;
        settings_of(&def, list, n, deflt, &d);
        if (device == 21 && deflt < 0) {    /* the default, Print to PDF (D47): a file of its own */
            def.printer_id = 0;
            def.device[0] = 0;
        } else {
            int i = device == 21 ? deflt : device - 22;
            def.printer_id = i + 1;
            copy(def.device, sizeof(def.device), list[i].name);
        }
        s = &def;
    }
    const VDI_PRINTER *p = NULL;
    if (s->printer_id) {
        for (int k = 0; k < n && !p; k++)
            if (!strcmp(list[k].name, s->device))
                p = &list[k];
        if (!p && s->printer_id <= n)
            p = &list[s->printer_id - 1];
        if (!p)
            return 0;
    }
    struct prn_job *j = calloc(1, sizeof(*j));
    if (!j)
        return 0;
    j->to_file = !p;
    j->fmt = !p || has_word(p->pdl, "pdf") || !p->pdl[0] ? OUT_PDF : OUT_PWG;
    j->paper = paper_id(s->size_id);
    if (!j->paper && p)
        j->paper = paper_pwg(p->media_default);
    if (!j->paper)
        j->paper = paper_local();
    j->dpi = s->mode_hdpi >= 72 && s->mode_hdpi <= 1200 ? s->mode_hdpi : p && p->dpi[0] ? p->dpi[0] : 300;
    j->landscape = s->orientation == PG_LANDSCAPE;
    j->gray = (p && !p->color) || !(s->color_mode & 0xFF00);
    j->copies = s->no_copies > 0 ? s->no_copies : 1;
    j->sides = (short)(s->prn_sides >= 0 && s->prn_sides <= 2 ? s->prn_sides : 0);
    for (;;) {                              /* GEM's coordinates are 16 bits */
        j->W = (int)lround(j->paper->w / 25.4 * j->dpi);
        j->H = (int)lround(j->paper->h / 25.4 * j->dpi);
        if (j->W <= 32767 && j->H <= 32767)
            break;
        j->dpi /= 2;
    }
    if (j->landscape) {
        int t = j->W;
        j->W = j->H, j->H = t;
    }
    copy(j->title, sizeof(j->title), s->mac_settings.inside[0] ? s->mac_settings.inside : "GEM output");
    if (p) {
        copy(j->printer, sizeof(j->printer), p->name);
        copy(j->uri, sizeof(j->uri), p->uri);
        j->f = spool_file(j, j->fmt == OUT_PDF ? "PDF" : "PWG");
    } else {
        char deflt[512];                        /* ~/Documents/<program> <date> <time>.pdf */
        if (!s->device[0])
            pdf_name(deflt, sizeof(deflt));
        copy(j->data, sizeof(j->data), s->device[0] ? s->device : deflt);
        j->ask = !s->device[0] && prn_ask != NULL;  /* no name: the program's save dialog, if it has one */
    }
    if (!j->f && !j->to_file) {
        free(j);
        return 0;
    }
    if (j->fmt == OUT_PDF) {
        j->pdf = cairo_pdf_surface_create_for_stream(pdf_write, j, j->W * 72.0 / j->dpi, j->H * 72.0 / j->dpi);
        cairo_pdf_surface_set_metadata(j->pdf, CAIRO_PDF_METADATA_TITLE, j->title);
        cairo_pdf_surface_set_metadata(j->pdf, CAIRO_PDF_METADATA_CREATOR, "GemX (VDI.SLB)");
    } else {
        fwrite("RaS2", 1, 4, j->f);         /* PWG raster's sync word */
    }
    short h;
    struct ws *w = vdi_ws_alloc(&h);
    if (!w) {
        if (j->pdf)
            cairo_surface_destroy(j->pdf);
        if (j->f) {
            fclose(j->f);
            remove(j->data);
        }
        free(j);
        return 0;
    }
    w->phys = 1;
    w->prn = j;
    w->dpi = j->dpi;
    vdi_pens_init(j->pens);
    w->pens = j->pens;
    new_page(w);
    vdi_ws_defaults(w, in);
    w->t_size = 12 * j->dpi / 72.0;         /* 12 points, as the screen's */
    prn_work_out(j, io);
    return h;
}

short v_opnprn(short aes_handle, PRN_SETTINGS *settings, short work_out[])
{
    (void)aes_handle;
    short in[11] = { 21, 1, 1, 1, 1, 1, 1, 0, 0, 1, 2 }, o[57];
    short h = vdi_prn_open(21, in, work_out ? work_out : o, settings);
    return h;
}

/* the job ended: its file whole, its .JOB beside it, PRINTD told */
static void prn_close(struct ws *w)
{
    struct prn_job *j = w->prn;
    page_out(w);
    j->discard = j->to_file && !j->pages;
    if (j->pdf) {
        cairo_surface_finish(j->pdf);
        cairo_surface_destroy(j->pdf);
    }
    cairo_destroy(w->cr);
    w->cr = NULL;
    cairo_surface_destroy(j->rec);
    int bad = 0;
    if (j->f) {
        bad = ferror(j->f) != 0;
        bad |= fclose(j->f) != 0;
    }
    if (!j->to_file) {
        if (!j->pages || bad) {
            remove(j->data);
            FILE *c = fopen(SPOOL_DIR "/NEXT", "w");  /* its number free again */
            if (c) {
                fprintf(c, "%u\n", j->num);
                fclose(c);
            }
        } else {
            char tmp[100];
            snprintf(tmp, sizeof(tmp), SPOOL_DIR "/J%05u.TMP", j->num);
            FILE *f = fopen(tmp, "w");
            if (f) {
                const char *dn = strrchr(j->data, '/');
                fprintf(f, "; a print job (D117): PRINTD.PRG sends it\n"
                           "printer = %s\nuri = %s\ntitle = %s\nformat = %s\ndata = %s\npages = %d\n"
                           "copies = %d\nsides = %s\ncolor = %d\nmedia = %s\ndpi = %d\norientation = %s\n"
                           "time = %lld\n",
                        j->printer, j->uri, j->title, j->fmt == OUT_PDF ? "pdf" : "pwg", dn ? dn + 1 : j->data,
                        j->pages, j->copies,
                        j->sides == 1 ? "two-sided-long-edge" : j->sides == 2 ? "two-sided-short-edge" : "one-sided",
                        !j->gray, j->paper->pwg, j->dpi, j->landscape ? "landscape" : "portrait",
                        (long long)time(NULL));
                bad = ferror(f) != 0;
                if (fclose(f) || bad || rename(tmp, j->job)) {
                    remove(tmp);
                    remove(j->data);
                } else {
                    printd_wake();
                }
            }
        }
    }
    free(j);
    w->prn = NULL;
    w->used = 0;
}

void *v_page_cairo(short handle, short *dpi)
{
    struct ws *w = vdi_ws_of(handle);
    if (!w || !w->prn)
        return NULL;
    if (dpi)
        *dpi = (short)w->prn->dpi;
    w->prn->drawn = 1;                      /* a toolkit draws on it */
    return w->cr;
}

/* ---- the calls ------------------------------------------------------------------------ */

int vdi_prn_call(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po)
{
    struct prn_job *j = w->prn;
    (void)in, (void)pt;
    switch (op) {
    case 2:                                 /* v_clswk */
    case 101:
        prn_close(w);
        return 1;
    case 3:                                 /* v_clrwk: a form feed, if the page has anything */
        page_out(w);
        return 1;
    case 4:                                 /* v_updwk: the page stays */
        return 1;
    case 5:                                 /* the printers' escapes */
        switch (c[5]) {
        case 1:                             /* vq_chcells: ten characters an inch, six lines */
            io[0] = (short)(j->H * 6 / j->dpi);
            io[1] = (short)(j->W * 10 / j->dpi);
            c[4] = 2;
            break;
        case 20:                            /* v_form_adv */
        case 21:                            /* v_output_window */
            page_out(w);
            break;
        case 22:                            /* v_clear_disp_list */
            new_page(w);
            break;
        case 24:                            /* vq_scan: no slices here */
            memset(io, 0, 5 * sizeof(short));
            c[4] = 5;
            break;
        default:                            /* the other dialects' (vdix.c): orientation, copies, trays ... */
            vdix_escape(w, c[5], c, in, pt, io, po);
            break;
        }
        return 1;
    case 102:                               /* vq_extnd */
        if (in[0]) {
            memset(io, 0, 57 * sizeof(short));
            io[0] = 0;                      /* not a screen */
            io[1] = PENS;
            io[2] = 0x1F;
            io[4] = j->gray ? 8 : 24;
            io[6] = 1000;
            io[8] = 1;
            io[9] = 4;
            io[11] = 1;
            io[14] = io[15] = -1;
            io[19] = 1;
        } else {
            prn_work_out(j, io);
        }
        memset(po, 0, 12 * sizeof(short));
        c[4] = 45;
        c[2] = 6;
        return 1;
    case 28: case 29: case 30: case 31: case 33: case 111: case 115: case 118:
    case 122: case 123: case 124: case 125: case 126: case 127: case 128:
        return 1;                           /* input: a printer has none */
    case 6: case 7: case 8: case 9: case 10: case 11: case 114:
        j->drawn = 1;                       /* drawn on the page: vdi.c's */
        return 0;
    }
    return 0;
}

int vdi_prn_cpyfm_draw(struct ws *w, cairo_surface_t *img, int op, int dx, int dy)
{
    int wd = cairo_image_surface_get_width(img), ht = cairo_image_surface_get_height(img);
    cairo_t *cr = w->cr;
    cairo_save(cr);
    cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
    cairo_rectangle(cr, dx, dy, wd, ht);
    switch (op & 15) {
    case ALL_WHITE:
    case ALL_BLACK:
        cairo_set_source_rgb(cr, (op & 15) == ALL_WHITE, (op & 15) == ALL_WHITE, (op & 15) == ALL_WHITE);
        cairo_fill(cr);
        cairo_restore(cr);
        w->prn->drawn = 1;
        return 1;
    case D_ONLY:
        cairo_new_path(cr);
        cairo_restore(cr);
        return 1;
    case NOT_D:                             /* the page inverted there */
        cairo_set_operator(cr, CAIRO_OPERATOR_DIFFERENCE);
        cairo_set_source_rgb(cr, 1, 1, 1);
        cairo_fill(cr);
        cairo_restore(cr);
        w->prn->drawn = 1;
        return 1;
    case S_OR_D:                            /* ink over the paper: white leaves it */
    case NOTS_OR_D:
        cairo_set_operator(cr, CAIRO_OPERATOR_MULTIPLY);
        break;
    case S_AND_D:                           /* ink only where both are: the lighter */
    case NOTS_AND_D:
        cairo_set_operator(cr, CAIRO_OPERATOR_LIGHTEN);
        break;
    case S_XOR_D:
        cairo_set_operator(cr, CAIRO_OPERATOR_DIFFERENCE);
        break;
    default:
        cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
        break;
    }
    cairo_set_source_surface(cr, img, dx, dy);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
    cairo_fill(cr);
    cairo_restore(cr);
    w->prn->drawn = 1;
    return 1;
}
