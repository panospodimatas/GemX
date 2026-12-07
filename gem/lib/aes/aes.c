/* GemX -- libaes: GEM's AES in each program, the server's half asked
 * through its slot of GEM's shared state (N6a; the bare-metal edition's AES.SLB, G5,
 * design.md D41, D50).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * aes() takes GEM's parameter block (<aes.h>).  What works on the
 * program's own memory is answered here; what needs the server -- the
 * programs, their messages -- goes to GEM.PRG through the program's slot
 * of the shared state (gemshm.h): the call's words and the data its
 * pointers point to copied in, a byte on the program's connection to the
 * server (gemsys.c: its socket, made at the first call that needs it,
 * close-on-exec), its answer's byte waited for.
 *
 * G5a: the programs (appl_*), graf_handle.  G5b: events (evnt_*), held by
 * the server until they come; graf_mouse, through VDI.SLB, which under
 * GEM.PRG asks the server for the one cursor; graf_mkstate from the
 * shared memory; appl_trecord, appl_tplay.  G5c: objects (objc.c) and
 * resources (rsrc.c), the program's own.  G5d: forms and alerts
 * (form.c).  G5e: the windows, GEM.PRG's (wind_calc the program's own
 * sums, wframe.h); MagiC's objc_wdraw and the others, drawn through a
 * window's rectangle list.  G5f: the menus (menu.c: the bar's copy,
 * GEM.PRG's to show; menu_popup the program's own) and the graf_* that
 * follow the mouse or draw boxes moving (graf.c).  The other opcodes
 * answer 0 and do nothing until their parts.
 *
 * C9b6c: GEMTRACE in the program's environment: each window it opens
 * ("AES: NAME window H at X,Y WxH"), its menu bar shown ("AES: NAME menu
 * bar shown") and its end ("AES: NAME ended") said
 * on its standard output, for a gate that clicks a window's closer and
 * waits for a program's end -- whatever library made the window
 * (gemlib's mt_ calls, CF-Lib's, WinDom's, a trap #2 program's).
 *
 * AESTRACE in the program's environment: each button event it is given
 * said on its console ("AES: evnt_multi MU_BUTTON: clicks 1, at X Y,
 * buttons B"), so that a gate driving the mouse knows a click was taken
 * before it sends the next (G5's selectors); each wait for the mouse to
 * leave or enter a rectangle as it is asked ("AES: evnt_multi asked:
 * MU_M1 out of X Y W H") and each such event ("AES: evnt_multi MU_M1: at
 * X Y, buttons B"), so that it moves the mouse only once the program
 * follows it, and lets go only once the move was taken (G5f's graf_*);
 * and each key ("AES: evnt_multi MU_KEYBD: key 324D"), its scan code and
 * character in hex, so that it types the next only once the last was
 * taken (G5's typing: QEMU's USB keyboard keeps 16 changes, a guest that
 * polls late takes one a poll, and typing ahead of it lost keys).
 */
#include <locale.h>
#include <basepage.h>
#include <ctype.h>
#include <osbind.h>
#include <mintbind.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <vdi.h>
#include "aes_int.h"
#include "codepages.h"                      /* N7j: a key's byte in ATARICP's set */
#include "look.h"
#include "wframe.h"
#include "gemshm.h"
#include "../sys/gemsys.h"

short _GemParBlk_global[AES_GLOBAL];

static struct gem_state *gs;
static int me = -1;                         /* the program's slot: its ap_id, while it is GEM's */
static int slot = -1;                       /* its connection's slot */
static short vdi_handle;

/* ---- the server -------------------------------------------------------------- */

static int server_connect(void)
{
    if (gs)
        return 0;
    struct gem_state *g = gemsys_gem(&slot);       /* the socket, the state, the slot (gemsys.c) */
    if (!g || memcmp(g->magic, GEM_MAGIC, sizeof(g->magic)) || g->size != sizeof(*g) || slot < 1)
        return -1;
    gs = g;
    return 0;
}

/* A call the server answers: its words and data into the slot, the
 * server woken, its answer waited for -- intout[0] returned, the rest of
 * intout and the data it gives back copied out. */
static short server(short op, const short *in, int nin, const void *data, int ndata, short *out,
                    void *back, int nback);

int aes_slot(void)
{
    return me;
}

short aes_server(short op, const short *in, int nin, const void *data, int ndata)
{
    return server(op, in, nin, data, ndata, NULL, NULL, 0);
}

short aes_server_back(short op, const short *in, int nin, const void *data, int ndata, short *out,
                      void *back, int nback)
{
    return server(op, in, nin, data, ndata, out, back, nback);
}

static short server(short op, const short *in, int nin, const void *data, int ndata, short *out,
                    void *back, int nback)
{
    struct gem_slot *s = &gs->slot[me];
    s->op = op;
    memset(s->intin, 0, sizeof(s->intin));
    memcpy(s->intin, in, (size_t)nin * sizeof(short));
    s->ndata = ndata;
    if (ndata)
        memcpy(s->data, data, (size_t)ndata);
    __atomic_store_n(&s->state, GEM_ASKED, __ATOMIC_RELEASE);
    int lost = gemsys_ask() < 0;
    while (!lost && __atomic_load_n(&s->state, __ATOMIC_ACQUIRE) != GEM_ANSWERED)
        lost = gemsys_wait() < 0;
    if (lost) {
        /* the server gone -- no answer will ever come, and a program's event loop would spin
         * on calls that fail; it ends, as an X client ends when its display's connection is lost */
        fprintf(stderr, "AES: the GEM server has gone; %s ends\n", gs->slot[me].title[0] ? gs->slot[me].title : "the program");
        exit(1);
    }
    if (out)
        memcpy(out, s->intout, sizeof(s->intout));
    if (back && nback)
        memcpy(back, s->data, (size_t)nback);
    short r = s->intout[0];
    __atomic_store_n(&s->state, GEM_IDLE, __ATOMIC_RELEASE);
    return r;
}

/* The program's name, as appl_find knows it: its file's, eight capitals,
 * blanks after -- from its path (the bare-metal edition: its basepage's image list, gemsys). */
/* the program's directory, '\\' last */
void aes_own_dir(char *buf, size_t n)
{
    const char *path = gemsys_own_path();
    size_t k = 0, last = 0;
    for (; path[k] && k + 1 < n; k++) {
        buf[k] = path[k];
        if (path[k] == '\\' || path[k] == ':' || path[k] == '/')    /* '/' too */
            last = k + 1;
    }
    buf[last] = 0;
}

/* the program's file name without its type, whole: the menu bar's first title (design.md D127) */
static void own_title(char *out, size_t n)
{
    const char *path = gemsys_own_path();
    const char *b = path;
    for (const char *q = path; *q; q++)
        if (*q == '\\' || *q == ':' || *q == '/')
            b = q + 1;
    size_t k = 0;
    for (; b[k] && b[k] != '.' && k + 1 < n; k++)
        out[k] = b[k];
    out[k] = 0;
}

static void own_name(char out[9])
{
    const char *path = gemsys_own_path();
    const char *b = path;
    for (const char *q = path; *q; q++)
        if (*q == '\\' || *q == ':' || *q == '/')
            b = q + 1;
    int k = 0;
    for (; b[k] && b[k] != '.' && k < 8; k++)
        out[k] = (char)toupper((unsigned char)b[k]);
    for (; k < 8; k++)
        out[k] = ' ';
    out[8] = 0;
}

/* ---- the programs (G5a) ------------------------------------------------------ */

static short do_appl_init(void)
{
    if (me >= 0)
        return (short)me;
    if (server_connect())
        return -1;
    int i = slot;                           /* the server gave it at connect */
    me = i;
    own_title(gs->slot[i].title, sizeof(gs->slot[i].title));
    char name[9];
    own_name(name);
    short in[1] = { APP_APPLICATION };
    if (server(10, in, 1, name, 9, NULL, NULL, 0) < 0) {
        me = -1;
        return -1;
    }
    _GemParBlk_global[0] = 0x0410;          /* AES 4.1 */
    _GemParBlk_global[1] = -1;              /* any number of programs */
    _GemParBlk_global[2] = (short)me;
    _GemParBlk_global[16] = 32;             /* planes */
    return (short)me;
}

static short do_appl_exit(void)
{
    if (me < 0)
        return 0;
    server(19, NULL, 0, NULL, 0, NULL, NULL, 0);   /* the slot stays the connection's, idle */
    me = -1;
    if (vdi_handle)
        v_clswk(vdi_handle), vdi_handle = 0;
    return 1;
}

/* ---- events and the cursor (G5b) ---------------------------------------------- */

/* C9b6g: WF_NEWDESK's tree, when a program gives one (the Desktop gives 1,
 * no tree: it draws the desktop itself, G6b).  GEM.PRG cannot draw a
 * program's tree, so it asks the desktop's owner to (WM_REDRAW, handle 0);
 * for a program made for GEM, whose AES drew its desk (BIG2's), the tree
 * is drawn here, in the desktop's rectangles, and the message given too. */
static OBJECT *desk_tree;

static void desk_redraw(const char *msg)
{
    short m[8], a[2] = { 0, WF_FIRSTXYWH }, r[16];
    memcpy(m, msg, sizeof(m));
    if (!desk_tree || m[0] != WM_REDRAW || m[3] != 0)
        return;
    for (int k = 0; k < 256; k++, a[1] = WF_NEXTXYWH) {
        memset(r, 0, sizeof(r));
        server(104, a, 2, NULL, 0, r, NULL, 0);
        if (r[3] <= 0 || r[4] <= 0)
            break;
        short x = r[1] > m[4] ? r[1] : m[4], y = r[2] > m[5] ? r[2] : m[5];
        short x2 = r[1] + r[3] < m[4] + m[6] ? r[1] + r[3] : m[4] + m[6];
        short y2 = r[2] + r[4] < m[5] + m[7] ? r[2] + r[4] : m[5] + m[7];
        if (x2 > x && y2 > y)
            aes_objc_draw(desk_tree, 0, MAX_DEPTH, x, y, (short)(x2 - x), (short)(y2 - y));
    }
}

/* evnt_multi's: the server holds it until what it waits for comes; intout
 * as GEM's (which, x, y, buttons, shift keys, key, clicks), a message's 16
 * bytes into buf. */
/* a key's byte (D33; the user, 2026-11-22): the server's word carries the layout's Atari byte and the key's
 * Unicode; a program gets the byte in its own 8-bit set -- GemX's PC code page (CODEPAGE), or the one it
 * asked for (ot_key_set: GEM68's Atari set) -- 0 if that set has none of it */
static const uint16_t *key_high;
static short key_out;                       /* the last key word handed out, its byte remade */

void ot_key_set(const uint16_t *high)
{
    key_high = high;
}

static const uint16_t *key_set(void)
{
    if (!key_high)
        key_high = codepage_now();
    return key_high;
}

static short key_byte(short key)
{
    unsigned u = gs && me > 0 && gs->slot[me].ukey_word == key ? gs->slot[me].ukey : 0;
    if (u >= 0x80)
        key = (short)(((unsigned short)key & 0xFF00) | (unsigned)codepage_byte(key_set(), u));
    key_out = key;
    return key;
}

static short multi(const short *in16, short *out7, void *buf)
{
    short out[16] = { 0 };
    char msg[16];
    if ((in16[0] & MU_M1) && getenv("AESTRACE"))   /* (asked: so that a move sent after it is one it sees) */
        printf("AES: evnt_multi asked: MU_M1 %s %d %d %d %d\n", in16[4] ? "out of" : "into", in16[5], in16[6],
               in16[7], in16[8]);
    server(25, in16, 16, NULL, 0, out, msg, 16);
    if (out[0] & MU_KEYBD)
        out[5] = key_byte(out[5]);          /* its byte in this program's 8-bit set (D33) */
    memcpy(out7, out, 7 * sizeof(short));
    if ((out[0] & (MU_KEYBD | MU_BUTTON | MU_M1 | MU_M2)) && getenv("AESTRACE")) {
        if (out[0] & MU_KEYBD)
            printf("AES: evnt_multi MU_KEYBD: key %04X\n", (unsigned)(uint16_t)out[5]);
        if (out[0] & MU_BUTTON)
            printf("AES: evnt_multi MU_BUTTON: clicks %d, at %d %d, buttons %d\n", out[6], out[1], out[2], out[3]);
        if (out[0] & (MU_M1 | MU_M2))
            printf("AES: evnt_multi MU_M%d: at %d %d, buttons %d\n", out[0] & MU_M1 ? 1 : 2, out[1], out[2], out[3]);
    }
    if (out[0] & MU_MESAG)
        aes_xlate_in((int16_t *)(void *)msg);   /* an echo of a pointer of ours, ours again (D17) */
    if (out[0] & MU_MESAG)
        desk_redraw(msg);                   /* C9b6g: a program's own desk */
    if ((out[0] & MU_MESAG) && buf)
        memcpy(buf, msg, 16);
    short m0, m3;
    memcpy(&m0, msg, 2);
    memcpy(&m3, msg + 6, 2);
    if ((out[0] & MU_MESAG) && m0 == MN_SELECTED)
        aes_menu_selected(m3);              /* the title selected in its tree too (G5f) */
    if ((out[0] & MU_MESAG) && m0 == AP_THEME) {
        look_reload();                      /* the theme's colours again, before the redraws after it */
        look_pens(aes_screen_handle());
    }
    if ((out[0] & MU_MESAG) && m0 == AP_LANG) {
        char loc[9], lang[24];              /* the program's language the new one: its gettext's, the AES's (D105) */
        memcpy(loc, msg + 8, 8);
        loc[8] = 0;
        if (loc[0]) {
            snprintf(lang, sizeof(lang), "%s.UTF-8", loc);
            setenv("LANG", lang, 1);
            setlocale(LC_MESSAGES, lang);   /* GemX: musl's gettext follows the locale, not LANG itself */
        }
    }
    return out[0];
}

/* The AES's mouse forms (D98): the TOS cursor theme's (the "Atari TOS 4 GEM Theme", pling.com project 1679327)
 * -- the ST's arrow, I-beam, busy bee, pointing and flat hands and three crosses -- each cut out of its 32x32
 * image at its own size (16x16; the outlined cross's 17x17 less its last row and column), black the data, black or
 * white the mask, the theme's hot spots, made once from the theme (design.md D98). */
static const uint16_t forms[8][2][16] = {
    /* ARROW: the TOS theme's left_ptr (11x16) */
    { { 0xC000, 0xE000, 0xF000, 0xF800, 0xFC00, 0xFE00, 0xFF00, 0xFF80,
        0xFFC0, 0xFFE0, 0xFE00, 0xEF00, 0xCF00, 0x8780, 0x0780, 0x0380 },
      { 0x0000, 0x4000, 0x6000, 0x7000, 0x7800, 0x7C00, 0x7E00, 0x7F00,
        0x7F80, 0x7C00, 0x6C00, 0x4600, 0x0600, 0x0300, 0x0300, 0x0000 } },
    /* TEXT_CRSR: the TOS theme's xterm (7x15) */
    { { 0xEE00, 0xFE00, 0x3800, 0x3800, 0x3800, 0x3800, 0x3800, 0x3800,
        0x3800, 0x3800, 0x3800, 0x3800, 0x3800, 0xFE00, 0xEE00, 0x0000 },
      { 0xC600, 0x2800, 0x1000, 0x1000, 0x1000, 0x1000, 0x1000, 0x1000,
        0x1000, 0x1000, 0x1000, 0x1000, 0x1000, 0x2800, 0xC600, 0x0000 } },
    /* BUSY_BEE: the TOS theme's watch (16x16) */
    { { 0x1C7E, 0x1CFF, 0x1CFF, 0xEFFF, 0xFFFF, 0xFFFF, 0x3FFE, 0x3FFC,
        0x7FFE, 0xFFFE, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFEFF, 0x7C3E },
      { 0x0800, 0x083C, 0x0062, 0x06C2, 0xC684, 0x198A, 0x1B54, 0x06E0,
        0x1D58, 0x33FC, 0x6160, 0x42DE, 0x44D8, 0x4A56, 0x3414, 0x0000 } },
    /* POINT_HAND: the TOS theme's hand2 (16x16) */
    { { 0x3000, 0x7C00, 0x7E00, 0x1F80, 0x0FC0, 0x3FF8, 0x3FFC, 0x7FFC,
        0xFFFE, 0xFFFE, 0x7FFF, 0x3FFF, 0x1FFF, 0x0FFF, 0x03F8, 0x00E0 },
      { 0x3000, 0x4C00, 0x6200, 0x1980, 0x0C40, 0x32F8, 0x2904, 0x6624,
        0x93C2, 0xCF42, 0x7C43, 0x2021, 0x1001, 0x0C41, 0x0380, 0x00C0 } },
    /* FLAT_HAND: the TOS theme's fleur (16x16) */
    { { 0x0300, 0x1FB0, 0x3FF8, 0x3FFC, 0x7FFE, 0xFFFE, 0xFFFE, 0x7FFF,
        0x7FFF, 0xFFFF, 0xFFFF, 0x7FFF, 0x3FFE, 0x0FFC, 0x01FC, 0x0038 },
      { 0x0300, 0x1CB0, 0x2448, 0x2224, 0x7112, 0x9882, 0x8402, 0x4201,
        0x7001, 0x9801, 0x8401, 0x4000, 0x3000, 0x0E00, 0x01C0, 0x0030 } },
    /* THIN_CROSS: the TOS theme's tcross (13x13) */
    { { 0x0700, 0x0700, 0x0700, 0x0700, 0x0700, 0xFFF8, 0xFFF8, 0xFFF8,
        0x0700, 0x0700, 0x0700, 0x0700, 0x0700, 0x0000, 0x0000, 0x0000 },
      { 0x0000, 0x0200, 0x0200, 0x0200, 0x0200, 0x0200, 0x7FF0, 0x0200,
        0x0200, 0x0200, 0x0200, 0x0200, 0x0000, 0x0000, 0x0000, 0x0000 } },
    /* THICK_CROSS: the TOS theme's cross (16x16) */
    { { 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0xFFFF, 0xFFFF,
        0xFFFF, 0xFFFF, 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0x03C0, 0x03C0 },
      { 0x0000, 0x0180, 0x0180, 0x0180, 0x0180, 0x0180, 0x0180, 0x7FFE,
        0x7FFE, 0x0180, 0x0180, 0x0180, 0x0180, 0x0180, 0x0180, 0x0000 } },
    /* OUTLN_CROSS: the TOS theme's crosshair (17x17) */
    { { 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0xFE3F,
        0xFE3F, 0xFE3F, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0, 0x01C0 },
      { 0x0000, 0x0080, 0x0080, 0x0080, 0x0080, 0x0080, 0x0000, 0x0000,
        0x7C1F, 0x0000, 0x0000, 0x0080, 0x0080, 0x0080, 0x0080, 0x0080 } },
};
static const short hot[8][2] = { { 0, 1 }, { 4, 8 }, { 8, 8 }, { 2, 1 }, { 8, 7 }, { 6, 6 }, { 8, 8 }, { 8, 8 } };

static MFORM now_form, prev_form, saved_form;
static int now_set;                         /* a form given: graf_mouse called once */

static int screen_w = 640, screen_h = 480;

static short screen_handle(void)
{
    if (!vdi_handle) {
        short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 2 }, wo[57];
        short h = 0;
        v_opnwk(wi, &h, wo);                /* the screen's: VDI.SLB's own in this program */
        vdi_handle = h;
        screen_w = wo[0] + 1;
        screen_h = wo[1] + 1;
        look_pens(h);                       /* the theme's colours on its pens (G6c) */
    }
    return vdi_handle;
}

short ot_theme_changed(void)
{
    if (server_connect())
        return 0;
    return server(140, NULL, 0, NULL, 0, NULL, NULL, 0);
}

/* GemX's (D130): this program's menu bar title, in place of its file's name -- an old program's, with the machine
 * it is run for, no extension: "COMMAND (x86)" */
short ot_menu_title(const char *title)
{
    if (server_connect() || !title)
        return 0;
    int n = (int)strnlen(title, 39);
    return server(142, NULL, 0, title, n, NULL, NULL, 0);
}

/* GemX's (D130): the menu bar of a program that has none of its own -- an old program's console window: its name
 * first (GEM's Desk menu: its About, a line, then the desk accessories), then File with Exit.  Items OT_MENU_ABOUT and
 * OT_MENU_EXIT come as MN_SELECTED's.  The words are the caller's, translated. */
enum { SM_ROOT, SM_BAR, SM_ACTIVE, SM_TNAME, SM_TFILE, SM_SCREEN, SM_BNAME, SM_ABOUT, SM_LINE, SM_BFILE, SM_EXIT, SM_N };
static OBJECT simple_menu[SM_N];
static char sm_name[] = " Desk ", sm_file[40], sm_about[64], sm_line[] = "---------------------", sm_exit[48];

static void sm_obj(int i, int next, int head, int tail, int type, int flags, int state, long spec, int x, int y, int w, int h)
{
    simple_menu[i] = (OBJECT){ (short)next, (short)head, (short)tail, (unsigned short)type, (unsigned short)flags,
                               (unsigned short)state, { .index = spec }, (short)x, (short)y, (short)w, (short)h };
}

/* a title let go after its item was handled (menu_tnormal on the simple bar) */
short ot_menu_simple_done(short title)
{
    return menu_tnormal(simple_menu, title, 1);
}

short ot_menu_simple(const char *about, const char *file, const char *exit_word)
{
    const int IW = 176, IH = 16, BAR = 19;
    snprintf(sm_file, sizeof(sm_file), " %s ", file);
    snprintf(sm_about, sizeof(sm_about), "  %s", about);
    snprintf(sm_exit, sizeof(sm_exit), "  %s   Ctrl+Q", exit_word);
    short w = (short)screen_w, h = (short)screen_h;
    sm_obj(SM_ROOT, -1, SM_BAR, SM_SCREEN, G_IBOX, 0, 0, 0, 0, 0, w, h);
    sm_obj(SM_BAR, SM_SCREEN, SM_ACTIVE, SM_ACTIVE, G_BOX, 0, 0, 0x1100L, 0, 0, w, BAR);
    sm_obj(SM_ACTIVE, SM_BAR, SM_TNAME, SM_TFILE, G_IBOX, 0, 0, 0, 0, 0, w, BAR);
    sm_obj(SM_TNAME, SM_TFILE, -1, -1, G_TITLE, 0, 0, (long)sm_name, 8, 1, 48, 17);
    sm_obj(SM_TFILE, SM_ACTIVE, -1, -1, G_TITLE, 0, 0, (long)sm_file, 56, 1, 48, 17);
    sm_obj(SM_SCREEN, SM_ROOT, SM_BNAME, SM_BFILE, G_IBOX, 0, 0, 0, 0, BAR, w, (short)(h - BAR));
    sm_obj(SM_BNAME, SM_BFILE, SM_ABOUT, SM_LINE, G_BOX, 0, 0, 0xFF1100L, 8, 0, IW, 2 * IH);
    sm_obj(SM_ABOUT, SM_LINE, -1, -1, G_STRING, 0, 0, (long)sm_about, 0, 0, IW, IH);
    sm_obj(SM_LINE, SM_BNAME, -1, -1, G_STRING, 0, OS_DISABLED, (long)sm_line, 0, IH, IW, IH);
    sm_obj(SM_BFILE, SM_SCREEN, SM_EXIT, SM_EXIT, G_BOX, 0, 0, 0xFF1100L, 56, 0, IW, IH);
    sm_obj(SM_EXIT, SM_BFILE, -1, -1, G_STRING, OF_LASTOB, 0, (long)sm_exit, 0, 0, IW, IH);
    return menu_bar(simple_menu, 1);          /* MENU_INSTALL */
}

/* N7j: the last key's character as the server made it (D19's one keyboard path) */
long ot_key_unicode(void)
{
    if (!gs || me <= 0)
        return 0;
    return (long)gs->slot[me].ukey;
}

/* X15: the last key's PC key (the server's, from evdev); asking says the PC's own keys are wanted too */
/* X15b: a full-screen program's (SDL's GEM driver's): its screen shown as it draws, the update held all along */
short ot_screen_own(short on)
{
    if (!gs || me <= 0)
        return 0;
    __atomic_store_n(&gs->slot[me].screen_own, on ? 1 : 0, __ATOMIC_RELEASE);
    return 1;
}

long ot_key_pc(void)
{
    if (!gs || me <= 0)
        return 0;
    gs->slot[me].pc_wanted = 1;
    return (long)gs->slot[me].pckey;
}

long ot_key_char(short key)
{
    int c = key & 0xFF;
    if (gs && me > 0 && gs->slot[me].ukey && (gs->slot[me].ukey_word == key || key == key_out))
        return (long)gs->slot[me].ukey;
    if (c < 0x80)
        return c;
    const uint16_t *set = key_set();
    return set[c - 0x80] ? set[c - 0x80] : c;
}

/* N9e: a VNC viewer's input, to GEM.PRG (VNCSRV.PRG's alone, which GEM.PRG checks) */
short ot_remote(short kind, short a, short b, short c, long uc)
{
    if (server_connect())
        return 0;
    short in[6] = { kind, a, b, c, (short)((unsigned long)uc >> 16), (short)(uc & 0xFFFF) };
    return server(143, in, 6, NULL, 0, NULL, NULL, 0);
}

/* the language chosen again (D105): GEM.PRG's LANG (SWM_ENVIRON's) told to every program, AP_LANG */
short ot_lang_changed(void)
{
    if (server_connect())
        return 0;
    return server(141, NULL, 0, NULL, 0, NULL, NULL, 0);
}

/* the theme GEM.PRG chose (G6c, D73): the same file, the same accent */
const char *look_source(char *accent, unsigned n)
{
    if (server_connect())
        return NULL;
    snprintf(accent, n, "%s", gs->theme_accent);
    return gs->theme;
}

short aes_screen_handle(void)
{
    return screen_handle();
}

int aes_screen_width(void)
{
    screen_handle();
    return screen_w;
}

int aes_screen_height(void)
{
    screen_handle();
    return screen_h;
}

/* global[]'s ap_ptree: rsrc_load's trees, four words, low first */
void aes_set_ptree(OBJECT **trees)
{
    uint64_t v = (uint64_t)(uintptr_t)trees;
    for (int k = 0; k < 4; k++)
        _GemParBlk_global[7 + k] = (short)(v >> (16 * k));
}

/* graf_mouse: a form, or the cursor hidden, shown, saved, given back --
 * through VDI.SLB, which under GEM.PRG asks the server (G5b). */
static short do_graf_mouse(short what, const MFORM *user)
{
    short h = screen_handle();
    MFORM f;
    if (what >= 0 && what <= 7) {
        memset(&f, 0, sizeof(f));
        f.mf_xhot = hot[what][0];
        f.mf_yhot = hot[what][1];
        f.mf_nplanes = 1;
        f.mf_fg = 0;                        /* the mask white, the data black */
        f.mf_bg = 1;
        memcpy(f.mf_mask, forms[what][0], sizeof(f.mf_mask));
        memcpy(f.mf_data, forms[what][1], sizeof(f.mf_data));
    } else if (what == 255 && user) {       /* USER_DEF */
        f = *user;
    } else if (what == 256) {               /* M_OFF */
        v_hide_c(h);
        return 1;
    } else if (what == 257) {               /* M_ON */
        v_show_c(h, 1);
        return 1;
    } else if (what == 258) {               /* M_SAVE */
        saved_form = now_form;
        return 1;
    } else if (what == 259) {               /* M_RESTORE */
        f = saved_form;
    } else if (what == 260) {               /* M_PREVIOUS */
        f = prev_form;
    } else {
        return 0;
    }
    prev_form = now_form;
    now_form = f;
    now_set = 1;
    vsc_form(h, &f);
    return 1;
}

/* form_alert's mouse, as TOS's ct_mouse: the arrow while the alert is up,
 * the program's own form back after (WORKS's busy bee over its "modified?");
 * shown even if the program hid it -- its own hides undone for the alert,
 * done again after (Publisher's M_OFF at its start: its "PUBLISH.WID not
 * found" had no mouse to answer it with, 2026-12-07) */
void aes_alert_mouse(int up)
{
    static MFORM keep, keep_prev;
    static int had, hides;
    short h = screen_handle();
    if (up) {
        had = now_set;
        keep = now_form;
        keep_prev = prev_form;
        do_graf_mouse(0, NULL);
        hides = 0;
        if (gs && slot > 0 && slot < GEM_SLOTS)
            for (int n = __atomic_load_n(&gs->slot[slot].cur_hide, __ATOMIC_ACQUIRE); n > 0 && hides < 64; n--)
                v_show_c(h, 1), hides++;
    } else {
        if (had) {
            now_form = keep;
            prev_form = keep_prev;
            vsc_form(h, &keep);
        }
        for (; hides > 0; hides--)
            v_hide_c(h);
    }
}

/* appl_getinfo's answers, by type: 1 and four words, or 0. */
static void getinfo(short type, short *io)
{
    io[1] = io[2] = io[3] = io[4] = 0;
    io[0] = 1;
    if (type == 0 || type == 1) {           /* the AES's fonts: the system font, Unifont, in its 8x16 cell (D97) */
        /* the height as vst_height takes it -- the character's, not the
         * cell's -- so a program that sets its text by this gets the AES's
         * own 8x16 (D86: FlyDials, CF-Lib) */
        short h = screen_handle(), cw, ch, bw, bh, want = 13;
        vst_font(h, 1);
        for (short k = 1; k <= 24; k++) {          /* the first that gives the 8x16 cell */
            vst_height(h, k, &cw, &ch, &bw, &bh);
            if (bw == 8 && bh == 16) {
                want = k;
                break;
            }
        }
        io[1] = want, io[2] = 1, io[3] = 0;
    }
    else if (type == 2)                     /* resolution, colours; no colour icons (G_CICON draws its mono
                                             * icon), no colour-icon RSC files (D119) */
        io[1] = 0, io[2] = 256, io[3] = 0, io[4] = 0;
    else if (type == 3)                     /* the language: English */
        io[1] = 0;
    else if (type == 4)                     /* pre-emptive, appl_find's forms, appl_search, rsrc_rcfix */
        io[1] = 1, io[2] = 1, io[3] = 1, io[4] = 1;
    else if (type == 7)                     /* MagiC's: wdlg_*, lbox_*, fnts_*, fslx_*, pdlg_* (D117; CF-Lib asks) */
        io[1] = 0x1F;
    else if (type == 13)                    /* 3D objects, objc_sysvar; MagiC's object styles by WHITEBAK (CF-Lib, WinDom and
                                             * FlyDials then leave them to the AES: drawn in the theme, objc.c) */
        io[1] = 1, io[2] = 1, io[3] = 0, io[4] = 0x04;
    else
        io[0] = 0;
}

/* ---- aes() ---------------------------------------------------------------------- */

long aes(AESPB *pb)
{
    short *c = pb->control, *in = pb->intin, *io = pb->intout;
    void **ai = pb->addrin;
    short op = c[0];
    if (pb->global && pb->global != _GemParBlk_global)
        memcpy(pb->global, _GemParBlk_global, 15 * sizeof(short));
    c[2] = 1;
    c[4] = 0;
    io[0] = 0;
    if (op != 10 && op != 13 && op != 17 && op != 77 && op != 130 && me < 0) {
        io[0] = 0;                          /* not registered: nothing */
        return 0;
    }
    switch (op) {
    case 10:                                /* appl_init */
        io[0] = do_appl_init();
        break;
    case 19:                                /* appl_exit */
        if (getenv("GEMTRACE")) {           /* C9b6c */
            char n[9];
            own_name(n);
            printf("AES: %.8s ended\n", n);
            fflush(stdout);
        }
        io[0] = do_appl_exit();
        break;
    case 11: {                              /* appl_read(ap_id, length; buffer) */
        int n = in[1] < 0 ? 0 : in[1] > GEM_QUEUE ? GEM_QUEUE : in[1];
        short a[2] = { in[0], (short)n };
        io[0] = server(11, a, 2, NULL, 0, NULL, ai[0], n);
        if (io[0] > 0 && n >= 16)               /* an echo of a pointer of ours, ours again (D17) */
            aes_xlate_in((int16_t *)ai[0]);
        break;
    }
    case 12: {                              /* appl_write(ap_id, length; buffer) */
        int n = in[1] < 0 ? 0 : in[1] > GEM_QUEUE ? GEM_QUEUE : in[1];
        short a[2] = { in[0], (short)n };
        if (n >= 16 && n <= 256) {              /* a message's pointers made good everywhere (D17) */
            int16_t m[128];
            memcpy(m, ai[0], (size_t)n);
            aes_xlate_out(m);
            io[0] = server(12, a, 2, m, n, NULL, NULL, 0);
            break;
        }
        io[0] = server(12, a, 2, ai[0], n, NULL, NULL, 0);
        break;
    }
    case 13: {                              /* appl_find(name) */
        if (me < 0 && do_appl_init() < 0) {
            io[0] = -1;
            break;
        }
        const char *name = ai[0];
        if (!name) {                        /* MagiC: the program's own */
            io[0] = (short)me;
            break;
        }
        char n[9];
        int k = 0;
        for (; name[k] && k < 8; k++)
            n[k] = (char)toupper((unsigned char)name[k]);
        for (; k < 8; k++)
            n[k] = ' ';
        n[8] = 0;
        io[0] = server(13, NULL, 0, n, 9, NULL, NULL, 0);
        break;
    }
    case 17:                                /* appl_yield */
        Syield();
        io[0] = 1;
        break;
    case 18: {                              /* appl_search(mode; name) -> type, ap_id */
        if (c[3] == 0) {                    /* GEM/4's appl_xbvget/xbvset: no name (aesx.c) */
            aesx(pb);
            break;
        }
        char back[12] = { 0 };
        short out[16];
        short a[1] = { in[0] };
        io[0] = server(18, a, 1, NULL, 0, out, back, 9);
        if (io[0] && ai[0])
            memcpy(ai[0], back, 9);
        io[1] = out[1];
        io[2] = out[2];
        c[2] = 3;
        break;
    }
    case 14: {                              /* appl_tplay(buffer; num, scale) */
        int n = in[0] < 0 ? 0 : in[0] > GEM_DATA / 16 ? GEM_DATA / 16 : in[0];
        short p[2] = { (short)n, in[1] };
        io[0] = server(14, p, 2, ai[0], n * 16, NULL, NULL, 0);
        break;
    }
    case 15: {                              /* appl_trecord(buffer; num): the server's records */
        int n = in[0] < 1 ? 1 : in[0] > GEM_DATA / 16 ? GEM_DATA / 16 : in[0];
        short p[1] = { (short)n };
        io[0] = server(15, p, 1, NULL, 0, NULL, ai[0], n * 16);
        break;
    }
    case 20: {                              /* evnt_keybd */
        short m[16] = { MU_KEYBD }, e[7];
        multi(m, e, NULL);
        io[0] = e[5];
        break;
    }
    case 21: {                              /* evnt_button(clicks, mask, state) */
        short m[16] = { MU_BUTTON, in[0], in[1], in[2] }, e[7];
        multi(m, e, NULL);
        io[0] = e[6];
        memcpy(io + 1, e + 1, 4 * sizeof(short));
        c[2] = 5;
        break;
    }
    case 22: {                              /* evnt_mouse(flag, x, y, w, h) */
        short m[16] = { MU_M1, 0, 0, 0, in[0], in[1], in[2], in[3], in[4] }, e[7];
        multi(m, e, NULL);
        io[0] = 1;
        memcpy(io + 1, e + 1, 4 * sizeof(short));
        c[2] = 5;
        break;
    }
    case 23: {                              /* evnt_mesag(; buffer) */
        short m[16] = { MU_MESAG }, e[7];
        multi(m, e, ai[0]);
        io[0] = 1;
        break;
    }
    case 24: {                              /* evnt_timer(low, high) */
        short m[16] = { MU_TIMER }, e[7];
        m[14] = in[0];
        m[15] = in[1];
        multi(m, e, NULL);
        io[0] = 1;
        break;
    }
    case 25:                                /* evnt_multi(16 words; buffer) */
        multi(in, io, ai[0]);
        c[2] = 7;
        break;
    case 26:                                /* evnt_dclick(speed, set): GEM.PRG's, shared */
        if (in[1])
            gs->dclick = in[0] < 0 ? 0 : in[0] > 4 ? 4 : in[0];
        io[0] = gs->dclick;
        break;
    case 78:                                /* graf_mouse(form; MFORM) */
        io[0] = do_graf_mouse(in[0], ai[0]);
        break;
    case 79:                                /* graf_mkstate: as GEM.PRG last saw them */
        io[0] = 1;
        io[1] = gs->mx;
        io[2] = gs->my;
        io[3] = gs->mbutton;
        io[4] = gs->kstate;
        c[2] = 5;
        break;
    case 40:                                /* objc_add(tree; parent, child) */
        io[0] = aes_objc_add(ai[0], in[0], in[1]);
        break;
    case 41:                                /* objc_delete(tree; obj) */
        io[0] = aes_objc_delete(ai[0], in[0]);
        break;
    case 42:                                /* objc_draw(tree; start, depth, clip) */
        io[0] = aes_objc_draw(ai[0], in[0], in[1], in[2], in[3], in[4], in[5]);
        break;
    case 43:                                /* objc_find(tree; start, depth, x, y) */
        io[0] = aes_objc_find(ai[0], in[0], in[1], in[2], in[3]);
        break;
    case 44:                                /* objc_offset(tree; obj) -> x, y */
        io[0] = aes_objc_offset(ai[0], in[0], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 45:                                /* objc_order(tree; obj, newpos) */
        io[0] = aes_objc_order(ai[0], in[0], in[1]);
        break;
    case 46: {                              /* objc_edit(tree; obj, key, idx, kind) -> idx */
        short idx = in[2];
        io[0] = aes_objc_edit(ai[0], in[0], in[1], &idx, in[3]);
        io[1] = idx;
        c[2] = 2;
        break;
    }
    case 47:                                /* objc_change(tree; obj, 0, clip, state, redraw) */
        io[0] = aes_objc_change(ai[0], in[0], in[2], in[3], in[4], in[5], in[6], in[7]);
        break;
    case 48:                                /* objc_sysvar(mode, which, in1, in2) -> out1, out2 */
        io[0] = aes_objc_sysvar(in[0], in[1], in[2], in[3], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 50:                                /* form_do(tree; start) */
        io[0] = aes_form_do(ai[0], in[0]);
        break;
    case 51:                                /* form_dial(flag, little, big) */
        io[0] = aes_form_dial(in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7], in[8]);
        break;
    case 52:                                /* form_alert(default; text) */
        io[0] = aes_form_alert(in[0], ai[0]);
        break;
    case 53:                                /* form_error(code) */
        io[0] = aes_form_error(in[0]);
        break;
    case 54:                                /* form_center(tree) -> x, y, w, h */
        io[0] = aes_form_center(ai[0], &io[1], &io[2], &io[3], &io[4]);
        c[2] = 5;
        break;
    case 55:                                /* form_keybd(tree; obj, next, key) -> next, key */
        io[0] = aes_form_keybd(ai[0], in[0], in[1], in[2], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 56:                                /* form_button(tree; obj, clicks) -> next */
        io[0] = aes_form_button(ai[0], in[0], in[1], &io[1]);
        c[2] = 2;
        break;
    case 135:                               /* form_popup(tree; x, y) (MagiC) */
        if (c[1] > 2) {                     /* xfrm_popup (aesx.c) */
            aesx(pb);
            break;
        }
        io[0] = aes_form_popup(ai[0], in[0], in[1]);
        break;
    case 136:                               /* form_xerr(code (long); file) (MagiC) */
        io[0] = aes_form_xerr((short)(in[0] | in[1] << 16), ai[0]);
        break;
    case 100:                               /* wind_create(kind, x, y, w, h) */
    case 101:                               /* wind_open(handle, x, y, w, h) */
        io[0] = server(op, in, 5, NULL, 0, NULL, NULL, 0);
        if (op == 101 && io[0] > 0 && getenv("GEMTRACE")) {     /* C9b6c: wind_open's alone */
            char n[9];
            own_name(n);
            printf("AES: %.8s window %d at %d,%d %dx%d\n", n, in[0], in[1], in[2], in[3], in[4]);
            fflush(stdout);
        }
        break;
    case 102:                               /* wind_close(handle) */
    case 103:                               /* wind_delete(handle) */
        io[0] = server(op, in, 1, NULL, 0, NULL, NULL, 0);
        break;
    case 104: {                             /* wind_get(handle, field) -> 4 words */
        short out[16];
        io[0] = server(104, in, 2, NULL, 0, out, NULL, 0);
        memcpy(io + 1, out + 1, 4 * sizeof(short));
        c[2] = 5;
        break;
    }
    case 105: {                             /* wind_set(handle, field, 4 words): WF_NAME's, WF_INFO's a pointer */
        const char *str = NULL;
        int n = 0;
        if (in[1] == WF_NAME || in[1] == WF_INFO) {
            uint64_t p = 0;
            for (int k = 0; k < 4; k++)
                p |= (uint64_t)(uint16_t)in[2 + k] << (16 * k);
            str = (const char *)(uintptr_t)p;
            n = str ? (int)strnlen(str, 127) : 0;
        }
        if (in[0] == 0 && in[1] == WF_NEWDESK) {  /* C9b6g: a tree (an address), or the Desktop's 1, or none */
            uint64_t p = 0;
            for (int k = 0; k < 4; k++)
                p |= (uint64_t)(uint16_t)in[2 + k] << (16 * k);
            desk_tree = p > 0xFFFF ? (OBJECT *)(uintptr_t)p : NULL;
        }
        io[0] = server(105, in, 6, str, n, NULL, NULL, 0);
        break;
    }
    case 106:                               /* wind_find(x, y) */
        io[0] = server(106, in, 2, NULL, 0, NULL, NULL, 0);
        break;
    case 107:                               /* wind_update(mode) */
        io[0] = server(107, in, 1, NULL, 0, NULL, NULL, 0);
        break;
    case 108: {                             /* wind_calc(type, kind, x, y, w, h): the program's own sums */
        struct wrect r = wf_calc(in[0], in[1], (struct wrect){ in[2], in[3], in[4], in[5] });
        io[0] = 1, io[1] = r.x, io[2] = r.y, io[3] = r.w, io[4] = r.h;
        c[2] = 5;
        break;
    }
    case 109:                               /* wind_new */
        io[0] = server(109, in, 0, NULL, 0, NULL, NULL, 0);
        break;
    case 60: {                              /* objc_wdraw(tree, clip; start, depth, whandle) (MagiC) */
        GRECT *cl = ai[1];
        aes_objc_window(in[2]);
        io[0] = aes_objc_draw(ai[0], in[0], in[1], cl ? cl->g_x : 0, cl ? cl->g_y : 0,
                              cl ? cl->g_w : (short)aes_screen_width(), cl ? cl->g_h : (short)aes_screen_height());
        aes_objc_window(0);
        break;
    }
    case 61: {                              /* objc_wchange(tree, clip; obj, newstate, whandle) (MagiC) */
        GRECT *cl = ai[1];
        aes_objc_window(in[2]);
        io[0] = aes_objc_change(ai[0], in[0], cl ? cl->g_x : 0, cl ? cl->g_y : 0,
                                cl ? cl->g_w : (short)aes_screen_width(), cl ? cl->g_h : (short)aes_screen_height(),
                                in[1], 1);
        aes_objc_window(0);
        break;
    }
    case 63:                                /* form_wbutton(tree; obj, clicks, whandle) -> next (MagiC) */
        aes_objc_window(in[2]);
        io[0] = aes_form_button(ai[0], in[0], in[1], &io[1]);
        aes_objc_window(0);
        c[2] = 2;
        break;
    case 64:                                /* form_wkeybd(tree; obj, next, key, whandle) -> next, key (MagiC) */
        aes_objc_window(in[3]);
        io[0] = aes_form_keybd(ai[0], in[0], in[1], in[2], &io[1], &io[2]);
        aes_objc_window(0);
        c[2] = 3;
        break;
    case 65: {                              /* objc_wedit(tree; obj, key, idx, kind, whandle) -> idx (MagiC) */
        short idx = in[2];
        aes_objc_window(in[4]);
        io[0] = aes_objc_edit(ai[0], in[0], in[1], &idx, in[3]);
        aes_objc_window(0);
        io[1] = idx;
        c[2] = 2;
        break;
    }
    case 30:                                /* menu_bar(tree; show) */
        io[0] = aes_menu_bar(ai[0], in[0]);
        if (in[0] == 1 && io[0] > 0 && getenv("GEMTRACE")) {   /* C9b6c */
            char n[9];
            own_name(n);
            printf("AES: %.8s menu bar shown\n", n);
            fflush(stdout);
        }
        break;
    case 31:                                /* menu_icheck(tree; item, check) */
        io[0] = aes_menu_icheck(ai[0], in[0], in[1]);
        break;
    case 32:                                /* menu_ienable(tree; item, enable) */
        io[0] = aes_menu_ienable(ai[0], in[0], in[1]);
        break;
    case 33:                                /* menu_tnormal(tree; title, normal) */
        io[0] = aes_menu_tnormal(ai[0], in[0], in[1]);
        break;
    case 34:                                /* menu_text(tree, text; item) */
        io[0] = aes_menu_text(ai[0], in[0], ai[1]);
        break;
    case 35:                                /* menu_register(name; ap_id) */
        io[0] = aes_menu_register(in[0], ai[0]);
        break;
    case 16:                                /* appl_bvset(disks, hard disks) (PC GEM) */
        io[0] = aes_appl_bvset(in[0], in[1]);
        break;
    case 49:                                /* objc_xfind(tree; start, depth, x, y) (MagiC) */
        io[0] = aes_objc_xfind(ai[0], in[0], in[1], in[2], in[3]);
        break;
    case 80:                                /* scrp_read(dir) */
        io[0] = aes_scrp_read(ai[0]);
        break;
    case 81:                                /* scrp_write(dir) */
        io[0] = aes_scrp_write(ai[0]);
        break;
    case 82:                                /* scrp_clear (PC GEM) */
        io[0] = aes_scrp_clear();
        break;
    case 90:                                /* fsel_input(path, file) -> button */
        io[0] = aes_fsel_input(ai[0], ai[1], &io[1]);
        c[2] = 2;
        break;
    case 91:                                /* fsel_exinput(path, file, label) -> button */
        io[0] = aes_fsel_exinput(ai[0], ai[1], &io[1], ai[2]);
        c[2] = 2;
        break;
    case 120:                               /* shel_read(cmd, tail) */
        io[0] = aes_shel_read(ai[0], ai[1]);
        break;
    case 121:                               /* shel_write(doex, isgr, iscr; cmd, tail) */
        io[0] = aes_shel_write(in[0], in[1], in[2], ai[0], ai[1]);
        break;
    case 122:                               /* shel_get(len; buf) */
        io[0] = aes_shel_get(ai[0], in[0]);
        break;
    case 123:                               /* shel_put(len; buf) */
        io[0] = aes_shel_put(ai[0], in[0]);
        break;
    case 124:                               /* shel_find(buf) */
        io[0] = aes_shel_find(ai[0]);
        break;
    case 125:                               /* shel_envrn(value, name) */
        io[0] = aes_shel_envrn(ai[0], ai[1]);
        break;
    case 126:                               /* shel_rdef(cmd, dir) (PC GEM) */
        io[0] = aes_shel_rdef(ai[0], ai[1]);
        break;
    case 127:                               /* shel_wdef(cmd, dir) (PC GEM) */
        io[0] = aes_shel_wdef(ai[0], ai[1]);
        break;
    case 129:                               /* appl_control(ap_id, what; out) (MagiC) */
        io[0] = aes_appl_control(in[0], in[1], ai[0]);
        break;
    case 210:                               /* edit_create -> XEDITINFO */
        pb->addrout[0] = aes_edit_create();
        io[0] = pb->addrout[0] != NULL;
        c[4] = 1;
        break;
    case 211:                               /* edit_open(obj; tree) */
        io[0] = aes_edit_open(ai[0], in[0]);
        break;
    case 212:                               /* edit_close(obj; tree) */
        aes_edit_close(ai[0], in[0]);
        io[0] = 1;
        break;
    case 213:                               /* edit_delete(info) */
        aes_edit_delete(ai[0]);
        io[0] = 1;
        break;
    case 214:                               /* edit_cursor(obj, whdl, show; tree) */
        io[0] = aes_edit_cursor(ai[0], in[0], in[1], in[2]);
        break;
    case 215: {                             /* edit_evnt(obj, whdl; tree, events) -> errcode (long) */
        long err = 0;
        io[0] = aes_edit_evnt(ai[0], in[0], in[1], ai[1], &err);
        LONG_TO(io, 1, err);
        c[2] = 3;
        break;
    }
    case 216:                               /* edit_get(sub, obj; tree, six pointers) (MagiC's numbers) */
        io[0] = aes_edit_get(in[0], ai[0], in[1], ai[1], ai[2], ai[3], ai[4], ai[5], ai[6]);
        break;
    case 217:                               /* edit_set(sub, obj, a, b, c, v (long); tree, pointer) */
        io[0] = aes_edit_set(in[0], ai[0], in[1], LONG_AT(in, 5), ai[1], ai[2], in[2], in[3], in[4]);
        break;
    case 180:                               /* fnts_create(vh, no_fonts, font_flags, dialog_flags; sample, opt) */
        pb->addrout[0] = aes_fnts_create(in[0], in[1], in[2], in[3], ai[0], ai[1]);
        io[0] = pb->addrout[0] != NULL;
        c[4] = 1;
        break;
    case 181:                               /* fnts_delete(vh; fd) */
        io[0] = aes_fnts_delete(ai[0], in[0]);
        break;
    case 182:                               /* fnts_open(button_flags, x, y, id, pt, ratio (longs); fd) */
        io[0] = aes_fnts_open(ai[0], in[0], in[1], in[2], LONG_AT(in, 3), LONG_AT(in, 5), LONG_AT(in, 7));
        break;
    case 183:                               /* fnts_close(fd) -> x, y */
        io[0] = aes_fnts_close(ai[0], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 184: {                             /* fnts_get(sub, id (long), index; fd, names...) */
        long l = 0;
        io[0] = aes_fnts_get(in[0], ai[0], LONG_AT(in, 1), in[3], ai[1], ai[2], ai[3], &l, &io[1], &io[2]);
        if (in[0] == 1)
            io[1] = (short)(l >> 16), io[2] = (short)l;
        c[2] = 3;
        break;
    }
    case 185:                               /* fnts_set(sub, button_flags, id, pt, ratio; fd, items) */
        io[0] = in[0] == 2 ? aes_fnts_update(ai[0], in[1], LONG_AT(in, 2), LONG_AT(in, 4), LONG_AT(in, 6)) : 0;
        break;
    case 186: {                             /* fnts_evnt(fd, events) -> button, check, id, pt, ratio */
        long id = 0, pt = 0, ratio = 0;
        io[0] = aes_fnts_evnt(ai[0], ai[1], &io[1], &io[2], &id, &pt, &ratio);
        LONG_TO(io, 3, id), LONG_TO(io, 5, pt), LONG_TO(io, 7, ratio);
        c[2] = 9;
        break;
    }
    case 187: {                             /* fnts_do(button_flags, id, pt, ratio; fd) -> button, check, ... */
        long id = 0, pt = 0, ratio = 0;
        io[0] = aes_fnts_do(ai[0], in[0], LONG_AT(in, 1), LONG_AT(in, 3), LONG_AT(in, 5), &io[1], &id, &pt, &ratio);
        LONG_TO(io, 2, id), LONG_TO(io, 4, pt), LONG_TO(io, 6, ratio);
        c[2] = 8;
        break;
    }
    case 190:                               /* fslx_open(x, y, pathlen, fnamelen, sort, flags; title, path, ...) */
        pb->addrout[0] = aes_fslx_open(ai[0], in[0], in[1], &io[1], ai[1], in[2], ai[2], in[3], ai[3],
                                       (XFSL_FILTER)ai[4], ai[5], in[4], in[5]);
        io[0] = pb->addrout[0] != NULL;
        c[2] = 2;
        c[4] = 1;
        break;
    case 191:                               /* fslx_close(fsd) */
        io[0] = aes_fslx_close(ai[0]);
        break;
    case 192:                               /* fslx_getnxtfile(fsd, fname) */
        io[0] = aes_fslx_getnxtfile(ai[0], ai[1]);
        break;
    case 193:                               /* fslx_evnt(fsd, events, path, fname, pattern) -> button, nfiles, sort */
        io[0] = aes_fslx_evnt(ai[0], ai[1], ai[2], ai[3], &io[1], &io[2], &io[3], ai[4]);
        c[2] = 4;
        break;
    case 194: {                             /* fslx_do(pathlen, fnamelen, sort, flags; title, path, ...) */
        short sort = in[2];
        pb->addrout[0] = aes_fslx_do(ai[0], ai[1], in[0], ai[2], in[1], ai[3], (XFSL_FILTER)ai[4], ai[5], &sort,
                                     in[3], &io[1], &io[2], ai[6]);
        io[0] = pb->addrout[0] != NULL;
        io[3] = sort;
        c[2] = 4;
        c[4] = 1;
        break;
    }
    case 195:                               /* fslx_set_flags(flags) -> old */
        io[0] = aes_fslx_set_flags(in[0], &io[1]);
        c[2] = 2;
        break;
    case 200:                               /* pdlg_create(dialog_flags) -> dialog (D117) */
        pb->addrout[0] = aes_pdlg_create(in[0]);
        io[0] = pb->addrout[0] != NULL;
        c[4] = 1;
        break;
    case 201:                               /* pdlg_delete(; dialog) */
        io[0] = aes_pdlg_delete(ai[0]);
        break;
    case 202:                               /* pdlg_open(option_flags, x, y; dialog, settings, document) */
        io[0] = aes_pdlg_open(ai[0], ai[1], ai[2], in[0], in[1], in[2]);
        break;
    case 203:                               /* pdlg_close(; dialog) -> x, y */
        io[0] = aes_pdlg_close(ai[0], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 204:                               /* pdlg_get(0: the settings' size) */
        LONG_TO(io, 1, (long)sizeof(PRN_SETTINGS));
        io[0] = 1;
        c[2] = 3;
        break;
    case 205:                               /* pdlg_set(sub; dialog, pointer): 2 update, 5 new_settings */
        if (in[0] == 2) {
            io[0] = aes_pdlg_update(ai[0], ai[1]);
        } else if (in[0] == 5) {
            pb->addrout[0] = aes_pdlg_new_settings(ai[0]);
            io[0] = pb->addrout[0] != NULL;
            c[4] = 1;
        } else {
            io[0] = aes_pdlg_set(in[0], ai[0], ai[1]);
        }
        break;
    case 206:                               /* pdlg_evnt(; dialog, settings, events) -> go on, button */
        io[0] = aes_pdlg_evnt(ai[0], ai[1], ai[2], &io[1]);
        c[2] = 2;
        break;
    case 207:                               /* pdlg_do(option_flags; dialog, settings, document) -> button */
        io[0] = aes_pdlg_do(ai[0], ai[1], ai[2], in[0]);
        break;
    case 160:                               /* wdlg_create(code, flags; handler, tree, udata, data) -> dialog */
        pb->addrout[0] = aes_wdlg_create((HNDL_OBJ)ai[0], ai[1], ai[2], in[0], ai[3], in[1]);
        io[0] = pb->addrout[0] != NULL;
        c[4] = 1;
        break;
    case 161:                               /* wdlg_open(kind, x, y, code; dialog, title, data) */
        io[0] = aes_wdlg_open(ai[0], ai[1], in[0], in[1], in[2], in[3], ai[2]);
        break;
    case 162:                               /* wdlg_close(dialog) -> x, y */
        io[0] = aes_wdlg_close(ai[0], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 163:                               /* wdlg_delete(dialog) */
        io[0] = aes_wdlg_delete(ai[0]);
        break;
    case 164: {                             /* wdlg_get(sub; dialog, ...): tree, edit, udata, handle */
        void *p = NULL;
        short cur = 0;
        io[0] = aes_wdlg_get(in[0], ai[0], in[0] == 1 ? (void *)&cur : ai[1], ai[2], &p);
        io[1] = cur;
        pb->addrout[0] = p;
        c[2] = 2;
        c[4] = 1;
        break;
    }
    case 165:                               /* wdlg_set(sub, value; dialog, pointer) */
        io[0] = aes_wdlg_set(in[0], ai[0], in[1], ai[1]);
        break;
    case 166:                               /* wdlg_evnt(dialog, events) */
        io[0] = aes_wdlg_evnt(ai[0], ai[1]);
        break;
    case 167:                               /* wdlg_redraw(obj, depth; dialog, rect) */
        aes_wdlg_redraw(ai[0], ai[1], in[0], in[1]);
        io[0] = 1;
        break;
    case 170: {                             /* lbox_create(8 words; 8 pointers) -> box */
        pb->addrout[0] = aes_lbox_create(ai[0], (SLCT_ITEM)ai[1], (SET_ITEM)ai[2], ai[3], in[0], in[1], ai[4],
                                         ai[5], in[2], in[3], ai[6], ai[7], in[4], in[5], in[6], in[7]);
        io[0] = pb->addrout[0] != NULL;
        c[4] = 1;
        break;
    }
    case 171:                               /* lbox_update(box, rect) */
        aes_lbox_update(ai[0], ai[1]);
        io[0] = 1;
        break;
    case 172:                               /* lbox_do(obj; box) */
        io[0] = aes_lbox_do(ai[0], in[0]);
        break;
    case 173:                               /* lbox_delete(box) */
        io[0] = aes_lbox_delete(ai[0]);
        break;
    case 174:                               /* lbox_get(sub, n; box, search) -> a number or a pointer */
        pb->addrout[0] = aes_lbox_get(in[0], ai[0], in[1], ai[1], &io[0]);
        c[4] = 1;
        break;
    case 175:                               /* lbox_set(sub, value; box, pointer) */
        aes_lbox_set(in[0], ai[0], in[1], ai[1]);
        io[0] = 1;
        break;
    case 36:                                /* menu_popup(menu, chosen; x, y) */
        io[0] = aes_menu_popup(ai[0], in[0], in[1], ai[1]);
        break;
    case 37:                                /* menu_attach(tree, mdata; flag, item) */
        io[0] = aes_menu_attach(in[0], ai[0], in[1], ai[1]);
        break;
    case 38:                                /* menu_istart(tree; flag, imenu, item) */
        io[0] = aes_menu_istart(in[0], ai[0], in[1], in[2]);
        break;
    case 39:                                /* menu_settings(values; flag) */
        io[0] = aes_menu_settings(in[0], ai[0]);
        break;
    case 62:                                /* graf_wwatchbox(tree; obj, in, out, whandle) (MagiC) */
        io[0] = aes_graf_wwatchbox(ai[0], in[0], in[1], in[2], in[3]);
        break;
    case 70:                                /* graf_rubberbox(x, y, minw, minh) -> w, h */
        io[0] = aes_graf_rubberbox(in[0], in[1], in[2], in[3], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 71:                                /* graf_dragbox(w, h, sx, sy, bx, by, bw, bh) -> x, y */
        io[0] = aes_graf_dragbox(in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7], &io[1], &io[2]);
        c[2] = 3;
        break;
    case 72:                                /* graf_movebox(w, h, sx, sy, dx, dy) */
        io[0] = aes_graf_movebox(in[0], in[1], in[2], in[3], in[4], in[5]);
        break;
    case 73:                                /* graf_growbox(the little box, the big) */
        io[0] = aes_graf_growbox(in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7]);
        break;
    case 74:                                /* graf_shrinkbox(the big box, the little) */
        io[0] = aes_graf_shrinkbox(in[0], in[1], in[2], in[3], in[4], in[5], in[6], in[7]);
        break;
    case 75:                                /* graf_watchbox(tree; 0, obj, in, out) */
        io[0] = aes_graf_watchbox(ai[0], in[1], in[2], in[3]);
        break;
    case 76:                                /* graf_slidebox(tree; parent, obj, vertical) */
        io[0] = aes_graf_slidebox(ai[0], in[0], in[1], in[2]);
        break;
    case 110:                               /* rsrc_load(name) */
        io[0] = aes_rsrc_load(ai[0]);
        break;
    case 111:                               /* rsrc_free */
        aes_rsrc_free();
        io[0] = 1;
        break;
    case 112:                               /* rsrc_gaddr(type, index) -> address */
        io[0] = aes_rsrc_gaddr(in[0], in[1], &pb->addrout[0]);
        c[4] = 1;
        break;
    case 113:                               /* rsrc_saddr(type, index; address) */
        io[0] = aes_rsrc_saddr(in[0], in[1], ai[0]);
        break;
    case 114:                               /* rsrc_obfix(tree; obj) */
        io[0] = aes_rsrc_obfix(ai[0], in[0]);
        break;
    case 115:                               /* rsrc_rcfix(header) */
        io[0] = aes_rsrc_rcfix(ai[0]);
        break;
    case 130:                               /* appl_getinfo(type) */
        if (c[1] >= 6) {                    /* GEM/3's xgrf_stepcalc (aesx.c) */
            aesx(pb);
            break;
        }
        getinfo(in[0], io);
        c[2] = 5;
        break;
    case 77: {                              /* graf_handle: the VDI's, the AES's cell */
        io[0] = screen_handle();
        io[1] = 8, io[2] = 16, io[3] = 8, io[4] = 16;
        c[2] = 5;
        break;
    }
    default:                                /* the other dialects' (aesx.c) */
        aesx(pb);
        break;
    }
    if (pb->global && pb->global != _GemParBlk_global)
        memcpy(pb->global, _GemParBlk_global, 15 * sizeof(short));
    return io[0];
}

/* ---- GEM's trap (svc #2, D41) ---------------------------------------------------- */

/* x0 200, the AES, here; anything else to the vector before -- VDI.SLB's,
 * which is set first, AES.SLB needing VDI.SLB. */
static long (*before)(long op, void *pb);

static long aes_trap(long op, void *pb)
{
    if (op == 200)
        return aes(pb);
    return before ? before(op, pb) : -32;
}

__attribute__((constructor)) static void aes_trap_set(void)
{
    before = (long (*)(long, void *))(uintptr_t)Setexc(34, (long)aes_trap);     /* trap #2's */
}

/* ---- the bindings (gemlib's) ---------------------------------------------------- */

static short call(short op, short nin, short *in, short nout, short *out, short nai, void **ai)
{
    short control[5] = { op, nin, nout, nai, 0 };
    static short dummy[16];
    static void *dai[4], *dao[4];
    AESPB pb = { control, _GemParBlk_global, in ? in : dummy, out ? out : dummy, ai ? ai : dai, dao };
    aes(&pb);
    return out ? out[0] : dummy[0];
}

short appl_init(void)
{
    short o[1];
    static int bound;
    if (!bound) {           /* the AES's words, gem/lang's aes.po, in /usr/share/locale (N8d) */
        /* GemX: the messages in the language LANG names -- musl's gettext follows the program's locale, which
         * stays "C" until set (the NetBSD edition's libintl read LANG itself); the other categories as they are */
        if (!strcmp(setlocale(LC_MESSAGES, NULL), "C"))
            setlocale(LC_MESSAGES, "");
        bindtextdomain("aes", AES_LOCALEDIR);
        bind_textdomain_codeset("aes", "UTF-8");    /* GEM's text is UTF-8 whatever LC_CTYPE says (C: '?') */
        bound = 1;
    }
    return call(10, 0, NULL, 1, o, 0, NULL);
}

short appl_exit(void)
{
    short o[1];
    return call(19, 0, NULL, 1, o, 0, NULL);
}

short appl_read(short ap_id, short length, void *buf)
{
    short in[2] = { ap_id, length }, o[1];
    void *ai[1] = { buf };
    return call(11, 2, in, 1, o, 1, ai);
}

short appl_write(short ap_id, short length, const void *buf)
{
    short in[2] = { ap_id, length }, o[1];
    void *ai[1] = { (void *)buf };
    return call(12, 2, in, 1, o, 1, ai);
}

short appl_find(const char *name)
{
    short o[1];
    void *ai[1] = { (void *)name };
    return call(13, 0, NULL, 1, o, 1, ai);
}

short appl_yield(void)
{
    short o[1];
    return call(17, 0, NULL, 1, o, 0, NULL);
}

short appl_search(short mode, char *name, short *type, short *ap_id)
{
    short in[1] = { mode }, o[3] = { 0 };
    void *ai[1] = { name };
    call(18, 1, in, 3, o, 1, ai);
    *type = o[1];
    *ap_id = o[2];
    return o[0];
}

short appl_getinfo(short type, short *o1, short *o2, short *o3, short *o4)
{
    short in[1] = { type }, o[5] = { 0 };
    call(130, 1, in, 5, o, 0, NULL);
    *o1 = o[1], *o2 = o[2], *o3 = o[3], *o4 = o[4];
    return o[0];
}

short graf_handle(short *wchar, short *hchar, short *wbox, short *hbox)
{
    short o[5] = { 0 };
    call(77, 0, NULL, 5, o, 0, NULL);
    *wchar = o[1], *hchar = o[2], *wbox = o[3], *hbox = o[4];
    return o[0];
}

short evnt_keybd(void)
{
    short o[1];
    return call(20, 0, NULL, 1, o, 0, NULL);
}

short evnt_button(short clicks, short mask, short state, short *mx, short *my, short *button, short *kstate)
{
    short in[3] = { clicks, mask, state }, o[5] = { 0 };
    call(21, 3, in, 5, o, 0, NULL);
    *mx = o[1], *my = o[2], *button = o[3], *kstate = o[4];
    return o[0];
}

short evnt_mouse(short flag, short x, short y, short w, short h, short *mx, short *my, short *button,
                 short *kstate)
{
    short in[5] = { flag, x, y, w, h }, o[5] = { 0 };
    call(22, 5, in, 5, o, 0, NULL);
    *mx = o[1], *my = o[2], *button = o[3], *kstate = o[4];
    return o[0];
}

short evnt_mesag(short *buf)
{
    short o[1];
    void *ai[1] = { buf };
    return call(23, 0, NULL, 1, o, 1, ai);
}

short evnt_timer(unsigned long ms)
{
    short in[2] = { (short)(ms & 0xFFFF), (short)(ms >> 16) }, o[1];
    return call(24, 2, in, 1, o, 0, NULL);
}

short evnt_multi(short flags, short bclicks, short bmask, short bstate, short m1flag, short m1x, short m1y,
                 short m1w, short m1h, short m2flag, short m2x, short m2y, short m2w, short m2h, short *msg,
                 unsigned long ms, short *mx, short *my, short *button, short *kstate, short *key,
                 short *clicks)
{
    short in[16] = { flags, bclicks, bmask, bstate, m1flag, m1x, m1y, m1w, m1h, m2flag, m2x, m2y, m2w, m2h,
                     (short)(ms & 0xFFFF), (short)(ms >> 16) };
    short o[7] = { 0 };
    void *ai[1] = { msg };
    call(25, 16, in, 7, o, 1, ai);
    *mx = o[1], *my = o[2], *button = o[3], *kstate = o[4], *key = o[5], *clicks = o[6];
    return o[0];
}

short evnt_dclick(short speed, short set)
{
    short in[2] = { speed, set }, o[1];
    return call(26, 2, in, 1, o, 0, NULL);
}

short graf_mouse(short form, const MFORM *user)
{
    short in[1] = { form }, o[1];
    void *ai[1] = { (void *)user };
    return call(78, 1, in, 1, o, 1, ai);
}

short graf_mkstate(short *mx, short *my, short *button, short *kstate)
{
    short o[5] = { 0 };
    call(79, 0, NULL, 5, o, 0, NULL);
    *mx = o[1], *my = o[2], *button = o[3], *kstate = o[4];
    return o[0];
}

short appl_tplay(void *buf, short num, short scale)
{
    short in[2] = { num, scale }, o[1];
    void *ai[1] = { buf };
    return call(14, 2, in, 1, o, 1, ai);
}

short appl_trecord(void *buf, short num)
{
    short in[1] = { num }, o[1];
    void *ai[1] = { buf };
    return call(15, 1, in, 1, o, 1, ai);
}

/* objects and resources (G5c) */

static short tcall(short op, OBJECT *tree, short nin, short *in, short nout, short *out)
{
    void *ai[1] = { tree };
    return call(op, nin, in, nout, out, 1, ai);
}

short objc_add(OBJECT *tree, short parent, short child)
{
    short in[2] = { parent, child }, o[1];
    return tcall(40, tree, 2, in, 1, o);
}

short objc_delete(OBJECT *tree, short obj)
{
    short in[1] = { obj }, o[1];
    return tcall(41, tree, 1, in, 1, o);
}

short objc_draw(OBJECT *tree, short start, short depth, short x, short y, short w, short h)
{
    short in[6] = { start, depth, x, y, w, h }, o[1];
    return tcall(42, tree, 6, in, 1, o);
}

short objc_find(OBJECT *tree, short start, short depth, short x, short y)
{
    short in[4] = { start, depth, x, y }, o[1];
    return tcall(43, tree, 4, in, 1, o);
}

short objc_offset(OBJECT *tree, short obj, short *x, short *y)
{
    short in[1] = { obj }, o[3] = { 0 };
    tcall(44, tree, 1, in, 3, o);
    *x = o[1], *y = o[2];
    return o[0];
}

short objc_order(OBJECT *tree, short obj, short newpos)
{
    short in[2] = { obj, newpos }, o[1];
    return tcall(45, tree, 2, in, 1, o);
}

short objc_edit(OBJECT *tree, short obj, short ch, short *idx, short kind)
{
    short in[4] = { obj, ch, *idx, kind }, o[2] = { 0 };
    tcall(46, tree, 4, in, 2, o);
    *idx = o[1];
    return o[0];
}

short objc_change(OBJECT *tree, short obj, short res, short x, short y, short w, short h, short newstate,
                  short redraw)
{
    short in[8] = { obj, res, x, y, w, h, newstate, redraw }, o[1];
    return tcall(47, tree, 8, in, 1, o);
}

short objc_sysvar(short mode, short which, short in1, short in2, short *out1, short *out2)
{
    short in[4] = { mode, which, in1, in2 }, o[3] = { 0 };
    call(48, 4, in, 3, o, 0, NULL);
    *out1 = o[1], *out2 = o[2];
    return o[0];
}

short rsrc_load(const char *name)
{
    short o[1];
    void *ai[1] = { (void *)name };
    return call(110, 0, NULL, 1, o, 1, ai);
}

short rsrc_free(void)
{
    short o[1];
    return call(111, 0, NULL, 1, o, 0, NULL);
}

short rsrc_gaddr(short type, short index, void *addr)
{
    short control[5] = { 112, 2, 1, 0, 1 }, in[2] = { type, index }, o[1] = { 0 };
    void *ao[1] = { NULL }, *ai[1] = { NULL };
    AESPB pb = { control, _GemParBlk_global, in, o, ai, ao };
    aes(&pb);
    *(void **)addr = ao[0];
    return o[0];
}

short rsrc_saddr(short type, short index, void *addr)
{
    short in[2] = { type, index }, o[1];
    void *ai[1] = { addr };
    return call(113, 2, in, 1, o, 1, ai);
}

short rsrc_obfix(OBJECT *tree, short obj)
{
    short in[1] = { obj }, o[1];
    return tcall(114, tree, 1, in, 1, o);
}

short rsrc_rcfix(void *rc_header)
{
    short o[1];
    void *ai[1] = { rc_header };
    return call(115, 0, NULL, 1, o, 1, ai);
}

/* forms and alerts (G5d) */

short form_do(OBJECT *tree, short start)
{
    short in[1] = { start }, o[1];
    return tcall(50, tree, 1, in, 1, o);
}

short form_dial(short flag, short lx, short ly, short lw, short lh, short x, short y, short w, short h)
{
    short in[9] = { flag, lx, ly, lw, lh, x, y, w, h }, o[1];
    return call(51, 9, in, 1, o, 0, NULL);
}

short form_alert(short defbut, const char *text)
{
    short in[1] = { defbut }, o[1];
    void *ai[1] = { (void *)text };
    return call(52, 1, in, 1, o, 1, ai);
}

short form_error(short code)
{
    short in[1] = { code }, o[1];
    return call(53, 1, in, 1, o, 0, NULL);
}

short form_center(OBJECT *tree, short *x, short *y, short *w, short *h)
{
    short o[5] = { 0 };
    tcall(54, tree, 0, NULL, 5, o);
    *x = o[1], *y = o[2], *w = o[3], *h = o[4];
    return o[0];
}

short form_keybd(OBJECT *tree, short obj, short next, short key, short *next_obj, short *key_out)
{
    short in[3] = { obj, next, key }, o[3] = { 0 };
    tcall(55, tree, 3, in, 3, o);
    *next_obj = o[1], *key_out = o[2];
    return o[0];
}

short form_button(OBJECT *tree, short obj, short clicks, short *next_obj)
{
    short in[2] = { obj, clicks }, o[2] = { 0 };
    tcall(56, tree, 2, in, 2, o);
    *next_obj = o[1];
    return o[0];
}

short form_popup(OBJECT *tree, short x, short y)
{
    short in[2] = { x, y }, o[1];
    return tcall(135, tree, 2, in, 1, o);
}

short form_xerr(long code, const char *file)
{
    short in[2] = { (short)(code & 0xFFFF), (short)(code >> 16) }, o[1];
    void *ai[1] = { (void *)file };
    return call(136, 2, in, 1, o, 1, ai);
}

/* windows (G5e) */

short wind_create(short kind, short x, short y, short w, short h)
{
    short in[5] = { kind, x, y, w, h }, o[1];
    return call(100, 5, in, 1, o, 0, NULL);
}

short wind_open(short handle, short x, short y, short w, short h)
{
    short in[5] = { handle, x, y, w, h }, o[1];
    return call(101, 5, in, 1, o, 0, NULL);
}

short wind_close(short handle)
{
    short in[1] = { handle }, o[1];
    return call(102, 1, in, 1, o, 0, NULL);
}

short wind_delete(short handle)
{
    short in[1] = { handle }, o[1];
    return call(103, 1, in, 1, o, 0, NULL);
}

short wind_get(short handle, short field, short *w1, short *w2, short *w3, short *w4)
{
    short in[2] = { handle, field }, o[5] = { 0 };
    call(104, 2, in, 5, o, 0, NULL);
    if (w1)
        *w1 = o[1];
    if (w2)
        *w2 = o[2];
    if (w3)
        *w3 = o[3];
    if (w4)
        *w4 = o[4];
    return o[0];
}

short wind_get_grect(short handle, short field, GRECT *r)
{
    return wind_get(handle, field, &r->g_x, &r->g_y, &r->g_w, &r->g_h);
}

short wind_set(short handle, short field, short w1, short w2, short w3, short w4)
{
    short in[6] = { handle, field, w1, w2, w3, w4 }, o[1];
    return call(105, 6, in, 1, o, 0, NULL);
}

/* WF_NAME, WF_INFO: the string's address in four words, low first (abi.md §8) */
short wind_set_str(short handle, short field, const char *s)
{
    uint64_t p = (uint64_t)(uintptr_t)s;
    return wind_set(handle, field, (short)p, (short)(p >> 16), (short)(p >> 32), (short)(p >> 48));
}

short wind_set_grect(short handle, short field, const GRECT *r)
{
    return wind_set(handle, field, r->g_x, r->g_y, r->g_w, r->g_h);
}

short wind_find(short x, short y)
{
    short in[2] = { x, y }, o[1];
    return call(106, 2, in, 1, o, 0, NULL);
}

short wind_update(short mode)
{
    short in[1] = { mode }, o[1];
    return call(107, 1, in, 1, o, 0, NULL);
}

short wind_calc(short type, short kind, short x, short y, short w, short h, short *ox, short *oy, short *ow,
                short *oh)
{
    short in[6] = { type, kind, x, y, w, h }, o[5] = { 0 };
    call(108, 6, in, 5, o, 0, NULL);
    *ox = o[1], *oy = o[2], *ow = o[3], *oh = o[4];
    return o[0];
}

short wind_new(void)
{
    short o[1];
    return call(109, 0, NULL, 1, o, 0, NULL);
}

/* MagiC's, in a window (G5e) */

short objc_wdraw(OBJECT *tree, short start, short depth, GRECT *clip, short whandle)
{
    short in[3] = { start, depth, whandle }, o[1];
    void *ai[2] = { tree, clip };
    return call(60, 3, in, 1, o, 2, ai);
}

short objc_wchange(OBJECT *tree, short obj, short newstate, GRECT *clip, short whandle)
{
    short in[3] = { obj, newstate, whandle }, o[1];
    void *ai[2] = { tree, clip };
    return call(61, 3, in, 1, o, 2, ai);
}

short form_wbutton(OBJECT *tree, short obj, short clicks, short *next_obj, short whandle)
{
    short in[3] = { obj, clicks, whandle }, o[2] = { 0 };
    void *ai[1] = { tree };
    call(63, 3, in, 2, o, 1, ai);
    *next_obj = o[1];
    return o[0];
}

short form_wkeybd(OBJECT *tree, short obj, short next, short key, short *next_obj, short *key_out, short whandle)
{
    short in[4] = { obj, next, key, whandle }, o[3] = { 0 };
    void *ai[1] = { tree };
    call(64, 4, in, 3, o, 1, ai);
    *next_obj = o[1], *key_out = o[2];
    return o[0];
}

short objc_wedit(OBJECT *tree, short obj, short key, short *idx, short kind, short whandle)
{
    short in[5] = { obj, key, *idx, kind, whandle }, o[2] = { 0 };
    void *ai[1] = { tree };
    call(65, 5, in, 2, o, 1, ai);
    *idx = o[1];
    return o[0];
}

/* menus (G5f) */

short menu_bar(OBJECT *tree, short show)
{
    short in[1] = { show }, o[1];
    void *ai[1] = { tree };
    return call(30, 1, in, 1, o, 1, ai);
}

short menu_icheck(OBJECT *tree, short item, short check)
{
    short in[2] = { item, check }, o[1];
    void *ai[1] = { tree };
    return call(31, 2, in, 1, o, 1, ai);
}

short menu_ienable(OBJECT *tree, short item, short enable)
{
    short in[2] = { item, enable }, o[1];
    void *ai[1] = { tree };
    return call(32, 2, in, 1, o, 1, ai);
}

short menu_tnormal(OBJECT *tree, short title, short normal)
{
    short in[2] = { title, normal }, o[1];
    void *ai[1] = { tree };
    return call(33, 2, in, 1, o, 1, ai);
}

short menu_text(OBJECT *tree, short item, const char *text)
{
    short in[1] = { item }, o[1];
    void *ai[2] = { tree, (void *)text };
    return call(34, 1, in, 1, o, 2, ai);
}

short menu_register(short ap_id, const char *name)
{
    short in[1] = { ap_id }, o[1];
    void *ai[1] = { (void *)name };
    return call(35, 1, in, 1, o, 1, ai);
}

short menu_popup(MENU *menu, short x, short y, MENU *chosen)
{
    short in[2] = { x, y }, o[1];
    void *ai[2] = { menu, chosen };
    return call(36, 2, in, 1, o, 2, ai);
}

/* ---- MagiC's WDIALOG: window dialogs, list boxes (G5g2) ------------------------------ */

/* a call whose answer is a pointer too (addrout[0]) */
static void *call_ptr(short op, short nin, short *in, short nout, short *out, short nai, void **ai)
{
    short control[5] = { op, nin, nout, nai, 1 };
    static short dummy[16];
    void *ao[1] = { NULL };
    AESPB pb = { control, _GemParBlk_global, in ? in : dummy, out ? out : dummy, ai, ao };
    aes(&pb);
    return ao[0];
}

DIALOG *wdlg_create(HNDL_OBJ handle_exit, OBJECT *tree, void *user_data, short code, void *data, short flags)
{
    short in[2] = { code, flags }, o[1];
    void *ai[4] = { (void *)handle_exit, tree, user_data, data };
    return call_ptr(160, 2, in, 1, o, 4, ai);
}

short wdlg_open(DIALOG *dialog, const char *title, short kind, short x, short y, short code, void *data)
{
    short in[4] = { kind, x, y, code }, o[1];
    void *ai[3] = { dialog, (void *)title, data };
    return call(161, 4, in, 1, o, 3, ai);
}

short wdlg_close(DIALOG *dialog, short *x, short *y)
{
    short o[3] = { 0 };
    void *ai[1] = { dialog };
    call(162, 0, NULL, 3, o, 1, ai);
    if (x)
        *x = o[1];
    if (y)
        *y = o[2];
    return o[0];
}

short wdlg_delete(DIALOG *dialog)
{
    short o[1];
    void *ai[1] = { dialog };
    return call(163, 0, NULL, 1, o, 1, ai);
}

short wdlg_get_tree(DIALOG *dialog, OBJECT **tree, GRECT *r)
{
    short in[1] = { 0 }, o[2];
    void *ai[3] = { dialog, tree, r };
    call_ptr(164, 1, in, 2, o, 3, ai);
    return o[0];
}

short wdlg_get_edit(DIALOG *dialog, short *cursor)
{
    short in[1] = { 1 }, o[2] = { 0 };
    void *ai[3] = { dialog, NULL, NULL };
    call_ptr(164, 1, in, 2, o, 3, ai);
    if (cursor)
        *cursor = o[1];
    return o[0];
}

void *wdlg_get_udata(DIALOG *dialog)
{
    short in[1] = { 2 }, o[2];
    void *ai[3] = { dialog, NULL, NULL };
    return call_ptr(164, 1, in, 2, o, 3, ai);
}

short wdlg_get_handle(DIALOG *dialog)
{
    short in[1] = { 3 }, o[2];
    void *ai[3] = { dialog, NULL, NULL };
    call_ptr(164, 1, in, 2, o, 3, ai);
    return o[0];
}

static short wdlg_set(short sub, DIALOG *dialog, short v, void *p)
{
    short in[2] = { sub, v }, o[1];
    void *ai[2] = { dialog, p };
    return call(165, 2, in, 1, o, 2, ai);
}

short wdlg_set_edit(DIALOG *dialog, short obj) { return wdlg_set(0, dialog, obj, NULL); }
short wdlg_set_tree(DIALOG *dialog, OBJECT *new_tree) { return wdlg_set(1, dialog, 0, new_tree); }
short wdlg_set_size(DIALOG *dialog, GRECT *new_size) { return wdlg_set(2, dialog, 0, new_size); }

short wdlg_set_iconify(DIALOG *dialog, GRECT *g, char *title, OBJECT *tree, short obj)
{
    (void)g, (void)title, (void)tree;
    return wdlg_set(3, dialog, obj, NULL);
}

short wdlg_set_uniconify(DIALOG *dialog, GRECT *g, char *title, OBJECT *tree)
{
    (void)g, (void)title, (void)tree;
    return wdlg_set(4, dialog, 0, NULL);
}

short wdlg_evnt(DIALOG *dialog, EVNT *events)
{
    short o[1];
    void *ai[2] = { dialog, events };
    return call(166, 0, NULL, 1, o, 2, ai);
}

void wdlg_redraw(DIALOG *dialog, GRECT *rect, short obj, short depth)
{
    short in[2] = { obj, depth }, o[1];
    void *ai[2] = { dialog, rect };
    call(167, 2, in, 1, o, 2, ai);
}

LIST_BOX *lbox_create(OBJECT *tree, SLCT_ITEM slct, SET_ITEM set, LBOX_ITEM *items, short visible_a,
                      short first_a, const short *ctrl_objs, const short *objs, short flags, short pause_a,
                      void *user_data, DIALOG *dialog, short visible_b, short first_b, short entries_b,
                      short pause_b)
{
    short in[8] = { visible_a, first_a, flags, pause_a, visible_b, first_b, entries_b, pause_b }, o[1];
    void *ai[8] = { tree, (void *)slct, (void *)set, items, (void *)ctrl_objs, (void *)objs, user_data, dialog };
    return call_ptr(170, 8, in, 1, o, 8, ai);
}

void lbox_update(LIST_BOX *box, GRECT *rect)
{
    short o[1];
    void *ai[2] = { box, rect };
    call(171, 0, NULL, 1, o, 2, ai);
}

short lbox_do(LIST_BOX *box, short obj)
{
    short in[1] = { obj }, o[1];
    void *ai[1] = { box };
    return call(172, 1, in, 1, o, 1, ai);
}

short lbox_delete(LIST_BOX *box)
{
    short o[1];
    void *ai[1] = { box };
    return call(173, 0, NULL, 1, o, 1, ai);
}

static void *lbox_get(short sub, void *box, short n, void *search, short *num)
{
    short in[2] = { sub, n }, o[1] = { 0 };
    void *ai[2] = { box, search };
    void *p = call_ptr(174, 2, in, 1, o, 2, ai);
    if (num)
        *num = o[0];
    return p;
}

static short lbox_num(short sub, LIST_BOX *box)
{
    short n = 0;
    lbox_get(sub, box, 0, NULL, &n);
    return n;
}

short lbox_cnt_items(LIST_BOX *box) { return lbox_num(0, box); }
OBJECT *lbox_get_tree(LIST_BOX *box) { return lbox_get(1, box, 0, NULL, NULL); }
short lbox_get_visible(LIST_BOX *box) { return lbox_num(2, box); }
void *lbox_get_udata(LIST_BOX *box) { return lbox_get(3, box, 0, NULL, NULL); }
short lbox_get_afirst(LIST_BOX *box) { return lbox_num(4, box); }
short lbox_get_slct_idx(LIST_BOX *box) { return lbox_num(5, box); }
LBOX_ITEM *lbox_get_items(LIST_BOX *box) { return lbox_get(6, box, 0, NULL, NULL); }
LBOX_ITEM *lbox_get_item(LIST_BOX *box, short n) { return lbox_get(7, box, n, NULL, NULL); }
LBOX_ITEM *lbox_get_slct_item(LIST_BOX *box) { return lbox_get(8, box, 0, NULL, NULL); }

short lbox_get_idx(LBOX_ITEM *items, LBOX_ITEM *search)
{
    short n = -1;
    lbox_get(9, items, 0, search, &n);
    return n;
}

short lbox_get_bvis(LIST_BOX *box) { return lbox_num(10, box); }
short lbox_get_bentries(LIST_BOX *box) { return lbox_num(11, box); }
short lbox_get_bfirst(LIST_BOX *box) { return lbox_num(12, box); }

static void lbox_set(short sub, void *box, short v, void *p)
{
    short in[2] = { sub, v }, o[1];
    void *ai[2] = { box, p };
    call(175, 2, in, 1, o, 2, ai);
}

void lbox_set_asldr(LIST_BOX *box, short first, GRECT *rect) { lbox_set(0, box, first, rect); }
void lbox_set_items(LIST_BOX *box, LBOX_ITEM *items) { lbox_set(1, box, 0, items); }
void lbox_free_items(LIST_BOX *box) { lbox_set(2, box, 0, NULL); }
void lbox_free_list(LBOX_ITEM *items) { lbox_set(3, NULL, 0, items); }

void lbox_ascroll_to(LIST_BOX *box, short first, GRECT *box_rect, GRECT *slider_rect)
{
    (void)slider_rect;
    lbox_set(4, box, first, box_rect);
}

void lbox_set_bsldr(LIST_BOX *box, short first, GRECT *rect) { lbox_set(5, box, first, rect); }
void lbox_set_bentries(LIST_BOX *box, short entries) { lbox_set(6, box, entries, NULL); }

void lbox_bscroll_to(LIST_BOX *box, short first, GRECT *box_rect, GRECT *slider_rect)
{
    (void)slider_rect;
    lbox_set(7, box, first, box_rect);
}

/* ---- MagiC's font and file selectors (G5g3) ------------------------------------------ */

FNT_DIALOG *fnts_create(short vdi_handle, short no_fonts, short font_flags, short dialog_flags, const char *sample,
                        const char *opt_button)
{
    short in[4] = { vdi_handle, no_fonts, font_flags, dialog_flags }, o[1];
    void *ai[2] = { (void *)sample, (void *)opt_button };
    return call_ptr(180, 4, in, 1, o, 2, ai);
}

short fnts_delete(FNT_DIALOG *fnt_dialog, short vdi_handle)
{
    short in[1] = { vdi_handle }, o[1];
    void *ai[1] = { fnt_dialog };
    return call(181, 1, in, 1, o, 1, ai);
}

short fnts_open(FNT_DIALOG *fnt_dialog, short button_flags, short x, short y, long id, long pt, long ratio)
{
    short in[9] = { button_flags, x, y }, o[1];
    LONG_TO(in, 3, id), LONG_TO(in, 5, pt), LONG_TO(in, 7, ratio);
    void *ai[1] = { fnt_dialog };
    return call(182, 9, in, 1, o, 1, ai);
}

short fnts_close(FNT_DIALOG *fnt_dialog, short *x, short *y)
{
    short o[3] = { 0 };
    void *ai[1] = { fnt_dialog };
    call(183, 0, NULL, 3, o, 1, ai);
    if (x)
        *x = o[1];
    if (y)
        *y = o[2];
    return o[0];
}

static short fnts_get(short sub, FNT_DIALOG *fd, long id, short index, char *a, char *b, char *c, short *o)
{
    short in[4] = { sub, 0, 0, index };
    LONG_TO(in, 1, id);
    void *ai[4] = { fd, a, b, c };
    return call(184, 4, in, 3, o, 4, ai);
}

short fnts_get_no_styles(FNT_DIALOG *fnt_dialog, long id)
{
    short o[3];
    return fnts_get(0, fnt_dialog, id, 0, NULL, NULL, NULL, o);
}

long fnts_get_style(FNT_DIALOG *fnt_dialog, long id, short index)
{
    short o[3] = { 0 };
    fnts_get(1, fnt_dialog, id, index, NULL, NULL, NULL, o);
    return LONG_AT(o, 1);
}

short fnts_get_name(FNT_DIALOG *fnt_dialog, long id, char *full_name, char *family_name, char *style_name)
{
    short o[3];
    return fnts_get(2, fnt_dialog, id, 0, full_name, family_name, style_name, o);
}

short fnts_get_info(FNT_DIALOG *fnt_dialog, long id, short *mono, short *outline)
{
    short o[3] = { 0 };
    short r = fnts_get(3, fnt_dialog, id, 0, NULL, NULL, NULL, o);
    if (mono)
        *mono = o[1];
    if (outline)
        *outline = o[2];
    return r;
}

short fnts_add(FNT_DIALOG *fnt_dialog, FNTS_ITEM *user_fonts)
{
    (void)fnt_dialog, (void)user_fonts;
    return 0;                               /* a program's own fonts: not here */
}

void fnts_remove(FNT_DIALOG *fnt_dialog)
{
    (void)fnt_dialog;
}

short fnts_update(FNT_DIALOG *fnt_dialog, short button_flags, long id, long pt, long ratio)
{
    short in[8] = { 2, button_flags }, o[1];
    LONG_TO(in, 2, id), LONG_TO(in, 4, pt), LONG_TO(in, 6, ratio);
    void *ai[2] = { fnt_dialog, NULL };
    return call(185, 8, in, 1, o, 2, ai);
}

short fnts_evnt(FNT_DIALOG *fnt_dialog, EVNT *events, short *button, short *check_boxes, long *id, long *pt,
                long *ratio)
{
    short o[9] = { 0 };
    void *ai[2] = { fnt_dialog, events };
    call(186, 0, NULL, 9, o, 2, ai);
    if (button)
        *button = o[1];
    if (check_boxes)
        *check_boxes = o[2];
    if (id)
        *id = LONG_AT(o, 3);
    if (pt)
        *pt = LONG_AT(o, 5);
    if (ratio)
        *ratio = LONG_AT(o, 7);
    return o[0];
}

short fnts_do(FNT_DIALOG *fnt_dialog, short button_flags, long id_in, long pt_in, long ratio_in, short *check_boxes,
              long *id, long *pt, long *ratio)
{
    short in[7] = { button_flags }, o[8] = { 0 };
    LONG_TO(in, 1, id_in), LONG_TO(in, 3, pt_in), LONG_TO(in, 5, ratio_in);
    void *ai[1] = { fnt_dialog };
    call(187, 7, in, 8, o, 1, ai);
    if (check_boxes)
        *check_boxes = o[1];
    if (id)
        *id = LONG_AT(o, 2);
    if (pt)
        *pt = LONG_AT(o, 4);
    if (ratio)
        *ratio = LONG_AT(o, 6);
    return o[0];
}

void *fslx_open(const char *title, short x, short y, short *handle, char *path, short pathlen, char *fname,
                short fnamelen, const char *patterns, XFSL_FILTER filter, char *paths, short sort_mode, short flags)
{
    short in[6] = { x, y, pathlen, fnamelen, sort_mode, flags }, o[2] = { 0 };
    void *ai[6] = { (void *)title, path, fname, (void *)patterns, (void *)filter, paths };
    void *p = call_ptr(190, 6, in, 2, o, 6, ai);
    if (handle)
        *handle = o[1];
    return p;
}

short fslx_close(void *fsd)
{
    short o[1];
    void *ai[1] = { fsd };
    return call(191, 0, NULL, 1, o, 1, ai);
}

short fslx_getnxtfile(void *fsd, char *fname)
{
    short o[1];
    void *ai[2] = { fsd, fname };
    return call(192, 0, NULL, 1, o, 2, ai);
}

short fslx_evnt(void *fsd, EVNT *events, char *path, char *fname, short *button, short *nfiles, short *sort_mode,
                char **pattern)
{
    short o[4] = { 0 };
    void *ai[5] = { fsd, events, path, fname, pattern };
    call(193, 0, NULL, 4, o, 5, ai);
    if (button)
        *button = o[1];
    if (nfiles)
        *nfiles = o[2];
    if (sort_mode)
        *sort_mode = o[3];
    return o[0];
}

void *fslx_do(const char *title, char *path, short pathlen, char *fname, short fnamelen, const char *patterns,
              XFSL_FILTER filter, char *paths, short *sort_mode, short flags, short *button, short *nfiles,
              char **pattern)
{
    short in[4] = { pathlen, fnamelen, sort_mode ? *sort_mode : SORTBYNAME, flags }, o[4] = { 0 };
    void *ai[7] = { (void *)title, path, fname, (void *)patterns, (void *)filter, paths, pattern };
    void *p = call_ptr(194, 4, in, 4, o, 7, ai);
    if (button)
        *button = o[1];
    if (nfiles)
        *nfiles = o[2];
    if (sort_mode)
        *sort_mode = o[3];
    return p;
}

short fslx_set_flags(short flags, short *oldval)
{
    short in[1] = { flags }, o[2] = { 0 };
    call(195, 1, in, 2, o, 0, NULL);
    if (oldval)
        *oldval = o[1];
    return o[0];
}

/* ---- MagiC's print dialog (D117) ------------------------------------------------------- */

PRN_DIALOG *pdlg_create(short dialog_flags)
{
    short in[1] = { dialog_flags }, o[1];
    return call_ptr(200, 1, in, 1, o, 0, NULL);
}

short pdlg_delete(PRN_DIALOG *prn_dialog)
{
    short o[1];
    void *ai[1] = { prn_dialog };
    return call(201, 0, NULL, 1, o, 1, ai);
}

short pdlg_open(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags,
                short x, short y)
{
    short in[3] = { option_flags, x, y }, o[1];
    void *ai[3] = { prn_dialog, settings, (void *)document_name };
    return call(202, 3, in, 1, o, 3, ai);
}

short pdlg_close(PRN_DIALOG *prn_dialog, short *x, short *y)
{
    short o[3] = { 0 };
    void *ai[1] = { prn_dialog };
    call(203, 0, NULL, 3, o, 1, ai);
    if (x)
        *x = o[1];
    if (y)
        *y = o[2];
    return o[0];
}

long pdlg_get_setsize(void)
{
    short in[1] = { 0 }, o[3] = { 0 };
    call(204, 1, in, 3, o, 0, NULL);
    return LONG_AT(o, 1);
}

static short pdlg_set(short sub, PRN_DIALOG *d, void *p)
{
    short in[1] = { sub }, o[1];
    void *ai[2] = { d, p };
    return call(205, 1, in, 1, o, 2, ai);
}

short pdlg_add_printers(PRN_DIALOG *prn_dialog, DRV_INFO *drv_info) { return pdlg_set(0, prn_dialog, drv_info); }
short pdlg_remove_printers(PRN_DIALOG *prn_dialog) { return pdlg_set(1, prn_dialog, NULL); }
short pdlg_update(PRN_DIALOG *prn_dialog, const char *document_name)
{
    return pdlg_set(2, prn_dialog, (void *)document_name);
}
short pdlg_add_sub_dialogs(PRN_DIALOG *prn_dialog, PDLG_SUB *sub_dialogs) { return pdlg_set(3, prn_dialog, sub_dialogs); }
short pdlg_remove_sub_dialogs(PRN_DIALOG *prn_dialog) { return pdlg_set(4, prn_dialog, NULL); }

PRN_SETTINGS *pdlg_new_settings(PRN_DIALOG *prn_dialog)
{
    short in[1] = { 5 }, o[1];
    void *ai[2] = { prn_dialog, NULL };
    return call_ptr(205, 1, in, 1, o, 2, ai);
}

short pdlg_free_settings(PRN_SETTINGS *settings) { return pdlg_set(6, NULL, settings); }
short pdlg_dflt_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings) { return pdlg_set(7, prn_dialog, settings); }
short pdlg_validate_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings)
{
    return pdlg_set(8, prn_dialog, settings);
}
short pdlg_use_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings) { return pdlg_set(9, prn_dialog, settings); }
short pdlg_save_default_settings(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings)
{
    return pdlg_set(10, prn_dialog, settings);
}

short pdlg_evnt(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, EVNT *events, short *button)
{
    short o[2] = { 0 };
    void *ai[3] = { prn_dialog, settings, events };
    call(206, 0, NULL, 2, o, 3, ai);
    if (button)
        *button = o[1];
    return o[0];
}

short pdlg_do(PRN_DIALOG *prn_dialog, PRN_SETTINGS *settings, const char *document_name, short option_flags)
{
    short in[1] = { option_flags }, o[1];
    void *ai[3] = { prn_dialog, settings, (void *)document_name };
    return call(207, 1, in, 1, o, 3, ai);
}

/* ---- MagiC's editor object (G5g4) ------------------------------------------------------ */

XEDITINFO *edit_create(void)
{
    short o[1];
    return call_ptr(210, 0, NULL, 1, o, 0, NULL);
}

short edit_open(OBJECT *tree, short obj)
{
    short in[1] = { obj }, o[1];
    void *ai[1] = { tree };
    return call(211, 1, in, 1, o, 1, ai);
}

void edit_close(OBJECT *tree, short obj)
{
    short in[1] = { obj }, o[1];
    void *ai[1] = { tree };
    call(212, 1, in, 1, o, 1, ai);
}

void edit_delete(XEDITINFO *editinfo)
{
    short o[1];
    void *ai[1] = { editinfo };
    call(213, 0, NULL, 1, o, 1, ai);
}

short edit_cursor(OBJECT *tree, short obj, short whdl, short show)
{
    short in[3] = { obj, whdl, show }, o[1];
    void *ai[1] = { tree };
    return call(214, 3, in, 1, o, 1, ai);
}

short edit_evnt(OBJECT *tree, short obj, short whdl, EVNT *events, long *errcode)
{
    short in[2] = { obj, whdl }, o[3] = { 0 };
    void *ai[2] = { tree, events };
    call(215, 2, in, 3, o, 2, ai);
    if (errcode)
        *errcode = LONG_AT(o, 1);
    return o[0];
}

static short edit_get(short sub, OBJECT *tree, short obj, void *a, void *b, void *c, void *d)
{
    short in[2] = { sub, obj }, o[1];
    void *ai[7] = { tree, a, b, c, d, NULL, NULL };
    return call(216, 2, in, 1, o, 7, ai);
}

short edit_get_buf(OBJECT *tree, short obj, char **buffer, long *buflen, long *txtlen)
{
    return edit_get(0, tree, obj, buffer, buflen, txtlen, NULL);
}

short edit_get_format(OBJECT *tree, short obj, short *tabwidth, short *autowrap)
{
    return edit_get(1, tree, obj, tabwidth, autowrap, NULL, NULL);
}

short edit_get_colour(OBJECT *tree, short obj, short *tcolour, short *bcolour)
{
    return edit_get(2, tree, obj, tcolour, bcolour, NULL, NULL);
}

short edit_get_font(OBJECT *tree, short obj, short *fontID, short *fontH, short *fontPix, short *mono)
{
    return edit_get(3, tree, obj, fontID, fontH, fontPix, mono);
}

short edit_get_cursor(OBJECT *tree, short obj, char **cursorpos)
{
    return edit_get(4, tree, obj, cursorpos, NULL, NULL, NULL);
}

short edit_get_dirty(OBJECT *tree, short obj)
{
    return edit_get(7, tree, obj, NULL, NULL, NULL, NULL);
}

void edit_get_sel(OBJECT *tree, short obj, char **bsel, char **esel)
{
    edit_get(8, tree, obj, bsel, esel, NULL, NULL);
}

void edit_get_scrollinfo(OBJECT *tree, short obj, long *nlines, long *yscroll, short *yvis, short *yval,
                         short *ncols, short *xscroll, short *xvis)
{
    edit_get(9, tree, obj, nlines, yscroll, yvis, NULL);
    if (yval)
        *yval = 0;
    if (ncols)
        *ncols = 0;
    if (xscroll)
        *xscroll = 0;
    if (xvis)
        *xvis = 0;
}

static void edit_set(short sub, OBJECT *tree, short obj, long v, void *p, short a, short b, short c)
{
    short in[7] = { sub, obj, a, b, c }, o[1];
    LONG_TO(in, 5, v);
    void *ai[3] = { tree, p, NULL };
    call(217, 7, in, 1, o, 3, ai);
}

void edit_set_buf(OBJECT *tree, short obj, char *buffer, long buflen) { edit_set(0, tree, obj, buflen, buffer, 0, 0, 0); }
void edit_set_format(OBJECT *tree, short obj, short tabwidth, short autowrap) { edit_set(1, tree, obj, 0, NULL, tabwidth, autowrap, 0); }
void edit_set_colour(OBJECT *tree, short obj, short tcolour, short bcolour) { edit_set(2, tree, obj, 0, NULL, tcolour, bcolour, 0); }

void edit_set_font(OBJECT *tree, short obj, short fontID, short fontH, short fontPix, short mono)
{
    edit_set(3, tree, obj, fontID, NULL, fontH, fontPix, mono);
}

void edit_set_cursor(OBJECT *tree, short obj, char *cursorpos) { edit_set(4, tree, obj, 0, cursorpos, 0, 0, 0); }
void edit_set_dirty(OBJECT *tree, short obj, short dirty) { edit_set(7, tree, obj, dirty, NULL, 0, 0, 0); }

/* MagiC 5.20's: the scroll position and cursor, a resized object, scrolling */
void edit_get_pos(OBJECT *tree, short obj, short *xscroll, long *yscroll, char **cyscroll, char **cursorpos,
                  short *cx, short *cy)
{
    short in[2] = { 5, obj }, o[1];
    void *ai[7] = { tree, xscroll, yscroll, cyscroll, cursorpos, cx, cy };
    call(216, 2, in, 1, o, 7, ai);
}

void edit_set_pos(OBJECT *tree, short obj, short xscroll, long yscroll, char *cyscroll, char *cursorpos, short cx,
                  short cy)
{
    short in[7] = { 5, obj, xscroll, cx, cy }, o[1];
    LONG_TO(in, 5, yscroll);
    void *ai[3] = { tree, cyscroll, cursorpos };
    call(217, 7, in, 1, o, 3, ai);
}

short edit_resized(OBJECT *tree, short obj, short *oldrh, short *newrh)
{
    short in[2] = { 6, obj }, o[1];
    void *ai[3] = { tree, oldrh, newrh };
    return call(217, 2, in, 1, o, 3, ai);
}

short edit_scroll(OBJECT *tree, short obj, short whdl, long yscroll, short xscroll)
{
    short in[7] = { 9, obj, whdl, xscroll, 0 }, o[1];
    LONG_TO(in, 5, yscroll);
    void *ai[1] = { tree };
    return call(217, 7, in, 1, o, 1, ai);
}

/* ---- the scrap, the file selector, the shell (G5g1) ---------------------------------- */

short appl_bvset(short disks, short hard)
{
    short in[2] = { disks, hard }, o[1];
    return call(16, 2, in, 1, o, 0, NULL);
}

short objc_xfind(OBJECT *tree, short start, short depth, short x, short y)
{
    short in[4] = { start, depth, x, y }, o[1];
    void *ai[1] = { tree };
    return call(49, 4, in, 1, o, 1, ai);
}

short scrp_read(char *dir)
{
    short o[1];
    void *ai[1] = { dir };
    return call(80, 0, NULL, 1, o, 1, ai);
}

short scrp_write(const char *dir)
{
    short o[1];
    void *ai[1] = { (void *)dir };
    return call(81, 0, NULL, 1, o, 1, ai);
}

short scrp_clear(void)
{
    short o[1];
    return call(82, 0, NULL, 1, o, 0, NULL);
}

short fsel_input(char *path, char *file, short *button)
{
    short o[2] = { 0 };
    void *ai[2] = { path, file };
    call(90, 0, NULL, 2, o, 2, ai);
    *button = o[1];
    return o[0];
}

short fsel_exinput(char *path, char *file, short *button, const char *label)
{
    short o[2] = { 0 };
    void *ai[3] = { path, file, (void *)label };
    call(91, 0, NULL, 2, o, 3, ai);
    *button = o[1];
    return o[0];
}

short shel_read(char *cmd, char *tail)
{
    short o[1];
    void *ai[2] = { cmd, tail };
    return call(120, 0, NULL, 1, o, 2, ai);
}

short shel_write(short doex, short isgr, short iscr, const void *cmd, const char *tail)
{
    short in[3] = { doex, isgr, iscr }, o[1];
    void *ai[2] = { (void *)cmd, (void *)tail };
    return call(121, 3, in, 1, o, 2, ai);
}

short shel_get(char *buf, short len)
{
    short in[1] = { len }, o[1];
    void *ai[1] = { buf };
    return call(122, 1, in, 1, o, 1, ai);
}

short shel_put(const char *buf, short len)
{
    short in[1] = { len }, o[1];
    void *ai[1] = { (void *)buf };
    return call(123, 1, in, 1, o, 1, ai);
}

short shel_find(char *buf)
{
    short o[1];
    void *ai[1] = { buf };
    return call(124, 0, NULL, 1, o, 1, ai);
}

short shel_envrn(char **value, const char *name)
{
    short o[1];
    void *ai[2] = { value, (void *)name };
    return call(125, 0, NULL, 1, o, 2, ai);
}

short shel_rdef(char *cmd, char *dir)
{
    short o[1];
    void *ai[2] = { cmd, dir };
    return call(126, 0, NULL, 1, o, 2, ai);
}

short shel_wdef(const char *cmd, const char *dir)
{
    short o[1];
    void *ai[2] = { (void *)cmd, (void *)dir };
    return call(127, 0, NULL, 1, o, 2, ai);
}

short appl_control(short ap_id, short what, void *out)
{
    short in[2] = { ap_id, what }, o[1];
    void *ai[1] = { out };
    return call(129, 2, in, 1, o, 1, ai);
}

short menu_attach(short flag, OBJECT *tree, short item, MENU *mdata)
{
    short in[2] = { flag, item }, o[1];
    void *ai[2] = { tree, mdata };
    return call(37, 2, in, 1, o, 2, ai);
}

short menu_istart(short flag, OBJECT *tree, short imenu, short item)
{
    short in[3] = { flag, imenu, item }, o[1];
    void *ai[1] = { tree };
    return call(38, 3, in, 1, o, 1, ai);
}

short menu_settings(short flag, MN_SET *values)
{
    short in[1] = { flag }, o[1];
    void *ai[1] = { values };
    return call(39, 1, in, 1, o, 1, ai);
}

/* graf_* (G5f) */

short graf_rubberbox(short x, short y, short minw, short minh, short *lastw, short *lasth)
{
    short in[4] = { x, y, minw, minh }, o[3] = { 0 };
    call(70, 4, in, 3, o, 0, NULL);
    *lastw = o[1], *lasth = o[2];
    return o[0];
}

short graf_dragbox(short w, short h, short sx, short sy, short bx, short by, short bw, short bh, short *fx,
                   short *fy)
{
    short in[8] = { w, h, sx, sy, bx, by, bw, bh }, o[3] = { 0 };
    call(71, 8, in, 3, o, 0, NULL);
    *fx = o[1], *fy = o[2];
    return o[0];
}

short graf_movebox(short w, short h, short sx, short sy, short dx, short dy)
{
    short in[6] = { w, h, sx, sy, dx, dy }, o[1];
    return call(72, 6, in, 1, o, 0, NULL);
}

short graf_growbox(short sx, short sy, short sw, short sh, short fx, short fy, short fw, short fh)
{
    short in[8] = { sx, sy, sw, sh, fx, fy, fw, fh }, o[1];
    return call(73, 8, in, 1, o, 0, NULL);
}

short graf_shrinkbox(short fx, short fy, short fw, short fh, short sx, short sy, short sw, short sh)
{
    short in[8] = { fx, fy, fw, fh, sx, sy, sw, sh }, o[1];
    return call(74, 8, in, 1, o, 0, NULL);
}

short graf_watchbox(OBJECT *tree, short obj, short instate, short outstate)
{
    short in[4] = { 0, obj, instate, outstate }, o[1];
    void *ai[1] = { tree };
    return call(75, 4, in, 1, o, 1, ai);
}

short graf_slidebox(OBJECT *tree, short parent, short obj, short vertical)
{
    short in[3] = { parent, obj, vertical }, o[1];
    void *ai[1] = { tree };
    return call(76, 3, in, 1, o, 1, ai);
}

short graf_wwatchbox(OBJECT *tree, short obj, short instate, short outstate, short whandle)
{
    short in[4] = { obj, instate, outstate, whandle }, o[1];
    void *ai[1] = { tree };
    return call(62, 4, in, 1, o, 1, ai);
}
