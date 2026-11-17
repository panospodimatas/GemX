/* OpenTOS -- BGI.SLB: Turbo C's Borland Graphics Interface over GEM
 * (C9b6e; OpenTOS's lib/bgi/bgi.c, its D30 and G10, without its DOS).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The picture is the library's: a pixel a byte, the colour's index (0-15,
 * as VGA's sixteen-colour modes keep them), drawn here by BGI's own rules
 * -- its line styles and widths, its fill patterns, its arcs and
 * ellipses, flood fill, getimage and putimage's operations, the write
 * mode.  It is shown in a GEM window of its own (initgraph opens it), the
 * rows that changed copied to the
 * screen through VDI.SLB, the palette mapping indices to colours, at
 * most fifty times a second and whenever the program waits (getch,
 * kbhit, delay).  Text is FreeType's, from the system's fonts:
 * DEFAULT_FONT GNU Unifont at 16 pixels (an 8 by 16 cell, GEM's font 1),
 * the stroked fonts Noto Sans at the size their charsize gives.  The
 * window's keys are the program's getch and kbhit's (<conio.h>'s hooks).
 */
#include <aes.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <vdi.h>
/* GEM's colour indices' names are BGI's colours' too: the BGI's here */
#undef WHITE
#undef BLACK
#undef RED
#undef GREEN
#undef BLUE
#undef CYAN
#undef YELLOW
#undef MAGENTA
#undef LWHITE
#undef LBLACK
#undef LRED
#undef LGREEN
#undef LBLUE
#undef LCYAN
#undef LYELLOW
#undef LMAGENTA
#include "graphics.h"

#ifdef __GEMX__                                     /* Gem-X: the system's fonts, /System/Fonts (D26) */
#define FONT_MONO   "/System/Fonts/UNIFONT.OTF"
#define FONT_SANS   "/System/Fonts/NOTOSANS.TTF"
#else
#define FONT_MONO   "C:\\SYSTEM\\FONTS\\UNIFONT.OTF"      /* GEM's font 1 (D97) */
#define FONT_SANS   "C:\\SYSTEM\\FONTS\\NOTOSANS.TTF"
#endif

/* <conio.h>'s hooks (libopentos's conio.c, C9b6e): keys from the window */
#include <conio.h>

static struct {
    int open, result;
    int w, h;
    uint8_t *pix;                           /* w * h, colour indices */
    uint8_t *page[2];
    int active, visual;
    uint32_t pal[16];                       /* the palette: index -> 0xRRGGBB */
    struct palettetype palette;
    int color, bkcolor, mode;               /* mode: COPY_PUT or XOR_PUT */
    int cpx, cpy;                           /* the current position, viewport-relative */
    struct viewporttype vp;
    struct linesettingstype ls;
    struct fillsettingstype fs;
    uint8_t upattern[8];
    struct textsettingstype ts;
    int multx, divx, multy, divy;
    struct arccoordstype arc;
    int xasp, yasp;
    int dirty_y0, dirty_y1;                 /* rows changed since shown; y0 > y1 none */
    uint64_t last_show;
    unsigned since;                         /* changes since the clock was last looked at (OpenTOS, C9b6e) */
    /* GEM */
    short ap, vh, win;
    GRECT work;
    uint32_t *rgb;                          /* a row band, as the screen takes it */
    int keys[32], kn;
    /* fonts */
    FT_Library ft;
    FT_Face mono, sans;
} G;

static const uint8_t fill_pat[12][8] = {
    { 0, 0, 0, 0, 0, 0, 0, 0 },                                 /* EMPTY_FILL */
    { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF },         /* SOLID_FILL */
    { 0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0 },                     /* LINE_FILL */
    { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80 },         /* LTSLASH_FILL */
    { 0xE0, 0xC1, 0x83, 0x07, 0x0E, 0x1C, 0x38, 0x70 },         /* SLASH_FILL */
    { 0xF0, 0x78, 0x3C, 0x1E, 0x0F, 0x87, 0xC3, 0xE1 },         /* BKSLASH_FILL */
    { 0xA5, 0xD2, 0x69, 0xB4, 0x5A, 0x2D, 0x96, 0x4B },         /* LTBKSLASH_FILL */
    { 0xFF, 0x88, 0x88, 0x88, 0xFF, 0x88, 0x88, 0x88 },         /* HATCH_FILL */
    { 0x81, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x81 },         /* XHATCH_FILL */
    { 0xCC, 0x33, 0xCC, 0x33, 0xCC, 0x33, 0xCC, 0x33 },         /* INTERLEAVE_FILL */
    { 0x80, 0x00, 0x08, 0x00, 0x80, 0x00, 0x08, 0x00 },         /* WIDE_DOT_FILL */
    { 0x88, 0x00, 0x22, 0x00, 0x88, 0x00, 0x22, 0x00 },         /* CLOSE_DOT_FILL */
};

static const unsigned line_pat[4] = { 0xFFFF, 0xCCCC, 0xFC78, 0xF8F8 };

/* the EGA's 64 colours, as setpalette names them: bits rgbRGB */
static uint32_t ega_rgb(int c)
{
    int r = ((c >> 2) & 1) * 0xAA + ((c >> 5) & 1) * 0x55;
    int g = ((c >> 1) & 1) * 0xAA + ((c >> 4) & 1) * 0x55;
    int b = (c & 1) * 0xAA + ((c >> 3) & 1) * 0x55;
    return (uint32_t)(r << 16 | g << 8 | b);
}

static const signed char default_ega[16] = { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 };

static uint64_t now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (uint64_t)tv.tv_sec * 1000 + (uint64_t)tv.tv_usec / 1000;
}

/* ---- the window ------------------------------------------------------------------- */

/* rows y0..y1 of the picture onto the screen, within the window's visible parts */
static void show_rows(int y0, int y1)
{
    if (!G.open || G.win <= 0 || y0 > y1)
        return;
    int band = 32;
    if (!G.rgb && !(G.rgb = malloc((size_t)((G.w + 15) & ~15) * band * 4)))
        return;
    int stride = (G.w + 15) & ~15;
    const uint8_t *src = G.page[G.visual];
    wind_update(BEG_UPDATE);
    graf_mouse(M_OFF, NULL);
    for (int yb = y0; yb <= y1; yb += band) {
        int n = yb + band - 1 > y1 ? y1 - yb + 1 : band;
        for (int j = 0; j < n; j++)
            for (int x = 0; x < G.w; x++)
                G.rgb[j * stride + x] = G.pal[src[(size_t)(yb + j) * G.w + x] & 15];
        MFDB m = { G.rgb, (short)stride, (short)n, (short)(stride / 16), 0, 32, 0, 0, 0 }, scr = { 0 };
        GRECT want = { G.work.g_x, (short)(G.work.g_y + yb), (short)G.w, (short)n }, r;
        wind_get(G.win, WF_FIRSTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
        while (r.g_w && r.g_h) {
            short x1 = r.g_x > want.g_x ? r.g_x : want.g_x, y1_ = r.g_y > want.g_y ? r.g_y : want.g_y;
            short x2 = (short)((r.g_x + r.g_w < want.g_x + want.g_w ? r.g_x + r.g_w : want.g_x + want.g_w) - 1);
            short y2 = (short)((r.g_y + r.g_h < want.g_y + want.g_h ? r.g_y + r.g_h : want.g_y + want.g_h) - 1);
            if (x1 <= x2 && y1_ <= y2) {
                short clip[4] = { x1, y1_, x2, y2 };
                vs_clip(G.vh, 1, clip);
                short pxy[8] = { (short)(x1 - G.work.g_x), (short)(y1_ - want.g_y), (short)(x2 - G.work.g_x),
                                 (short)(y2 - want.g_y), x1, y1_, x2, y2 };
                vro_cpyfm(G.vh, S_ONLY, pxy, &m, &scr);
            }
            wind_get(G.win, WF_NEXTXYWH, &r.g_x, &r.g_y, &r.g_w, &r.g_h);
        }
    }
    short none[4] = { 0, 0, 0, 0 };
    vs_clip(G.vh, 0, none);
    graf_mouse(M_ON, NULL);
    wind_update(END_UPDATE);
}

static void show(int now)
{
    if (G.dirty_y0 > G.dirty_y1)
        return;
    uint64_t t = now_ms();
    if (!now && t - G.last_show < 20)
        return;
    G.last_show = t;
    int y0 = G.dirty_y0, y1 = G.dirty_y1;
    G.dirty_y0 = G.h, G.dirty_y1 = -1;
    if (G.active == G.visual)
        show_rows(y0, y1);
}

/* the window's messages and keys: a redraw drawn, a key kept for getch */
static void events(int wait_key)
{
    for (;;) {
        short m[8], mx, my, mb, ks, key, cl;
        short ev = evnt_multi((short)(MU_MESAG | MU_KEYBD | MU_TIMER), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m,
                              wait_key ? 50 : 0, &mx, &my, &mb, &ks, &key, &cl);
        if ((ev & MU_KEYBD) && G.kn < 32)
            G.keys[G.kn++] = (uint16_t)key;
        if (ev & MU_MESAG) {
            if (m[0] == WM_REDRAW && m[3] == G.win)
                show_rows(0, G.h - 1);
            else if (m[0] == WM_TOPPED && m[3] == G.win)
                wind_set(G.win, WF_TOP, 0, 0, 0, 0);
            else if (m[0] == WM_MOVED && m[3] == G.win) {
                wind_set(G.win, WF_CURRXYWH, m[4], m[5], m[6], m[7]);
                wind_get(G.win, WF_WORKXYWH, &G.work.g_x, &G.work.g_y, &G.work.g_w, &G.work.g_h);
            } else if (m[0] == WM_CLOSED && m[3] == G.win) {
                closegraph();
                exit(0);
            }
        }
        if (wait_key && G.kn)
            return;
        if (!wait_key && !(ev & (MU_KEYBD | MU_MESAG)))
            return;
    }
}

/* <conio.h>'s getch and kbhit while the window is open: 0 a key waiting?;
 * 1 the next key, as INT 16h's AX (scan code high), waited for */
static int gem_key(int take)
{
    show(1);
    events(0);
    if (!take)
        return G.kn > 0;
    while (!G.kn)
        events(1);
    int k = G.keys[0];
    memmove(G.keys, G.keys + 1, (size_t)--G.kn * sizeof(int));
    return k;
}

static void gem_idle(void)
{
    show(1);
    events(0);
}

static void dirty(int y0, int y1)
{
    if (y0 < G.dirty_y0)
        G.dirty_y0 = y0 < 0 ? 0 : y0;
    if (y1 > G.dirty_y1)
        G.dirty_y1 = y1 >= G.h ? G.h - 1 : y1;
    /* OpenTOS (C9b6e): the clock looked at once in 512 changes, not at each pixel -- a system call under QEMU
     * took a circle seconds; the picture is still shown whenever the program waits (getch, kbhit, delay) */
    if (++G.since < 512)
        return;
    G.since = 0;
    show(0);
}

/* ---- pixels ------------------------------------------------------------------------ */

static inline void plot_abs(int x, int y, int c)
{
    if (x < 0 || y < 0 || x >= G.w || y >= G.h)
        return;
    uint8_t *p = &G.pix[(size_t)y * G.w + x];
    *p = (uint8_t)(G.mode == XOR_PUT ? (*p ^ c) & 15 : c & 15);
}

/* a pixel at viewport coordinates, clipped to it if it clips */
static inline void plot(int x, int y, int c)
{
    int ax = x + G.vp.left, ay = y + G.vp.top;
    if (G.vp.clip && (ax < G.vp.left || ax > G.vp.right || ay < G.vp.top || ay > G.vp.bottom))
        return;
    plot_abs(ax, ay, c);
}

static int pattern_at(int x, int y)
{
    int ax = x + G.vp.left, ay = y + G.vp.top;
    const uint8_t *p = G.fs.pattern == USER_FILL ? G.upattern : fill_pat[G.fs.pattern < 12 ? G.fs.pattern : 1];
    return (p[ay & 7] >> (7 - (ax & 7))) & 1;
}

/* a span filled with the fill pattern: the fill colour where it is set, the background where not */
static void span(int x0, int x1, int y)
{
    if (x0 > x1) {
        int t = x0;
        x0 = x1, x1 = t;
    }
    for (int x = x0; x <= x1; x++)
        plot(x, y, pattern_at(x, y) ? G.fs.color : G.bkcolor);
}

/* ---- lines ------------------------------------------------------------------------- */

static void line_thin(int x0, int y0, int x1, int y1, unsigned pat, int *step)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        if ((pat >> (15 - (*step & 15))) & 1)
            plot(x0, y0, G.color);
        (*step)++;
        if (x0 == x1 && y0 == y1)
            break;
        int e2 = 2 * err;
        if (e2 >= dy)
            err += dy, x0 += sx;
        if (e2 <= dx)
            err += dx, y0 += sy;
    }
}

static void draw_line(int x0, int y0, int x1, int y1)
{
    unsigned pat = G.ls.linestyle == USERBIT_LINE ? G.ls.upattern : line_pat[G.ls.linestyle & 3];
    int step = 0;
    if (G.ls.thickness == THICK_WIDTH) {
        int horiz = abs(x1 - x0) >= abs(y1 - y0);
        for (int d = -1; d <= 1; d++) {
            step = 0;
            if (horiz)
                line_thin(x0, y0 + d, x1, y1 + d, pat, &step);
            else
                line_thin(x0 + d, y0, x1 + d, y1, pat, &step);
        }
    } else {
        line_thin(x0, y0, x1, y1, pat, &step);
    }
    int a = y0 < y1 ? y0 : y1, b = y0 < y1 ? y1 : y0;
    dirty(a + G.vp.top - 1, b + G.vp.top + 1);
}

/* ---- the API ----------------------------------------------------------------------- */

static void defaults(void)
{
    G.color = WHITE, G.bkcolor = BLACK, G.mode = COPY_PUT;
    G.cpx = G.cpy = 0;
    G.vp = (struct viewporttype){ 0, 0, G.w - 1, G.h - 1, 1 };
    G.ls = (struct linesettingstype){ SOLID_LINE, 0xFFFF, NORM_WIDTH };
    G.fs = (struct fillsettingstype){ SOLID_FILL, WHITE };
    memset(G.upattern, 0xFF, 8);
    G.ts = (struct textsettingstype){ DEFAULT_FONT, HORIZ_DIR, 1, LEFT_TEXT, TOP_TEXT };
    G.multx = G.divx = G.multy = G.divy = 1;
    G.palette.size = 16;
    for (int i = 0; i < 16; i++) {
        G.palette.colors[i] = default_ega[i];
        G.pal[i] = ega_rgb(default_ega[i]);
    }
    G.xasp = G.yasp = 10000;
}

void detectgraph(int *graphdriver, int *graphmode)
{
    *graphdriver = VGA;
    *graphmode = VGAHI;
}

void initgraph(int *graphdriver, int *graphmode, char *pathtodriver)
{
    (void)pathtodriver;
    if (G.open) {
        G.result = grOk;
        return;
    }
    if (*graphdriver == DETECT || *graphdriver == VGA || *graphdriver == EGA || *graphdriver == CGA)
        detectgraph(graphdriver, graphmode);
    G.ap = appl_init();
    if (G.ap < 0) {
        G.result = grNotDetected;           /* no GEM: nowhere to draw */
        *graphdriver = grNotDetected;
        return;
    }
    short wc, hc, wb, hb, wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
    G.vh = graf_handle(&wc, &hc, &wb, &hb);
    v_opnvwk(wi, &G.vh, wo);
    GRECT d, o;
    wind_get(0, WF_WORKXYWH, &d.g_x, &d.g_y, &d.g_w, &d.g_h);
    int kind = NAME | MOVER | CLOSER;
    G.w = 640, G.h = 480;                   /* VGA's, or what the desktop has room for */
    wind_calc(WC_BORDER, (short)kind, 0, 0, (short)G.w, (short)G.h, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    if (o.g_w > d.g_w)
        G.w -= o.g_w - d.g_w;
    if (o.g_h > d.g_h)
        G.h -= o.g_h - d.g_h;
    wind_calc(WC_BORDER, (short)kind, 0, 0, (short)G.w, (short)G.h, &o.g_x, &o.g_y, &o.g_w, &o.g_h);
    G.page[0] = calloc((size_t)G.w * G.h, 1);
    G.page[1] = calloc((size_t)G.w * G.h, 1);
    if (!G.page[0] || !G.page[1]) {
        G.result = grNoLoadMem;
        return;
    }
    G.pix = G.page[0];
    G.active = G.visual = 0;
    short x = (short)(d.g_x + (d.g_w - o.g_w) / 2), y = (short)(d.g_y + (d.g_h - o.g_h) / 2);
    G.win = wind_create((short)kind, x, y, o.g_w, o.g_h);
    if (G.win <= 0) {
        G.result = grError;
        return;
    }
    wind_set_str(G.win, WF_NAME, " BGI ");
    wind_open(G.win, x, y, o.g_w, o.g_h);
    wind_get(G.win, WF_WORKXYWH, &G.work.g_x, &G.work.g_y, &G.work.g_w, &G.work.g_h);
    G.open = 1;
    G.result = grOk;
    defaults();
    G.dirty_y0 = 0, G.dirty_y1 = G.h - 1;
    __conio_gem_key = gem_key;
    __conio_gem_idle = gem_idle;
    if (!FT_Init_FreeType(&G.ft)) {
        FT_New_Face(G.ft, FONT_MONO, 0, &G.mono);
        FT_New_Face(G.ft, FONT_SANS, 0, &G.sans);
    }
    show(1);
}

void closegraph(void)
{
    if (!G.open)
        return;
    __conio_gem_key = NULL;
    __conio_gem_idle = NULL;
    wind_close(G.win);
    wind_delete(G.win);
    v_clsvwk(G.vh);
    appl_exit();
    free(G.page[0]);
    free(G.page[1]);
    free(G.rgb);
    G.page[0] = G.page[1] = G.pix = NULL;
    G.rgb = NULL;
    if (G.ft)
        FT_Done_FreeType(G.ft);
    G.ft = NULL, G.mono = G.sans = NULL;
    G.open = 0;
}

int graphresult(void)
{
    int r = G.result;
    G.result = grOk;
    return r;
}

char *grapherrormsg(int e)
{
    switch (e) {
    case grOk: return "No error";
    case grNoInitGraph: return "(BGI) graphics not installed";
    case grNotDetected: return "Graphics hardware not detected";
    case grFileNotFound: return "Device driver file not found";
    case grInvalidDriver: return "Invalid device driver file";
    case grNoLoadMem: return "Not enough memory to load driver";
    case grInvalidMode: return "Invalid graphics mode for selected driver";
    case grFontNotFound: return "Font file not found";
    case grInvalidFont: return "Invalid font file";
    default: return "Graphics error";
    }
}

void graphdefaults(void) { defaults(); }
void restorecrtmode(void) { if (G.win > 0) wind_close(G.win); }
void setgraphmode(int mode) { (void)mode; if (G.win > 0) { wind_open(G.win, G.work.g_x, G.work.g_y, G.work.g_w, G.work.g_h); defaults(); cleardevice(); } }
int getgraphmode(void) { return VGAHI; }
int getmaxmode(void) { return VGAHI; }
char *getdrivername(void) { return "VGA"; }
char *getmodename(int m) { return m == VGALO ? "640 x 200 VGA" : m == VGAMED ? "640 x 350 VGA" : "640 x 480 VGA"; }
void getmoderange(int d, int *lo, int *hi) { (void)d; *lo = VGALO, *hi = VGAHI; }
int getmaxx(void) { return G.w - 1; }
int getmaxy(void) { return G.h - 1; }
int getmaxcolor(void) { return 15; }
int getpalettesize(void) { return 16; }
int getx(void) { return G.cpx; }
int gety(void) { return G.cpy; }
void moveto(int x, int y) { G.cpx = x, G.cpy = y; }
void moverel(int dx, int dy) { G.cpx += dx, G.cpy += dy; }
void setcolor(int c) { G.color = c & 15; }
int getcolor(void) { return G.color; }
void setwritemode(int mode) { G.mode = mode ? XOR_PUT : COPY_PUT; }
void getaspectratio(int *x, int *y) { *x = G.xasp, *y = G.yasp; }
void setaspectratio(int x, int y) { G.xasp = x, G.yasp = y; }
int registerbgidriver(void (*d)(void)) { (void)d; return VGA; }
int registerbgifont(void (*f)(void)) { (void)f; return 1; }
int installuserdriver(char *n, int (*d)(void)) { (void)n, (void)d; return grError; }
int installuserfont(char *n) { (void)n; return DEFAULT_FONT; }
unsigned setgraphbufsize(unsigned n) { (void)n; return 4096; }
void *_graphgetmem(unsigned n) { return malloc(n); }
void _graphfreemem(void *p, unsigned n) { (void)n; free(p); }

void setbkcolor(int c)
{
    G.bkcolor = c & 15;
    G.pal[0] = G.pal[c & 15];               /* the background is index 0's colour, as on the EGA */
    dirty(0, G.h - 1);
}

int getbkcolor(void) { return G.bkcolor; }

void setpalette(int i, int c)
{
    if (i < 0 || i > 15)
        return;
    G.palette.colors[i] = (signed char)c;
    G.pal[i] = ega_rgb(c & 63);
    dirty(0, G.h - 1);
}

void setallpalette(struct palettetype *p)
{
    for (int i = 0; i < 16 && i < p->size; i++)
        if (p->colors[i] >= 0)
            setpalette(i, p->colors[i]);
}

void getpalette(struct palettetype *p) { *p = G.palette; }

struct palettetype *getdefaultpalette(void)
{
    static struct palettetype d = { 16, { 0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63 } };
    return &d;
}

void setrgbpalette(int i, int r, int g, int b)
{
    if (i < 0 || i > 15)
        return;
    G.pal[i] = (uint32_t)(((r & 63) * 255 / 63) << 16 | ((g & 63) * 255 / 63) << 8 | ((b & 63) * 255 / 63));
    dirty(0, G.h - 1);
}

void setviewport(int l, int t, int r, int b, int clip)
{
    if (l < 0 || t < 0 || r >= G.w || b >= G.h || l > r || t > b) {
        G.result = grError;
        return;
    }
    G.vp = (struct viewporttype){ l, t, r, b, clip };
    G.cpx = G.cpy = 0;
}

void getviewsettings(struct viewporttype *v) { *v = G.vp; }

void clearviewport(void)
{
    for (int y = G.vp.top; y <= G.vp.bottom; y++)
        memset(&G.pix[(size_t)y * G.w + G.vp.left], 0, (size_t)(G.vp.right - G.vp.left + 1));
    G.cpx = G.cpy = 0;
    dirty(G.vp.top, G.vp.bottom);
}

void cleardevice(void)
{
    memset(G.pix, 0, (size_t)G.w * G.h);
    G.cpx = G.cpy = 0;
    dirty(0, G.h - 1);
}

void setactivepage(int p) { G.active = p & 1; G.pix = G.page[G.active]; }

void setvisualpage(int p)
{
    G.visual = p & 1;
    show_rows(0, G.h - 1);
}

void putpixel(int x, int y, int c)
{
    int m = G.mode;
    G.mode = COPY_PUT;
    plot(x, y, c);
    G.mode = m;
    dirty(y + G.vp.top, y + G.vp.top);
}

unsigned getpixel(int x, int y)
{
    int ax = x + G.vp.left, ay = y + G.vp.top;
    if (ax < 0 || ay < 0 || ax >= G.w || ay >= G.h)
        return 0;
    return G.pix[(size_t)ay * G.w + ax];
}

void setlinestyle(int style, unsigned pattern, int thickness)
{
    if (style < 0 || style > USERBIT_LINE) {
        G.result = grError;
        return;
    }
    G.ls = (struct linesettingstype){ style, pattern, thickness == THICK_WIDTH ? THICK_WIDTH : NORM_WIDTH };
}

void getlinesettings(struct linesettingstype *l) { *l = G.ls; }

void setfillstyle(int pattern, int color)
{
    if (pattern < 0 || pattern > USER_FILL) {
        G.result = grError;
        return;
    }
    G.fs = (struct fillsettingstype){ pattern, color & 15 };
}

void setfillpattern(char *p, int color)
{
    memcpy(G.upattern, p, 8);
    G.fs = (struct fillsettingstype){ USER_FILL, color & 15 };
}

void getfillpattern(char *p) { memcpy(p, G.upattern, 8); }
void getfillsettings(struct fillsettingstype *f) { *f = G.fs; }

void line(int x1, int y1, int x2, int y2) { draw_line(x1, y1, x2, y2); }

void lineto(int x, int y)
{
    draw_line(G.cpx, G.cpy, x, y);
    G.cpx = x, G.cpy = y;
}

void linerel(int dx, int dy) { lineto(G.cpx + dx, G.cpy + dy); }

void rectangle(int l, int t, int r, int b)
{
    draw_line(l, t, r, t);
    draw_line(r, t, r, b);
    draw_line(r, b, l, b);
    draw_line(l, b, l, t);
}

void drawpoly(int n, int *p)
{
    for (int i = 0; i + 1 < n; i++)
        draw_line(p[2 * i], p[2 * i + 1], p[2 * i + 2], p[2 * i + 3]);
}

void bar(int l, int t, int r, int b)
{
    if (t > b) {
        int s = t;
        t = b, b = s;
    }
    int m = G.mode;
    G.mode = COPY_PUT;
    for (int y = t; y <= b; y++)
        span(l, r, y);
    G.mode = m;
    dirty(t + G.vp.top, b + G.vp.top);
}

void bar3d(int l, int t, int r, int b, int depth, int topflag)
{
    bar(l, t, r, b);
    rectangle(l, t, r, b);
    if (depth) {
        int d = depth, h = depth * 3 / 4 ? depth * 3 / 4 : depth;
        if (topflag) {
            draw_line(l, t, l + d, t - h);
            draw_line(l + d, t - h, r + d, t - h);
        }
        draw_line(r, t, r + d, t - h);
        draw_line(r + d, t - h, r + d, b - h);
        draw_line(r + d, b - h, r, b);
    }
}

/* a polygon filled by scanlines (even-odd), its outline drawn after */
void fillpoly(int n, int *p)
{
    if (n < 3)
        return;
    int ymin = p[1], ymax = p[1];
    for (int i = 1; i < n; i++) {
        if (p[2 * i + 1] < ymin) ymin = p[2 * i + 1];
        if (p[2 * i + 1] > ymax) ymax = p[2 * i + 1];
    }
    int *xs = malloc((size_t)n * sizeof(int));
    if (!xs)
        return;
    int m = G.mode;
    G.mode = COPY_PUT;
    for (int y = ymin; y <= ymax; y++) {
        int k = 0;
        for (int i = 0; i < n; i++) {
            int x0 = p[2 * i], y0 = p[2 * i + 1], x1 = p[2 * ((i + 1) % n)], y1 = p[2 * ((i + 1) % n) + 1];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y))
                xs[k++] = x0 + (int)((long)(y - y0) * (x1 - x0) / (y1 - y0));
        }
        for (int a = 1; a < k; a++)
            for (int b = a; b > 0 && xs[b] < xs[b - 1]; b--) {
                int t = xs[b];
                xs[b] = xs[b - 1], xs[b - 1] = t;
            }
        for (int a = 0; a + 1 < k; a += 2)
            span(xs[a], xs[a + 1], y);
    }
    G.mode = m;
    free(xs);
    drawpoly(n, p);
    draw_line(p[2 * (n - 1)], p[2 * (n - 1) + 1], p[0], p[1]);
    dirty(ymin + G.vp.top, ymax + G.vp.top);
}

/* ---- arcs and ellipses: by angle, BGI's degrees counterclockwise from 3 o'clock ---- */

static void ellipse_points(int cx, int cy, int sa, int ea, int rx, int ry, int *pts, int *n, int most)
{
    while (ea < sa)
        ea += 360;
    int steps = (int)((ea - sa) * (rx > ry ? rx : ry) / 30) + 8;
    if (steps > most - 1)
        steps = most - 1;
    *n = 0;
    for (int i = 0; i <= steps; i++) {
        double a = (sa + (double)(ea - sa) * i / steps) * M_PI / 180.0;
        pts[2 * *n] = cx + (int)lround(rx * cos(a));
        pts[2 * *n + 1] = cy - (int)lround(ry * sin(a));
        (*n)++;
    }
}

void ellipse(int x, int y, int sa, int ea, int rx, int ry)
{
    static int pts[2 * 2048];
    int n;
    ellipse_points(x, y, sa, ea, rx, ry, pts, &n, 2048);
    struct linesettingstype was = G.ls;
    G.ls.linestyle = SOLID_LINE;
    drawpoly(n, pts);
    G.ls = was;
    G.arc = (struct arccoordstype){ x, y, pts[0], pts[1], pts[2 * (n - 1)], pts[2 * (n - 1) + 1] };
}

void arc(int x, int y, int sa, int ea, int r)
{
    int ry = (int)((long)r * G.xasp / (G.yasp ? G.yasp : 1));
    ellipse(x, y, sa, ea, r, ry);
}

void circle(int x, int y, int r) { arc(x, y, 0, 360, r); }

void getarccoords(struct arccoordstype *a) { *a = G.arc; }

void sector(int x, int y, int sa, int ea, int rx, int ry)
{
    static int pts[2 * 2050];
    int n;
    ellipse_points(x, y, sa, ea, rx, ry, pts + 2, &n, 2048);
    pts[0] = x, pts[1] = y;
    fillpoly(n + 1, pts);
    G.arc = (struct arccoordstype){ x, y, pts[2], pts[3], pts[2 * n], pts[2 * n + 1] };
}

void pieslice(int x, int y, int sa, int ea, int r)
{
    int ry = (int)((long)r * G.xasp / (G.yasp ? G.yasp : 1));
    sector(x, y, sa, ea, r, ry);
}

void fillellipse(int x, int y, int rx, int ry)
{
    static int pts[2 * 2048];
    int n;
    ellipse_points(x, y, 0, 360, rx, ry, pts, &n, 2048);
    fillpoly(n, pts);
}

/* flood fill: the region around (x, y) bounded by the border colour */
void floodfill(int x, int y, int border)
{
    int ax = x + G.vp.left, ay = y + G.vp.top;
    if (ax < 0 || ay < 0 || ax >= G.w || ay >= G.h || G.pix[(size_t)ay * G.w + ax] == (border & 15))
        return;
    uint8_t *seen = calloc((size_t)G.w * G.h, 1);
    int cap = 4096, n = 0;
    int *st = malloc((size_t)cap * 2 * sizeof(int));
    if (!seen || !st) {
        free(seen);
        free(st);
        G.result = grNoFloodMem;
        return;
    }
    int m = G.mode, y0 = ay, y1 = ay;
    G.mode = COPY_PUT;
    st[n * 2] = ax, st[n * 2 + 1] = ay, n++;
    while (n) {
        n--;
        int px = st[n * 2], py = st[n * 2 + 1];
        int l = px, r = px;
        while (l > 0 && G.pix[(size_t)py * G.w + l - 1] != (border & 15) && !seen[(size_t)py * G.w + l - 1])
            l--;
        while (r < G.w - 1 && G.pix[(size_t)py * G.w + r + 1] != (border & 15) && !seen[(size_t)py * G.w + r + 1])
            r++;
        for (int i = l; i <= r; i++)
            seen[(size_t)py * G.w + i] = 1;
        for (int i = l; i <= r; i++)
            plot_abs(i, py, pattern_at(i - G.vp.left, py - G.vp.top) ? G.fs.color : G.bkcolor);
        if (py < y0) y0 = py;
        if (py > y1) y1 = py;
        for (int dy = -1; dy <= 1; dy += 2) {
            int ny = py + dy;
            if (ny < 0 || ny >= G.h)
                continue;
            for (int i = l; i <= r; i++) {
                size_t k = (size_t)ny * G.w + i;
                if (!seen[k] && G.pix[k] != (border & 15)) {
                    if (n == cap) {
                        int *s2 = realloc(st, (size_t)cap * 4 * sizeof(int));
                        if (!s2)
                            goto out;
                        st = s2, cap *= 2;
                    }
                    st[n * 2] = i, st[n * 2 + 1] = ny, n++;
                    while (i <= r && !seen[(size_t)ny * G.w + i] && G.pix[(size_t)ny * G.w + i] != (border & 15))
                        i++;
                }
            }
        }
    }
out:
    G.mode = m;
    free(seen);
    free(st);
    dirty(y0, y1);
}

/* ---- images: width - 1, height - 1, then a byte a pixel ------------------------------ */

unsigned imagesize(int l, int t, int r, int b)
{
    return (unsigned)(4 + (abs(r - l) + 1) * (abs(b - t) + 1));
}

void getimage(int l, int t, int r, int b, void *bitmap)
{
    uint16_t *h = bitmap;
    int w = r - l + 1, ht = b - t + 1;
    h[0] = (uint16_t)(w - 1), h[1] = (uint16_t)(ht - 1);
    uint8_t *p = (uint8_t *)bitmap + 4;
    for (int y = 0; y < ht; y++)
        for (int x = 0; x < w; x++)
            *p++ = (uint8_t)getpixel(l + x, t + y);
}

void putimage(int l, int t, void *bitmap, int op)
{
    const uint16_t *h = bitmap;
    int w = h[0] + 1, ht = h[1] + 1;
    const uint8_t *p = (const uint8_t *)bitmap + 4;
    for (int y = 0; y < ht; y++)
        for (int x = 0; x < w; x++) {
            int c = *p++, ax = l + x + G.vp.left, ay = t + y + G.vp.top;
            if (ax < 0 || ay < 0 || ax >= G.w || ay >= G.h)
                continue;
            uint8_t *d = &G.pix[(size_t)ay * G.w + ax];
            switch (op) {
            case XOR_PUT: *d = (uint8_t)((*d ^ c) & 15); break;
            case OR_PUT: *d = (uint8_t)((*d | c) & 15); break;
            case AND_PUT: *d = (uint8_t)(*d & c); break;
            case NOT_PUT: *d = (uint8_t)(~c & 15); break;
            default: *d = (uint8_t)c; break;
            }
        }
    dirty(t + G.vp.top, t + ht - 1 + G.vp.top);
}

/* ---- text ---------------------------------------------------------------------------- */

void settextstyle(int font, int direction, int charsize)
{
    if (font < DEFAULT_FONT || font > GOTHIC_FONT) {
        G.result = grInvalidFontNum;
        return;
    }
    G.ts.font = font, G.ts.direction = direction, G.ts.charsize = charsize ? charsize : 1;
    if (!charsize)
        G.ts.charsize = 0;                  /* USER_CHAR_SIZE: setusercharsize's */
}

void setusercharsize(int mx, int dx, int my, int dy)
{
    G.multx = mx, G.divx = dx ? dx : 1, G.multy = my, G.divy = dy ? dy : 1;
}

void settextjustify(int horiz, int vert) { G.ts.horiz = horiz, G.ts.vert = vert; }
void gettextsettings(struct textsettingstype *t) { *t = G.ts; }

/* the text's pixel height: DEFAULT_FONT 16 a size, the stroked ones 8 */
static int px_size(void)
{
    int n = G.ts.charsize ? G.ts.charsize : 1;
    int base = G.ts.font == DEFAULT_FONT ? 16 : (G.ts.font == SMALL_FONT ? 6 : 10) * 2;
    int h = base * n;
    if (!G.ts.charsize)
        h = base * 4 * G.multy / G.divy;
    return h < 6 ? 6 : h;
}

static FT_Face face(void)
{
    FT_Face f = G.ts.font == DEFAULT_FONT ? G.mono : G.sans;
    if (!f)
        f = G.mono ? G.mono : G.sans;
    if (f)
        FT_Set_Pixel_Sizes(f, 0, (FT_UInt)px_size());
    return f;
}

int textheight(char *s)
{
    (void)s;
    return px_size();
}

int textwidth(char *s)
{
    FT_Face f = face();
    if (!f || G.ts.font == DEFAULT_FONT)
        return (int)strlen(s) * px_size() / 2;
    int w = 0;
    for (; *s; s++)
        if (!FT_Load_Char(f, (unsigned char)*s, FT_LOAD_DEFAULT))
            w += (int)(f->glyph->advance.x >> 6);
    return w;
}

static void draw_text(int x, int y, const char *s)
{
    FT_Face f = face();
    int w = textwidth((char *)s), h = px_size();
    int vert = G.ts.direction == VERT_DIR;
    /* justification: x, y the text's left or middle or right; top or middle or bottom */
    if (!vert) {
        x -= G.ts.horiz == CENTER_TEXT ? w / 2 : G.ts.horiz == RIGHT_TEXT ? w : 0;
        y -= G.ts.vert == CENTER_TEXT ? h / 2 : G.ts.vert == BOTTOM_TEXT ? h : 0;
    } else {
        y += G.ts.horiz == CENTER_TEXT ? w / 2 : G.ts.horiz == RIGHT_TEXT ? w : 0;
        x -= G.ts.vert == CENTER_TEXT ? h / 2 : G.ts.vert == BOTTOM_TEXT ? h : 0;
    }
    if (!f)
        return;
    int pen = 0;
    int asc = (int)(f->size->metrics.ascender >> 6);
    for (; *s; s++) {
        unsigned c = (unsigned char)*s;
        /* DEFAULT_FONT, Unifont's: its outlines are the pixels themselves (CFF, 4 units a pixel at 16) and
         * carry no hints -- hinted for a mono target, FreeType's CFF engine snapped them onto the baseline,
         * each glyph a dash (the manual's bgidemo); unhinted, they land on the grid as drawn */
        if (FT_Load_Char(f, c, FT_LOAD_RENDER | FT_LOAD_TARGET_MONO |
                               (G.ts.font == DEFAULT_FONT ? FT_LOAD_NO_HINTING : 0)))
            continue;
        FT_GlyphSlot g = f->glyph;
        FT_Bitmap *b = &g->bitmap;
        int ox = G.ts.font == DEFAULT_FONT ? pen : pen + g->bitmap_left, oy = asc - g->bitmap_top;
        for (unsigned j = 0; j < b->rows; j++)
            for (unsigned i = 0; i < b->width; i++) {
                int on = b->pixel_mode == FT_PIXEL_MODE_MONO ? (b->buffer[j * b->pitch + i / 8] >> (7 - i % 8)) & 1
                                                             : b->buffer[j * b->pitch + i] > 127;
                if (!on)
                    continue;
                if (!vert)
                    plot(x + ox + (int)i, y + oy + (int)j, G.color);
                else
                    plot(x + oy + (int)j, y - ox - (int)i, G.color);
            }
        pen += G.ts.font == DEFAULT_FONT ? h / 2 : (int)(g->advance.x >> 6);
    }
    int ay = y + G.vp.top;
    dirty(vert ? ay - w : ay, vert ? ay : ay + h);
}

void outtextxy(int x, int y, char *s)
{
    draw_text(x, y, s);
}

void outtext(char *s)
{
    draw_text(G.cpx, G.cpy, s);
    if (G.ts.direction == HORIZ_DIR && G.ts.horiz == LEFT_TEXT)
        G.cpx += textwidth(s);
}
