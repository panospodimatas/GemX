/* OpenTOS -- VDI.SLB's own: the screen, a workstation, between its
 * files (lib/vdi).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef VDI_INT_H
#define VDI_INT_H

#include <cairo.h>
#include <stddef.h>
#include <stdint.h>
#include <threads.h>
#include <vdi.h>

#define MAX_WS      16
#define PENS        256
#define PIXEL_UM    265             /* 96 dpi (D23) */

/* X11e S1: the kernel's dirty page beside a shadowed screen, a byte per tile (include/ot/shadow.h's
 * struct ot_dirty, the same layout): set after drawing there, the kernel's copier takes it */
#define VDI_DIRTY_MAGIC 0x44495254u     /* 'DIRT' */
struct vdi_dirty {
    uint32_t magic;
    uint16_t tile_w, tile_h, cols, rows;
    uint32_t hold;                  /* GEM.PRG's: a program holds the screen (wind_update) */
    uint32_t direct;                /* GemBSD: a program writes the screen itself (Physbase): all shown */
    uint8_t  tile[];
};

struct vdi_screen {
    int              refs;
    struct vdi_dirty *dirty;        /* X11e S1: the screen is the kernel's shadow: mark what is drawn */
    long             disp;          /* DISPLAY$'s handle */
    uint8_t         *fb;
    unsigned         w, h, pitch;
    cairo_surface_t *surf;
    short            pen[PENS][3]; /* 0-1000 each */
    uint32_t         invert;        /* XOR's: every bit a pixel has */
    int              mem;           /* fb a remote desktop's memory screen (G5h): shared memory */
    /* a TOS program's own screen (vdivirt.c, G4h): fb its shadow */
    int              virt, indexed, rez;
    unsigned         planes;
    uint8_t         *vbase, *vcopy, *vrow;
    size_t           vline;
    mtx_t            vlock;
};

struct ws {
    int      used, phys;
    cairo_t *cr;
    short    wrmode;
    short    l_type, l_width, l_color, l_beg, l_end;
    unsigned short l_udsty;
    short    m_type, m_height, m_color;
    short    f_interior, f_style, f_color, f_perimeter;
    uint16_t f_udpat[16];
    short    clip, cx1, cy1, cx2, cy2;
    /* text (vditext.c) */
    int      t_font;                /* index in the font table */
    short    t_loaded;              /* the fonts vst_load_fonts added for it (D118) */
    double   t_size;                /* the em's pixels */
    short    t_rotation, t_color, t_effects, t_halign, t_valign;
    /* input (vdiinput.c): each device's mode, 1 request, 2 sample */
    short    in_mode[5];
    /* a driver's workstation (G4f): its .SLB, which takes every call */
    void    *drv;
    void   (*drv_call)(void *drv, VDIPB *pb);
    void   (*drv_close)(void *drv);
    long     drv_lib;
    /* the pens it draws in: the screen's, or a printer's own; a point's
     * pixels are dpi / 72 (the screen's 96, D23) */
    short  (*pens)[3];
    double   dpi;
    /* a printer's (vdiprint.c, D117): its job, the page cr draws on */
    struct prn_job *prn;
};

extern struct vdi_screen vdi_scr;

/* a workstation's: a pen's colour, a screen of indexes (G4h: never a
 * printer's), what XOR inverts */
static inline int vdi_indexed(const struct ws *w)
{
    return !w->prn && vdi_scr.indexed;
}
static inline uint32_t vdi_invert(const struct ws *w)
{
    return w->prn || !vdi_scr.invert ? 0xFFFFFF : vdi_scr.invert;
}
void vdi_flush(struct ws *w);               /* what was drawn, onto the screen */
void vdi_mark(int x1, int y1, int x2, int y2);  /* X11e S1: pixels drawn, for the copier */
uint32_t vdi_ws_pen_pixel(struct ws *w, short pen);

/* vdi.c: the workstations, for vdiprint.c */
struct ws *vdi_ws_alloc(short *handle);     /* a free one, zeroed and used */
struct ws *vdi_ws_of(short handle);         /* an open one, or NULL */
void vdi_ws_defaults(struct ws *w, const short *in);
void vdi_pens_init(short (*pen)[3]);
void vdi_clip_set(struct ws *w);

struct gemvdi_state;
const struct gemvdi_state *vdi_gemvdi(void);    /* NULL: GEMVDI.PRG not resident */

void vdi_source_pen(struct ws *w, short pen);
uint32_t vdi_pen_pixel(short pen);

/* a pen's level (0-1000) as a pixel's byte, as cairo makes it -- the
 * level a double, 65535 times it rounded a short, its high byte -- so a
 * pen is one colour whether cairo draws it or the raster code (G6c) */
static inline unsigned vdi_level_byte(short l)
{
    return (unsigned)(((long)l * 65535 * 2 / 1000 + 1) / 2) >> 8;
}
void vdi_source_raw(cairo_t *cr, short pen);
short vdi_clamp_pen(short c);
void vdi_fill_path(struct ws *w, int perimeter);

/* vditext.c */
void vdi_text_init(struct ws *w, short font_id, short color);
void vdi_text(struct ws *w, short op, short sub, short *c, short *in, short *pt, short *io, short *po);
void vdi_alpha_cell(struct ws *w, int *cw, int *ch);
void vdi_alpha_text(struct ws *w, int x, int y, const short *cp, int n, int reverse);
void vdi_text_echo(struct ws *w, short x, short y, const short *cp, int n);
int vdi_codes(const char *s, short *in, int n);
char *vdi_utf8(const short *in, int n);

/* vdiraster.c */
void vdi_raster(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po);

/* vdiinput.c */
void vdi_input_start(void);
void vdi_input_stop(void);
void vdi_input(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po);
void vdi_escape(struct ws *w, short sub, short *c, short *in, short *pt, short *io, short *po);

/* vdiprint.c (D117): devices 21-30.  vdi_prn_call: 1 if the call was
 * the printer's own, 0 for vdi.c's drawing (the page marked drawn) */
short vdi_prn_open(short device, const short *in, short *io, const PRN_SETTINGS *s);
int vdi_prn_call(struct ws *w, short op, short *c, short *in, short *pt, short *io, short *po);
int vdi_prn_cpyfm_draw(struct ws *w, cairo_surface_t *img, int op, int dx, int dy);

/* vdivirt.c (G4h) */
unsigned vdi_virt_index(short pen);
int vdi_virt_open(void);
void vdi_virt_pens(void);
void vdi_virt_color(short pen);
void vdi_virt_in(void);
void vdi_virt_out(void);
void vdi_virt_close(void);

#endif
