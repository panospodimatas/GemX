/* GemX -- CALC.PRG: the Calculator, a desk accessory (the bare-metal edition's design.md D123).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM's own calculator, as OpenGEM's CALCLOCK.ACC has it: a window of a
 * display and a keypad -- the memory's MC MR M+ M-, C (all clear), CE (the
 * entry), %, the four operations, the digits, the point, ± and =.  The
 * operations come as they are pressed (no precedence: a pocket
 * calculator's), twelve digits shown.  The keyboard works too: the digits,
 * + - * / and x, Return or = for =, Esc for C, Backspace for CE, . or ,
 * for the point.  Each = said on its console too ("CALC: = 42", the gates').
 *
 * A desk accessory is a program of its own (D123): GEM.PRG starts each in
 * /System/GEM/share/accessories/ when GEM starts, a process scheduled as every other, on any
 * of the four cores.  It registers its name (menu_register) -- the first
 * menu of every program's bar shows it after its first two items -- and
 * waits: AC_OPEN opens its window (or tops it), the window's closer only
 * closes the window; the accessory goes on, until AP_TERM.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <libintl.h>
#include <vdi.h>

#define _(s)        dgettext("aes", s)
#define DIGITS      12
#define BW          44                      /* a key's width, height, the gap */
#define BH          26
#define GAP         6
#define COLS        4
#define ROWS        6

enum { K_MC, K_MR, K_MPLUS, K_MMINUS, K_C, K_CE, K_PCT, K_DIV, K_7, K_8, K_9, K_MUL, K_4, K_5, K_6, K_SUB,
       K_1, K_2, K_3, K_ADD, K_0, K_POINT, K_SIGN, K_EQ, NKEYS };
static const char *const labels[NKEYS] = {
    "MC", "MR", "M+", "M-", "C", "CE", "%", "\xC3\xB7", "7", "8", "9", "\xC3\x97", "4", "5", "6", "\xE2\x88\x92",
    "1", "2", "3", "+", "0", ".", "\xC2\xB1", "=",
};

enum { O_ROOT, O_DISPLAY, O_MEM, O_KEY0, O_COUNT = O_KEY0 + NKEYS };

static OBJECT tree[O_COUNT];
static TEDINFO te_display, te_mem;
static char display[DIGITS + 4] = "0", mem_mark[4] = "";
static DIALOG *dlg;
static short wx = -1, wy = -1;

/* ---- the arithmetic --------------------------------------------------------------------- */

static double acc, entry, memory;
static int op;                              /* the operation waiting: K_ADD ... K_DIV, 0 none */
static int entering;                        /* digits being typed: display is the entry */
static int has_point, error;

static void show_number(double v)
{
    if (!isfinite(v) || fabs(v) >= 1e12) {
        snprintf(display, sizeof(display), "%s", "E");
        error = 1;
        return;
    }
    char b[48];
    snprintf(b, sizeof(b), "%.*g", DIGITS, v);
    if (strchr(b, 'e')) {                   /* very small: as many places as the display has */
        snprintf(b, sizeof(b), "%.*f", DIGITS - 2, v);
        size_t n = strlen(b);
        while (n > 1 && b[n - 1] == '0')
            b[--n] = 0;
        if (b[n - 1] == '.')
            b[--n] = 0;
    }
    if (!strcmp(b, "-0"))
        strcpy(b, "0");
    snprintf(display, sizeof(display), "%.*s", DIGITS + 2, b);
}

static double apply(double a, int o, double b)
{
    switch (o) {
    case K_ADD: return a + b;
    case K_SUB: return a - b;
    case K_MUL: return a * b;
    case K_DIV: return b == 0 ? NAN : a / b;
    }
    return b;
}

static void key(int k)
{
    if (error && k != K_C)
        return;
    if (k >= K_7 && k <= K_3 && labels[k][0] >= '0' && labels[k][0] <= '9')
        goto digit;
    switch (k) {
    case K_0:
    digit: {
        if (!entering) {
            strcpy(display, "0");
            entering = 1, has_point = 0;
        }
        size_t n = strlen(display), digits = 0;
        for (size_t i = 0; i < n; i++)
            digits += display[i] >= '0' && display[i] <= '9';
        if (digits >= DIGITS)
            return;
        if (!strcmp(display, "0"))
            display[0] = 0, n = 0;
        else if (!strcmp(display, "-0"))
            display[1] = 0, n = 1;
        display[n] = labels[k][0];
        display[n + 1] = 0;
        entry = atof(display);
        return;
    }
    case K_POINT:
        if (!entering) {
            strcpy(display, "0");
            entering = 1, has_point = 0;
        }
        if (!has_point) {
            strcat(display, ".");
            has_point = 1;
        }
        return;
    case K_SIGN:
        if (entering) {
            if (display[0] == '-')
                memmove(display, display + 1, strlen(display));
            else if (strlen(display) < sizeof(display) - 1) {
                memmove(display + 1, display, strlen(display) + 1);
                display[0] = '-';
            }
            entry = atof(display);
        } else {
            acc = -atof(display);
            show_number(acc);
            entry = acc;
        }
        return;
    case K_ADD: case K_SUB: case K_MUL: case K_DIV:
        if (entering || !op)
            acc = op ? apply(acc, op, atof(display)) : atof(display);
        op = k;
        entering = 0;
        show_number(acc);
        return;
    case K_EQ:
        if (op) {
            double b = entering ? atof(display) : entry;
            entry = b;
            acc = apply(acc, op, b);
            show_number(acc);
            op = 0;
        }
        entering = 0;
        printf("CALC: = %s\n", display);
        fflush(stdout);
        return;
    case K_PCT:                             /* a per cent of what waits: 200 + 10 % = 220 */
        if (op) {
            double b = acc * atof(display) / 100.0;
            show_number(b);
            entry = b;
            entering = 0;
            acc = apply(acc, op, b);
            show_number(acc);
            op = 0;
        } else {
            show_number(atof(display) / 100.0);
            entering = 0;
        }
        return;
    case K_C:
        acc = entry = 0;
        op = entering = has_point = error = 0;
        strcpy(display, "0");
        return;
    case K_CE:
        strcpy(display, "0");
        entering = 1, has_point = 0;
        return;
    case K_MC:
        memory = 0;
        break;
    case K_MR:
        show_number(memory);
        entering = 0;
        entry = memory;
        if (!op)
            acc = memory;
        break;
    case K_MPLUS:
        memory += atof(display);
        entering = 0;
        break;
    case K_MMINUS:
        memory -= atof(display);
        entering = 0;
        break;
    }
    snprintf(mem_mark, sizeof(mem_mark), "%s", memory != 0 ? "M" : "");
}

/* ---- the window ---------------------------------------------------------------------------- */

static void build(void)
{
    short w = (short)(2 * GAP + COLS * BW + (COLS - 1) * GAP), top = 2 * GAP + 30;
    short h = (short)(top + ROWS * BH + (ROWS - 1) * GAP + GAP);
    tree[O_ROOT] = (OBJECT){ -1, O_DISPLAY, (short)(O_KEY0 + NKEYS - 1), G_BOX, 0, 0, { .index = 0x1170 }, 0, 0, w, h };
    te_display = (TEDINFO){ display, "", "", IBM, 0, TE_RIGHT, 0x1180, 0, 1, (short)sizeof(display), 1 };
    tree[O_DISPLAY] = (OBJECT){ O_MEM, -1, -1, G_BOXTEXT, 0, 0, { .tedinfo = &te_display }, GAP, GAP,
                                (short)(w - 2 * GAP), 30 };
    te_mem = (TEDINFO){ mem_mark, "", "", SMALL, 0, TE_LEFT, 0x1180, 0, 0, 4, 1 };
    tree[O_MEM] = (OBJECT){ O_KEY0, -1, -1, G_TEXT, 0, 0, { .tedinfo = &te_mem }, GAP + 4, GAP + 2, 16, 10 };
    for (int k = 0; k < NKEYS; k++) {
        short x = (short)(GAP + (k % COLS) * (BW + GAP)), y = (short)(top + (k / COLS) * (BH + GAP));
        unsigned short flags = OF_SELECTABLE | OF_EXIT | (k == K_EQ ? OF_DEFAULT : 0) |
                               (k == NKEYS - 1 ? OF_LASTOB : 0);
        tree[O_KEY0 + k] = (OBJECT){ (short)(k + 1 < NKEYS ? O_KEY0 + k + 1 : O_ROOT), -1, -1, G_BUTTON, flags, 0,
                                     { .free_string = (char *)labels[k] }, x, y, BW, BH };
    }
}

static void redraw_display(void)
{
    if (dlg) {
        wdlg_redraw(dlg, NULL, O_DISPLAY, 0);
        wdlg_redraw(dlg, NULL, O_MEM, 0);
    }
}

static short handler(DIALOG *d, EVNT *ev, short obj, short clicks, void *data)
{
    (void)d, (void)clicks, (void)data;
    if (obj == HNDL_CLSD)
        return 0;                           /* the closer: the window goes, the accessory stays */
    if (obj == HNDL_EDCH || obj < 0)
        return 1;
    if (obj >= O_KEY0 && obj < O_KEY0 + NKEYS) {
        tree[obj].ob_state &= (unsigned short)~OS_SELECTED;
        wdlg_redraw(dlg, NULL, obj, 0);
        key(obj - O_KEY0);
        redraw_display();
    }
    (void)ev;
    return 1;
}

static void open_window(void)
{
    if (dlg) {
        wind_set(wdlg_get_handle(dlg), WF_TOP, 0, 0, 0, 0);
        return;
    }
    build();
    dlg = wdlg_create(handler, tree, NULL, 0, NULL, 0);
    if (dlg && wdlg_open(dlg, _(" Calculator "), NAME | MOVER | CLOSER, wx, wy, 0, NULL) <= 0) {
        wdlg_delete(dlg);
        dlg = NULL;
    }
}

static void close_window(void)
{
    if (!dlg)
        return;
    wdlg_close(dlg, &wx, &wy);
    wdlg_delete(dlg);
    dlg = NULL;
}

/* a key typed while the window is on top */
static int typed(short ks)
{
    int c = ks & 0xFF, scan = (ks >> 8) & 0xFF;
    static const char digits[] = "0123456789";
    static const int dk[10] = { K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9 };
    const char *p = c ? strchr(digits, c) : NULL;
    if (p)
        return dk[p - digits];
    switch (c) {
    case '+': return K_ADD;
    case '-': return K_SUB;
    case '*': case 'x': case 'X': return K_MUL;
    case '/': return K_DIV;
    case '=': case '\r': return K_EQ;
    case '.': case ',': return K_POINT;
    case '%': return K_PCT;
    case 27: return K_C;
    case 8: return K_CE;
    }
    return scan == 0x72 ? K_EQ : -1;        /* the keypad's Enter */
}

int main(void)
{
    short ap = appl_init();
    if (ap < 0)
        return 1;
    short id = menu_register(ap, _("Calculator"));      /* the AES puts the two spaces before it */
    /* the fonts loaded now, while nothing waits for them (FreeType reads each file: seconds on a card), so
     * the window's first drawing is at once; the process's own, every workstation of it sharing them */
    short wc, hc, wb, hb, in[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, out[57];
    short vh = graf_handle(&wc, &hc, &wb, &hb);
    v_opnvwk(in, &vh, out);
    if (vh > 0) {
        vst_load_fonts(vh, 0);
        v_clsvwk(vh);
    }
    for (;;) {
        EVNT ev;
        memset(&ev, 0, sizeof(ev));
        ev.mwhich = evnt_multi(MU_MESAG | MU_BUTTON | MU_KEYBD, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, ev.msg, 0,
                               &ev.mx, &ev.my, &ev.mbutton, &ev.kstate, &ev.key, &ev.mclicks);
        if ((ev.mwhich & MU_MESAG) && ev.msg[0] == AC_OPEN && (ev.msg[4] == id || id < 0)) {
            open_window();
            continue;
        }
        if ((ev.mwhich & MU_MESAG) && ev.msg[0] == AC_CLOSE) {
            dlg = NULL;                     /* its window is gone already */
            continue;
        }
        if ((ev.mwhich & MU_MESAG) && ev.msg[0] == AP_TERM)
            break;
        if (!dlg)
            continue;
        short top = 0, d;
        wind_get(0, WF_TOP, &top, &d, &d, &d);
        if ((ev.mwhich & MU_KEYBD) && top == wdlg_get_handle(dlg)) {
            int k = typed(ev.key);
            if (k >= 0) {
                key(k);
                redraw_display();
                ev.mwhich &= ~MU_KEYBD;
            }
        }
        if (!wdlg_evnt(dlg, &ev))
            close_window();
    }
    close_window();
    appl_exit();
    return 0;
}
