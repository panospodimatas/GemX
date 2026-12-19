/* GemX -- the console window, CONSOLE.PRG (G6b2, design.md D59, D61,
 * D72).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * CONSOLE [/T] [/W] [program [arguments]]
 * CONSOLE [/W] /M fd program
 *
 * A DOS or TOS program -- the bare-metal edition: COMMAND.PRG when none is named (COMSPEC,
 * else C:\COMMAND.PRG); GemX: bash, below -- on a pseudo-console of its own (238h,
 * D61), as SSHD.PRG runs a session's, in a GEM window: what it prints
 * drawn in cells of the system font (Unifont, 8x16, D97), the keys typed
 * in the window given to it as a keyboard gives them (a character, or 0
 * and the scan code), the window's size the console's (440Ch, 035Fh).
 * It understands TOS's VT52 escapes and the ANSI ones a program on an SSH
 * terminal writes: the cursor moved, the screen and lines cleared, the
 * colours.  The program's end closes the window -- with /W after a key,
 * so that what it printed can be read (the Desktop's way to run a console
 * program, D116, or a .BAT); the closer ends the program.
 *
 * /T keeps its window, its cells' characters and what it did in
 * "*CONSOLE" (conshm.h) for the Desktop's gate.
 *
 * /M fd: a terminal made by the program itself, fd its master (inherited) -- GEM68's, for a TOS program
 * with a .PRG name that writes before it is a GEM program (gem68/bios.c console_window); the program is
 * the one that started this (its parent), named only for the title, and its end is the master's EOF.
 *
 * The bare-metal edition (C9b4b): the program is its console (COMSPEC; GemX: EmuCon, /bin/emucon) when none is
 * named and COMSPEC says none, on a PTY: of its own (Fopen, its slave
 * Fcntl FPTYSLAVE, sized with FPTYSIZE), as SSHD.PRG runs a session's,
 * its size in COLUMNS and LINES too.  A key with no character goes to it
 * as 0 and the scan code, which the bare-metal edition's ptys take.
 *
 * The mouse is a terminal's, xterm's: a program that asks for it (ESC [ ?
 * 1000 h, 1002 h, 1003 h; 1006 h for the SGR form -- tvision does) gets
 * the pointer over the window's cells as reports among its keys, ESC [ <
 * button ; column ; row M (m when let go), as an SSH client's terminal
 * sends them through SSHD.PRG.  Sequences of ANSI's that are not drawn
 * (xterm's modes, OSC strings ...) are skipped, not printed.
 *
 * GemX (N6g): the program is the user's shell (SHELL, else
 * /System/bin/bash, a login shell) when none is named, on a
 * pseudo-terminal (openpty, as sshd): its own session, the terminal its
 * controlling one, TERM=xterm, in HOME; the window's size is the
 * terminal's (TIOCSWINSZ, which signals SIGWINCH).  A key is sent as an
 * xterm sends it: a character in UTF-8 (the key's Unicode, or its byte in
 * GemX's PC code page, CODEPAGE), the arrows, Home, End, Insert, Delete, the page keys
 * and F1-F10 as their escape sequences.  Its menu bar: Console (About),
 * File with New Window (another of the user's shell), New EmuCon Window
 * (/bin/emucon, the bare-metal edition's console on the system's paths, D12) and Close.
 */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <pty.h>           /* GemX: openpty (musl's libc) */
#include <utmp.h>          /* login_tty */
#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <osbind.h>

#include <aes.h>
#include <libintl.h>
#include <vdi.h>
#include "conshm.h"
#include "theme.h"         /* N7j: INPUT.INF's blink; B14b: the font and colour scheme */
#include "look.h"          /* B14b: the theme in force, read again on AP_THEME */
#include "../lib/sys/gemsys.h"
#include "codepages.h"     /* the Atari character sets (the keys' characters) */

#define _(s)        dgettext("aes", s)          /* the menu's words, in the language of the day */

static int CW = 8, CH = 16;                 /* a cell: the system font's, 8x16; B14b: the person's mono-font's own */
#define MAXC            CON_COLS
#define MAXR            CON_ROWS
#define WKIND           (NAME | CLOSER | FULLER | MOVER | SIZER)

struct cell {
    uint32_t ch;                            /* a character (Unicode) */
    uint8_t fg, bg;                         /* pens */
};

static short ap, vh, win;
static GRECT work;
static struct cell grid[MAXR][MAXC];
static int cols = 80, rows = 24, cx, cy, saved_x, saved_y;
static uint8_t fg = 1, bg = 0, rev;         /* the pens written with; reversed */
static int fgc = -1, bgc = -1;              /* the colours asked for (0-255, or a pen 256 + n for 24-bit; -1 the default) */
static int bold, blink;                     /* SGR 1: the foreground's bright ones; 5: the background's (the PC's blink bit) */
static int cursor_on = 1;
static int blink_on = 1, blink_hidden;     /* N7j: the cursor blinks (INPUT.INF's blink, AP_INPUT), now off */
static long long blink_at;
static int mouse_on;                        /* the program asked for the mouse's reports (xterm 1000, 1002, 1003) */
static int mouse_btn, mouse_drag, mouse_any, mouse_sgr; /* 1000, 1002, 1003 and 1006 asked for */
static int alt_screen;                      /* xterm's alternate screen asked for (47, 1047, 1049): a whole-screen
                                             * program's -- less, man, nano -- the wheel its arrow keys */
static int app_cursor;                      /* DECCKM (1): the arrows, Home and End ESC O x, as terminfo's xterm says
                                             * them (less, vim), not ESC [ x */
static int fed_x = -1, fed_y = -1, fed_b;   /* the cell and the buttons last reported */
static short last_mb;                       /* the buttons as evnt_multi last said */
static int maker = -1;                     /* the pseudo-terminal's master */
static pid_t child = -1;
static struct con_shm *T;
static void *shm_at;
static char title[160];
static int testing;                         /* /T */
static int login_shell;                         /* the program a login shell (argv[0] "-bash") */
static int shm_private;                     /* T our own, not shared: another console has "*CONSOLE" */
static char self_path[256];                 /* this program's path, for New Window */
#define DEFAULT_SHELL   "/System/bin/bash"
#define EMUCON          "/System/GEM/bin/EmuCon"     /* GemX */

/* The PC's colours and xterm's 256 (D136), as pens 16 to 255: the PC's sixteen, in ANSI's order (0 black, 1 red,
 * 2 green, 3 yellow -- the PC's brown --, 4 blue, 5 magenta, 6 cyan, 7 white, 8 to 15 their bright ones), at pens
 * 16-31; xterm's 6 by 6 by 6 cube (16-231) at 32-247; its 24 greys (232-255) in eight steps, 248-255.  The pens are
 * set, in GEM's 0-1000, the first time a program names a colour (the screen's palette is shared: pens 0-15 are the
 * system's and are not touched).  24-bit colours are the nearest of these. */
static const short pc_rgb[16][3] = {
    { 0, 0, 0 }, { 667, 0, 0 }, { 0, 667, 0 }, { 667, 333, 0 }, { 0, 0, 667 }, { 667, 0, 667 }, { 0, 667, 667 },
    { 667, 667, 667 }, { 333, 333, 333 }, { 1000, 333, 333 }, { 333, 1000, 333 }, { 1000, 1000, 333 },
    { 333, 333, 1000 }, { 1000, 333, 1000 }, { 333, 1000, 1000 }, { 1000, 1000, 1000 },
};
static const short cube_level[6] = { 0, 373, 529, 686, 843, 1000 };
static int pal_ready;
/* B14b: the person's colour scheme (THEME.INF's colors, its term.* keys) over today's look: the ground and ink
 * pens 0 and 1, the cursor's pen CURSOR_PEN, the PC's sixteen pens 16-31.  Only on a screen of more than 8 planes
 * (truecolor: the pens are this program's own; an indexed screen's 0-15 are the system's palette). */
#define CURSOR_PEN      15
static struct theme_colors scheme;
static int scheme_on, own_pens;

static short level(unsigned char c)                 /* a byte as GEM's 0-1000 */
{
    return (short)((c * 1000 + 127) / 255);
}

static void pen_set(short pen, struct theme_rgba c)
{
    short rgb[3] = { level(c.r), level(c.g), level(c.b) };
    vs_color(vh, pen, rgb);
}

static void ensure_pal(void)
{
    if (pal_ready)
        return;
    pal_ready = 1;
    short rgb[3];
    for (int i = 0; i < 16; i++) {
        rgb[0] = pc_rgb[i][0], rgb[1] = pc_rgb[i][1], rgb[2] = pc_rgb[i][2];
        if (scheme_on)
            pen_set((short)(16 + i), scheme.term[i]);
        else
            vs_color(vh, (short)(16 + i), rgb);
    }
    for (int i = 0; i < 216; i++) {
        rgb[0] = cube_level[i / 36], rgb[1] = cube_level[i / 6 % 6], rgb[2] = cube_level[i % 6];
        vs_color(vh, (short)(32 + i), rgb);
    }
    for (int g = 0; g < 8; g++) {
        short v = (short)((8 + 10 * g * 3) * 1000 / 255);
        rgb[0] = rgb[1] = rgb[2] = v;
        vs_color(vh, (short)(248 + g), rgb);
    }
}

/* the pen of colour i of xterm's 256 (0-15 the PC's) */
static uint8_t pen_256(int i)
{
    ensure_pal();
    if (i < 16)
        return (uint8_t)(16 + i);
    if (i < 232)
        return (uint8_t)(32 + (i - 16));
    return (uint8_t)(248 + (i - 232) / 3);
}

/* the nearest of the cube and the greys to r, g, b (0-255): 24-bit colour */
static uint8_t pen_rgb24(int r, int g, int b)
{
    static const int lv[6] = { 0, 95, 135, 175, 215, 255 };
    int best = 0, bi = 0, bd = 1 << 30;
    for (int i = 0; i < 6; i++)
        if (abs(lv[i] - r) < abs(lv[best] - r))
            best = i;
    int ri = best, gi = 0, bj = 0;
    for (int i = 0; i < 6; i++) {
        if (abs(lv[i] - g) < abs(lv[gi] - g))
            gi = i;
        if (abs(lv[i] - b) < abs(lv[bj] - b))
            bj = i;
    }
    int cr = lv[ri] - r, cg = lv[gi] - g, cb = lv[bj] - b;
    bd = cr * cr + cg * cg + cb * cb;
    bi = 16 + 36 * ri + 6 * gi + bj;
    for (int s = 0; s < 8; s++) {            /* the greys: 8 + 30 s */
        int v = 8 + 30 * s, dr = v - r, dg = v - g, db = v - b, d = dr * dr + dg * dg + db * db;
        if (d < bd)
            bd = d, bi = 232 + 3 * s;
    }
    return pen_256(bi);
}

/* ---- the cells ----------------------------------------------------------------------- */

static void clear_cells(int r0, int c0, int r1, int c1)  /* r0,c0 .. r1,c1 inclusive, row by row */
{
    for (int r = r0; r <= r1 && r < rows; r++)
        for (int c = r == r0 ? c0 : 0; c < cols && (r < r1 || c <= c1); c++)
            grid[r][c] = (struct cell){ ' ', fg, bg };
}

static void scroll_up(void)
{
    memmove(&grid[0], &grid[1], sizeof(grid[0]) * (size_t)(rows - 1));
    for (int c = 0; c < MAXC; c++)
        grid[rows - 1][c] = (struct cell){ ' ', fg, bg };
}

static void note(void)
{
    if (!T)
        return;
    T->cols = cols, T->rows = rows, T->cx = cx, T->cy = cy;
    T->mouse_on = mouse_on;
    for (int r = 0; r < rows && r < CON_ROWS; r++) {
        for (int c = 0; c < cols && c < CON_COLS; c++) {
            uint32_t ch = grid[r][c].ch;
            T->text[r][c] = ch >= 32 && ch < 127 ? (char)ch : '?';
            T->pen_fg[r][c] = grid[r][c].fg, T->pen_bg[r][c] = grid[r][c].bg;
        }
        T->text[r][cols < CON_COLS ? cols : CON_COLS] = 0;
    }
}

/* ---- drawing ------------------------------------------------------------------------- */

static int isect(GRECT a, GRECT b, GRECT *o)
{
    short x0 = a.g_x > b.g_x ? a.g_x : b.g_x, y0 = a.g_y > b.g_y ? a.g_y : b.g_y;
    short x1 = a.g_x + a.g_w < b.g_x + b.g_w ? a.g_x + a.g_w : b.g_x + b.g_w;
    short y1 = a.g_y + a.g_h < b.g_y + b.g_h ? a.g_y + a.g_h : b.g_y + b.g_h;
    if (x1 <= x0 || y1 <= y0)
        return 0;
    *o = (GRECT){ x0, y0, (short)(x1 - x0), (short)(y1 - y0) };
    return 1;
}

static int utf8(uint32_t c, char *o)
{
    if (c < 0x80)
        return o[0] = (char)c, 1;
    if (c < 0x800)
        return o[0] = (char)(0xC0 | c >> 6), o[1] = (char)(0x80 | (c & 63)), 2;
    if (c < 0x10000)
        return o[0] = (char)(0xE0 | c >> 12), o[1] = (char)(0x80 | ((c >> 6) & 63)),
               o[2] = (char)(0x80 | (c & 63)), 3;
    return o[0] = (char)(0xF0 | c >> 18), o[1] = (char)(0x80 | ((c >> 12) & 63)),
           o[2] = (char)(0x80 | ((c >> 6) & 63)), o[3] = (char)(0x80 | (c & 63)), 4;
}

/* rows r0..r1 drawn inside c: each run of one colour pair, its ground then its text */
static void draw_rows(int r0, int r1, GRECT c)
{
    short clip[4] = { c.g_x, c.g_y, (short)(c.g_x + c.g_w - 1), (short)(c.g_y + c.g_h - 1) };
    vs_clip(vh, 1, clip);
    /* the work area past the cells: white */
    short gp[4] = { (short)(work.g_x + cols * CW), work.g_y, (short)(work.g_x + work.g_w - 1),
                    (short)(work.g_y + work.g_h - 1) };
    vsf_color(vh, 0);
    if (gp[0] <= gp[2])
        vr_recfl(vh, gp);
    short gb[4] = { work.g_x, (short)(work.g_y + rows * CH), (short)(work.g_x + work.g_w - 1),
                    (short)(work.g_y + work.g_h - 1) };
    if (gb[1] <= gb[3])
        vr_recfl(vh, gb);
    for (int r = r0; r <= r1 && r < rows; r++) {
        short y = (short)(work.g_y + r * CH);
        if (y > c.g_y + c.g_h || y + CH < c.g_y)
            continue;
        for (int c0 = 0; c0 < cols;) {
            int c1 = c0;
            while (c1 < cols && grid[r][c1].fg == grid[r][c0].fg && grid[r][c1].bg == grid[r][c0].bg)
                c1++;
            short p[4] = { (short)(work.g_x + c0 * CW), y, (short)(work.g_x + c1 * CW - 1), (short)(y + CH - 1) };
            vsf_color(vh, grid[r][c0].bg);
            vr_recfl(vh, p);
            char s[MAXC * 4 + 1];
            int n = 0, any = 0;
            for (int k = c0; k < c1; k++) {
                uint32_t ch = grid[r][k].ch;
                any |= ch != ' ';
                n += utf8(ch >= 32 ? ch : ' ', s + n);
            }
            s[n] = 0;
            if (any) {
                vst_color(vh, grid[r][c0].fg);
                v_gtext(vh, (short)(work.g_x + c0 * CW), y, s);
            }
            c0 = c1;
        }
    }
    /* the cursor: its cell inverted -- B14b: a scheme's term.cursor, its cell in that colour, its character in the
     * cell's ground */
    if (cursor_on && !blink_hidden && cy >= r0 && cy <= r1 && cx < cols) {
        short p[4] = { (short)(work.g_x + cx * CW), (short)(work.g_y + cy * CH), (short)(work.g_x + cx * CW + CW - 1),
                       (short)(work.g_y + cy * CH + CH - 1) };
        if (own_pens && scheme.term_cursor_set) {
            char s[5];
            uint32_t ch = grid[cy][cx].ch;
            vsf_color(vh, CURSOR_PEN);
            vr_recfl(vh, p);
            s[utf8(ch >= 32 ? ch : ' ', s)] = 0;
            vst_color(vh, grid[cy][cx].bg);
            v_gtext(vh, p[0], p[1], s);
        } else {
            vswr_mode(vh, MD_XOR);
            vsf_color(vh, 1);
            vr_recfl(vh, p);
            vswr_mode(vh, MD_TRANS);
        }
    }
    vs_clip(vh, 0, clip);
}

/* rows r0..r1 drawn where the window is seen, inside a */
static void redraw(int r0, int r1, GRECT a)
{
    GRECT v, c;
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    wind_get(win, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    while (v.g_w && v.g_h) {
        if (isect(v, a, &c) && isect(c, work, &c))
            draw_rows(r0, r1, c);
        wind_get(win, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

/* ---- what the program prints ----------------------------------------------------------- */

static int dirty0 = MAXR, dirty1 = -1;      /* the rows changed since drawn */

static void touch(int r)
{
    if (r < dirty0)
        dirty0 = r;
    if (r > dirty1)
        dirty1 = r;
}

static void newline(void)
{
    if (cy + 1 < rows) {
        cy++;
    } else {
        scroll_up();
        dirty0 = 0, dirty1 = rows - 1;
    }
}

static void put_char(uint32_t ch)
{
    if (cx >= cols) {                       /* wrapped */
        cx = 0;
        newline();
    }
    grid[cy][cx] = (struct cell){ ch, rev ? bg : fg, rev ? fg : bg };
    touch(cy);
    cx++;
}

static enum { ST_NORMAL, ST_ESC, ST_CSI, ST_VT52_Y1, ST_VT52_Y2, ST_VT52_FG, ST_VT52_BG, ST_STR, ST_STR_ESC,
              ST_DESIG } state;
/* xterm's character sets (X28g): ESC ( c and ESC ) c name G0's and G1's, SO and SI choose between them; '0', DEC's
 * line drawing, the one not ASCII here (a terminfo's sgr0, ESC ( B ESC [ m, S-Lang's on 32-bit ARM, and its smacs) */
static int desig, shifted;
static uint8_t graphics[2];
static const uint16_t dec_graphics[32] = {     /* 0x5F-0x7E */
    0x00A0, 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0x00B0, 0x00B1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C,
    0x2514, 0x253C, 0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, 0x252C, 0x2502, 0x2264, 0x2265,
    0x03C0, 0x2260, 0x00A3, 0x00B7 };
static int par[16], npar, priv, other, y52;  /* other: ESC [ > ..., ESC [ = ... -- one not ours, skipped */
static uint32_t u8;                         /* a UTF-8 character being read */
static int u8left;

/* the pens for the colours asked for: SGR 1 brightens a foreground of the PC's eight, 5 a background's */
static void pens(void)
{
    if (fgc < 0)
        fg = 1;
    else if (fgc >= 256)
        fg = (uint8_t)(fgc - 256);
    else
        fg = pen_256(fgc < 8 && bold ? fgc + 8 : fgc);
    if (bgc < 0)
        bg = 0;
    else if (bgc >= 256)
        bg = (uint8_t)(bgc - 256);
    else
        bg = pen_256(bgc < 8 && blink ? bgc + 8 : bgc);
}

static void sgr(void)
{
    if (!npar)
        par[npar++] = 0;
    for (int k = 0; k < npar; k++) {
        int p = par[k];
        if (p == 0)
            fgc = bgc = -1, bold = blink = 0, rev = 0;
        else if (p == 1)
            bold = 1;
        else if (p == 22)
            bold = 0;
        else if (p == 5 || p == 6)
            blink = 1;
        else if (p == 25)
            blink = 0;
        else if (p == 7)
            rev = 1;
        else if (p == 27)
            rev = 0;
        else if (p >= 30 && p <= 37)
            fgc = p - 30;
        else if (p >= 90 && p <= 97)
            fgc = p - 90 + 8;
        else if (p == 39)
            fgc = -1;
        else if (p >= 40 && p <= 47)
            bgc = p - 40;
        else if (p >= 100 && p <= 107)
            bgc = p - 100 + 8;
        else if (p == 49)
            bgc = -1;
        else if (p == 38 || p == 48) {       /* 38;5;n and 38;2;r;g;b (48 the background) */
            int c = -1;
            if (k + 2 < npar && par[k + 1] == 5) {
                c = par[k + 2] & 255;
                k += 2;
            } else if (k + 4 < npar && par[k + 1] == 2) {
                c = 256 + pen_rgb24(par[k + 2] & 255, par[k + 3] & 255, par[k + 4] & 255);
                k += 4;
            } else {
                break;
            }
            if (p == 38)
                fgc = c;
            else
                bgc = c;
        }
    }
    pens();
}

static int arg(int k, int dflt)
{
    return k < npar && par[k] > 0 ? par[k] : dflt;
}

static void at(int x, int y)
{
    touch(cy);
    cx = x < 0 ? 0 : x >= cols ? cols - 1 : x;
    cy = y < 0 ? 0 : y >= rows ? rows - 1 : y;
    touch(cy);
}

static void csi(uint8_t f)
{
    switch (f) {
    case 'A': at(cx, cy - arg(0, 1)); break;
    case 'B': at(cx, cy + arg(0, 1)); break;
    case 'C': at(cx + arg(0, 1), cy); break;
    case 'D': at(cx - arg(0, 1), cy); break;
    case 'H':
    case 'f': at(arg(1, 1) - 1, arg(0, 1) - 1); break;
    case 'J':
        if (arg(0, 0) == 2 || (npar && par[0] == 2))
            clear_cells(0, 0, rows - 1, cols - 1);
        else if (npar && par[0] == 1)
            clear_cells(0, 0, cy, cx);
        else
            clear_cells(cy, cx, rows - 1, cols - 1);
        dirty0 = 0, dirty1 = rows - 1;
        break;
    case 'K':
        if (npar && par[0] == 2)
            clear_cells(cy, 0, cy, cols - 1);
        else if (npar && par[0] == 1)
            clear_cells(cy, 0, cy, cx);
        else
            clear_cells(cy, cx, cy, cols - 1);
        touch(cy);
        break;
    case 'G': at(arg(0, 1) - 1, cy); break;
    case 'd': at(cx, arg(0, 1) - 1); break;
    case 'E': at(0, cy + arg(0, 1)); break;
    case 'F': at(0, cy - arg(0, 1)); break;
    case 'X':                               /* characters erased, the cursor staying */
        clear_cells(cy, cx, cy, cx + arg(0, 1) - 1 < cols - 1 ? cx + arg(0, 1) - 1 : cols - 1);
        touch(cy);
        break;
    case 'P':                               /* characters deleted, the rest of the line drawn left */
    case '@': {                             /* blanks inserted, the rest drawn right */
        int n = arg(0, 1), left = cols - cx;
        if (n > left)
            n = left;
        if (f == 'P')
            memmove(&grid[cy][cx], &grid[cy][cx + n], sizeof(grid[0][0]) * (size_t)(left - n));
        else
            memmove(&grid[cy][cx + n], &grid[cy][cx], sizeof(grid[0][0]) * (size_t)(left - n));
        if (f == 'P')
            clear_cells(cy, cols - n, cy, cols - 1);
        else
            clear_cells(cy, cx, cy, cx + n - 1);
        touch(cy);
        break;
    }
    case 'L':                               /* lines inserted at the cursor's, those below moved down */
    case 'M': {                             /* lines deleted there, those below moved up */
        int n = arg(0, 1), left = rows - cy;
        if (n > left)
            n = left;
        if (f == 'M')
            memmove(&grid[cy], &grid[cy + n], sizeof(grid[0]) * (size_t)(left - n));
        else
            memmove(&grid[cy + n], &grid[cy], sizeof(grid[0]) * (size_t)(left - n));
        if (f == 'M')
            clear_cells(rows - n, 0, rows - 1, cols - 1);
        else
            clear_cells(cy, 0, cy + n - 1, cols - 1);
        dirty0 = cy, dirty1 = rows - 1;
        break;
    }
    case 'm': sgr(); break;
    case 's':                               /* ESC [ ? n s, xterm's saving a mode: not the cursor's */
        if (!priv)
            saved_x = cx, saved_y = cy;
        break;
    case 'u': at(saved_x, saved_y); break;
    case 'h':
    case 'l':
        for (int k = 0; priv && k < npar; k++) {
            int on = f == 'h';
            if (par[k] == 25)
                cursor_on = on, touch(cy);
            else if (par[k] == 1000)        /* a program wants the mouse: xterm's reports (D136) */
                mouse_btn = on;
            else if (par[k] == 1002)
                mouse_drag = on;
            else if (par[k] == 1003)
                mouse_any = on;
            else if (par[k] == 1006)
                mouse_sgr = on;
            else if (par[k] == 47 || par[k] == 1047 || par[k] == 1049)
                alt_screen = on;
            else if (par[k] == 1)
                app_cursor = on;
        }
        mouse_on = mouse_btn || mouse_drag || mouse_any;
        if (!mouse_on)
            fed_x = fed_y = -1, fed_b = 0;
        break;
    }
}

/* VT52's, TOS's console: ST_ESC and a letter */
static void vt52(uint8_t c)
{
    state = ST_NORMAL;
    switch (c) {
    case 'A': at(cx, cy - 1); break;
    case 'B': at(cx, cy + 1); break;
    case 'C': at(cx + 1, cy); break;
    case 'D': at(cx - 1, cy); break;
    case 'E': clear_cells(0, 0, rows - 1, cols - 1), at(0, 0), dirty0 = 0, dirty1 = rows - 1; break;
    case 'H': at(0, 0); break;
    case 'I':
        if (cy > 0)
            at(cx, cy - 1);
        break;
    case 'J': clear_cells(cy, cx, rows - 1, cols - 1), dirty0 = cy, dirty1 = rows - 1; break;
    case 'K': clear_cells(cy, cx, cy, cols - 1), touch(cy); break;
    case 'Y': state = ST_VT52_Y1; break;
    case 'b': state = ST_VT52_FG; break;
    case 'c': state = ST_VT52_BG; break;
    case 'd': clear_cells(0, 0, cy, cx), dirty0 = 0, dirty1 = cy; break;
    case 'e': cursor_on = 1, touch(cy); break;
    case 'f': cursor_on = 0, touch(cy); break;
    case 'j': saved_x = cx, saved_y = cy; break;
    case 'k': at(saved_x, saved_y); break;
    case 'l': clear_cells(cy, 0, cy, cols - 1), at(0, cy); break;
    case 'o': clear_cells(cy, 0, cy, cx), touch(cy); break;
    case 'p': rev = 1; break;
    case 'q': rev = 0; break;
    case '[': state = ST_CSI, npar = 0, priv = 0, other = 0, memset(par, 0, sizeof(par)); break;
    case '(': case ')': case '*': case '+': case '-': case '.': case '/':   /* a character set named: its letter next */
    case '#': case '%': case ' ':           /* DEC's line sizes, ISO 2022's UTF-8, ANSI's conformance: skipped */
        desig = c == '(' ? 0 : c == ')' ? 1 : -1, state = ST_DESIG;
        break;
    case ']':                               /* ANSI's strings, OSC, DCS, APC, PM: skipped to BEL or ESC \ */
    case 'P':
    case '_':
    case '^': state = ST_STR; break;
    }
}

static void feed(uint8_t c)
{
    switch (state) {
    case ST_ESC:
        vt52(c);
        return;
    case ST_CSI:
        if (c == '?') {
            priv = 1;
        } else if (c >= '0' && c <= '9') {
            if (!npar)
                npar = 1;
            par[npar - 1] = par[npar - 1] * 10 + (c - '0');
        } else if (c == ';' || c == ':') {
            if (!npar)
                npar = 1;
            if (npar < 16)
                npar++;
        } else if ((c >= '<' && c <= '>') || (c >= 0x20 && c <= 0x2F)) {
            other = 1;                      /* xterm's and kitty's own (ESC [ > 4 ; 1 m ...) */
        } else if (c >= 0x40 && c <= 0x7E) {
            state = ST_NORMAL;
            if (!other)
                csi(c);
        } else if (c == 0x1B) {
            state = ST_ESC;                 /* cut short */
        }
        return;
    case ST_STR:
        if (c == 7)
            state = ST_NORMAL;
        else if (c == 0x1B)
            state = ST_STR_ESC;
        return;
    case ST_STR_ESC:
        state = c == '\\' ? ST_NORMAL : ST_STR;
        return;
    case ST_DESIG:
        if (c >= 0x20 && c <= 0x2F)         /* more of its name (ESC ( % 5) */
            return;
        if (desig >= 0)
            graphics[desig] = c == '0';
        state = ST_NORMAL;
        return;
    case ST_VT52_Y1:
        y52 = c - 32, state = ST_VT52_Y2;
        return;
    case ST_VT52_Y2:
        at(c - 32, y52), state = ST_NORMAL;
        return;
    case ST_VT52_FG:
        fg = (uint8_t)(c & 15), state = ST_NORMAL;
        return;
    case ST_VT52_BG:
        bg = (uint8_t)(c & 15), state = ST_NORMAL;
        return;
    case ST_NORMAL:
        break;
    }
    if (u8left) {                           /* a UTF-8 character's next byte */
        if ((c & 0xC0) == 0x80) {
            u8 = u8 << 6 | (c & 63);
            if (--u8left == 0)
                put_char(u8);
            return;
        }
        u8left = 0;
        put_char('?');
    }
    if (c >= 0xC0 && c < 0xF8) {
        u8left = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        u8 = c & (c >= 0xF0 ? 7 : c >= 0xE0 ? 15 : 31);
        return;
    }
    switch (c) {
    case 27: state = ST_ESC; break;
    case '\r': touch(cy), cx = 0; break;
    case '\n': touch(cy), newline(), touch(cy); break;
    case 8:
        if (cx > 0)
            touch(cy), cx--;
        break;
    case '\t':
        do
            put_char(' ');
        while (cx % 8 && cx < cols);
        break;
    case 14: shifted = 1; break;            /* SO: G1 */
    case 15: shifted = 0; break;            /* SI: G0 */
    case 7:
    case 0:
        break;
    default:
        if (c >= 32)
            put_char(c >= 0x80 ? '?' : graphics[shifted] && c >= 0x5F && c < 0x7F ? dec_graphics[c - 0x5F] : c);
    }
}

/* /T, for the gates (tvision64.py): while the program wants the mouse -- a whole-screen program, tvision's -- each
 * row drawn anew whose text changed, on AUX ("CONSOLE: row 3: ..."), UTF-8, its trailing blanks left out */
static void dump_rows(int r0, int r1)
{
    static char last[MAXR][MAXC * 4 + 1];
    if (!T)                                 /* the gates' (gem0g), always */
        return;
    for (int r = r0; r <= r1 && r < rows; r++) {
        char s[MAXC * 4 + 1];
        int n = 0, end = 0;
        for (int c = 0; c < cols; c++) {
            uint32_t ch = grid[r][c].ch;
            n += utf8(ch >= 32 ? ch : ' ', s + n);
            if (ch != ' ')
                end = n;
        }
        s[end] = 0;
        if (strcmp(s, last[r])) {
            strcpy(last[r], s);
            printf("CONSOLE: row %d: %s\n", r, s);
        }
    }
    fflush(stdout);
}

/* ---- the program ------------------------------------------------------------------------ */

static void set_size(void)
{
    if (maker >= 0) {                       /* the terminal's size: the program gets SIGWINCH */
        struct winsize ws = { (unsigned short)rows, (unsigned short)cols, (unsigned short)(cols * CW),
                              (unsigned short)(rows * CH) };
        ioctl(maker, TIOCSWINSZ, &ws);
    }
}

/* the program on a pseudo-terminal of its own -- its session, the terminal its controlling one,
 * in HOME, TERM=xterm and the size said; args its words, split at blanks */
static int start(const char *path, const char *args)
{
    /* openpty (musl's), as sshd: /dev/ptmx and devpts */
    int slave;
    struct winsize ws = { (unsigned short)rows, (unsigned short)cols, (unsigned short)(cols * CW),
                          (unsigned short)(rows * CH) };
    if (openpty(&maker, &slave, NULL, NULL, &ws) < 0) {
        fprintf(stderr, "CONSOLE: no pseudo-terminal: %s\n", strerror(errno));
        maker = -1;
        return -1;
    }
    fcntl(slave, F_SETFD, FD_CLOEXEC);
    fcntl(maker, F_SETFL, fcntl(maker, F_GETFL) | O_NONBLOCK);
    fcntl(maker, F_SETFD, FD_CLOEXEC);
    set_size();
    char words[256], *argv[24];
    int n = 0;
    const char *b = strrchr(path, '/');
    char zero[96];
    b = b ? b + 1 : path;
    snprintf(zero, sizeof(zero), "%s%s", login_shell ? "-" : "", b);   /* a login shell: "-bash" */
    argv[n++] = zero;
    snprintf(words, sizeof(words), "%s", args ? args : "");
    for (char *w = strtok(words, " "); w && n < 23; w = strtok(NULL, " "))
        argv[n++] = w;
    argv[n] = NULL;
    child = fork();
    if (child == 0) {
        if (login_tty(slave) < 0)           /* its own session, the terminal its controlling one, 0-2 */
            _exit(126);
        const char *home = getenv("HOME");
        if (!home || chdir(home))
            chdir("/");
        char c[16], l[16];
        snprintf(c, sizeof(c), "%d", cols);
        snprintf(l, sizeof(l), "%d", rows);
        setenv("COLUMNS", c, 1);
        setenv("LINES", l, 1);
        setenv("TERM", "xterm", 1);
        setenv("COLORTERM", "truecolor", 1);    /* colours: S-Lang's xterm (mc's) uses them only when it is set; the
                                                 * window takes 16, 256 and 38;2's 24-bit ones */
        /* the terminal speaks UTF-8: its programs too -- mc's line drawing, readline's characters -- when nothing
         * names a UTF-8 character type (a session over SSH has no LANG); the language of their words unchanged */
        const char *lc = getenv("LC_ALL"), *ct = getenv("LC_CTYPE"), *lang = getenv("LANG");
        if (!(lc && *lc) && !(ct && *ct) && !(lang && strstr(lang, "UTF-8")))
            setenv("LC_CTYPE", "en_US.UTF-8", 1);
        signal(SIGPIPE, SIG_DFL);
        execv(path, argv);
        _exit(127);
    }
    close(slave);                           /* the program's alone: its end is the master's EOF */
    return child > 0 ? 0 : -1;
}

/* what the program printed since, read and fed to the screen (rounds of 512 bytes at most); 0 once the pty
 * has hung up or failed */
static long con_bytes;                      /* X11e: read from the program, all told */

static long long ms_now(void)              /* (64-bit: a 32-bit long ends after 24 days) */
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int pump_read(int rounds)
{
    int alive = 1;
    for (int round = 0; round < rounds; round++) {
        struct pollfd p = { (int)maker, POLLIN, 0 };
        if (poll(&p, 1, 0) <= 0)
            break;
        if (!(p.revents & POLLIN)) {
            if (p.revents & (POLLHUP | POLLERR))
                alive = 0;
            break;
        }
        uint8_t b[512];
        ssize_t n = read(maker, b, sizeof(b));
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            break;                          /* none after all */
        if (n <= 0) {                       /* the terminal's other end closed: EOF, or EIO */
            alive = 0;
            break;
        }
        if (T)
            T->bytes += (int32_t)n;
        con_bytes += n;
        for (long k = 0; k < n; k++)
            feed(b[k]);
    }
    return alive;
}

/* what the program printed since: read and drawn; 1 while it runs */
/* the program's end waited for, ms at most, its terminal read meanwhile: 1 when it has ended (st its status).
 * Never a waitpid that blocks: an exiting session leader could drain its controlling terminal (as the
 * NetBSD edition's exit1 did, ttywait) -- what bash writes on its way out (readline's reset, "logout") waits for the master to read it,
 * so a Console waiting without reading waited for ever, its window frozen (the user's, 2026-11-11) */
static int reap(int *st, int ms)
{
    long long until = ms_now() + ms;
    for (;;) {
        pid_t w = waitpid(child, st, WNOHANG);
        if (w == child || (w < 0 && errno == ECHILD))
            return 1;
        if (ms_now() >= until)
            return 0;
        pump_read(64);                      /* the terminal drained (and drawn, if the window stays) */
        usleep(10000);
    }
}

/* the program at its end, as reap: SIGKILL if it does not end in ms; if even that does not end it, the
 * master closed (the carrier dropped: no drain waits on it) and the program left to init */
static void reap_or_kill(int *st, int ms)
{
    if (reap(st, ms))
        return;
    kill(-child, SIGKILL);
    kill(child, SIGKILL);
    if (reap(st, 1000))
        return;
    if (maker >= 0) {
        close(maker);
        maker = -1;
    }
    if (!reap(st, 500))
        *st = SIGKILL;                      /* as killed: what it was told */
}

static int pump(void)
{
    int alive = pump_read(16);
    int st = 0;
    pid_t w = child > 0 ? waitpid(child, &st, WNOHANG) : -1;
    if (w != child && !alive && child > 0) {    /* its terminal hung up: it is ending */
        reap_or_kill(&st, 2000);
        w = child;
    }
    if (w == child) {
        if (T)
            T->exit_code = WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st);
        child = -1;
        alive = 0;
        /* what it wrote after the read above and before its end, still in the pty: read too, or a
         * script's last lines were never drawn (COMMCON's HELLO.BAT, the Desktop's Run) */
        pump_read(64);
    }
    if (T && mouse_on != T->mouse_on) {
        printf("CONSOLE: mouse %s%s%s%s%s\n", mouse_on ? "on" : "off", mouse_btn ? " 1000" : "",
               mouse_drag ? " 1002" : "", mouse_any ? " 1003" : "", mouse_sgr ? " 1006" : "");
        fflush(stdout);
        T->mouse_on = mouse_on;
    }
    if (dirty1 >= dirty0) {
        redraw(dirty0, dirty1, work);
        dump_rows(dirty0, dirty1);
        dirty0 = MAXR, dirty1 = -1;
        note();
    }
    return alive;
}

static void con_send(const void *b, long n)
{
    if (maker >= 0)
        while (n > 0) {
            ssize_t w = write(maker, b, (size_t)n);
            if (w <= 0) {
                if (w < 0 && errno == EAGAIN) {
                    poll(&(struct pollfd){ maker, POLLOUT, 0 }, 1, 50);
                    continue;
                }
                break;
            }
            b = (const char *)b + w, n -= w;
        }
    if (T)
        T->keys++;
}

/* ---- the window ------------------------------------------------------------------------- */

static void layout(void)
{
    wind_get(win, WF_WORKXYWH, &work.g_x, &work.g_y, &work.g_w, &work.g_h);
    int nc = work.g_w / CW, nr = work.g_h / CH;
    nc = nc < 20 ? 20 : nc > MAXC ? MAXC : nc;
    nr = nr < 4 ? 4 : nr > MAXR ? MAXR : nr;
    if (nr < rows && cy >= nr) {            /* smaller: the cursor's row kept, the top let go */
        int up = cy - nr + 1;
        memmove(&grid[0], &grid[up], sizeof(grid[0]) * (size_t)(rows - up));
        cy -= up;
    }
    for (int r = 0; r < MAXR; r++)
        for (int c = (r < rows ? cols : 0); c < MAXC; c++)
            grid[r][c] = (struct cell){ ' ', 1, 0 };
    cols = nc, rows = nr;
    if (cx >= cols)
        cx = cols - 1;
    set_size();
    if (T) {
        T->win_x = work.g_x, T->win_y = work.g_y, T->win_w = work.g_w, T->win_h = work.g_h;
        note();
        printf("CONSOLE: cells at %d,%d, %d by %d, each %dx%d\n", work.g_x, work.g_y, cols, rows, CW, CH);
        fflush(stdout);                     /* the gates': where a cell is (tvision64.py) */
    }
}

/* One of xterm's mouse reports to the program, as its keys: SGR's (1006) ESC [ < b ; column ; row M, or m for a
 * button let go; else X10's ESC [ M and three bytes, 32 more than the button, the column and the row. */
static void mouse_report(int code, int col, int row, int release)
{
    char s[32];
    int n;
    if (mouse_sgr) {
        n = snprintf(s, sizeof(s), "\033[<%d;%d;%d%c", code, col + 1, row + 1, release ? 'm' : 'M');
    } else {
        if (release)
            code = (code & ~3) | 3;         /* X10's: which one let go is not said */
        n = snprintf(s, sizeof(s), "\033[M%c%c%c", (char)(32 + code), (char)(32 + 1 + (col > 222 ? 222 : col)),
                     (char)(32 + 1 + (row > 222 ? 222 : row)));
    }
    con_send(s, n);
    if (T)
        T->mouse_feeds++;
}

/* The wheel (WM_WHEEL: lines, three a notch, down or right positive), as xterm gives it: to a program that asked for
 * the mouse, its buttons 64 and 65 (66 and 67 the horizontal wheel's) a notch, at the cell under the pointer; to a
 * whole-screen one (the alternate screen) the arrow keys, a line each (xterm's alternateScroll); else nothing -- the
 * window keeps no lines that went by */
static void mouse_wheel(short mx, short my, int lines, int kstate)
{
    int across = (kstate & 0x100) != 0, n = lines < 0 ? -lines : lines;
    if (!lines || maker < 0)
        return;
    if (mouse_on) {
        int col = (mx - work.g_x) / CW, row = (my - work.g_y) / CH;
        col = col < 0 ? 0 : col >= cols ? cols - 1 : col;
        row = row < 0 ? 0 : row >= rows ? rows - 1 : row;
        int mods = (kstate & 3 ? 4 : 0) | (kstate & 8 ? 8 : 0) | (kstate & 4 ? 16 : 0);
        for (int k = (n + 2) / 3; k > 0; k--)
            mouse_report(64 + (across ? 2 : 0) + (lines > 0) + mods, col, row, 0);
    } else if (alt_screen) {
        char key[3] = { '\033', app_cursor ? 'O' : '[', across ? (lines < 0 ? 'D' : 'C') : (lines < 0 ? 'A' : 'B') };
        for (int k = n; k > 0; k--)
            con_send(key, 3);
    }
}

/* The pointer over the window's cells, to the program as a terminal's mouse while it asks for it (xterm's 1000:
 * a button pressed and let go; 1002: moved while one is held; 1003: moved at all; 1006 the SGR form): GEM's left
 * button xterm's 0, its right xterm's 2; Shift 4, Alternate 8, Control 16 added.  A press counts inside the window's
 * cells only; one held, the pointer outside is the nearest cell, so that a drag ends where it is let go. */
static void mouse_feed(short mx, short my, short mb, short ks)
{
    if (!mouse_on || maker < 0)
        return;
    int inside = mx >= work.g_x && my >= work.g_y && mx < work.g_x + cols * CW && my < work.g_y + rows * CH &&
                 wind_find(mx, my) == win;
    int b = mb & 3;
    if (!inside && !fed_b) {
        fed_x = fed_y = -1;                 /* nothing held: outside is nowhere */
        return;
    }
    if (!inside)
        b &= fed_b;                         /* none pressed out there */
    int col = (mx - work.g_x) / CW, row = (my - work.g_y) / CH;
    col = col < 0 ? 0 : col >= cols ? cols - 1 : col;
    row = row < 0 ? 0 : row >= rows ? rows - 1 : row;
    int mods = (ks & 3 ? 4 : 0) | (ks & 8 ? 8 : 0) | (ks & 4 ? 16 : 0);
    static const int xb[2] = { 0, 2 };
    if (b == fed_b) {
        if (col == fed_x && row == fed_y)
            return;
        if (b && (mouse_drag || mouse_any))
            mouse_report(32 + xb[b & 1 ? 0 : 1] + mods, col, row, 0);
        else if (!b && mouse_any)
            mouse_report(32 + 3 + mods, col, row, 0);
    } else {
        for (int i = 0; i < 2; i++) {       /* each button that changed, at the pointer's cell */
            int now = b >> i & 1, was = fed_b >> i & 1;
            if (now != was)
                mouse_report(xb[i] + mods, col, row, !now);
        }
    }
    fed_x = col, fed_y = row, fed_b = b;
}

/* GemX: Alt and a key as xterm sends it (its metaSendsEscape): ESC and the key's character, the layout's
 * unshifted one (Keytbl's) -- the AES gives Alt and a letter no character, Alt and a digit of the top row the
 * scan code plus 76h (TOS's); Alt and F1-F10 as xterm's modifier 3.  1 sent */
static int alt_key(uint8_t scan)
{
    static const struct { uint8_t scan; const char *seq; } fn[] = {
        { 0x3B, "\033[1;3P" }, { 0x3C, "\033[1;3Q" }, { 0x3D, "\033[1;3R" }, { 0x3E, "\033[1;3S" },
        { 0x3F, "\033[15;3~" }, { 0x40, "\033[17;3~" }, { 0x41, "\033[18;3~" }, { 0x42, "\033[19;3~" },
        { 0x43, "\033[20;3~" }, { 0x44, "\033[21;3~" },
    };
    for (size_t i = 0; i < sizeof(fn) / sizeof(fn[0]); i++)
        if (fn[i].scan == scan) {
            con_send(fn[i].seq, (long)strlen(fn[i].seq));
            return 1;
        }
    if (scan >= 0x78 && scan <= 0x83)
        scan -= 0x76;                       /* the top row's 1..= */
    /* the US layout's, where Keytbl has none */
    static const char us[0x36] = "\0\0331234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./";
    const unsigned char *const *t = Keytbl((void *)-1, (void *)-1, (void *)-1);
    unsigned char c = scan < 128 && (long)t > 0 && t[0] ? t[0][scan] : 0;      /* an error is negative */
    if (!c && scan < sizeof(us))
        c = (unsigned char)us[scan];
    if (c < 0x20 || c >= 0x7F)
        return 0;
    char o[2] = { '\033', (char)c };
    con_send(o, 2);
    return 1;
}

/* a key as xterm sends it -- its character in UTF-8, else the key's escape sequence */
static void key(short k, short ks)
{
    uint8_t ascii = (uint8_t)(k & 0xFF), scan = (uint8_t)((k >> 8) & 0xFF);
    if ((ks & 0x0008) && !ascii && alt_key(scan))      /* K_ALT */
        return;
    long u = ot_key_char(k);                /* N7j: the server's character (a layout's, a dead key's, Compose's) */
    if (u >= 0x80) {
        char o[4];
        int n = utf8((unsigned)u, o);
        if (n)
            con_send(o, n);
        return;
    }
    /* the keypad's digits with Shift on the ST are the arrows' keys: the arrows */
    static const uint8_t digit_of[][2] = { { 0x48, '8' }, { 0x50, '2' }, { 0x4B, '4' }, { 0x4D, '6' },
                                           { 0x47, '7' }, { 0x52, '0' } };
    for (size_t i = 0; i < sizeof(digit_of) / sizeof(digit_of[0]); i++)
        if (scan == digit_of[i][0] && ascii == digit_of[i][1])
            ascii = 0;
    static const struct { uint8_t scan; const char *seq; } seqs[] = {
        { 0x48, "\033[A" }, { 0x50, "\033[B" }, { 0x4D, "\033[C" }, { 0x4B, "\033[D" },
        { 0x47, "\033[H" }, { 0x4F, "\033[F" }, { 0x52, "\033[2~" }, { 0x53, "\033[3~" },
        { 0x49, "\033[5~" }, { 0x51, "\033[6~" }, { 0x62, "\033OP" },         /* Help: F1's */
        { 0x3B, "\033OP" }, { 0x3C, "\033OQ" }, { 0x3D, "\033OR" }, { 0x3E, "\033OS" }, { 0x3F, "\033[15~" },
        { 0x40, "\033[17~" }, { 0x41, "\033[18~" }, { 0x42, "\033[19~" }, { 0x43, "\033[20~" },
        { 0x44, "\033[21~" },
    };
    if (scan == 0x53 && ascii == 0x7F)
        ascii = 0;                          /* Delete: the character after the cursor, as a PC's */
    if (ascii) {
        if (ascii < 0x80) {
            con_send(&ascii, 1);
        } else {                            /* the key's byte: GemX's PC code page's character, in UTF-8 (D33) */
            static const uint16_t *set;
            if (!set)
                set = codepage_now();
            char o[4];
            int n = set[ascii - 0x80] ? utf8(set[ascii - 0x80], o) : 0;
            if (n)
                con_send(o, n);
        }
        return;
    }
    for (size_t i = 0; i < sizeof(seqs) / sizeof(seqs[0]); i++)
        if (seqs[i].scan == scan) {
            const char *q = seqs[i].seq;
            if (app_cursor && q[1] == '[' && strchr("ABCDHF", q[2]) && !q[3]) {
                char o[3] = { '\033', 'O', q[2] };        /* DECCKM's */
                con_send(o, 3);
            } else {
                con_send(q, (long)strlen(q));
            }
            return;
        }
}

/* whether a file is an Atari program, TOS's 601Ah first (C9c2: GEM68 runs one wherever it is) */
static int st_program(const char *path)
{
    unsigned char m[2] = { 0, 0 };
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    size_t r = fread(m, 1, 2, f);
    fclose(f);
    return r == 2 && m[0] == 0x60 && m[1] == 0x1A;
}

/* An ST's program (D126; the bare-metal edition: GEM68's, C9c -- no DOS, no x86), by its file (C9c2; it was by /Applications68K, where
 * it is): the machine it is run for, "68K", and its name in capitals with it, no extension, "CALC (68K)" for the
 * menu bar's first title; 0 not one (D130) */
static int emulated(const char *prog, char *out, size_t n)
{
    const char *b = strrchr(prog, '/');
    b = b ? b + 1 : prog;
    const char *e = strrchr(b, '.');
    int machine = 0;
    if (st_program(prog))
        machine = 2;
    if (!machine)
        return 0;
    size_t k = 0, len = strlen(b);
    if (e && e > b)
        len = (size_t)(e - b);              /* no .PRG, .TOS ... (D135) */
    for (; k < len && k + 8 < n; k++)
        out[k] = (char)(b[k] >= 'a' && b[k] <= 'z' ? b[k] - 32 : b[k]);
    snprintf(out + k, n - k, " (68K)");
    return machine;
}

/* ---- the menu bar (N6g) --------------------------------------------------------------- */

/* Console: About, then the desk accessories; File: New Window, New EmuCon Window, a line, Close */
enum { CM_ROOT, CM_BAR, CM_ACTIVE, CM_TNAME, CM_TFILE, CM_SCREEN, CM_BNAME, CM_ABOUT, CM_LINE, CM_BFILE, CM_NEW,
       CM_EMUCON, CM_LINE2, CM_CLOSE, CM_N };
static OBJECT con_bar[CM_N];
static char cm_name[] = " Console ", cm_file[40], cm_about[64], cm_line[] = "-------------------------",
            cm_new[48], cm_emucon[48], cm_close[48];

static void cm_obj(int i, int next, int head, int tail, int type, int flags, int state, long spec, int x, int y, int w,
                   int h)
{
    con_bar[i] = (OBJECT){ (short)next, (short)head, (short)tail, (unsigned short)type, (unsigned short)flags,
                           (unsigned short)state, { .index = spec }, (short)x, (short)y, (short)w, (short)h };
}

static void con_menu(const char *about)
{
    const int IW = 208, IH = 16, BAR = 19, NW = 80, FW = 48;
    short dx, dy, dw, dh;
    wind_get(0, WF_WORKXYWH, &dx, &dy, &dw, &dh);   /* the screen's size: the desktop's and the bar above it */
    short sw = (short)(dx + dw), sh = (short)(dy + dh);
    snprintf(cm_file, sizeof(cm_file), " %s ", _("File"));
    snprintf(cm_about, sizeof(cm_about), "  %s", about);
    snprintf(cm_new, sizeof(cm_new), "  %s", _("New Window"));
    snprintf(cm_emucon, sizeof(cm_emucon), "  %s", _("New EmuCon Window"));
    snprintf(cm_close, sizeof(cm_close), "  %s", _("Close"));
    cm_obj(CM_ROOT, -1, CM_BAR, CM_SCREEN, G_IBOX, 0, 0, 0, 0, 0, sw, sh);
    cm_obj(CM_BAR, CM_SCREEN, CM_ACTIVE, CM_ACTIVE, G_BOX, 0, 0, 0x1100L, 0, 0, sw, BAR);
    cm_obj(CM_ACTIVE, CM_BAR, CM_TNAME, CM_TFILE, G_IBOX, 0, 0, 0, 0, 0, sw, BAR);
    cm_obj(CM_TNAME, CM_TFILE, -1, -1, G_TITLE, 0, 0, (long)cm_name, 8, 1, NW, 17);
    cm_obj(CM_TFILE, CM_ACTIVE, -1, -1, G_TITLE, 0, 0, (long)cm_file, 8 + NW, 1, FW, 17);
    cm_obj(CM_SCREEN, CM_ROOT, CM_BNAME, CM_BFILE, G_IBOX, 0, 0, 0, 0, BAR, sw, (short)(sh - BAR));
    cm_obj(CM_BNAME, CM_BFILE, CM_ABOUT, CM_LINE, G_BOX, 0, 0, 0xFF1100L, 8, 0, IW, 2 * IH);
    cm_obj(CM_ABOUT, CM_LINE, -1, -1, G_STRING, 0, 0, (long)cm_about, 0, 0, IW, IH);
    cm_obj(CM_LINE, CM_BNAME, -1, -1, G_STRING, 0, OS_DISABLED, (long)cm_line, 0, IH, IW, IH);
    cm_obj(CM_BFILE, CM_SCREEN, CM_NEW, CM_CLOSE, G_BOX, 0, 0, 0xFF1100L, 8 + NW, 0, IW, 4 * IH);
    cm_obj(CM_NEW, CM_EMUCON, -1, -1, G_STRING, 0, 0, (long)cm_new, 0, 0, IW, IH);
    cm_obj(CM_EMUCON, CM_LINE2, -1, -1, G_STRING, 0, 0, (long)cm_emucon, 0, IH, IW, IH);
    cm_obj(CM_LINE2, CM_CLOSE, -1, -1, G_STRING, 0, OS_DISABLED, (long)cm_line, 0, 2 * IH, IW, IH);
    cm_obj(CM_CLOSE, CM_BFILE, -1, -1, G_STRING, OF_LASTOB, 0, (long)cm_close, 0, 3 * IH, IW, IH);
    menu_bar(con_bar, 1);
    if (testing) {                          /* the gates': where the titles and items are */     /* the gates': where the titles and items are */
        static const struct { int o; const char *name; } at[] = {
            { CM_TFILE, "file" }, { CM_NEW, "new" }, { CM_EMUCON, "emucon" }, { CM_CLOSE, "close" } };
        for (size_t k = 0; k < sizeof(at) / sizeof(at[0]); k++) {
            short x, y;
            objc_offset(con_bar, (short)at[k].o, &x, &y);
            printf("CONSOLE: menu %s at %d,%d\n", at[k].name, x + 24, y + 8);
        }
        fflush(stdout);
    }
}

/* File > New Window, New EmuCon Window: another console window, with the user's shell or with prog */
/* ---- the look: the font and the colours (B14b) ------------------------------------------- */

static short nfonts;                        /* the VDI's fonts, loaded once */
static char look_font[64];                  /* the face the cells are drawn in, "" the system font */
static int look_points;

/* the font family's regular face, its VDI id, 0 none: its name the family, or the family and "Regular"; else the
 * first of its faces that is not bold, italic or oblique */
static short font_of(const char *family)
{
    size_t n = strlen(family);
    short any = 0;
    for (short k = 2; k <= nfonts && n; k++) {
        char name[33] = "";
        short f = vqt_name(vh, k, name);
        if (strncasecmp(name, family, n) || (name[n] && name[n] != ' '))
            continue;
        if (!name[n] || !strcasecmp(name + n, " Regular"))
            return f;
        if (!any && !strcasestr(name + n, "Bold") && !strcasestr(name + n, "Italic") && !strcasestr(name + n, "Oblique"))
            any = f;
    }
    return any;
}

/* the cells' font: the person's mono-font (THEME.INF, the theme's font.mono with it), its own cell; none chosen,
 * Fira Code 10 in the system font's 8x16 cells (D96, D97), as always; neither there, the system font */
static void con_font(void)
{
    char chosen[128], colors[64];
    const struct theme *t = look();
    short f = 0, dd, cw = 8, chh = 16;
    theme_chosen_mono(chosen, sizeof(chosen), colors, sizeof(colors));
    if (*chosen && (f = font_of(t->font[TF_MONO].family)) > 0) {
        vst_font(vh, f);
        vst_point(vh, (short)(t->font[TF_MONO].points > 0 ? t->font[TF_MONO].points : 10), &dd, &dd, &cw, &chh);
        snprintf(look_font, sizeof(look_font), "%s", t->font[TF_MONO].family);
        look_points = t->font[TF_MONO].points;
    } else if ((f = font_of("Fira Code")) > 0) {
        vst_font(vh, f);
        vst_point(vh, 10, &dd, &dd, &dd, &dd);
        snprintf(look_font, sizeof(look_font), "Fira Code");
        look_points = 10;
    } else {
        vst_font(vh, 1);
        look_font[0] = 0, look_points = 0;
    }
    CW = cw > 0 ? cw : 8, CH = chh > 0 ? chh : 16;
    short d;
    vst_alignment(vh, 0, 5, &d, &d);        /* the cell's top */
}

/* the colours: the person's scheme's term.* keys over today's (theme_colors_resolve), on pens of our own */
static void con_colors(void)
{
    const struct theme *t = look();
    short wo[57];
    vq_extnd(vh, 1, wo);
    own_pens = wo[4] > 8;
    theme_colors_resolve(t, t->colors, &scheme);
    scheme_on = t->colors[0] != 0;
    if (!own_pens)
        return;
    pen_set(0, scheme.term_ground);
    pen_set(1, scheme.term_ink);
    pen_set(CURSOR_PEN, scheme.term_cursor);
    if (pal_ready) {                        /* the sixteen again, if a program has named a colour */
        pal_ready = 0;
        ensure_pal();
    }
}

/* the gates' (/T): the look the console is drawn in */
static void look_say(void)
{
    if (!T)
        return;
    const struct theme *t = look();
    struct theme_rgba g = scheme.term_ground, i = scheme.term_ink;
    printf("CONSOLE: look %s %d, cells %dx%d, colors %s, ground %02x%02x%02x ink %02x%02x%02x%s\n",
           look_font[0] ? look_font : "system", look_points, CW, CH, t->colors[0] ? t->colors : "(theme)",
           g.r, g.g, g.b, i.r, i.g, i.b, own_pens ? "" : " (an indexed screen: not set)");
    fflush(stdout);
}

/* AP_THEME: the font and the colours chosen again -- the cells sized again, the window's columns and rows from them,
 * the program told (TIOCSWINSZ), everything drawn again */
static void restyle(void)
{
    con_font();
    con_colors();
    layout();
    redraw(0, rows - 1, work);
    look_say();
}

static void another(const char *prog)
{
    char tail[160];
    int n = snprintf(tail + 1, sizeof(tail) - 2, "%s%s%s", T ? " /T" : "", prog ? " " : "", prog ? prog : "");
    tail[0] = (char)n;
    if (!shel_write(SHW_EXEC, 1, 1, self_path, tail))
        form_alert(1, "[1][Another console window|could not be started.][ OK ]");
    else if (T) {
        printf("CONSOLE: another window, %s\n", prog ? prog : "the user's shell");
        fflush(stdout);
    }
}

int main(int argc, char **argv)
{
    int test = 0, wait_key = 0, k = 1, given = -1;
    /* its options are /T, /W and /M fd alone -- a program's path starts with '/' too */
    for (; k < argc && (!strcasecmp(argv[k], "/T") || !strcasecmp(argv[k], "/W") ||
                        (!strcasecmp(argv[k], "/M") && k + 1 < argc)); k++) {
        if (!strcasecmp(argv[k], "/T"))
            test = 1;
        else if (!strcasecmp(argv[k], "/W"))
            wait_key = 1;
        else
            given = atoi(argv[++k]);
    }
    if (given >= 0)
        rows = 25;                          /* GEM68's TOS screen: the ST's 80 by 25 (SYSINFO's 25th line scrolled
                                             * its first away in 24) */
    testing = test;
    char prog[256], args[256] = "";
    if (k < argc) {
        snprintf(prog, sizeof(prog), "%s", argv[k++]);
        for (; k < argc; k++) {
            size_t l = strlen(args);
            snprintf(args + l, sizeof(args) - l, "%s%s", l ? " " : "", argv[k]);
        }
    } else {
        const char *sh = getenv("SHELL");           /* the user's shell, a login shell (D12) */
        snprintf(prog, sizeof(prog), "%s", sh && *sh && !access(sh, X_OK) ? sh : DEFAULT_SHELL);
        login_shell = 1;
    }
    signal(SIGPIPE, SIG_IGN);

    {
        ssize_t len = readlink("/proc/self/exe", self_path, sizeof(self_path) - 1);    /* GemX: Linux's own */
        if (len > 0)
            self_path[len] = 0;
        else
            snprintf(self_path, sizeof(self_path), "%s", argv[0]);
    }
    ap = appl_init();
    if (ap < 0)
        return 1;
    blink_on = theme_input_choice("blink", 1);     /* N7j: the person's (INPUT.INF) */
    /* its menu bar: the program's name -- for an old machine's, with the machine -- and File, Exit (D130) */
    char ptitle[64] = "", about[96];
    int emu = emulated(prog, ptitle, sizeof(ptitle));
    if (emu)
        ot_menu_title(ptitle);
    snprintf(about, sizeof(about), _("About %s..."), emu ? ptitle : _("Console"));
    con_menu(about);
    if (test) {
        shm_at = gemsys_shm_create(CON_SHM, sizeof(*T));
        if (!shm_at)                        /* another console's (New Window): this one's own */
            shm_at = calloc(1, sizeof(*T)), shm_private = 1;
        if (shm_at) {
            T = (struct con_shm *)shm_at;
            memset(T, 0, sizeof(*T));
            snprintf(T->program, sizeof(T->program), "%s", prog);
        }
    }
    short wc, hc, wb, hb;
    vh = graf_handle(&wc, &hc, &wb, &hb);
    short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    v_opnvwk(wi, &vh, wo);
    vst_font(vh, 1);                        /* the system font at its own size: Unifont, 8x16 (D97) */
    nfonts = (short)(1 + vst_load_fonts(vh, 0));
    con_font();                             /* Fira Code 10pt in those cells (D96), or the person's mono-font (B14b) */
    con_colors();
    vswr_mode(vh, MD_TRANS);
    vsf_interior(vh, FIS_SOLID);
    vsf_perimeter(vh, 0);
    for (int r = 0; r < MAXR; r++)
        for (int c = 0; c < MAXC; c++)
            grid[r][c] = (struct cell){ ' ', 1, 0 };

    GRECT full;
    wind_get(0, WF_WORKXYWH, &full.g_x, &full.g_y, &full.g_w, &full.g_h);
    win = wind_create(WKIND, full.g_x, full.g_y, full.g_w, full.g_h);
    if (win <= 0) {
        form_alert(1, "[1][No window for the console.][ OK ]");
        appl_exit();
        return 1;
    }
    const char *base = strrchr(prog, '/');
    snprintf(title, sizeof(title), " %s ", base ? base + 1 : prog);
    wind_set_str(win, WF_NAME, title);
    /* 80 columns by 24 rows (25: GEM68's TOS screen) where they fit, else what does */
    short ox, oy, ow, oh;
    wind_calc(WC_BORDER, WKIND, 0, 0, cols * CW, rows * CH, &ox, &oy, &ow, &oh);
    if (ow > full.g_w)
        ow = full.g_w;
    if (oh > full.g_h)
        oh = full.g_h;
    wind_open(win, (short)(full.g_x + (full.g_w - ow) / 2), full.g_y, ow, oh);
    if (T) {                                /* the gates' (gem0g: its closer at the border's top left) */
        printf("CONSOLE: window at %d,%d\n", full.g_x + (full.g_w - ow) / 2, full.g_y);
        fflush(stdout);
    }
    layout();
    look_say();
    if (given >= 0) {                       /* /M: the program's own terminal, the program our parent */
        maker = given;
        fcntl(maker, F_SETFL, fcntl(maker, F_GETFL) | O_NONBLOCK);
        fcntl(maker, F_SETFD, FD_CLOEXEC);
        child = getppid();
        set_size();
    } else if (start(prog, args)) {
        form_alert(1, "[1][The program could not|be started.][ OK ]");
        wind_close(win);
        wind_delete(win);
        appl_exit();
        return 1;
    }
    if (T)
        T->ready = 1;

    int running = 1, done = 0;
    long n_loops = 0, n_keys = 0, n_buttons = 0, n_msgs = 0, n_timers = 0, n_bytes0 = 0;
    long long said = ms_now();
    while (!done) {
        short m[8], mx, my, mb, ks, kk, cl;
        /* while the program wants the mouse, a button's change at once (bit 8 of the clicks: when the buttons
         * are NOT as they were), the pointer every 20 ms */
        /* X11e: a key's echo or the program's output looked for every 5 ms for a second after either,
         * every 30 ms when it is quiet */
        static long long busy_until;
        long wait = ms_now() < busy_until ? 5 : mouse_on ? 20 : 30;
        short ev = evnt_multi(MU_MESAG | MU_KEYBD | MU_TIMER | (mouse_on ? MU_BUTTON : 0), 0x101, 3, last_mb,
                              0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, (unsigned long)wait, &mx, &my, &mb, &ks, &kk, &cl);
        static long bytes_seen;
        if ((ev & MU_KEYBD) || con_bytes != bytes_seen)
            busy_until = ms_now() + 1000;
        bytes_seen = con_bytes;
        last_mb = mb;
        /* X11e: what woke the loop, said every 5 s (the Mac mini's console spun, its program silent) */
        n_loops++;
        n_keys += (ev & MU_KEYBD) != 0;
        n_buttons += (ev & MU_BUTTON) != 0;
        n_msgs += (ev & MU_MESAG) != 0;
        n_timers += (ev & MU_TIMER) != 0;
        if (ms_now() - said >= 5000) {
            long b = con_bytes;
            printf("CONSOLE: %ld loops in 5 s: %ld keys (the last %04x), %ld buttons, %ld messages, %ld timers; "
                   "%ld bytes from the program; mouse %s\n", n_loops, n_keys, (unsigned)kk & 0xFFFF, n_buttons,
                   n_msgs, n_timers, b - n_bytes0, mouse_on ? "on" : "off");
            fflush(stdout);
            n_loops = n_keys = n_buttons = n_msgs = n_timers = 0;
            n_bytes0 = b;
            said = ms_now();
        }
        if ((ev & MU_MESAG) && m[0] == MN_SELECTED) {
            if (m[4] == CM_CLOSE) {
                done = 1;                   /* File, Close: the program ended, the window closed */
            } else if (m[4] == CM_NEW || m[4] == CM_EMUCON) {
                another(m[4] == CM_EMUCON ? EMUCON : NULL);
            } else if (m[4] == CM_ABOUT) {
                char box[256];
                snprintf(box, sizeof(box), "[1][%s|%s][ OK ]", emu ? ptitle : "Console",
                         emu ? "Run by GEM68: the 68000 is|emulated, all else is the system's."
                             : "A console window of GemX:|your shell on a terminal.");
                form_alert(1, box);
            }
            menu_tnormal(con_bar, m[3], 1);
        } else if (ev & MU_MESAG) {
            GRECT r = { m[4], m[5], m[6], m[7] };
            if (m[3] != win)
                ;
            else if (m[0] == WM_REDRAW)
                redraw(0, rows - 1, r);
            else if (m[0] == WM_TOPPED)
                wind_set(win, WF_TOP, 0, 0, 0, 0);
            else if (m[0] == WM_CLOSED)
                done = 1;
            else if (m[0] == WM_WHEEL)
                mouse_wheel(m[4], m[5], m[7], m[6]);
            else if (m[0] == WM_MOVED || m[0] == WM_SIZED || m[0] == WM_FULLED) {
                if (m[0] == WM_FULLED) {
                    static int full_now;
                    if (full_now)
                        wind_get(win, WF_PREVXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
                    else
                        wind_get(win, WF_FULLXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
                    full_now = !full_now;
                }
                wind_set(win, WF_CURRXYWH, r.g_x, r.g_y, r.g_w, r.g_h);
                layout();
                if (m[0] != WM_MOVED)
                    redraw(0, rows - 1, work);
            }
        }
        if ((ev & MU_MESAG) && m[0] == AP_THEME)       /* B14b: the font and the colours chosen again */
            restyle();
        if ((ev & MU_MESAG) && m[0] == AP_INPUT) {     /* N7j: the blink chosen again */
            blink_on = theme_input_choice("blink", 1);
            printf("CONSOLE: cursor blink %s\n", blink_on ? "on" : "off");
            fflush(stdout);
        }
        if (ev & MU_KEYBD) {                    /* N7j: typing shows the cursor, its blink starting again */
            if (blink_hidden)
                touch(cy);
            blink_hidden = 0;
            blink_at = ms_now() + 600;
        }
        if (blink_on && ms_now() >= blink_at) {    /* GTK's rhythm: 600 ms on, 600 off */
            blink_hidden = !blink_hidden;
            blink_at = ms_now() + 600;
            touch(cy);
        } else if (!blink_on && blink_hidden) {
            blink_hidden = 0;
            touch(cy);
        }
        if (ev & MU_KEYBD) {
            if (running)
                key(kk, ks);
            else
                done = 1;                   /* /W: the key after the end */
        }
        if (running)
            mouse_feed(mx, my, mb, ks);
        if (running && !pump()) {
            running = 0;
            if (T)
                T->ended = 1;
            if (!wait_key)
                done = 1;
            else {
                snprintf(title, sizeof(title), " %s -- ended: a key closes it ", base ? base + 1 : prog);
                wind_set_str(win, WF_NAME, title);
            }
        }
    }
    if (child > 0) {                        /* the closer: the terminal hung up, as xterm's does */
        kill(-child, SIGHUP);
        kill(child, SIGHUP);
        int st;
        reap_or_kill(&st, 1000);            /* its terminal read meanwhile: reap's comment says why */
    }
    if (maker >= 0)
        close(maker);
    if (T) {
        printf("CONSOLE: ended, %s, %d\n", prog, (int)T->exit_code);    /* the gates' (gem0g) */
        fflush(stdout);
    }
    wind_close(win);
    wind_delete(win);
    v_clsvwk(vh);
    if (T) {
        T->ended = 2;
        if (!shm_private)
            gemsys_shm_close(shm_at);
    }
    appl_exit();
    return 0;
}
