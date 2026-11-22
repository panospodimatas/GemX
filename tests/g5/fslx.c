/* GemX -- G5g3's test: MagiC's file and font selectors (FSLX.PRG).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Linked with -laes -lvdi; GEM.PRG starts it (GEMVDI /X FSLX.PRG).  The
 * gate's QMP script clicks, moves and types when it asks ("G5X: ..."),
 * the mouse put where it must by appl_tplay first; in the window
 * dialogs the program moves it between the steps itself, each step once
 * the last one's click was taken.  In the modal ones the gate waits for
 * AES.SLB's word that a click was taken (AESTRACE) before its next.  fnts_create's
 * fonts, their names and kinds; fnts_do with a font clicked and Return;
 * fnts_open and fnts_evnt in the program's loop, a font and a size
 * clicked and OK; fslx_do with its patterns, its filter, a sort by size
 * and two files marked (GETMULTI), fslx_getnxtfile; fslx_open and
 * fslx_evnt in a window, a name clicked and OK; fslx_set_flags.  Each
 * check prints "G5X ok: ..." or "G5X FAIL: ...".
 */
#include "g5screen.h"     /* the screen, sleeping */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <aes.h>
#include <vdi.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("G5X %s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok)
        failed++;
}

static void mouse_to(int x, int y)
{
    long rec[1][2] = { { 2, (long)x << 16 | y } };
    appl_tplay(rec, 1, 100);
}

static void put(const char *p, int bytes)
{
    FILE *f = fopen(p, "wb");
    for (int k = 0; f && k < bytes; k++)
        fputc('x', f);
    if (f)
        fclose(f);
}

/* the program's filter: HIDE.TXT not shown */
static short no_hide(char *path, char *name, void *xattr)
{
    (void)path, (void)xattr;
    return strcmp(name, "HIDE.TXT") != 0;
}

/* a window dialog's work area, centred as wdlg_open centres it */
static void centred_work(int sw, int sh, short kind, short w, short h, short *wx, short *wy)
{
    short bx, by, bw, bh, x, y, ww, wh;
    wind_calc(WC_BORDER, kind, 0, 0, w, h, &bx, &by, &bw, &bh);
    x = (short)((sw - bw) / 2);
    y = (short)((sh - bh) / 2);
    if (y < 19)
        y = 19;
    wind_calc(WC_WORK, kind, x, y, bw, bh, wx, wy, &ww, &wh);
}

/* the event loop of a window dialog: one evnt_multi's answer */
static void next_event(EVNT *ev)
{
    memset(ev, 0, sizeof(*ev));
    ev->mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD | MU_TIMER, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                            ev->msg, 100, &ev->mx, &ev->my, &ev->mbutton, &ev->kstate, &ev->key, &ev->mclicks);
}

int main(void)
{
    setenv("AESTRACE", "1", 1);             /* the clicks taken, for the gate to wait on */
    appl_init();
    short wc, hc, wb, hb, vh = graf_handle(&wc, &hc, &wb, &hb);
    short in[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, out[57], h = vh;
    v_opnvwk(in, &h, out);
    int sw = out[0] + 1, sh = out[1] + 1;

    /* the fonts as the VDI has them; the list's rows their families, in that order (D99) */
    short nloaded = vst_load_fonts(h, 0);
    long noto = 0, noto_bold = 0;
    int noto_row = -1, nfam = 0;
    char fams[64][33];
    for (short k = 1; k <= nloaded + 1; k++) {
        char name[33] = "";
        short id = vqt_name(h, k, name);
        int regular = !strcmp(name, "Noto Sans");
        if (!strcmp(name, "Noto Sans Bold"))
            noto_bold = id;
        char fam[50] = "";                  /* its family, as the font has it (vqt_xname, D99) */
        vqt_xname(h, k, fam, NULL, NULL, NULL, NULL, NULL);
        snprintf(name, sizeof(name), "%.32s", fam);
        int j = 0;
        while (j < nfam && strcmp(fams[j], name))
            j++;
        if (j == nfam && nfam < 64)
            snprintf(fams[nfam++], 33, "%s", name);
        if (regular)
            noto = id;
        if (!strcmp(name, "Noto Sans") && noto_row < 0)
            noto_row = j;
    }
    FNT_DIALOG *fd = fnts_create(h, 0, FNTS_OUTL | FNTS_MONO | FNTS_PROP, 0, "Sample text", NULL);
    char full[80] = "", fam[80] = "", sty[80] = "";
    short mono1 = -1, outl1 = -1, monon = -1, outln = -1;
    fnts_get_name(fd, 1, full, fam, sty);
    fnts_get_info(fd, 1, &mono1, &outl1);
    fnts_get_info(fd, noto, &monon, &outln);
    printf("G5X = fonts: %d loaded, Noto Sans %ld at row %d; 1 \"%s\" mono %d\n", nloaded, noto, noto_row, full,
           mono1);
    long st2;
    char nfull[80] = "", nfam_[80] = "", nsty[80] = "";
    st2 = fnts_get_style(fd, noto, 2);
    fnts_get_name(fd, noto_bold, nfull, nfam_, nsty);
    printf("G5X = Noto Sans: %d styles, the second %ld; %ld \"%s\" \"%s\"\n", fnts_get_no_styles(fd, noto), st2,
           noto_bold, nfam_, nsty);
    check(fd && noto > 1 && !strncmp(full, "Unifont", 7) && mono1 == 1 && monon == 0 && outln == 1,
          "fnts_create: the workstation's fonts; fnts_get_name, fnts_get_info: Unifont monospaced, Noto Sans not");
    check(fnts_get_no_styles(fd, noto) == 2 && st2 == noto_bold && !strcmp(nfam_, "Noto Sans") && !strcmp(nsty, "Bold"),
          "fnts_get_no_styles, fnts_get_style, fnts_get_name: Noto Sans's two styles, Regular and Bold (D99)");
    FNT_DIALOG *only_mono = fnts_create(h, 0, FNTS_OUTL | FNTS_MONO, 0, NULL, NULL);
    short m2 = -1, o2 = -1;
    check(only_mono && fnts_get_info(only_mono, noto, &m2, &o2) == 0 && fnts_get_info(only_mono, 1, &m2, &o2) == 1,
          "fnts_create(FNTS_MONO): only the monospaced fonts");
    fnts_delete(only_mono, h);

    /* the family clicked: Noto Sans if the list shows it, else the last row shown (six at once: since the Liberation
     * fonts, 2026-11-22, Noto Sans is the seventh); fnts_do and fnts_evnt answer that family's first font, Regular */
    int pick = noto_row >= 0 && noto_row < 6 ? noto_row : (nfam < 6 ? nfam - 1 : 5);
    char pfam[80] = "", psty[80] = "", pfull[80] = "";

    /* fnts_do: the family clicked, Return */
    short fwx, fwy;
    centred_work(sw, sh, NAME | MOVER | CLOSER, 480, 240, &fwx, &fwy);
    mouse_to(fwx + 8 + 40, fwy + 24 + pick * 16 + 8);
    printf("G5X: pick a font\n");
    short check_boxes = 0;
    long id = 0, pt = 0, ratio = 0;
    short fb = fnts_do(fd, 0, 1, 12L << 16, 1L << 16, &check_boxes, &id, &pt, &ratio);
    fnts_get_name(fd, id, pfull, pfam, psty);
    printf("G5X = fnts_do: %d, id %ld \"%s\" \"%s\" (row %d \"%s\"), %ld pt, ratio %lx\n", fb, id, pfam, psty, pick,
           fams[pick], pt >> 16, ratio);
    check(fb == FNTS_OK && !strcmp(pfam, fams[pick]) && !strcmp(psty, "Regular") && pt == 12L << 16
          && ratio == 1L << 16, "fnts_do: a family clicked and Return: OK, its Regular's id, the size and ratio given");

    /* fnts_open, fnts_evnt: a font and a size clicked, then OK, in the program's loop */
    short wh = fnts_open(fd, 0, 60, 40, 1, 12L << 16, 1L << 16);
    short wx, wy, ww, whh;
    wind_get(wh, WF_WORKXYWH, &wx, &wy, &ww, &whh);
    int step = 0;
    short button = -1;
    for (int k = 0; k < 600; k++) {
        EVNT ev;
        next_event(&ev);
        int redraw = (ev.mwhich & MU_MESAG) && ev.msg[0] == WM_REDRAW && ev.msg[3] == wh;
        int clicked = (ev.mwhich & MU_BUTTON) != 0;     /* before wdlg_evnt takes it */
        if (!fnts_evnt(fd, &ev, &button, &check_boxes, &id, &pt, &ratio))
            break;
        /* each step once the last one's click was taken: the mouse never
         * moved under a click not yet answered (a gate held up by load) */
        if (step == 0 && redraw) {
            mouse_to(wx + 8 + 40, wy + 24 + pick * 16 + 8);
            printf("G5X: click a font\n");
            step = 1;
        } else if (step == 1 && clicked) {
            mouse_to(wx + 384 + 20, wy + 24 + 4 * 16 + 8);  /* the fifth size: 10 */
            printf("G5X: click a size\n");
            step = 2;
        } else if (step == 2 && clicked) {
            mouse_to(wx + 384 + 40, wy + 212 + 8);          /* OK */
            printf("G5X: click OK\n");
            step = 3;
        }
    }
    short cx = -1, cy = -1;
    fnts_close(fd, &cx, &cy);
    pfam[0] = psty[0] = 0;
    fnts_get_name(fd, id, pfull, pfam, psty);
    printf("G5X = fnts_evnt: button %d, id %ld \"%s\" \"%s\", %ld pt; closed at %d %d\n", button, id, pfam, psty,
           pt >> 16, cx, cy);
    check(button == FNTS_OK && !strcmp(pfam, fams[pick]) && !strcmp(psty, "Regular") && pt == 10L << 16 && cx == 60
          && cy == 40, "fnts_open, fnts_evnt: a family and 10 points clicked, OK; fnts_close where it was");
    check(fnts_delete(fd, h) == 1, "fnts_delete");

    /* fslx_do: *.TXT, the filter, by size, two marked */
    mkdir("/tmp/g5fslx", 0777);
    put("/tmp/g5fslx/BIG.TXT", 30);
    put("/tmp/g5fslx/SMALL.TXT", 2);
    put("/tmp/g5fslx/MID.TXT", 10);
    put("/tmp/g5fslx/HIDE.TXT", 1);
    put("/tmp/g5fslx/OTHER.DAT", 5);
    char path[200] = "/tmp/g5fslx/", fname[64] = "";
    short sort = SORTBYSIZE, nfiles = 0;
    char *pat = NULL;
    static const char patterns[] = "*.TXT\0*.*\0";
    /* the first name in fsel's layout (46 by its rows of 8x16), centred */
    mouse_to((sw - 46 * 8) / 2 + 4 * 8 + 24, (sh - 304) / 2 + 112 + 8);
    printf("G5X: mark two\n");
    void *fsd = fslx_do("Two files", path, sizeof(path), fname, sizeof(fname), patterns, no_hide, NULL, &sort, GETMULTI,
                        &button, &nfiles, &pat);
    char n1[64] = "", n2[64] = "", n3[64] = "";
    short g1 = fslx_getnxtfile(fsd, n1), g2 = fslx_getnxtfile(fsd, n2), g3 = fslx_getnxtfile(fsd, n3);
    printf("G5X = fslx_do: button %d, %d files, \"%s\" \"%s\" (%d %d %d), path \"%s\", sort %d, pattern %d\n", button,
           nfiles, n1, n2, g1, g2, g3, path, sort, pat ? (int)(pat - patterns) : -1);
    check(fsd && button == 1 && nfiles == 2 && !strcmp(n1, "SMALL.TXT") && !strcmp(n2, "MID.TXT") && g3 == 0 &&
              pat == patterns && !strcmp(path, "/tmp/g5fslx/*.TXT") && sort == SORTBYSIZE,
          "fslx_do: *.TXT, the filter's HIDE.TXT gone, by size, two marked; fslx_getnxtfile each");
    check(fslx_close(fsd) == 1, "fslx_close");

    /* fslx_open, fslx_evnt: a name clicked and OK, in the program's loop */
    strcpy(path, "/tmp/g5fslx/*.*");
    strcpy(fname, "");
    short fh = -1;
    fsd = fslx_open("A file", 40, 30, &fh, path, sizeof(path), fname, sizeof(fname), NULL, NULL, NULL, SORTBYNAME, 0);
    wind_get(fh, WF_WORKXYWH, &wx, &wy, &ww, &whh);
    step = 0;
    button = -1;
    for (int k = 0; k < 600; k++) {
        EVNT ev;
        next_event(&ev);
        int redraw = (ev.mwhich & MU_MESAG) && ev.msg[0] == WM_REDRAW && ev.msg[3] == fh;
        int clicked = (ev.mwhich & MU_BUTTON) != 0;
        if (!fslx_evnt(fsd, &ev, path, fname, &button, &nfiles, &sort, &pat))
            break;
        if (step == 0 && redraw) {
            mouse_to(wx + 4 * 8 + 24, wy + 112 + 8);  /* the first name: BIG.TXT */
            printf("G5X: click a name\n");
            step = 1;
        } else if (step == 1 && clicked) {
            mouse_to(wx + 46 * 8 - 22 * 8 + 36, wy + 272 + 8);   /* OK */
            printf("G5X: click OK\n");
            step = 2;
        }
    }
    printf("G5X = fslx_evnt: button %d, \"%s\" \"%s\"\n", button, path, fname);
    check(fsd && fh > 0 && button == 1 && !strcmp(fname, "BIG.TXT"),
          "fslx_open, fslx_evnt: a window of its own, a name clicked and OK");
    fslx_close(fsd);
    short old = -1;
    fslx_set_flags(1, &old);
    short old2 = -1;
    fslx_set_flags(0, &old2);
    check(old == 0 && old2 == 1, "fslx_set_flags: set, and the old flags back");

    v_clsvwk(h);
    appl_exit();
    printf("G5X: %d failed\n", failed);
    return failed;
}
