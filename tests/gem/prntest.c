/* GemX -- PRNTEST: the VDI's printers, without GEM (the bare-metal edition's tests/sdk/prntest.c, C9f3, its D117; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Run by tests/qemu/prt0.py over SSH.  Sets two printers in /var/db/gem/printers/PRINTERS.INF (vs_printers) --
 * "Office", an IPP printer taking PWG raster, colour, both sides; "Laser", a PCL printer without colour --
 * and reads them back; the driver's information for the print dialog; then prints the same two pages four
 * ways: device 21 (the default, Office: PWG raster, A4 at 300 dpi, into the queue), "Print to PDF"
 * (/tmp/prt/OUT.PDF), Laser in landscape (grey PWG raster), Office on Letter.  Each page: a frame, filled
 * shapes in GEM's pens, a hatch, lines of text in Unifont and Noto Sans (Greek, German), a 32-bit image
 * (vro_cpyfm) and a one-plane one in two pens (vrt_cpyfm), markers.  The gate reads the files back.
 * PRNTEST P2: Dot (ESC/P 2 on 9101) added, a page each queued to Air (which PRINTD /ADD added) and to Dot.
 * It holds /var/spool/gem/PRINTD.FIFO open while it runs, as a running PRINTD would, so that the VDI
 * starts none: the queue stays for the gate to look at, and PRINTD /ONCE sends it.  Says "PRNTEST n ok:
 * ..." for each check, then "PRNTEST done, failures".  The bare-metal edition's PRN: text and USB printers are not
 * here yet.
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <vdi.h>
#include <fcntl.h>
#include <errno.h>
#include <unistd.h>

#define QUEUE "/var/spool/gem/"

static int fails;

static void check(int n, int ok, const char *what)
{
    printf("PRNTEST %d %s: %s\n", n, ok ? "ok" : "not ok", what);    /* "FAIL" ends a gate's boot */
    fflush(stdout);
    if (!ok)
        fails++;
}

static char *slurp(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = malloc((size_t)n + 1);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) {
        free(b);
        b = NULL;
    }
    fclose(f);
    if (b)
        b[n] = 0;
    if (len)
        *len = n;
    return b;
}

/* the font whose name has want in it, the shortest such (its regular, not "Noto Sans Bold") */
static short font_named(short h, const char *want)
{
    short n = (short)(1 + vst_load_fonts(h, 0)), best = 1;
    size_t best_len = 99;
    for (short k = 1; k <= n; k++) {
        char name[33] = "";
        short id = vqt_name(h, k, name);
        size_t l = strlen(name);
        while (l && name[l - 1] == ' ')
            l--;
        if (id > 0 && strstr(name, want) && l < best_len)
            best = id, best_len = l;
    }
    return best;
}

/* a page of everything, in the workstation's own size: w by h pixels at dpi */
static void page(short h, int n, short w, short ht, int dpi)
{
    short m = (short)(dpi / 2), cw, ch, bw, bh, ha, va;     /* half an inch's margin */
    short frame[10] = { m, m, (short)(w - m), m, (short)(w - m), (short)(ht - m), m, (short)(ht - m), m, m };
    vsl_color(h, BLACK);
    vsl_width(h, (short)(dpi / 100 | 1));
    v_pline(h, 5, frame);
    /* the title, Noto Sans 24 points */
    short noto = font_named(h, "Noto Sans");
    vst_font(h, noto);
    vst_point(h, 24, &cw, &ch, &bw, &bh);
    vst_color(h, BLACK);
    vst_alignment(h, 0, 5, &ha, &va);       /* left, top */
    char title[64];
    snprintf(title, sizeof(title), "GemX prints: page %d", n);
    v_gtext(h, (short)(m + dpi / 4), (short)(m + dpi / 4), title);
    /* filled shapes in GEM's pens */
    vsf_interior(h, FIS_SOLID);
    vsf_perimeter(h, 1);
    short y = (short)(m + dpi);
    short bar[4] = { (short)(m + dpi / 4), y, (short)(m + dpi / 4 + 2 * dpi), (short)(y + dpi / 2) };
    vsf_color(h, RED);
    v_bar(h, bar);
    vsf_color(h, BLUE);
    v_circle(h, (short)(m + 3 * dpi), (short)(y + dpi / 4), (short)(dpi / 4));
    vsf_color(h, GREEN);
    short rb[4] = { (short)(m + 4 * dpi), y, (short)(m + 5 * dpi), (short)(y + dpi / 2) };
    v_rfbox(h, rb);
    vsf_interior(h, FIS_HATCH);
    vsf_style(h, 3);
    vsf_color(h, BLACK);
    short hb[4] = { (short)(m + 5 * dpi + dpi / 4), y, (short)(m + 6 * dpi + dpi / 4), (short)(y + dpi / 2) };
    v_bar(h, hb);
    /* text: Unifont (font 1) 12 points, then Noto Sans 12 */
    y = (short)(y + dpi);
    vst_font(h, 1);
    vst_point(h, 12, &cw, &ch, &bw, &bh);
    v_gtext(h, (short)(m + dpi / 4), y, "GNU Unifont, 12 pt: The quick brown fox jumps over the lazy dog.");
    vst_font(h, noto);
    vst_point(h, 12, &cw, &ch, &bw, &bh);
    v_gtext(h, (short)(m + dpi / 4), (short)(y + bh + bh / 2), "Noto Sans, 12 pt: \xCE\x95\xCE\xBB\xCE\xBB\xCE"
            "\xB7\xCE\xBD\xCE\xB9\xCE\xBA\xCE\xAC, Gr\xC3\xBC\xC3\x9F" "e, \xE2\x82\xAC 42");
    vst_effects(h, TXT_THICKENED | TXT_UNDERLINED);
    v_gtext(h, (short)(m + dpi / 4), (short)(y + 3 * bh), "Bold and underlined");
    vst_effects(h, 0);
    /* a 32-bit image: a gradient, 256 by 128, copied to the page */
    y = (short)(y + 4 * bh + dpi / 4);
    static uint32_t img[128][256];
    for (int j = 0; j < 128; j++)
        for (int i = 0; i < 256; i++)
            img[j][i] = (uint32_t)(i << 16 | j * 2 << 8 | (255 - i));
    MFDB src = { img, 256, 128, 16, 0, 32, 0, 0, 0 }, scr = { 0 };
    short pxy[8] = { 0, 0, 255, 127, (short)(m + dpi / 4), y, (short)(m + dpi / 4 + 255), (short)(y + 127) };
    vro_cpyfm(h, S_ONLY, pxy, &src, &scr);
    /* a one-plane image in two pens: a checkerboard of 16-pixel squares, red on yellow */
    static uint16_t mono[128][8];
    for (int j = 0; j < 128; j++)
        for (int k = 0; k < 8; k++)
            mono[j][k] = (uint16_t)(((j / 16 + k) & 1) ? 0xFFFF : 0x0000);
    MFDB ms = { mono, 128, 128, 8, 0, 1, 0, 0, 0 };
    short pens[2] = { RED, YELLOW };
    short p2[8] = { 0, 0, 127, 127, (short)(m + dpi / 4 + 300), y, (short)(m + dpi / 4 + 427), (short)(y + 127) };
    vrt_cpyfm(h, MD_REPLACE, p2, &ms, &scr, pens);
    /* markers along the bottom */
    short mk[8] = { (short)(m + dpi / 2), (short)(ht - m - dpi / 2), (short)(m + dpi), (short)(ht - m - dpi / 2),
                    (short)(m + 3 * dpi / 2), (short)(ht - m - dpi / 2), (short)(m + 2 * dpi), (short)(ht - m - dpi / 2) };
    vsm_type(h, 6);
    vsm_height(h, (short)(dpi / 8));
    vsm_color(h, MAGENTA);
    v_pmarker(h, 4, mk);
}

/* two pages on an open printer, closed */
static void print_two(short h, short *wo)
{
    int dpi = 25400 / wo[3];
    page(h, 1, wo[0], wo[1], dpi);
    v_updwk(h);
    v_clrwk(h);
    page(h, 2, wo[0], wo[1], dpi);
    v_clswk(h);
}

static int has(const char *text, const char *want)
{
    return text && strstr(text, want);
}

/* a printer added to the list (or changed), the rest kept */
static void add_printer(const char *name, const char *uri, const char *pdl, int color)
{
    VDI_PRINTER list[9];
    short dflt = 0, n = vq_printers(list, 9, &dflt), at = n;
    for (short k = 0; k < n; k++)
        if (!strcmp(list[k].name, name))
            at = k;
    memset(&list[at], 0, sizeof(list[at]));
    strcpy(list[at].name, name);
    strcpy(list[at].uri, uri);
    strcpy(list[at].pdl, pdl);
    list[at].dpi[0] = 300;
    list[at].color = (short)color;
    strcpy(list[at].media[0], "iso_a4_210x297mm");
    strcpy(list[at].media_default, "iso_a4_210x297mm");
    vs_printers(list, at == n ? (short)(n + 1) : n, dflt);
}

/* one page on the printer named */
static int print_on(const char *name)
{
    PRN_SETTINGS s;
    v_read_default_settings(0, &s);
    VDI_PRINTER list[9];
    short n = vq_printers(list, 9, NULL);
    s.printer_id = 0;
    for (short k = 0; k < n; k++)
        if (!strcmp(list[k].name, name))
            s.printer_id = k + 1;
    strcpy(s.device, name);
    s.size_id = PAGE_A4;
    s.orientation = PG_PORTRAIT;
    s.mode_hdpi = s.mode_vdpi = 300;
    s.no_copies = 1;
    s.prn_sides = 0;
    s.color_mode = CC_16M_COLOR;
    snprintf(s.mac_settings.inside, sizeof(s.mac_settings.inside), "PRNTEST to %s", name);
    short wo[57], h = s.printer_id ? v_opnprn(0, &s, wo) : 0;
    if (h <= 0)
        return 0;
    page(h, 1, wo[0], wo[1], 300);
    v_clswk(h);
    return 1;
}

/* P2: printers on the network -- Dot (ESC/P 2 on 9101), a page to Air (URF), to Dot; text to PRN: */
static int p2(void)
{
    add_printer("Dot", "socket://10.0.2.2:9101", "escp", 1);
    VDI_PRINTER list[9];
    short n = vq_printers(list, 9, NULL);
    int air = 0;
    for (short k = 0; k < n; k++)
        air |= !strcmp(list[k].name, "Air") && strstr(list[k].pdl, "urf") && !strstr(list[k].pdl, "pwg");
    check(1, air, "Air, added by PRINTD /ADD: its attributes asked over IPP, URF alone");
    check(2, print_on("Air") && print_on("Dot"), "a page each to Air and Dot, queued");
    char *job = slurp(QUEUE "J00004.JOB", NULL), *job5 = slurp(QUEUE "J00005.JOB", NULL);
    check(3, has(job, "printer = Air") && has(job, "format = pwg") && has(job5, "printer = Dot"),
          "J00004 (Air, PWG raster, for URF), J00005 (Dot)");
    free(job);
    free(job5);
    printf("PRNTEST done, %d\n", fails);
    return fails;
}

/* how many PDF files in ~/Documents start with prefix */
static int pdfs_named(const char *prefix)
{
    char dir[512];
    const char *home = getenv("HOME");
    snprintf(dir, sizeof(dir), "%s/Documents", home && *home ? home : "");
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;
    while (d && (e = readdir(d))) {
        size_t l = strlen(e->d_name);
        if (!strncmp(e->d_name, prefix, strlen(prefix)) && l > 4 && !strcmp(e->d_name + l - 4, ".pdf"))
            n++;
    }
    if (d)
        closedir(d);
    return n;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "P4")) {      /* a page to Air, PRINTD not held off -- the VDI's */
        int ok = print_on("Air");
        printf("PRNTEST P4: %s\n", ok ? "a page queued to Air" : "nothing queued");
        return !ok;
    }
    /* PRINTD held off while this runs (see above): its FIFO held open here */
    mkdir("/var/db/gem/printers", 0755);
    if (mkfifo("/var/spool/gem/PRINTD.FIFO", 0600) && errno != EEXIST)
        printf("PRNTEST: no FIFO (%d)\n", errno);
    int fifo = open("/var/spool/gem/PRINTD.FIFO", O_RDWR | O_NONBLOCK);
    (void)fifo;
    if (argc > 1 && !strcmp(argv[1], "P2"))
        return p2();
    mkdir("/tmp/prt", 0755);
    /* 1: the printers written and read back */
    VDI_PRINTER p[2];
    memset(p, 0, sizeof(p));
    strcpy(p[0].name, "Office");
    strcpy(p[0].uri, "ipp://10.0.2.2:8631/ipp/print");
    strcpy(p[0].make, "IPP Everywhere test printer");
    strcpy(p[0].pdl, "pwg urf");
    p[0].dpi[0] = 300, p[0].dpi[1] = 600;
    p[0].color = 1, p[0].duplex = 1;
    strcpy(p[0].media[0], "iso_a4_210x297mm");
    strcpy(p[0].media[1], "na_letter_8.5x11in");
    strcpy(p[0].media_default, "iso_a4_210x297mm");
    strcpy(p[1].name, "Laser");
    strcpy(p[1].uri, "socket://10.0.2.2:9100");
    strcpy(p[1].pdl, "pcl");
    p[1].dpi[0] = 300;
    strcpy(p[1].media[0], "iso_a4_210x297mm");
    strcpy(p[1].media_default, "iso_a4_210x297mm");
    short ok = vs_printers(p, 2, 0);
    VDI_PRINTER back[9];
    short dflt = -1, n = vq_printers(back, 9, &dflt);
    check(1, ok && n == 2 && dflt == 0 && !strcmp(back[0].uri, p[0].uri) && back[0].dpi[1] == 600 &&
                 back[0].duplex == 1 && !strcmp(back[1].media[0], "iso_a4_210x297mm") && back[1].color == 0,
          "vs_printers, vq_printers: /var/db/gem/printers/PRINTERS.INF's two printers, the default, what each takes and can");
    /* 2: the driver's information, for the print dialog */
    DRV_INFO *di = v_create_driver_info(0, 21);
    int ne = 0, office_modes = 0, pdf = 0, laser_papers = 0;
    for (PRN_ENTRY *e = di ? di->printers : NULL; e; e = e->next) {
        ne++;
        if (!strcmp(e->name, "Office"))
            for (PRN_MODE *md = e->modes; md; md = md->next)
                office_modes++;
        if (!strcmp(e->name, "Laser"))
            for (MEDIA_SIZE *ms = e->papers; ms; ms = ms->next)
                laser_papers++;
        if (e->printer_id == 0)
            pdf = 1;
    }
    check(2, di && ne == 3 && office_modes == 2 && laser_papers == 1 && pdf,
          "v_create_driver_info: Office, Laser and PDF file; Office's 300 and 600 dpi, Laser's one paper");
    v_delete_driver_info(0, di);
    /* 3: device 21, the default printer: PWG raster into the queue */
    short in[11] = { 21, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57], h = 0;
    v_opnwk(in, &h, wo);
    check(3, h > 0 && wo[0] == 2480 - 1 && wo[1] == 3508 - 1 && wo[3] == 85 && wo[13] == 256,
          "v_opnwk(21): the default printer's page, A4 at 300 dpi (2480 by 3508), its pens");
    if (h > 0)
        print_two(h, wo);
    char *job = slurp(QUEUE "J00001.JOB", NULL);
    long plen = 0;
    char *pwg = slurp(QUEUE "J00001.PWG", &plen);
    check(4, has(job, "printer = Office") && has(job, "format = pwg") && has(job, "pages = 2") &&
                 has(job, "media = iso_a4_210x297mm") && pwg && plen > 2000 && !memcmp(pwg, "RaS2", 4) &&
                 !memcmp(pwg + 4, "PwgRaster", 9),
          "two pages queued: J00001.PWG (PWG raster, RaS2, its page headers), J00001.JOB (Office, A4, 2 pages)");
    free(job);
    free(pwg);
    /* 4: Print to PDF: v_opnprn by the settings, "PDF file" */
    PRN_SETTINGS s;
    v_read_default_settings(0, &s);
    s.printer_id = 0;
    strcpy(s.device, "/tmp/prt/OUT.PDF");
    strcpy(s.mac_settings.inside, "PRNTEST page");
    s.size_id = PAGE_A4;
    s.color_mode = CC_16M_COLOR;
    h = v_opnprn(0, &s, wo);
    check(5, h > 0 && wo[0] == 2480 - 1, "v_opnprn: PDF file, A4 at 300 dpi");
    if (h > 0)
        print_two(h, wo);
    long dlen = 0;
    char *pdfd = slurp("/tmp/prt/OUT.PDF", &dlen);
    /* its end, "%%EOF": a PDF's binary streams have NULs, so not strstr's */
    int eof = 0;
    for (long k = dlen > 32 ? dlen - 32 : 0; pdfd && k + 5 <= dlen && !eof; k++)
        eof = !memcmp(pdfd + k, "%%EOF", 5);
    check(6, pdfd && dlen > 1000 && !memcmp(pdfd, "%PDF-", 5) && eof,
          "/tmp/prt/OUT.PDF written: a PDF whole, nothing queued for it");
    if (!(pdfd && dlen > 1000 && eof))
        printf("PRNTEST: OUT.PDF %ld bytes, begins %.8s\n", dlen, pdfd ? pdfd : "(none)");
    free(pdfd);
    /* 5: Laser, landscape: grey raster, the page turned */
    v_read_default_settings(0, &s);
    s.printer_id = 2;
    strcpy(s.device, "Laser");
    s.orientation = PG_LANDSCAPE;
    h = v_opnprn(0, &s, wo);
    check(7, h > 0 && wo[0] == 3508 - 1 && wo[1] == 2480 - 1, "v_opnprn: Laser in landscape, 3508 by 2480");
    if (h > 0)
        print_two(h, wo);
    job = slurp(QUEUE "J00002.JOB", NULL);
    check(8, has(job, "printer = Laser") && has(job, "color = 0") && has(job, "orientation = landscape") &&
                 has(job, "uri = socket://10.0.2.2:9100"),
          "J00002.JOB: Laser, grey, landscape, its address");
    free(job);
    /* 6: Office on Letter, 600 dpi */
    v_read_default_settings(0, &s);
    s.printer_id = 1;
    strcpy(s.device, "Office");
    s.size_id = PAGE_LETTER;
    s.mode_hdpi = s.mode_vdpi = 600;
    s.no_copies = 2;
    s.prn_sides = 1;
    h = v_opnprn(0, &s, wo);
    check(9, h > 0 && wo[0] == 5100 - 1 && wo[1] == 6600 - 1 && wo[3] == 42,
          "v_opnprn: Office, Letter at 600 dpi (5100 by 6600)");
    if (h > 0) {
        page(h, 1, wo[0], wo[1], 600);
        v_clswk(h);
    }
    job = slurp(QUEUE "J00003.JOB", NULL);
    check(10, has(job, "media = na_letter_8.5x11in") && has(job, "copies = 2") &&
                  has(job, "sides = two-sided-long-edge") && has(job, "pages = 1") && has(job, "dpi = 600"),
          "J00003.JOB: Letter, two copies, both sides, one page at 600 dpi");
    free(job);
    /* 7: the settings kept */
    v_read_default_settings(0, &s);
    s.printer_id = 2;
    strcpy(s.device, "Laser");
    s.size_id = PAGE_A4;
    s.orientation = PG_LANDSCAPE;
    s.no_copies = 3;
    PRN_SETTINGS t;
    check(11, v_write_default_settings(0, &s) && v_read_default_settings(0, &t) && t.printer_id == 2 &&
                  !strcmp(t.device, "Laser") && t.orientation == PG_LANDSCAPE && t.no_copies == 3 &&
                  vq_printers(NULL, 9, NULL) == 2,
          "v_write_default_settings, v_read_default_settings: the last printer and its settings kept");
    /* 8: an empty page at a form feed: nothing printed */
    short hh = 0;
    v_opnwk(in, &hh, wo);
    if (hh > 0) {
        v_clrwk(hh);
        v_form_adv(hh);
        v_clswk(hh);
    }
    check(12, hh > 0 && !slurp(QUEUE "J00004.JOB", NULL), "nothing drawn: no page, no job");
    /* 9: no printer (D47): device 21 Print to PDF, the default and the driver information's first; its pages a file
     * of its own, ~/Documents/prntest <date> <time>.pdf */
    vs_printers(NULL, 0, 0);
    short d9 = 0;
    vq_printers(NULL, 9, &d9);
    DRV_INFO *d2 = v_create_driver_info(0, 21);
    int first = d2 && d2->printers && d2->printers->printer_id == 0 && !strcmp(d2->printers->name, VDI_PRINT_TO_PDF);
    v_delete_driver_info(0, d2);
    int before = pdfs_named("prntest "), after = 0;
    v_opnwk(in, &hh, wo);
    if (hh > 0) {
        print_two(hh, wo);
        after = pdfs_named("prntest ");
    }
    check(13, hh > 0 && d9 == -1 && first && after == before + 1,
          "no printer: v_opnwk(21) Print to PDF (the default, first in the list), ~/Documents/prntest <date>.pdf");
    vs_printers(p, 2, 0);
    printf("PRNTEST done, %d\n", fails);
    return fails;
}
