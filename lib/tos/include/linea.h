/*
 * linea.h - Line-A, the ST's graphics primitives, for programs recompiled for Gem-X (libtos's linea.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Line-A drew straight into the ST's video memory; on Gem-X it draws straight into GEM's screen, the
 * framebuffer every GEM program shares (screen.c), as the ST's did: no window, no AES, the whole screen.
 * A colour is the ST's: an index 0-15 (COLBIT0..3, TEXTFG ...), shown in the palette Setpalette and
 * Setcolor keep.  The calls take their arguments from the Line-A variables, as the 68000's $A00x took
 * them, through MiNTLib's names (linea0 .. lineaf, __aline, __fonts, __funcs, the upper-case fields) and
 * Pure C's (linea_init, put_pixel .., Linea, Fonts, Vdiesc, the lower-case fields).
 *
 * Gem-X's: a pointer is 64 bits, so copy_raster (lineae) takes its two MFDBs' addresses from CONTRL[7..10]
 * (the source) and CONTRL[11..14] (the destination), each a pointer's width there; an MFDB whose fd_addr
 * is NULL is the screen.  A form in memory is the ST's: planes of 16-bit words interleaved, the leftmost
 * pixel a word's bit 15.  The text blitter's fonts are EmuTOS's ST system fonts (6x6, 8x8, 8x16).
 */
#ifndef _LINEA_H
#define _LINEA_H

#ifdef __cplusplus
extern "C" {
#endif

/* a font's header: Line-A's FONT_HDR (MiNTLib's __FONT) */
typedef struct _font_hdr {
    short           font_id, size;
    char            name[32];
    unsigned short  first_ade, last_ade, top, ascent, half, descent, bottom;
    unsigned short  max_char_width, max_cell_width, left_offset, right_offset, thicken, ul_size;
    unsigned short  lighten, skew, flags;
    const unsigned char  *h_table;
    const unsigned short *off_table;
    const unsigned short *dat_table;
    unsigned short  form_width, form_height;
    struct _font_hdr *next_font;
    unsigned short  reserved;
} FONT_HDR, __FONT;

/* the Line-A variables (MiNTLib's names, and Pure C's) */
#define __LA2(a, b)   union { short a; short b; }
typedef struct {
    __LA2(VPLANES, v_planes);
    __LA2(VWRAP, v_lin_wr);
    union { short *CONTRL; short *contrl; };
    union { short *INTIN; short *intin; };
    union { short *PTSIN; short *ptsin; };
    union { short *INTOUT; short *intout; };
    union { short *PTSOUT; short *ptsout; };
    __LA2(COLBIT0, fg_bp_1);
    __LA2(COLBIT1, fg_bp_2);
    __LA2(COLBIT2, fg_bp_3);
    __LA2(COLBIT3, fg_bp_4);
    __LA2(LSTLIN, lstlin);
    __LA2(LNMASK, ln_mask);
    __LA2(WMODE, wrt_mode);
    __LA2(X1, x1);
    __LA2(Y1, y1);
    __LA2(X2, x2);
    __LA2(Y2, y2);
    union { short *PATPTR; short *patptr; };
    __LA2(PATMSK, patmsk);
    __LA2(MFILL, multifill);
    __LA2(CLIP, clip);
    __LA2(XMINCL, xmn_clip);
    __LA2(YMINCL, ymn_clip);
    __LA2(XMAXCL, xmx_clip);
    __LA2(YMAXCL, ymx_clip);
    __LA2(XDDA, xacc_dda);
    __LA2(DDAINC, dda_inc);
    __LA2(SCALDIR, t_sclsts);
    __LA2(MONO, mono_status);
    __LA2(SOURCEX, sourcex);
    __LA2(SOURCEY, sourcey);
    __LA2(DESTX, destx);
    __LA2(DESTY, desty);
    __LA2(DELX, delx);
    __LA2(DELY, dely);
    union { const void *FBASE; const void *fbase; };
    __LA2(FWIDTH, fwidth);
    __LA2(STYLE, style);
    __LA2(LITEMASK, litemask);
    __LA2(SKEWMASK, skewmask);
    __LA2(WEIGHT, weight);
    __LA2(ROFF, r_off);
    __LA2(LOFF, l_off);
    __LA2(SCALE, scale);
    __LA2(CHUP, chup);
    __LA2(TEXTFG, text_fg);
    union { void *SCRTCHP; void *scrtchp; };
    __LA2(SCRPT2, scrpt2);
    __LA2(TEXTBG, text_bg);
    __LA2(COPYTRAN, copy_tran);
    union { int (*SEEDABORT)(void); int (*fill_abort)(void); };
} __LINEA, LINEA;
#undef __LA2

/* the VDI's escape variables, Line-A's negative ones (Pure C's VDIESC) */
typedef struct {
    long            reserved6;
    const FONT_HDR  *cur_font;
    short           reserved5[23];
    short           m_pos_hx, m_pos_hy, m_planes, m_cdb_bg, m_cdb_fg;
    short           mask_form[32];
    short           inq_tab[45];
    short           dev_tab[45];
    short           gcurx, gcury, m_hid_ct, mouse_bt;
    short           req_col[3][16];
    short           siz_tab[15];
    short           reserved4[2];
    void            *cur_work;
    const FONT_HDR  *def_font;
    const FONT_HDR  *font_ring[4];
    short           font_count;
    short           reserved3[45];
    char            cur_ms_stat, reserved2;
    short           v_hid_cnt, cur_x, cur_y;
    char            cur_flag, mouse_flag;
    long            reserved1;
    short           v_sav_xy[2];
    short           save_len;
    void            *save_addr;
    short           save_stat;
    long            save_area[64];
    void            (*user_tim)(void);
    void            (*next_tim)(void);
    void            (*user_but)(void);
    void            (*user_cur)(void);
    void            (*user_mot)(void);
    short           v_cel_ht, v_cel_mx, v_cel_my, v_cel_wr, v_col_bg, v_col_fg;
    void            *v_cur_ad;
    short           v_cur_off, v_cur_xy[2];
    char            v_period, v_cur_ct;
    const void      *v_fnt_ad;
    short           v_fnt_nd, v_fnt_st, v_fnt_wd, v_rez_hz;
    const void      *v_off_ad;
    short           reserved, v_rez_vt, bytes_lin;
} VDIESC;

/* BitBlt's parameter block ($A007) */
typedef struct {
    short   b_wd, b_ht, plane_ct, fg_col, bg_col;
    char    op_tab[4];
    short   s_xmin, s_ymin;
    void    *s_form;
    short   s_nxwd, s_nxln, s_nxpl;
    short   d_xmin, d_ymin;
    void    *d_form;
    short   d_nxwd, d_nxln, d_nxpl;
    short   *p_addr;
    short   p_nxln, p_nxpl, p_mask;
    char    filler[24];
} BITBLT;

/* a sprite: its definition block and its save block ($A00D, $A00C) */
typedef struct {
    short   xhot, yhot, form, bgcol, fgcol;
    short   image[32];      /* sixteen lines: the mask's word, then the data's */
} SDB;

typedef struct {
    short   ssb_width, ssb_height;
    long    ssb_addr;       /* Gem-X: the saved pixels are libtos's, this their key */
    short   ssb_valid;
    short   save[256];
} SSB, SFORM;

/* a mouse form ($A00B), as the VDI's */
#ifndef __MFORM                     /* <vdi.h>'s, the same layout */
#define __MFORM
typedef struct {
    short           mf_xhot, mf_yhot, mf_nplanes, mf_fg, mf_bg;
    unsigned short  mf_mask[16], mf_data[16];
} MFORM;
#endif

/* ---- MiNTLib's: $A000 .. $A00F, the arguments in the variables ---- */
extern __LINEA *__aline;
extern const __FONT **__fonts;
extern long (**__funcs)(void);

__LINEA *linea0(void);              /* initialise: __aline, __fonts, __funcs */
void    linea1(void);               /* put pixel: PTSIN[0..1], INTIN[0] the colour */
short   linea2(void);               /* get pixel: PTSIN[0..1] */
void    linea3(void);               /* line: X1, Y1, X2, Y2 */
void    linea4(void);               /* horizontal line: X1, X2 at Y1 */
void    linea5(void);               /* filled rectangle: X1, Y1, X2, Y2 */
void    linea6(void);               /* filled polygon: one scan line, Y1; PTSIN, CONTRL[1] points */
void    linea7(BITBLT *);           /* bit block transfer */
void    linea8(void);               /* text block transfer: one character */
void    linea9(void);               /* show the mouse: INTIN[0] 0 at once */
void    lineaa(void);               /* hide the mouse */
void    lineab(void);               /* the mouse's form: INTIN the MFORM's words */
void    lineac(void *ssb);          /* undraw a sprite */
void    linead(short x, short y, const SDB *sdb, void *ssb);   /* draw a sprite */
void    lineae(void);               /* copy raster */
void    lineaf(void);               /* seed fill: PTSIN[0..1], INTIN[0] the colour */

/* ---- Pure C's (and MiNTLib's friendlier names) ---- */
extern LINEA *Linea;
extern VDIESC *Vdiesc;
extern const FONT_HDR **Fonts;

void    linea_init(void);
void    put_pixel(int x, int y, int color);
int     get_pixel(int x, int y);
void    draw_line(int x1, int y1, int x2, int y2);
void    horizontal_line(int x1, int y1, int x2);
void    filled_rect(int x1, int y1, int x2, int y2);
void    filled_polygon(int *xy, int count);
void    bit_blt(BITBLT *bitblt);
void    text_blt(int x, int y, unsigned char c);
void    show_mouse(int flag);
void    hide_mouse(void);
void    transform_mouse(MFORM *mform);
void    undraw_sprite(SFORM *ssb);
void    draw_sprite(int x, int y, SDB *sdb, SFORM *ssb);
void    copy_raster(void);
void    seed_fill(int x, int y, int color);

#ifdef __cplusplus
}
#endif

#endif
