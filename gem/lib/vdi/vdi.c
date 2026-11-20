/* GemX -- VDI.SLB: GEM's VDI in each program, drawn with cairo (G4b,
 * design.md D23, D41, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * vdi() takes GEM's parameter block (<vdi.h>) and answers in the program
 * itself, drawing straight into DISPLAY$'s framebuffer (K7) through a
 * cairo image surface over it.  A program has workstations: the screen
 * (v_opnwk, device 1) and virtual ones on it (v_opnvwk); each keeps its
 * own attributes and clipping, all share the screen and its palette of
 * 256 pens, set in GEM's 0-1000 by vs_color.  GEM's lines and fills are
 * pixels, and programs line their drawings up on them: they are drawn
 * with cairo's antialiasing off; text is antialiased (G4c, D23).
 *
 * The fill patterns are GemX's own, made by formula -- dithers of
 * eight densities, decorative patterns, hatches -- not TOS's bitmaps; a
 * program's own (vsf_udpat) are drawn as given.
 *
 * Four writing modes: replace; transparent, a pattern's 0 bits left;
 * XOR, each pixel drawn inverted (white drawn with cairo's difference);
 * reverse transparent, a line's or a fill's pattern's 0 bits drawn and its
 * 1 bits left -- markers and text in it are drawn as in transparent.
 *
 * G4b: the workstations, the output functions, the attributes, clipping
 * and the inquiries.  G4c: text and the fonts (vditext.c).  G4d: the
 * raster functions, cell arrays, the contour fill, a pixel read
 * (vdiraster.c), XOR and reverse transparent.  G4e: input, the mouse and
 * the screen's escapes (vdiinput.c).  G4f: the devices ASSIGN.SYS names
 * while GEMVDI.PRG is resident -- the screen (SCREEN, this), a driver's
 * .SLB taking every call on its workstation (META.SLB: metafiles) -- and
 * GEM's trap, svc #2, into vdi().  Without GEMVDI, devices 1-10 are the
 * screen and there are no others.
 *
 * The bare-metal edition (C9b3): the framebuffer is Physbase's, its form Vsetscreen's
 * (gemsys.c); a 16-bit one (RGB565, while its own VDI is the
 * screen's) is drawn through vdivirt.c's 32-bit shadow.  Drivers are
 * opened with MagiC's Slbopen and their entries found with dlsym; GEM's
 * trap is the process's Setexc(34).
 */
#include <cairo.h>
#include <dlfcn.h>
#include <math.h>
#include <osbind.h>
#include <mintbind.h>
#include "../sys/gemsys.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vdi.h>
#include "gemvdi.h"
#include "vdi_int.h"

/* ---- the screen ------------------------------------------------------------ */

struct vdi_screen vdi_scr;

/* GEM's first sixteen pens, in its 0-1000; the rest a grey ramp. */
static const short gem_pens[16][3] = {
    { 1000, 1000, 1000 }, { 0, 0, 0 }, { 1000, 0, 0 }, { 0, 1000, 0 },
    { 0, 0, 1000 }, { 0, 1000, 1000 }, { 1000, 1000, 0 }, { 1000, 0, 1000 },
    { 752, 752, 752 }, { 501, 501, 501 }, { 1000, 501, 501 }, { 501, 1000, 501 },
    { 501, 501, 1000 }, { 501, 1000, 1000 }, { 1000, 1000, 501 }, { 1000, 501, 1000 },
};

/* GEM's sixteen and the grey ramp: a screen's pens, a printer's (D117) */
void vdi_pens_init(short (*pen)[3])
{
    for (int i = 0; i < PENS; i++)
        for (int c = 0; c < 3; c++)
            pen[i][c] = i < 16 ? gem_pens[i][c] : (short)((i - 16) * 1000 / (PENS - 17));
}

static int screen_open(void)
{
    if (vdi_scr.refs++)
        return 0;
    vdi_scr.invert = 0xFFFFFF;
    const struct gemvdi_state *gv = vdi_gemvdi();
    if (vdi_virt_open()) {
        /* the program's own screen (G4h) */
    } else if (gv && gv->screen[0]) {       /* a remote desktop's memory screen (G5h) */
        void *a = gemsys_shm_open(gv->screen, NULL);
        if (!a) {
            vdi_scr.refs = 0;
            return -1;
        }
        vdi_scr.mem = 1;
        vdi_scr.disp = -1;
        vdi_scr.fb = a;
        vdi_scr.w = gv->width;
        vdi_scr.h = gv->height;
        vdi_scr.pitch = gv->width * 4;
    } else {                                /* the framebuffer, 32 bits a pixel */
        void *fb;
        unsigned w, h, bits;
        size_t pitch;
        if (gemsys_screen(&fb, &w, &h, &bits, &pitch) || bits != 32) {
            vdi_scr.refs = 0;
            return -1;
        }
        vdi_scr.disp = -1;
        vdi_scr.fb = fb;
        vdi_scr.pitch = (unsigned)pitch;
        vdi_scr.w = w;
        vdi_scr.h = h;
        /* N6b: the screen's dirty tiles, GEM.PRG's copier's (gemsys.c; the bare-metal edition's X11e layout) */
        vdi_scr.dirty = (struct vdi_dirty *)(void *)gemsys_dirty();
    }
    vdi_scr.surf = cairo_image_surface_create_for_data(vdi_scr.fb, CAIRO_FORMAT_RGB24, (int)vdi_scr.w,
                                                   (int)vdi_scr.h, (int)vdi_scr.pitch);
    vdi_pens_init(vdi_scr.pen);
    vdi_virt_pens();
    if (vdi_scr.virt)
        vdi_virt_in();                      /* what the planes have, first */
    vdi_input_start();
    return 0;
}

static void screen_close(void)
{
    if (--vdi_scr.refs > 0)
        return;
    vdi_input_stop();
    vdi_virt_close();
    cairo_surface_finish(vdi_scr.surf);
    cairo_surface_destroy(vdi_scr.surf);
    if (vdi_scr.virt)
        free(vdi_scr.fb);
    else if (vdi_scr.mem)
        gemsys_shm_close(vdi_scr.fb);       /* the framebuffer itself stays mapped */
    memset(&vdi_scr, 0, sizeof(vdi_scr));
}

/* ---- workstations ----------------------------------------------------------- */


static struct ws wss[MAX_WS];

/* ---- GEMVDI's state, the drivers (G4f) ---------------------------------------- */

const struct gemvdi_state *vdi_gemvdi(void)
{
    static const struct gemvdi_state *gv;
    static int asked;
    if (!asked) {
        asked = 1;
        const struct gemvdi_state *s = gemsys_shm_open(GEMVDI_SHM, NULL);
        if (s && !memcmp(s->magic, GEMVDI_MAGIC, sizeof(s->magic)) && s->size == sizeof(*s))
            gv = s;
    }
    return gv;
}

/* The device's driver: "SCREEN" (this) or an .SLB's name; NULL: none.  Since the NetBSD edition (N6e): without GEMVDI,
 * the system's own table -- 1-10 the screen, 21-30 the printers, 31-40 the metafile driver (META.SLB:
 * libmeta.so.0 in VDI_DRIVERS) -- as its ASSIGN.SYS says */
#define VDI_DRIVERS "/System/GEM/share/vdi"

static const char *device_driver(short id)
{
    const struct gemvdi_state *gv = vdi_gemvdi();
    if (!gv)
        return id >= 1 && id <= 10 ? "SCREEN" : id >= 21 && id <= 30 ? "PRINTER" :
               id >= 31 && id <= 40 ? "META.SLB" : NULL;
    for (uint32_t k = 0; k < gv->ndrivers && k < GEMVDI_DRIVERS; k++)
        if (gv->driver[k].id == id)
            return gv->driver[k].name;
    return NULL;
}

static void *lib_symbol(long lib, const char *name)
{
    return dlsym((void *)lib, name);
}

/* A driver's workstation: its .SLB from GEMVDI's directory, opened. */
static short drv_open(const char *name, const short *in, short *out)
{
    int i;
    for (i = 0; i < MAX_WS && wss[i].used; i++)
        ;
    if (i == MAX_WS)
        return 0;
    char dir[128];
    snprintf(dir, sizeof(dir), "%s", vdi_gemvdi() && vdi_gemvdi()->driver_dir[0] ? vdi_gemvdi()->driver_dir
                                                                                : VDI_DRIVERS);
    size_t l = strlen(dir);
    if (l > 3 && (dir[l - 1] == '\\' || dir[l - 1] == '/'))
        dir[l - 1] = 0;
    SHARED_LIB sl = 0;
    if (Slbopen(name, dir, 0, &sl, NULL) < 0)
        return 0;
    long lib = (long)sl;
    void *(*open)(const short *, short *) = (void *(*)(const short *, short *))lib_symbol(lib, "vdi_drv_open");
    void (*call)(void *, VDIPB *) = (void (*)(void *, VDIPB *))lib_symbol(lib, "vdi_drv_call");
    void (*close)(void *) = (void (*)(void *))lib_symbol(lib, "vdi_drv_close");
    void *d = open && call && close ? open(in, out) : NULL;
    if (!d) {
        Slbclose((SHARED_LIB)lib);
        return 0;
    }
    struct ws *w = &wss[i];
    memset(w, 0, sizeof(*w));
    w->used = 1;
    w->drv = d;
    w->drv_call = call;
    w->drv_close = close;
    w->drv_lib = lib;
    return (short)(i + 1);
}

static void drv_ws_close(struct ws *w)
{
    w->drv_close(w->drv);
    Slbclose((SHARED_LIB)w->drv_lib);
    w->used = 0;
}

/* GEM's trap (svc #2, D41): x0 115 the VDI, x1 its parameter block; the
 * AES's (200) not yet (G5). */
static long vdi_trap(long op, VDIPB *pb)
{
    if (op != 115)
        return -32;
    vdi(pb);
    return 0;
}

__attribute__((constructor)) static void vdi_trap_set(void)
{
    Setexc(34, (long)vdi_trap);             /* the process's own svc #2 (C9b2) */
}

static struct ws *ws_of(short handle)
{
    return handle >= 1 && handle <= MAX_WS && wss[handle - 1].used ? &wss[handle - 1] : NULL;
}

struct ws *vdi_ws_of(short handle)
{
    return ws_of(handle);
}

short vdi_clamp_pen(short c)
{
    return c < 0 || c >= PENS ? 1 : c;
}

/* The source for drawing in a pen: in XOR mode white, its operator
 * difference -- each pixel drawn, inverted, whatever the pen. */
void vdi_source_pen(struct ws *w, short pen)
{
    const short *p = vdi_ws_rgb(w, pen);
    if (w->wrmode == MD_XOR) {
        cairo_set_operator(w->cr, CAIRO_OPERATOR_DIFFERENCE);
        uint32_t x = vdi_invert(w);
        cairo_set_source_rgb(w->cr, (x >> 16 & 255) / 255.0, (x >> 8 & 255) / 255.0, (x & 255) / 255.0);
        return;
    }
    cairo_set_operator(w->cr, CAIRO_OPERATOR_OVER);
    if (vdi_indexed(w)) {
        vdi_source_raw(w->cr, pen);
        return;
    }
    cairo_set_source_rgb(w->cr, p[0] / 1000.0, p[1] / 1000.0, p[2] / 1000.0);
}

/* A pen as the screen's pixel: its colour, or on an indexed screen (G4h)
 * its colour index. */
uint32_t vdi_pen_pixel(short pen)
{
    if (vdi_scr.indexed)
        return vdi_virt_index(vdi_clamp_pen(pen));
    const short *p = vdi_scr.pen[vdi_clamp_pen(pen)];
    return vdi_level_byte(p[0]) << 16 | vdi_level_byte(p[1]) << 8 | vdi_level_byte(p[2]);
}

/* A workstation's pen as a pixel: vdi_pen_pixel's, a printer's own pens */
uint32_t vdi_ws_pen_pixel(struct ws *w, short pen)
{
    if (vdi_indexed(w))
        return vdi_virt_index(vdi_clamp_pen(pen));
    const short *p = vdi_ws_rgb(w, pen);
    return vdi_level_byte(p[0]) << 16 | vdi_level_byte(p[1]) << 8 | vdi_level_byte(p[2]);
}

/* What was drawn, onto the screen: cairo's image surface flushed (a
 * printer's page is not the screen's). */
void vdi_flush(struct ws *w)
{
    if (w && w->bm_surf) {                  /* an off-screen bitmap's (EdDI): its own memory */
        cairo_surface_flush(w->bm_surf);
        return;
    }
    if (!w || !w->prn)
        cairo_surface_flush(vdi_scr.surf);
}

/* The pen as the source, whatever the writing mode. */
void vdi_source_raw(cairo_t *cr, short pen)
{
    if (vdi_scr.indexed) {
        uint32_t x = vdi_pen_pixel(pen);
        cairo_set_source_rgb(cr, (x >> 16 & 255) / 255.0, (x >> 8 & 255) / 255.0, (x & 255) / 255.0);
        return;
    }
    const short *p = vdi_scr.pen[vdi_clamp_pen(pen)];
    cairo_set_source_rgb(cr, p[0] / 1000.0, p[1] / 1000.0, p[2] / 1000.0);
}

void vdi_clip_set(struct ws *w)
{
    cairo_reset_clip(w->cr);
    if (w->clip) {
        short x1 = w->cx1 < w->cx2 ? w->cx1 : w->cx2, x2 = w->cx1 < w->cx2 ? w->cx2 : w->cx1;
        short y1 = w->cy1 < w->cy2 ? w->cy1 : w->cy2, y2 = w->cy1 < w->cy2 ? w->cy2 : w->cy1;
        cairo_rectangle(w->cr, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
        cairo_clip(w->cr);
    }
}

/* The screen's first ws_open makes it; work_in as GEM's: 0 the device, 1
 * line type, 2 line colour, 3 marker type, 4 marker colour, 5 font, 6 text
 * colour, 7 fill interior, 8 fill style, 9 fill colour, 10 coordinates
 * (2: raster, the only kind). */
struct ws *vdi_ws_alloc(short *handle)
{
    int i;
    for (i = 0; i < MAX_WS && wss[i].used; i++)
        ;
    if (i == MAX_WS)
        return NULL;
    struct ws *w = &wss[i];
    memset(w, 0, sizeof(*w));
    w->used = 1;
    *handle = (short)(i + 1);
    return w;
}

static short ws_open(const short *in, int phys)
{
    short h;
    int i;
    for (i = 0; i < MAX_WS && wss[i].used; i++)
        ;
    if (i == MAX_WS || screen_open())
        return 0;
    struct ws *w = vdi_ws_alloc(&h);
    w->phys = phys;
    w->pens = vdi_scr.pen;
    w->dpi = 96;
    w->cr = cairo_create(vdi_scr.surf);
    cairo_set_antialias(w->cr, CAIRO_ANTIALIAS_NONE);
    vdi_ws_defaults(w, in);
    return h;
}

/* GEM's attributes as work_in asks (or its defaults, in NULL) */
void vdi_ws_defaults(struct ws *w, const short *in)
{
    w->wrmode = MD_REPLACE;
    w->l_type = in && in[1] >= 1 && in[1] <= 7 ? in[1] : SOLID;
    w->l_color = in ? vdi_clamp_pen(in[2]) : BLACK;
    w->l_width = 1;
    w->l_udsty = 0xFFFF;
    w->m_type = in && in[3] >= 1 && in[3] <= 6 ? in[3] : 3;
    w->m_color = in ? vdi_clamp_pen(in[4]) : BLACK;
    w->m_height = 11;
    w->f_interior = in && in[7] >= 0 && in[7] <= 4 ? in[7] : FIS_HOLLOW;
    w->f_style = in && in[8] >= 1 ? in[8] : 1;
    w->f_color = in ? vdi_clamp_pen(in[9]) : BLACK;
    w->f_perimeter = 1;
    for (int k = 0; k < 16; k++)
        w->f_udpat[k] = 0xFFFF;
    vdi_text_init(w, in ? in[5] : 1, in ? in[6] : BLACK);
}

static void ws_close(struct ws *w)
{
    cairo_destroy(w->cr);
    if (w->bm_surf)                         /* EdDI's bitmap: its surface, its memory if the VDI's */
        cairo_surface_destroy(w->bm_surf);
    free(w->bm_own);
    w->bm_surf = NULL, w->bm_own = NULL;
    w->used = 0;
    screen_close();
}

static void work_out_fill(short *o);

/* EdDI (tos.hyp coverage): an off-screen bitmap's workstation -- cairo draws into its memory, the
 * program's (bm->fd_addr) or the VDI's; 32 planes, the screen's pixels; width a multiple of 16 */
short vdi_open_bitmap(short *in, short *io, MFDB *bm, int width, int height)
{
    short h;
    int i;
    for (i = 0; i < MAX_WS && wss[i].used; i++)
        ;
    if (i == MAX_WS || width < 1 || height < 1 || screen_open())
        return 0;
    int wd = (width + 15) / 16, stride = wd * 64;
    void *mem = bm && bm->fd_addr ? bm->fd_addr : calloc((size_t)stride, (size_t)height);
    if (!mem) {
        screen_close();
        return 0;
    }
    struct ws *w = vdi_ws_alloc(&h);
    w->pens = vdi_scr.pen;
    w->dpi = 96;
    w->bm_own = bm && bm->fd_addr ? NULL : mem;
    w->bm_surf = cairo_image_surface_create_for_data(mem, CAIRO_FORMAT_RGB24, wd * 16, height, stride);
    w->cr = cairo_create(w->bm_surf);
    cairo_set_antialias(w->cr, CAIRO_ANTIALIAS_NONE);
    vdi_ws_defaults(w, in);
    w->bm = (MFDB){ mem, (short)(wd * 16), (short)height, (short)wd, 0, 32, 0, 0, 0 };
    if (bm)
        *bm = w->bm;
    if (w->bm_own) {                        /* the VDI's memory: white, as a new page */
        cairo_set_source_rgb(w->cr, 1, 1, 1);
        cairo_paint(w->cr);
    }
    if (io) {
        work_out_fill(io);
        io[0] = (short)(width - 1), io[1] = (short)(height - 1);
    }
    return h;
}

/* v_resize_bm: the bitmap's size, its memory the program's (addr) or the VDI's again */
int vdi_resize_bitmap(struct ws *w, int width, int height, void *addr)
{
    if (!w || !w->bm_surf || width < 1 || height < 1)
        return 0;
    int wd = (width + 15) / 16, stride = wd * 64;
    void *mem = addr ? addr : calloc((size_t)stride, (size_t)height);
    if (!mem)
        return 0;
    cairo_destroy(w->cr);
    cairo_surface_destroy(w->bm_surf);
    free(w->bm_own);
    w->bm_own = addr ? NULL : mem;
    w->bm_surf = cairo_image_surface_create_for_data(mem, CAIRO_FORMAT_RGB24, wd * 16, height, stride);
    w->cr = cairo_create(w->bm_surf);
    cairo_set_antialias(w->cr, CAIRO_ANTIALIAS_NONE);
    w->bm = (MFDB){ mem, (short)(wd * 16), (short)height, (short)wd, 0, 32, 0, 0, 0 };
    vdi_clip_set(w);
    return 1;
}

/* GEM's 57 words of a workstation's facts. */
static void work_out_fill(short *o)
{
    memset(o, 0, 57 * sizeof(short));
    o[0] = (short)(vdi_scr.w - 1);
    o[1] = (short)(vdi_scr.h - 1);
    o[2] = 0;                       /* can be scaled exactly */
    o[3] = o[4] = PIXEL_UM;
    o[5] = 0;                       /* character heights: continuous (G4c) */
    o[6] = 7;                       /* line types */
    o[7] = 0;                       /* line widths: continuous */
    o[8] = 6;                       /* marker types */
    o[9] = 0;                       /* marker heights: continuous */
    o[10] = 1;                      /* fonts */
    o[11] = 24;                     /* patterns */
    o[12] = 12;                     /* hatches */
    o[13] = vdi_scr.indexed ? (short)(1 << vdi_scr.planes) : PENS;    /* pens */
    o[14] = 10;                     /* GDPs */
    for (int i = 0; i < 10; i++) {
        o[15 + i] = (short)(i + 1);
        o[25 + i] = i == 0 || i == 2 || i == 3 || i == 4 || i == 6 || i == 8 ? 3 : 0;
    }
    o[25 + 1] = o[25 + 5] = o[25 + 7] = 0;      /* arcs, rounded boxes: lines */
    o[25 + 9] = 2;                  /* justified text: text */
    o[35] = 1;                      /* colour */
    o[36] = 1;                      /* text rotation */
    o[37] = 1;                      /* fill area */
    o[38] = 1;                      /* cell arrays */
    /* colours: the ST's 512, the TT's 4096; else more than 32767 */
    o[39] = vdi_scr.indexed ? (vdi_scr.rez <= 2 ? 512 : vdi_scr.rez == 3 ? 0 : 4096) : 0;
    o[40] = 2;                      /* locator: keyboard and mouse */
    o[41] = 1;
    o[42] = 1;
    o[43] = 1;
    o[44] = 2;                      /* output and input */
    o[45] = 5;  o[46] = 4;          /* character width, height (least) */
    o[47] = 7;  o[48] = 13;         /* most */
    o[49] = 1;  o[50] = 0;          /* line widths: least */
    o[51] = 63; o[52] = 0;          /* most */
    o[53] = 1;  o[54] = 1;          /* marker sizes: least */
    o[55] = 63; o[56] = 63;         /* most */
}

static void extnd_fill(short *o)
{
    memset(o, 0, 57 * sizeof(short));
    o[0] = 4;                       /* a screen of its own (no alpha cursor) */
    o[1] = PENS;                    /* background colours */
    o[2] = 0x1F;                    /* text effects (G4c) */
    o[3] = 0;                       /* scaling */
    o[4] = vdi_scr.virt ? (short)vdi_scr.planes : 32;  /* planes */
    o[5] = vdi_scr.indexed ? 1 : 0;     /* a lookup table: a palette */
    o[6] = 1000;                    /* performance */
    o[7] = 1;                       /* contour fill */
    o[8] = 1;                       /* text rotation */
    o[9] = 4;                       /* writing modes */
    o[10] = 2;                      /* input mode */
    o[11] = 1;                      /* text alignment */
    o[14] = -1;                     /* vertices: unlimited */
    o[15] = -1;                     /* intin: unlimited */
    o[16] = 2;                      /* mouse buttons */
    o[19] = 1;                      /* clipping */
}

/* ---- patterns --------------------------------------------------------------- */

static const unsigned char bayer4[4][4] = {
    { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 },
};

/* Pattern style 1-24 (FIS_PATTERN), hatch 1-12 (FIS_HATCH): a 16x16 bit
 * map, bit 15 the left pixel. */
static void pattern_bits(int interior, int style, uint16_t *rows)
{
    for (int y = 0; y < 16; y++) {
        uint16_t r = 0;
        for (int x = 0; x < 16; x++) {
            int on = 0;
            if (interior == FIS_PATTERN && style <= 8) {
                static const int dens[9] = { 0, 1, 2, 4, 6, 8, 10, 12, 16 };
                on = bayer4[y & 3][x & 3] < dens[style];
            } else if (interior == FIS_PATTERN) {
                switch (style) {
                case 9:  on = y % 4 == 3 || (x + (y / 4 % 2) * 4) % 8 == 0; break;   /* bricks */
                case 10: on = (x + y) % 8 == 0 || (y % 4 == 3 && x % 8 < 4); break;
                case 11: on = (x * 7 + y * 3) % 11 == 0; break;                      /* grass */
                case 12: on = (x % 8 == 3 && y % 8 < 5) || (y % 8 == 2 && x % 8 > 1 && x % 8 < 6); break;
                case 13: on = y % 4 == 0 && x % 8 < 5; break;                        /* dashes */
                case 14: on = (x % 8 == 0) != (y % 8 == 0); break;                   /* cobbles */
                case 15: on = (x * 5 + y * 9) % 7 == 0; break;                       /* sand */
                case 16: on = (x / 2 + y / 2) % 2 == 0 && (x + y) % 2 == 0; break;   /* weave */
                case 17: on = (x + y) % 8 == 0 || (x - y + 16) % 8 == 0; break;      /* quilt */
                case 18: on = x % 8 == 4 || y % 8 == 4; break;                       /* crosses */
                case 19: { int dx = x % 8 - 3, dy = y % 8 - 3; on = dx * dx + dy * dy <= 5; break; }
                case 20: on = (y % 4 == 0) || (x % 4 == 0 && y % 8 < 4); break;      /* scales */
                case 21: on = (x + 2 * y) % 8 == 0; break;
                case 22: on = (x / 4 + y / 4) % 2 == 0; break;                       /* checker */
                case 23: { int dx = abs(x % 8 - 4), dy = abs(y % 8 - 4); on = dx + dy <= 3; break; }
                default: on = (x + (y % 8 < 4 ? y : 8 - y)) % 8 == 0; break;        /* herringbone */
                }
            } else {                                                                /* hatches */
                int s = (style - 1) % 6, wide = style > 6;
                int step = wide ? 4 : 8;
                switch (s) {
                case 0: on = (x + y) % step == 0; break;
                case 1: on = (x - y + 32) % step == 0; break;
                case 2: on = (x + y) % step == 0 || (x - y + 32) % step == 0; break;
                case 3: on = y % step == 0; break;
                case 4: on = x % step == 0; break;
                default: on = x % step == 0 || y % step == 0; break;
                }
            }
            if (on)
                r |= (uint16_t)(0x8000 >> x);
        }
        rows[y] = r;
    }
}

/* The fill's source: a pen, or a 16x16 pattern repeating from the
 * screen's origin -- its 0 bits pen 0 in replace mode, nothing in
 * transparent and XOR; in reverse transparent its 0 bits the pen, its 1
 * bits nothing.  Solid is all 1 bits, hollow all 0.  0, or -1: nothing to
 * fill. */
static int source_fill(struct ws *w, cairo_pattern_t **made)
{
    *made = NULL;
    if (w->f_interior == FIS_SOLID) {
        if (w->wrmode == MD_ERASE)
            return -1;
        vdi_source_pen(w, w->f_color);
        return 0;
    }
    if (w->f_interior == FIS_HOLLOW) {
        if (w->wrmode == MD_TRANS || w->wrmode == MD_XOR)
            return -1;
        vdi_source_pen(w, w->wrmode == MD_ERASE ? w->f_color : WHITE);
        return 0;
    }
    uint16_t rows[16];
    if (w->f_interior == FIS_USER)
        memcpy(rows, w->f_udpat, sizeof(rows));
    else
        pattern_bits(w->f_interior, w->f_style, rows);
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 16, 16);
    uint32_t *d = (uint32_t *)cairo_image_surface_get_data(s);
    int stride = cairo_image_surface_get_stride(s) / 4;
    uint32_t on = 0xFF000000u | vdi_ws_pen_pixel(w, w->f_color);
    uint32_t off = w->wrmode == MD_TRANS ? 0 : 0xFF000000u | vdi_ws_pen_pixel(w, WHITE);
    cairo_set_operator(w->cr, CAIRO_OPERATOR_OVER);
    if (w->wrmode == MD_XOR) {
        on = 0xFF000000u | vdi_invert(w), off = 0;
        cairo_set_operator(w->cr, CAIRO_OPERATOR_DIFFERENCE);
    } else if (w->wrmode == MD_ERASE) {
        off = on, on = 0;
    }
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
            d[y * stride + x] = rows[y] & (0x8000 >> x) ? on : off;
    cairo_surface_mark_dirty(s);
    cairo_pattern_t *p = cairo_pattern_create_for_surface(s);
    cairo_surface_destroy(s);
    cairo_pattern_set_extend(p, CAIRO_EXTEND_REPEAT);
    cairo_pattern_set_filter(p, CAIRO_FILTER_NEAREST);
    cairo_set_source(w->cr, p);
    *made = p;
    return 0;
}

void vdi_fill_path(struct ws *w, int perimeter)
{
    cairo_pattern_t *p;
    cairo_set_fill_rule(w->cr, CAIRO_FILL_RULE_EVEN_ODD);
    if (source_fill(w, &p) == 0)
        cairo_fill_preserve(w->cr);
    if (p)
        cairo_pattern_destroy(p);
    if (perimeter && w->f_perimeter) {
        vdi_source_pen(w, w->f_color);
        cairo_set_line_width(w->cr, 1);
        cairo_set_dash(w->cr, NULL, 0, 0);
        cairo_stroke(w->cr);
    }
    cairo_new_path(w->cr);
}

/* ---- lines -------------------------------------------------------------------- */

static const unsigned short line_masks[7] = {
    0xFFFF, 0xFFF0, 0xE0E0, 0xFF18, 0xFF00, 0xF191, 0xFFFF,
};

/* The line's pen, width, ends and dashes (its mask as runs of pixels, for
 * lines one pixel wide, as GEM's). */
static void line_attrs(struct ws *w)
{
    vdi_source_pen(w, w->l_color);
    cairo_set_line_width(w->cr, w->l_width);
    cairo_set_line_cap(w->cr, w->l_beg == ROUNDED || w->l_end == ROUNDED ? CAIRO_LINE_CAP_ROUND
                                                                         : CAIRO_LINE_CAP_BUTT);
    cairo_set_line_join(w->cr, w->l_width > 1 ? CAIRO_LINE_JOIN_ROUND : CAIRO_LINE_JOIN_MITER);
    unsigned short m = w->l_type == USERLINE ? w->l_udsty : line_masks[w->l_type - 1];
    if (w->wrmode == MD_ERASE)
        m = (unsigned short)~m;             /* the gaps drawn */
    if (m == 0xFFFF || (w->l_width > 1 && w->wrmode != MD_ERASE)) {
        cairo_set_dash(w->cr, NULL, 0, 0);
        return;
    }
    /* the mask's runs, on and off in turn, from its first on bit; the line
     * starts at bit 15, (16 - start) pixels into them */
    double dash[18];
    int n = 0, start = 0;
    while (start < 16 && !(m & (0x8000 >> start)))
        start++;
    if (start == 16) {                      /* no bit on: nothing drawn */
        cairo_set_source_rgba(w->cr, 0, 0, 0, 0);
        return;
    }
    int len = 0, on = 1;
    for (int i = 0; i < 16; i++) {
        int b = (m >> (15 - (start + i) % 16)) & 1;
        if (b == on) {
            len++;
        } else {
            dash[n++] = len;
            len = 1;
            on = b;
        }
    }
    dash[n++] = len;
    if (n % 2)
        dash[n++] = 0;
    cairo_set_dash(w->cr, dash, n, (16 - start) % 16);
}

/* A path through pixel centres, its two ends half a pixel further on: GEM
 * draws a line's end pixels, which butt caps at the centres would halve,
 * and the dashes then fall on whole pixels. */
static void line_path(cairo_t *cr, int n, const double *x, const double *y)
{
    for (int i = 0; i < n; i++) {
        double px = x[i], py = y[i];
        if (i == 0 || i == n - 1) {
            int o = i == 0 ? 1 : n - 2;
            double dx = px - x[o], dy = py - y[o], l = sqrt(dx * dx + dy * dy);
            if (l > 0) {
                px += dx / l * 0.5;
                py += dy / l * 0.5;
            }
        }
        if (i)
            cairo_line_to(cr, px, py);
        else
            cairo_move_to(cr, px, py);
    }
}

static void seg(cairo_t *cr, double x1, double y1, double x2, double y2)
{
    double x[2] = { x1, x2 }, y[2] = { y1, y2 };
    line_path(cr, 2, x, y);
}

static void polyline(struct ws *w, int n, const short *p)
{
    if (n < 2)
        return;
    line_attrs(w);
    double xs[n], ys[n];
    for (int i = 0; i < n; i++) {
        xs[i] = p[2 * i] + 0.5;
        ys[i] = p[2 * i + 1] + 0.5;
    }
    line_path(w->cr, n, xs, ys);
    if (n == 2 && p[0] == p[2] && p[1] == p[3]) {   /* a point: a pixel */
        cairo_new_path(w->cr);
        cairo_rectangle(w->cr, p[0], p[1], 1, 1);
        cairo_fill(w->cr);
        return;
    }
    cairo_stroke(w->cr);
    /* arrowheads, ARROWED ends: a filled triangle at each */
    for (int e = 0; e < 2; e++) {
        if ((e ? w->l_end : w->l_beg) != ARROWED)
            continue;
        int a = e ? n - 1 : 0, b = e ? n - 2 : 1;
        double x = p[2 * a] + 0.5, y = p[2 * a + 1] + 0.5;
        double dx = x - (p[2 * b] + 0.5), dy = y - (p[2 * b + 1] + 0.5), l = sqrt(dx * dx + dy * dy);
        if (l < 1)
            continue;
        double s = 3 + 2 * w->l_width, ux = dx / l, uy = dy / l;
        cairo_move_to(w->cr, x, y);
        cairo_line_to(w->cr, x - s * ux * 2 + s * uy, y - s * uy * 2 - s * ux);
        cairo_line_to(w->cr, x - s * ux * 2 - s * uy, y - s * uy * 2 + s * ux);
        cairo_close_path(w->cr);
        cairo_fill(w->cr);
    }
}

/* ---- markers ------------------------------------------------------------------ */

static void markers(struct ws *w, int n, const short *p)
{
    vdi_source_pen(w, w->m_color);
    cairo_set_line_width(w->cr, 1);
    cairo_set_dash(w->cr, NULL, 0, 0);
    int h = w->m_height < 1 ? 1 : w->m_height, r = h / 2;
    for (int i = 0; i < n; i++) {
        double x = p[2 * i] + 0.5, y = p[2 * i + 1] + 0.5;
        switch (w->m_type) {
        case 1:                             /* a dot: a pixel */
            cairo_rectangle(w->cr, p[2 * i], p[2 * i + 1], 1, 1);
            cairo_fill(w->cr);
            continue;
        case 2:                             /* plus */
            seg(w->cr, x - r, y, x + r, y);
            seg(w->cr, x, y - r, x, y + r);
            break;
        case 3:                             /* asterisk */
            seg(w->cr, x, y - r, x, y + r);
            seg(w->cr, x - r, y - r / 2, x + r, y + r / 2);
            seg(w->cr, x - r, y + r / 2, x + r, y - r / 2);
            break;
        case 4:                             /* square */
            cairo_rectangle(w->cr, x - r, y - r, 2 * r, 2 * r);
            break;
        case 5:                             /* diagonal cross */
            seg(w->cr, x - r, y - r, x + r, y + r);
            seg(w->cr, x - r, y + r, x + r, y - r);
            break;
        default:                            /* diamond */
            cairo_move_to(w->cr, x, y - r); cairo_line_to(w->cr, x + r, y);
            cairo_line_to(w->cr, x, y + r); cairo_line_to(w->cr, x - r, y);
            cairo_close_path(w->cr);
            break;
        }
        cairo_stroke(w->cr);
    }
}

/* ---- the GDPs ----------------------------------------------------------------- */

/* GEM's angles: tenths of a degree, anticlockwise from three o'clock;
 * cairo's: radians, clockwise on the screen. */
static double rad(short tenths)
{
    return -tenths * M_PI / 1800.0;
}

static void ellipse_path(struct ws *w, double x, double y, double rx, double ry, short beg,
                         short end, int pie, int whole)
{
    cairo_new_path(w->cr);                  /* no line from a current point text left (D118) */
    cairo_save(w->cr);
    cairo_translate(w->cr, x + 0.5, y + 0.5);
    cairo_scale(w->cr, rx > 0 ? rx : 0.5, ry > 0 ? ry : 0.5);
    if (pie)
        cairo_move_to(w->cr, 0, 0);
    /* an open arc's ends half a pixel further on, as a line's (line_path) */
    double half = pie ? 0 : 0.5 / fmax(fmax(rx, ry), 1);
    if (whole)
        cairo_arc(w->cr, 0, 0, 1, 0, 2 * M_PI);
    else
        cairo_arc_negative(w->cr, 0, 0, 1, rad(beg) + half, rad(end) - half);
    if (pie)
        cairo_close_path(w->cr);
    cairo_restore(w->cr);
}

static void rbox_path(struct ws *w, const short *p)
{
    double x1 = (p[0] < p[2] ? p[0] : p[2]) + 0.5, x2 = (p[0] < p[2] ? p[2] : p[0]) + 0.5;
    double y1 = (p[1] < p[3] ? p[1] : p[3]) + 0.5, y2 = (p[1] < p[3] ? p[3] : p[1]) + 0.5;
    double r = fmin(8, fmin((x2 - x1) / 2, (y2 - y1) / 2));
    cairo_new_path(w->cr);                  /* as ellipse_path */
    cairo_arc(w->cr, x2 - r, y1 + r, r, -M_PI / 2, 0);
    cairo_arc(w->cr, x2 - r, y2 - r, r, 0, M_PI / 2);
    cairo_arc(w->cr, x1 + r, y2 - r, r, M_PI / 2, M_PI);
    cairo_arc(w->cr, x1 + r, y1 + r, r, M_PI, 3 * M_PI / 2);
    cairo_close_path(w->cr);
}

/* GDP's sub-function (contrl[5]). */
static void gdp(struct ws *w, short id, const short *pt, const short *in)
{
    switch (id) {
    case 1:                                 /* v_bar */
    case 9: {                               /* v_rfbox */
        if (id == 1) {
            short x1 = pt[0] < pt[2] ? pt[0] : pt[2], x2 = pt[0] < pt[2] ? pt[2] : pt[0];
            short y1 = pt[1] < pt[3] ? pt[1] : pt[3], y2 = pt[1] < pt[3] ? pt[3] : pt[1];
            cairo_rectangle(w->cr, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
            cairo_pattern_t *p;
            cairo_set_fill_rule(w->cr, CAIRO_FILL_RULE_WINDING);
            if (source_fill(w, &p) == 0)
                cairo_fill(w->cr);
            cairo_new_path(w->cr);
            if (p)
                cairo_pattern_destroy(p);
            if (w->f_perimeter) {
                vdi_source_pen(w, w->f_color);
                cairo_set_line_width(w->cr, 1);
                cairo_set_dash(w->cr, NULL, 0, 0);
                cairo_rectangle(w->cr, x1 + 0.5, y1 + 0.5, x2 - x1, y2 - y1);
                cairo_stroke(w->cr);
            }
        } else {
            rbox_path(w, pt);
            vdi_fill_path(w, 1);
        }
        break;
    }
    case 2:                                 /* v_arc: x, y; radius in ptsin[6] */
        line_attrs(w);
        ellipse_path(w, pt[0], pt[1], pt[6], pt[6], in[0], in[1], 0, 0);
        cairo_stroke(w->cr);
        break;
    case 3:                                 /* v_pieslice */
        ellipse_path(w, pt[0], pt[1], pt[6], pt[6], in[0], in[1], 1, 0);
        vdi_fill_path(w, 1);
        break;
    case 4:                                 /* v_circle: radius in ptsin[4] */
        ellipse_path(w, pt[0], pt[1], pt[4], pt[4], 0, 3600, 0, 1);
        vdi_fill_path(w, 1);
        break;
    case 5:                                 /* v_ellipse: radii ptsin[2], [3] */
        ellipse_path(w, pt[0], pt[1], pt[2], pt[3], 0, 3600, 0, 1);
        vdi_fill_path(w, 1);
        break;
    case 6:                                 /* v_ellarc */
        line_attrs(w);
        ellipse_path(w, pt[0], pt[1], pt[2], pt[3], in[0], in[1], 0, 0);
        cairo_stroke(w->cr);
        break;
    case 7:                                 /* v_ellpie */
        ellipse_path(w, pt[0], pt[1], pt[2], pt[3], in[0], in[1], 1, 0);
        vdi_fill_path(w, 1);
        break;
    case 8:                                 /* v_rbox */
        line_attrs(w);
        rbox_path(w, pt);
        cairo_stroke(w->cr);
        break;
    }
}

/* ---- the dispatcher ---------------------------------------------------------- */

static short set_short(short *intout, short v)
{
    intout[0] = v;
    return v;
}

static void vdi_call(VDIPB *pb);

/* A TOS program's own screen (G4h): its planes into the shadow before
 * each call, what the call drew back into them after. */
/* X11e S1: pixels drawn on a shadowed screen, the tiles they are in marked for the kernel's copier
 * (after the drawing: a tile it takes meanwhile is marked again) */
void vdi_mark(int x1, int y1, int x2, int y2)
{
    struct vdi_dirty *d = vdi_scr.dirty;

    if (!d)
        return;
    if (x1 < 0)
        x1 = 0;
    if (y1 < 0)
        y1 = 0;
    if (x2 >= (int)vdi_scr.w)
        x2 = (int)vdi_scr.w - 1;
    if (y2 >= (int)vdi_scr.h)
        y2 = (int)vdi_scr.h - 1;
    if (x1 > x2 || y1 > y2)
        return;
    for (int r = y1 / d->tile_h; r <= y2 / d->tile_h && r < d->rows; r++)
        for (int c = x1 / d->tile_w; c <= x2 / d->tile_w && c < d->cols; c++)
            __atomic_store_n(&d->tile[r * d->cols + c], 1, __ATOMIC_RELEASE);
}

/* the tiles a drawing call may have touched: its workstation's clip, else the screen -- a copy's
 * destination rectangle, nothing for a copy into memory; v_clrwk and the escapes the whole screen */
static void mark_drawn(const VDIPB *pb)
{
    const short *c = pb->contrl, *pt = pb->ptsin;
    short op = c[0];

    switch (op) {
    case 3: case 5: case 6: case 7: case 8: case 9: case 10: case 11:
    case 103: case 109: case 114: case 121: case 241:
        break;
    default:
        return;
    }
    struct ws *w = ws_of(c[6]);
    if (!w || w->prn || w->drv)
        return;
    int x1 = 0, y1 = 0, x2 = (int)vdi_scr.w - 1, y2 = (int)vdi_scr.h - 1;
    if (op == 3 || op == 5) {               /* the escapes' text screen ignores the clip */
        if (op == 3 || c[5] != 1)           /* vq_chcells draws nothing */
            vdi_mark(x1, y1, x2, y2);
        return;
    }
    if (op == 109 || op == 121) {
        uint64_t a = (uint16_t)c[11] | (uint64_t)(uint16_t)c[12] << 16 | (uint64_t)(uint16_t)c[13] << 32 |
                     (uint64_t)(uint16_t)c[14] << 48;
        const MFDB *d = (const MFDB *)(uintptr_t)a;
        if (d && d->fd_addr && d->fd_addr != (void *)vdi_scr.fb)
            return;                         /* into memory */
        x1 = pt[4] < pt[6] ? pt[4] : pt[6];
        x2 = pt[4] < pt[6] ? pt[6] : pt[4];
        y1 = pt[5] < pt[7] ? pt[5] : pt[7];
        y2 = pt[5] < pt[7] ? pt[7] : pt[5];
    } else if (op == 114) {
        x1 = pt[0] < pt[2] ? pt[0] : pt[2];
        x2 = pt[0] < pt[2] ? pt[2] : pt[0];
        y1 = pt[1] < pt[3] ? pt[1] : pt[3];
        y2 = pt[1] < pt[3] ? pt[3] : pt[1];
    }
    if (w->clip) {
        int cx1 = w->cx1 < w->cx2 ? w->cx1 : w->cx2, cx2 = w->cx1 < w->cx2 ? w->cx2 : w->cx1;
        int cy1 = w->cy1 < w->cy2 ? w->cy1 : w->cy2, cy2 = w->cy1 < w->cy2 ? w->cy2 : w->cy1;
        x1 = x1 > cx1 ? x1 : cx1;
        y1 = y1 > cy1 ? y1 : cy1;
        x2 = x2 < cx2 ? x2 : cx2;
        y2 = y2 < cy2 ? y2 : cy2;
    }
    vdi_mark(x1, y1, x2, y2);
}

void vdi(VDIPB *pb)
{
    if (vdi_scr.virt)
        vdi_virt_in();
    vdi_call(pb);
    if (vdi_scr.virt)
        vdi_virt_out();
    else if (vdi_scr.dirty)
        mark_drawn(pb);
}

static void vdi_call(VDIPB *pb)
{
    short *c = pb->contrl, *in = pb->intin, *pt = pb->ptsin, *io = pb->intout, *po = pb->ptsout;
    short op = c[0], nin = c[3], npt = c[1];
    const char *drv;
    struct ws *w = ws_of(c[6]);
    c[2] = c[4] = 0;
    if (w && w->drv) {                      /* a driver's workstation: its */
        if (op == 2)
            drv_ws_close(w);
        else
            w->drv_call(w->drv, pb);
        return;
    }
    if (!w && op != 1 && op != 100)
        return;                             /* no such workstation: nothing */
    if (w && w->prn && vdi_prn_call(w, op, c, in, pt, io, po))
        return;                             /* a printer's own (D117) */
    if (c[5] == 13 && (op == 6 || op == 9 || op == 11)) {     /* NVDI's Bezier curves (vdix.c) */
        vdix(w, pb);
        return;
    }
    switch (op) {
    case 1:                                 /* v_opnwk: the device's driver */
        drv = device_driver(in ? in[0] : 1);
        if (in && in[0] >= 21 && in[0] <= 30 && (!drv || !strcmp(drv, "PRINTER"))) {
            c[6] = vdi_prn_open(in[0], in, io, NULL);  /* the printers (D117): VDI.SLB's own */
            if (c[6]) {
                memcpy(po, io + 45, 12 * sizeof(short));
                c[4] = 45;
                c[2] = 6;
            }
            break;
        }
        if (!drv) {
            c[6] = 0;
            break;
        }
        if (strcmp(drv, "SCREEN") && strcmp(drv, "VDI.SLB")) {
            c[6] = drv_open(drv, in, io);
            if (c[6]) {
                memcpy(po, io + 45, 12 * sizeof(short));
                c[4] = 45;
                c[2] = 6;
            }
            break;
        }
        __attribute__((fallthrough));      /* the screen */
    case 100:                               /* v_opnvwk */
        if (c[5] != 0) {                    /* EdDI's v_opnbm, v_resize_bm, v_open_bm (vdix.c) */
            vdix(w, pb);
            break;
        }
        c[6] = ws_open(in, op == 1);
        if (c[6]) {
            work_out_fill(io);
            memcpy(po, io + 45, 12 * sizeof(short));
            c[4] = 45;
            c[2] = 6;
        }
        break;
    case 2:                                 /* v_clswk */
    case 101:                               /* v_clsvwk */
        ws_close(w);
        break;
    case 3:                                 /* v_clrwk */
        cairo_save(w->cr);
        cairo_reset_clip(w->cr);
        cairo_set_operator(w->cr, CAIRO_OPERATOR_SOURCE);
        vdi_source_raw(w->cr, WHITE);
        cairo_paint(w->cr);
        cairo_restore(w->cr);
        vdi_flush(w);
        break;
    case 4:                                 /* v_updwk */
        vdi_flush(w);
        break;
    case 6:                                 /* v_pline */
        polyline(w, npt, pt);
        vdi_flush(w);
        break;
    case 7:                                 /* v_pmarker */
        markers(w, npt, pt);
        vdi_flush(w);
        break;
    case 9:                                 /* v_fillarea */
        for (int i = 0; i < npt; i++) {
            if (i)
                cairo_line_to(w->cr, pt[2 * i] + 0.5, pt[2 * i + 1] + 0.5);
            else
                cairo_move_to(w->cr, pt[0] + 0.5, pt[1] + 0.5);
        }
        cairo_close_path(w->cr);
        vdi_fill_path(w, 1);
        vdi_flush(w);
        break;
    case 11:                                /* the GDPs; 10, v_justified, text's */
        if (c[5] == 10)
            vdi_text(w, op, c[5], c, in, pt, io, po);
        else
            gdp(w, c[5], pt, in);
        vdi_flush(w);
        break;
    case 8:                                 /* v_gtext (G4c: vditext.c) */
    case 12:                                /* vst_height */
    case 13:                                /* vst_rotation */
    case 21:                                /* vst_font */
    case 22:                                /* vst_color */
    case 38:                                /* vqt_attributes */
    case 39:                                /* vst_alignment */
    case 106:                               /* vst_effects */
    case 107:                               /* vst_point */
    case 116:                               /* vqt_extent */
    case 117:                               /* vqt_width */
    case 119:                               /* vst_load_fonts */
    case 120:                               /* vst_unload_fonts */
    case 130:                               /* vqt_name */
    case 131:                               /* vqt_fontinfo */
        vdi_text(w, op, c[5], c, in, pt, io, po);
        break;
    case 14:                                /* vs_color(index, rgb[3]) */
        if (nin >= 4 && in[0] >= 0 && in[0] < PENS)
            for (int k = 0; k < 3; k++)
                w->pens[in[0]][k] = in[1 + k] < 0 ? 0 : in[1 + k] > 1000 ? 1000 : in[1 + k];
        if (nin >= 4 && !w->prn)
            vdi_virt_color(in[0]);          /* an indexed screen's palette (G4h) */
        break;
    case 15:                                /* vsl_type */
        w->l_type = in[0] >= 1 && in[0] <= 7 ? in[0] : SOLID;
        set_short(io, w->l_type);
        c[4] = 1;
        break;
    case 16:                                /* vsl_width: odd, at least 1 */
        w->l_width = pt[0] < 1 ? 1 : pt[0] > 63 ? 63 : (pt[0] | 1);
        po[0] = w->l_width;
        po[1] = 0;
        c[2] = 1;
        break;
    case 17:                                /* vsl_color */
        w->l_color = vdi_clamp_pen(in[0]);
        set_short(io, w->l_color);
        c[4] = 1;
        break;
    case 18:                                /* vsm_type */
        w->m_type = in[0] >= 1 && in[0] <= 6 ? in[0] : 3;
        set_short(io, w->m_type);
        c[4] = 1;
        break;
    case 19:                                /* vsm_height */
        w->m_height = pt[1] < 1 ? 1 : pt[1] > 63 ? 63 : pt[1];
        po[0] = w->m_height;
        po[1] = w->m_height;
        c[2] = 1;
        break;
    case 20:                                /* vsm_color */
        w->m_color = vdi_clamp_pen(in[0]);
        set_short(io, w->m_color);
        c[4] = 1;
        break;
    case 23:                                /* vsf_interior */
        w->f_interior = in[0] >= 0 && in[0] <= 4 ? in[0] : FIS_HOLLOW;
        set_short(io, w->f_interior);
        c[4] = 1;
        break;
    case 24:                                /* vsf_style */
        w->f_style = w->f_interior == FIS_HATCH ? (in[0] >= 1 && in[0] <= 12 ? in[0] : 1)
                                                : (in[0] >= 1 && in[0] <= 24 ? in[0] : 1);
        set_short(io, w->f_style);
        c[4] = 1;
        break;
    case 25:                                /* vsf_color */
        w->f_color = vdi_clamp_pen(in[0]);
        set_short(io, w->f_color);
        c[4] = 1;
        break;
    case 26:                                /* vq_color(index, flag) */
        if (in[0] < 0 || in[0] >= PENS) {
            io[0] = -1;
        } else {
            io[0] = in[0];
            for (int k = 0; k < 3; k++)
                io[1 + k] = w->pens[in[0]][k];
        }
        c[4] = 4;
        break;
    case 32:                                /* vswr_mode: 1-4 */
        w->wrmode = in[0] >= MD_REPLACE && in[0] <= MD_ERASE ? in[0] : MD_REPLACE;
        set_short(io, w->wrmode);
        c[4] = 1;
        break;
    case 35:                                /* vql_attributes */
        io[0] = w->l_type;
        io[1] = w->l_color;
        io[2] = w->wrmode;
        io[3] = w->l_beg;
        io[4] = w->l_end;
        po[0] = w->l_width;
        po[1] = 0;
        c[4] = 5;
        c[2] = 1;
        break;
    case 36:                                /* vqm_attributes */
        io[0] = w->m_type;
        io[1] = w->m_color;
        io[2] = w->wrmode;
        po[0] = w->m_height;
        po[1] = w->m_height;
        c[4] = 3;
        c[2] = 1;
        break;
    case 37:                                /* vqf_attributes */
        io[0] = w->f_interior;
        io[1] = w->f_color;
        io[2] = w->f_style;
        io[3] = w->wrmode;
        io[4] = w->f_perimeter;
        c[4] = 5;
        break;
    case 5:                                 /* the escapes (vdiinput.c) */
        vdi_escape(w, c[5], c, in, pt, io, po);
        break;
    case 28:                                /* vrq_locator, vsm_locator (vdiinput.c) */
    case 29:                                /* the valuator */
    case 30:                                /* the choice */
    case 31:                                /* the string */
    case 33:                                /* vsin_mode */
    case 111:                               /* vsc_form */
    case 115:                               /* vqin_mode */
    case 118:                               /* vex_timv */
    case 122:                               /* v_show_c */
    case 123:                               /* v_hide_c */
    case 124:                               /* vq_mouse */
    case 125:                               /* vex_butv */
    case 126:                               /* vex_motv */
    case 127:                               /* vex_curv */
    case 128:                               /* vq_key_s */
        vdi_input(w, op, c, in, pt, io, po);
        break;
    case 10:                                /* v_cellarray (vdiraster.c) */
    case 27:                                /* vq_cellarray */
    case 103:                               /* v_contourfill */
    case 105:                               /* v_get_pixel */
    case 109:                               /* vro_cpyfm */
    case 110:                               /* vr_trnfm */
    case 121:                               /* vrt_cpyfm */
        vdi_raster(w, op, c, in, pt, io, po);
        break;
    case 102:                               /* vq_extnd(owflag) */
        if (in[0])
            extnd_fill(io);
        else {
            work_out_fill(io);              /* v_opnvwk's, its sizes too (D118) */
            io[10] = (short)(1 + w->t_loaded);  /* the fonts: the system font and those loaded */
        }
        memcpy(po, io + 45, 12 * sizeof(short));
        c[4] = 45;
        c[2] = 6;
        break;
    case 104:                               /* vsf_perimeter */
        w->f_perimeter = in[0] ? 1 : 0;
        set_short(io, w->f_perimeter);
        c[4] = 1;
        break;
    case 108:                               /* vsl_ends */
        w->l_beg = in[0] >= 0 && in[0] <= 2 ? in[0] : SQUARED;
        w->l_end = in[1] >= 0 && in[1] <= 2 ? in[1] : SQUARED;
        break;
    case 112:                               /* vsf_udpat(pattern, planes: 1) */
        for (int k = 0; k < 16 && k < nin; k++)
            w->f_udpat[k] = (uint16_t)in[k];
        break;
    case 113:                               /* vsl_udsty */
        w->l_udsty = (unsigned short)in[0];
        break;
    case 114: {                             /* vr_recfl: the fill, no perimeter */
        short x1 = pt[0] < pt[2] ? pt[0] : pt[2], x2 = pt[0] < pt[2] ? pt[2] : pt[0];
        short y1 = pt[1] < pt[3] ? pt[1] : pt[3], y2 = pt[1] < pt[3] ? pt[3] : pt[1];
        cairo_rectangle(w->cr, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
        vdi_fill_path(w, 0);
        vdi_flush(w);
        break;
    }
    case 129:                               /* vs_clip(flag, pxy) */
        w->clip = in[0] ? 1 : 0;
        if (w->clip) {
            w->cx1 = pt[0];
            w->cy1 = pt[1];
            w->cx2 = pt[2];
            w->cy2 = pt[3];
        }
        vdi_clip_set(w);
        break;
    default:                                /* the other dialects' (vdix.c) */
        vdix(w, pb);
        break;
    }
}

/* ---- the bindings (gemlib's) -------------------------------------------------- */

static void call(short op, short sub, short handle, short npt, short *pt, short nin, short *in,
                 short *io, short *po)
{
    short contrl[16] = { op, npt, 0, nin, 0, sub, handle };
    static short dummy[64];
    VDIPB pb = { contrl, in ? in : dummy, pt ? pt : dummy, io ? io : dummy, po ? po : dummy };
    vdi(&pb);
}

void v_opnwk(short *work_in, short *handle, short *work_out)
{
    short contrl[16] = { 1, 0, 0, 11, 0, 0, 0 };
    short po[12];
    VDIPB pb = { contrl, work_in, NULL, work_out, po };
    vdi(&pb);
    *handle = contrl[6];
    memcpy(work_out + 45, po, 12 * sizeof(short));
}

void v_opnvwk(short *work_in, short *handle, short *work_out)
{
    short contrl[16] = { 100, 0, 0, 11, 0, 0, *handle };
    short po[12];
    VDIPB pb = { contrl, work_in, NULL, work_out, po };
    vdi(&pb);
    *handle = contrl[6];
    memcpy(work_out + 45, po, 12 * sizeof(short));
}

void v_clswk(short h) { call(2, 0, h, 0, NULL, 0, NULL, NULL, NULL); }
void v_form_adv(short h) { call(5, 20, h, 0, NULL, 0, NULL, NULL, NULL); }
void v_clear_disp_list(short h) { call(5, 22, h, 0, NULL, 0, NULL, NULL, NULL); }
void v_clsvwk(short h) { call(101, 0, h, 0, NULL, 0, NULL, NULL, NULL); }
void v_clrwk(short h) { call(3, 0, h, 0, NULL, 0, NULL, NULL, NULL); }
void v_updwk(short h) { call(4, 0, h, 0, NULL, 0, NULL, NULL, NULL); }

void vs_clip(short h, short flag, short *pxy)
{
    short in[1] = { flag };
    call(129, 0, h, 2, pxy, 1, in, NULL, NULL);
}

void vq_extnd(short h, short owflag, short *work_out)
{
    short in[1] = { owflag }, po[12];
    call(102, 0, h, 0, NULL, 1, in, work_out, po);
    memcpy(work_out + 45, po, 12 * sizeof(short));
}

void v_pline(short h, short n, short *pxy) { call(6, 0, h, n, pxy, 0, NULL, NULL, NULL); }
void v_pmarker(short h, short n, short *pxy) { call(7, 0, h, n, pxy, 0, NULL, NULL, NULL); }
void v_fillarea(short h, short n, short *pxy) { call(9, 0, h, n, pxy, 0, NULL, NULL, NULL); }
void vr_recfl(short h, short *pxy) { call(114, 0, h, 2, pxy, 0, NULL, NULL, NULL); }
void v_bar(short h, short *pxy) { call(11, 1, h, 2, pxy, 0, NULL, NULL, NULL); }
void v_rbox(short h, short *pxy) { call(11, 8, h, 2, pxy, 0, NULL, NULL, NULL); }
void v_rfbox(short h, short *pxy) { call(11, 9, h, 2, pxy, 0, NULL, NULL, NULL); }

void v_arc(short h, short x, short y, short radius, short beg, short end)
{
    short pt[8] = { x, y, 0, 0, 0, 0, radius, 0 }, in[2] = { beg, end };
    call(11, 2, h, 4, pt, 2, in, NULL, NULL);
}

void v_pieslice(short h, short x, short y, short radius, short beg, short end)
{
    short pt[8] = { x, y, 0, 0, 0, 0, radius, 0 }, in[2] = { beg, end };
    call(11, 3, h, 4, pt, 2, in, NULL, NULL);
}

void v_circle(short h, short x, short y, short radius)
{
    short pt[6] = { x, y, 0, 0, radius, 0 };
    call(11, 4, h, 3, pt, 0, NULL, NULL, NULL);
}

void v_ellipse(short h, short x, short y, short xr, short yr)
{
    short pt[4] = { x, y, xr, yr };
    call(11, 5, h, 2, pt, 0, NULL, NULL, NULL);
}

void v_ellarc(short h, short x, short y, short xr, short yr, short beg, short end)
{
    short pt[4] = { x, y, xr, yr }, in[2] = { beg, end };
    call(11, 6, h, 2, pt, 2, in, NULL, NULL);
}

void v_ellpie(short h, short x, short y, short xr, short yr, short beg, short end)
{
    short pt[4] = { x, y, xr, yr }, in[2] = { beg, end };
    call(11, 7, h, 2, pt, 2, in, NULL, NULL);
}

static short set1(short op, short h, short v)
{
    short in[1] = { v }, io[1] = { 0 };
    call(op, 0, h, 0, NULL, 1, in, io, NULL);
    return io[0];
}

short vswr_mode(short h, short m) { return set1(32, h, m); }
short vsl_type(short h, short s) { return set1(15, h, s); }
short vsl_color(short h, short c) { return set1(17, h, c); }
short vsm_type(short h, short s) { return set1(18, h, s); }
short vsm_color(short h, short c) { return set1(20, h, c); }
short vsf_interior(short h, short s) { return set1(23, h, s); }
short vsf_style(short h, short s) { return set1(24, h, s); }
short vsf_color(short h, short c) { return set1(25, h, c); }
short vsf_perimeter(short h, short f) { return set1(104, h, f); }

void vsl_udsty(short h, short pattern)
{
    short in[1] = { pattern };
    call(113, 0, h, 0, NULL, 1, in, NULL, NULL);
}

short vsl_width(short h, short width)
{
    short pt[2] = { width, 0 }, po[2] = { 0, 0 };
    call(16, 0, h, 1, pt, 0, NULL, NULL, po);
    return po[0];
}

short vsm_height(short h, short height)
{
    short pt[2] = { 0, height }, po[2] = { 0, 0 };
    call(19, 0, h, 1, pt, 0, NULL, NULL, po);
    return po[1];
}

void vsl_ends(short h, short beg, short end)
{
    short in[2] = { beg, end };
    call(108, 0, h, 0, NULL, 2, in, NULL, NULL);
}

void vsf_udpat(short h, short *pattern, short planes)
{
    call(112, 0, h, 0, NULL, (short)(16 * planes), pattern, NULL, NULL);
}

void vs_color(short h, short index, short *rgb)
{
    short in[4] = { index, rgb[0], rgb[1], rgb[2] };
    call(14, 0, h, 0, NULL, 4, in, NULL, NULL);
}

short vq_color(short h, short index, short flag, short *rgb)
{
    short in[2] = { index, flag }, io[4] = { 0 };
    call(26, 0, h, 0, NULL, 2, in, io, NULL);
    rgb[0] = io[1];
    rgb[1] = io[2];
    rgb[2] = io[3];
    return io[0];
}

void vql_attributes(short h, short *attrib)
{
    short io[5], po[2];
    call(35, 0, h, 0, NULL, 0, NULL, io, po);
    memcpy(attrib, io, 5 * sizeof(short));
    attrib[5] = po[0];
}

void vqm_attributes(short h, short *attrib)
{
    short io[3], po[2];
    call(36, 0, h, 0, NULL, 0, NULL, io, po);
    memcpy(attrib, io, 3 * sizeof(short));
    attrib[3] = po[0];
    attrib[4] = po[1];
}

void vqf_attributes(short h, short *attrib)
{
    short io[5];
    call(37, 0, h, 0, NULL, 0, NULL, io, NULL);
    memcpy(attrib, io, 5 * sizeof(short));
}

/* An MFDB's address in four words of contrl, low word first (abi.md §8). */
static void put_mfdb(short *c, const MFDB *m)
{
    uint64_t a = (uint64_t)(uintptr_t)m;
    for (int k = 0; k < 4; k++)
        c[k] = (short)(a >> (16 * k));
}

void vro_cpyfm(short h, short mode, short *pxy, MFDB *src, MFDB *dst)
{
    short contrl[16] = { 109, 4, 0, 1, 0, 0, h }, in[1] = { mode };
    put_mfdb(contrl + 7, src);
    put_mfdb(contrl + 11, dst);
    VDIPB pb = { contrl, in, pxy, NULL, NULL };
    vdi(&pb);
}

void vrt_cpyfm(short h, short mode, short *pxy, MFDB *src, MFDB *dst, short *color_index)
{
    short contrl[16] = { 121, 4, 0, 3, 0, 0, h }, in[3] = { mode, color_index[0], color_index[1] };
    put_mfdb(contrl + 7, src);
    put_mfdb(contrl + 11, dst);
    VDIPB pb = { contrl, in, pxy, NULL, NULL };
    vdi(&pb);
}

void vr_trnfm(short h, MFDB *src, MFDB *dst)
{
    short contrl[16] = { 110, 0, 0, 0, 0, 0, h };
    put_mfdb(contrl + 7, src);
    put_mfdb(contrl + 11, dst);
    VDIPB pb = { contrl, NULL, NULL, NULL, NULL };
    vdi(&pb);
}

void v_cellarray(short h, short *pxy, short row_length, short el_used, short num_rows,
                 short wrt_mode, short *colarray)
{
    short contrl[16] = { 10, 2, 0, (short)(row_length * num_rows), 0, 0, h,
                         row_length, el_used, num_rows, wrt_mode };
    VDIPB pb = { contrl, colarray, pxy, NULL, NULL };
    vdi(&pb);
}

void vq_cellarray(short h, short *pxy, short row_len, short num_rows, short *el_used,
                  short *rows_used, short *status, short *colarray)
{
    short contrl[16] = { 27, 2, 0, 0, 0, 0, h, row_len, num_rows };
    VDIPB pb = { contrl, NULL, pxy, colarray, NULL };
    vdi(&pb);
    *el_used = contrl[9];
    *rows_used = contrl[10];
    *status = contrl[11];
}

void v_contourfill(short h, short x, short y, short index)
{
    short pt[2] = { x, y }, in[1] = { index };
    call(103, 0, h, 1, pt, 1, in, NULL, NULL);
}

/* True colour: pel the pixel's high word (0x00RR), index its low
 * (0xGGBB), as on a Falcon's and NVDI's 32-bit screens. */
void v_get_pixel(short h, short x, short y, short *pel, short *index)
{
    short pt[2] = { x, y }, io[3] = { 0 };
    call(105, 0, h, 1, pt, 0, NULL, io, NULL);
    *pel = io[0];
    *index = io[1];
}

/* ---- the metafiles' escapes (G4f) ------------------------------------------------ */

static void mcall(short h, short sub, short npt, short *pt, short nin, short *in)
{
    short contrl[16] = { 5, npt, 0, nin, 0, sub, h };
    static short dummy[64];
    VDIPB pb = { contrl, in ? in : dummy, pt ? pt : dummy, dummy, dummy };
    vdi(&pb);
}

void v_meta_extents(short h, short min_x, short min_y, short max_x, short max_y)
{
    short pt[4] = { min_x, min_y, max_x, max_y };
    mcall(h, 98, 2, pt, 0, NULL);
}

void v_write_meta(short h, short num_intin, short *intin, short num_ptsin, short *ptsin)
{
    mcall(h, 99, num_ptsin, ptsin, num_intin, intin);
}

void vm_pagesize(short h, short pgwidth, short pgheight)
{
    short in[3] = { 0, pgwidth, pgheight };
    mcall(h, 99, 0, NULL, 3, in);
}

void vm_coords(short h, short llx, short lly, short urx, short ury)
{
    short in[5] = { 1, llx, lly, urx, ury };
    mcall(h, 99, 0, NULL, 5, in);
}

void vm_filename(short h, const char *name)
{
    short in[128];
    int n = 0;
    while (name[n] && n < 127) {
        in[n] = (short)(unsigned char)name[n];
        n++;
    }
    mcall(h, 100, 0, NULL, (short)n, in);
}
