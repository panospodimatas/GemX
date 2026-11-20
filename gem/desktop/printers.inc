/* GemX -- the Desktop's Settings, Printers (C9f3; the bare-metal edition's, its D117): included by desktop.c after
 * its Settings' helpers (st_add, ted, set_popup, set_redraw).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The printers /var/db/gem/printers/PRINTERS.INF has (the VDI's vq_printers), the default marked; one chosen,
 * it is made the default, removed, or prints a test page (device 22 on).  Find asks the network
 * (DNS-SD, progs/print/mdns.c) and adds the one picked; an address typed (ipp://, ipps://,
 * socket://, usb://) is added by Add -- an IPP printer's attributes asked (ipp.c), as PRINTD /ADD
 * does.  Below, the queue: its jobs as /var/spool/gem has them, their state and error, and Print
 * queue..., its window (queue.inc; the bare-metal edition's Options menu had it, the Desktop's menus have not).
 */

/* the printers saved: the VDI's vs_printers, or (N11c: PRINTERS.INF the machine's, root's) its text through admind,
 * asked of an admin -- 1 saved, 0 not */
static int prn_save(const VDI_PRINTER *list, short n, short deflt)
{
    if (vs_printers(list, n, deflt))
        return 1;
    static char text[32768];
    long len = vs_printers_text(list, n, deflt, text, (long)sizeof(text));
    return len >= 0 && admin_do(_("to change the machine's printers"), "WRITE PRINTERS.INF", text, (size_t)len, NULL, 0) == 0;
}
#include "print/print.h"

#define PRN_ROWS        4
#define PRN_QROWS       3

static short st_prn[PRN_ROWS], st_prn_def, st_prn_rm, st_prn_test, st_prn_find, st_prn_addr, st_prn_add,
    st_prn_queue;
static void queue_open(void);              /* queue.inc's */
static TEDINFO st_prn_ted[PRN_ROWS], st_prn_addr_ted;
static char st_prn_s[PRN_ROWS][112], st_prn_q[PRN_QROWS + 1][128], st_prn_note[160];
static char st_prn_addr_text[61], st_prn_addr_tmpl[61], st_prn_addr_valid[61];
static VDI_PRINTER prn_list[VDI_PRINTERS];
static short prn_n, prn_def, prn_sel;

/* the list and the queue, as they are now */
static void prn_texts(void)
{
    prn_n = vq_printers(prn_list, VDI_PRINTERS, &prn_def);
    if (prn_sel >= prn_n)
        prn_sel = prn_n ? prn_n - 1 : 0;
    for (int k = 0; k < PRN_ROWS; k++) {
        if (k < prn_n)
            snprintf(st_prn_s[k], sizeof(st_prn_s[k]), " %s%s  %.60s", prn_list[k].name,
                     k == prn_def ? _(" (default)") : "", prn_list[k].uri);
        else if (k == 0)
            snprintf(st_prn_s[k], sizeof(st_prn_s[k]), " %s", _("None yet: find one, or type its address below."));
        else
            st_prn_s[k][0] = 0;
        if (st_prn[k] > 0) {
            st[st_prn[k]].ob_state = (unsigned short)((st[st_prn[k]].ob_state & ~OS_SELECTED) |
                                                      (k == prn_sel && k < prn_n ? OS_SELECTED : 0));
            if (k < prn_n || k == 0)
                st[st_prn[k]].ob_flags &= (unsigned short)~OF_HIDETREE;
            else
                st[st_prn[k]].ob_flags |= OF_HIDETREE;
        }
    }
    static struct job jobs[16];
    int nj = job_list(DESK_SPOOL, jobs, 16);
    snprintf(st_prn_q[0], sizeof(st_prn_q[0]), nj ? _("The queue: %d jobs") : _("The queue: empty"), nj);
    for (int k = 0; k < PRN_QROWS; k++) {
        if (k < nj)
            snprintf(st_prn_q[k + 1], sizeof(st_prn_q[k + 1]), "%s  %s  %s  %.40s%s%.40s", jobs[k].name,
                     jobs[k].printer, jobs[k].state, jobs[k].title, jobs[k].error[0] ? " -- " : "", jobs[k].error);
        else
            st_prn_q[k + 1][0] = 0;
    }
}

static void prn_page(short pg, short pw)
{
    static char s_head[96], s_def[48], s_rm[48], s_test[48], s_find[48], s_addr[48], s_add[32], s_queue[48];
    snprintf(s_head, sizeof(s_head), "%s", _("Printers"));
    snprintf(s_def, sizeof(s_def), "%s", _("Make default"));
    snprintf(s_rm, sizeof(s_rm), "%s", _("Remove"));
    snprintf(s_test, sizeof(s_test), "%s", _("Test page"));
    snprintf(s_find, sizeof(s_find), "%s", _("Find\xE2\x80\xA6"));
    snprintf(s_addr, sizeof(s_addr), "%s", _("Address:"));
    snprintf(s_add, sizeof(s_add), "%s", _("Add"));
    snprintf(s_queue, sizeof(s_queue), "%s", _("Print queue\xE2\x80\xA6"));
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = s_head }, 0, 2, pw, 18);
    short list = st_add(pg, G_BOX, 0, 0, (OBSPEC){ .index = (1L << 16) | 0x1170 }, 0, 22, pw, PRN_ROWS * 18 + 2);
    for (int k = 0; k < PRN_ROWS; k++) {
        ted(&st_prn_ted[k], st_prn_s[k], 0x01F0, 0);
        st_prn[k] = st_add(list, G_BOXTEXT, OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, 0,
                           (OBSPEC){ .tedinfo = &st_prn_ted[k] }, 1, (short)(1 + k * 18), (short)(pw - 2), 18);
    }
    short by = (short)(30 + PRN_ROWS * 18);
    /* the four buttons each as wide as its words and the room left shared out (Greek's are longer than
     * English's: Greek's four come to some 320 of the page's 390 pixels); where the words alone are too wide,
     * each its share of the room by its words' */
    char *bs[4] = { s_def, s_rm, s_test, s_find };
    short bw[4], bx = 0, sum = 0, room = (short)(pw - 3 * 4);
    for (int k = 0; k < 4; k++)
        sum = (short)(sum + (bw[k] = (short)(aes_text_width(bs[k]) + 12)));
    for (int k = 0; k < 4; k++)
        bw[k] = sum <= room ? (short)(bw[k] + (room - sum) / 4) : (short)(bw[k] * room / sum);
    short *bo[4] = { &st_prn_def, &st_prn_rm, &st_prn_test, &st_prn_find };
    for (int k = 0; k < 4; k++) {
        *bo[k] = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = bs[k] }, bx, by, bw[k], 22);
        bx = (short)(bx + bw[k] + 4);
    }
    by = (short)(by + 30);
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = s_addr }, 0, (short)(by + 2), 72, 18);
    /* the field as long as its box has room for (the system font's 8 pixels a character): its template's
     * underline no further than the box (the bare-metal edition, C9f3; its 60 ran under Add) */
    short aw = (short)(aes_text_width(s_add) + 16 > 56 ? aes_text_width(s_add) + 16 : 56);
    short fw = (short)(pw - 76 - aw - 8), nch = (short)(fw / 8 < 60 ? fw / 8 : 60);
    memset(st_prn_addr_text, 0, sizeof(st_prn_addr_text));
    memset(st_prn_addr_tmpl, 0, sizeof(st_prn_addr_tmpl));
    memset(st_prn_addr_valid, 0, sizeof(st_prn_addr_valid));
    memset(st_prn_addr_tmpl, '_', (size_t)nch);
    memset(st_prn_addr_valid, 'X', (size_t)nch);
    st_prn_addr_ted = (TEDINFO){ st_prn_addr_text, st_prn_addr_tmpl, st_prn_addr_valid, 3, 0, 0, 0x1180, 0, 1,
                                 (short)(nch + 1), (short)(nch + 1) };
    st_prn_addr = st_add(pg, G_FTEXT, OF_EDITABLE, 0, (OBSPEC){ .tedinfo = &st_prn_addr_ted }, 76, (short)(by + 1),
                         fw, 20);
    st_prn_add = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_add },
                        (short)(pw - aw), by, aw, 22);
    by = (short)(by + 28);
    st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = st_prn_note }, 0, by, pw, 18);
    for (int k = 0; k <= PRN_QROWS; k++)
        st_add(pg, G_STRING, 0, 0, (OBSPEC){ .free_string = st_prn_q[k] }, k ? 16 : 0, (short)(by + 18 + k * 17),
               (short)(pw - (k ? 16 : 150)), 17);
    /* beside the queue's heading: inside the page's box, where objc_find finds it (below, it was drawn
     * and could not be clicked) */
    st_prn_queue = st_add(pg, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, (OBSPEC){ .free_string = s_queue },
                          (short)(pw - 140), (short)(by + 14), 140, 22);
    prn_texts();
}

/* a printer added: an IPP printer's attributes asked, the others PCL at 300 dpi */
static int prn_add(const char *name, const char *uri)
{
    if (prn_n >= VDI_PRINTERS) {
        snprintf(st_prn_note, sizeof(st_prn_note), "%s", _("Nine printers already."));
        return 0;
    }
    VDI_PRINTER p;
    memset(&p, 0, sizeof(p));
    snprintf(p.name, sizeof(p.name), "%s", name);
    snprintf(p.uri, sizeof(p.uri), "%s", uri);
    char state[32], err[160] = "";
    graf_mouse(BUSYBEE, NULL);
    int ipp = !strncmp(uri, "ipp://", 6) || !strncmp(uri, "ipps://", 7) || !strncmp(uri, "usb://", 6);
    int ok = ipp && !ipp_query(uri, &p, state, sizeof(state), err, sizeof(err));
    graf_mouse(ARROW, NULL);
    if (ipp && !ok && strncmp(uri, "usb://", 6)) {
        snprintf(st_prn_note, sizeof(st_prn_note), "%.150s", err);
        return 0;
    }
    if (!ok) {
        strcpy(p.pdl, "pcl");
        p.dpi[0] = 300;
    }
    prn_list[prn_n] = p;
    if (!prn_save(prn_list, (short)(prn_n + 1), prn_n ? prn_def : 0))
        return 0;
    snprintf(st_prn_note, sizeof(st_prn_note), _("Added %.40s: %.60s"), p.name, p.make[0] ? p.make : p.pdl);
    printf("DESKTOP: settings: printer %s added, %s\n", p.name, p.uri);
    fflush(stdout);
    prn_sel = prn_n;
    return 1;
}

/* a test page on the chosen printer: device 22 + its place */
static void prn_test(void)
{
    short in[11] = { (short)(22 + prn_sel), 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57], h = 0;
    v_opnwk(in, &h, wo);
    if (h <= 0)
        return;
    int dpi = 25400 / wo[3], m = dpi / 2;
    short cw, ch, bw, bh, ha, va;
    short box[10] = { (short)m, (short)m, (short)(wo[0] - m), (short)m, (short)(wo[0] - m), (short)(wo[1] - m),
                      (short)m, (short)(wo[1] - m), (short)m, (short)m };
    vsl_width(h, (short)(dpi / 100 | 1));
    v_pline(h, 5, box);
    vst_point(h, 24, &cw, &ch, &bw, &bh);
    vst_alignment(h, 0, 5, &ha, &va);
    char line[160];
    snprintf(line, sizeof(line), "GemX: a test page for %s", prn_list[prn_sel].name);
    v_gtext(h, (short)(m + dpi / 4), (short)(m + dpi / 4), line);
    vst_point(h, 12, &cw, &ch, &bw, &bh);
    v_gtext(h, (short)(m + dpi / 4), (short)(m + dpi), prn_list[prn_sel].uri);
    static const short pens[6] = { RED, GREEN, BLUE, CYAN, MAGENTA, YELLOW };
    vsf_interior(h, FIS_SOLID);
    for (int k = 0; k < 6; k++) {
        short r[4] = { (short)(m + dpi / 4 + k * dpi), (short)(m + 3 * dpi / 2), (short)(m + dpi / 4 + k * dpi + dpi * 3 / 4),
                       (short)(m + 2 * dpi) };
        vsf_color(h, pens[k]);
        v_bar(h, r);
    }
    v_clswk(h);
    snprintf(st_prn_note, sizeof(st_prn_note), _("A test page queued for %.60s."), prn_list[prn_sel].name);
}

/* a click on the page's objects: 1 if it was one */
static int prn_click(short obj)
{
    for (int k = 0; k < PRN_ROWS; k++)
        if (obj == st_prn[k]) {
            if (k < prn_n)
                prn_sel = (short)k;
            prn_texts();
            set_redraw(st_page[SC_PRINTERS]);
            return 1;
        }
    if (obj == st_prn_queue) {
        st[obj].ob_state &= (unsigned short)~OS_SELECTED;
        set_redraw(obj);
        queue_open();
        return 1;
    }
    short buttons[5] = { st_prn_def, st_prn_rm, st_prn_test, st_prn_find, st_prn_add };
    int which = -1;
    for (int k = 0; k < 5; k++)
        if (obj == buttons[k])
            which = k;
    if (which < 0)
        return 0;
    st[obj].ob_state &= (unsigned short)~OS_SELECTED;
    st_prn_note[0] = 0;
    if (which == 0 && prn_sel < prn_n) {
        prn_save(prn_list, prn_n, prn_sel);
    } else if (which == 1 && prn_sel < prn_n) {
        memmove(&prn_list[prn_sel], &prn_list[prn_sel + 1], (size_t)(prn_n - prn_sel - 1) * sizeof(prn_list[0]));
        short d = prn_def > prn_sel ? (short)(prn_def - 1) : prn_def == prn_sel ? 0 : prn_def;
        prn_save(prn_list, (short)(prn_n - 1), d);
    } else if (which == 2 && prn_sel < prn_n) {
        prn_test();
    } else if (which == 3) {
        static struct found f[16];
        graf_mouse(BUSYBEE, NULL);
        int n = mdns_find(f, 16, 3000, getenv("PRINTD_MDNS"));
        graf_mouse(ARROW, NULL);
        if (!n) {
            snprintf(st_prn_note, sizeof(st_prn_note), "%s", _("No printers answered on the network."));
        } else {
            static char names[16][160];
            const char *np[16];
            for (int k = 0; k < n; k++) {
                snprintf(names[k], sizeof(names[k]), "%.50s  %.80s", f[k].name, f[k].uri);
                np[k] = names[k];
            }
            int k = set_popup(st_prn_find, np, n, -1);
            if (k >= 0)
                prn_add(f[k].name, f[k].uri);
        }
    } else if (which == 4) {
        char uri[64];
        snprintf(uri, sizeof(uri), "%s", st_prn_addr_text);
        size_t l = strlen(uri);
        while (l && uri[l - 1] == ' ')
            uri[--l] = 0;
        struct uri u;
        if (!l || uri_parse(uri, &u)) {
            snprintf(st_prn_note, sizeof(st_prn_note), "%s", _("Type an address: ipp://host/ipp/print, socket://host"));
        } else {
            char name[64];
            snprintf(name, sizeof(name), "%.40s", u.host);
            if (prn_add(name, uri))
                memset(st_prn_addr_text, 0, sizeof(st_prn_addr_text));
        }
    }
    prn_texts();
    set_redraw(st_page[SC_PRINTERS]);
    if (T)
        T->set_done++;
    return 1;
}
