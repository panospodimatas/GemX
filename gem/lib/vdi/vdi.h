/* GemX -- the VDI's bindings (G4, design.md D23, D41, D49).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM's names, numbers and argument orders, gemlib's bindings: each fills
 * a parameter block and calls vdi(), which VDI.SLB answers in the program
 * itself (D41).  The block's arrays are GEM's 16-bit words; the block
 * itself holds 64-bit pointers (abi.md §8).  Coordinates are raster
 * coordinates, (0, 0) the top left pixel.
 */
#ifndef _VDI_H
#define _VDI_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    short *contrl;
    short *intin;
    short *ptsin;
    short *intout;
    short *ptsout;
} VDIPB;

void vdi(VDIPB *pb);

/* A memory form: its address, width and height in pixels, a row's
 * 16-bit words a plane, 1 the standard form and 0 the device's, its
 * planes (1-8, or 32: the screen's).  fd_addr 0 is the screen. */
typedef struct {
    void *fd_addr;
    short fd_w, fd_h, fd_wdwidth, fd_stand, fd_nplanes;
    short fd_r1, fd_r2, fd_r3;
} MFDB;

/* control functions */
void v_opnwk(short *work_in, short *handle, short *work_out);
void v_clswk(short handle);
void v_opnvwk(short *work_in, short *handle, short *work_out);
void v_clsvwk(short handle);
void v_clrwk(short handle);
void v_updwk(short handle);
void vs_clip(short handle, short clip_flag, short *pxy);
void vq_extnd(short handle, short owflag, short *work_out);

/* output functions */
void v_pline(short handle, short count, short *pxy);
void v_pmarker(short handle, short count, short *pxy);
void v_fillarea(short handle, short count, short *pxy);
void vr_recfl(short handle, short *pxy);
void v_bar(short handle, short *pxy);
void v_arc(short handle, short x, short y, short radius, short begang, short endang);
void v_pieslice(short handle, short x, short y, short radius, short begang, short endang);
void v_circle(short handle, short x, short y, short radius);
void v_ellipse(short handle, short x, short y, short xrad, short yrad);
void v_ellarc(short handle, short x, short y, short xrad, short yrad, short begang, short endang);
void v_ellpie(short handle, short x, short y, short xrad, short yrad, short begang, short endang);
void v_rbox(short handle, short *pxy);
void v_rfbox(short handle, short *pxy);

/* attributes */
short vswr_mode(short handle, short mode);
void vs_color(short handle, short index, short *rgb_in);
short vsl_type(short handle, short style);
void vsl_udsty(short handle, short pattern);
short vsl_width(short handle, short width);
short vsl_color(short handle, short color);
void vsl_ends(short handle, short begin, short end);
short vsm_type(short handle, short symbol);
short vsm_height(short handle, short height);
short vsm_color(short handle, short color);
short vsf_interior(short handle, short style);
short vsf_style(short handle, short style);
short vsf_color(short handle, short color);
short vsf_perimeter(short handle, short flag);
void vsf_udpat(short handle, short *pattern, short planes);

/* inquiries */
short vq_color(short handle, short index, short flag, short *rgb);
void vql_attributes(short handle, short *attrib);
void vqm_attributes(short handle, short *attrib);
void vqf_attributes(short handle, short *attrib);

/* text (G4c): the strings are UTF-8 */
void v_gtext(short handle, short x, short y, const char *string);
void v_justified(short handle, short x, short y, const char *string, short length, short wordspace,
                 short charspace);
void vst_height(short handle, short height, short *char_width, short *char_height,
                short *cell_width, short *cell_height);
short vst_point(short handle, short point, short *char_width, short *char_height,
                short *cell_width, short *cell_height);
short vst_rotation(short handle, short angle);
short vst_font(short handle, short font);
short vst_color(short handle, short color);
short vst_effects(short handle, short effects);
void vst_alignment(short handle, short hor_in, short vert_in, short *hor_out, short *vert_out);
void vqt_attributes(short handle, short *attrib);
void vqt_extent(short handle, const char *string, short *extent);
short vqt_width(short handle, short character, short *cell_width, short *left_delta,
                short *right_delta);
short vst_load_fonts(short handle, short reserved);
/* GemX (GEM68): a GDOS's fonts instead of the system's -- the .FNT files names[] in dir, as an Atari's
 * C:\ASSIGN.SYS names them; before the first vst_load_fonts */
void vdi_gdos_fonts(const char *dir, const char *const *names, int n);
void vdi_ws_gdos(short handle);             /* that workstation a GDOS program's: vst_load_fonts counts its fonts */
void vdi_prn_pdf_default(int on);           /* (GEM68's; since D47 device 21 always opens: nothing to do) */
void vdi_prn_name(const char *program);     /* a file printed without the dialog: ~/Documents/<program> <date>.pdf */
void vdi_prn_ask(int (*ask)(char *path, unsigned long room));  /* GEM68, GEM86: Print to PDF's save dialog, at the
                                            * first page; 0 cancels (the pages dropped) */
void vst_unload_fonts(short handle, short reserved);
short vqt_name(short handle, short element, char *name);
short vqt_xname(short handle, short element, char *family, char *style, short *weight, short *width,
                short *italic, short *mono);                /* GemX's: a font's family and style (D99) */
void vqt_fontinfo(short handle, short *minade, short *maxade, short *distances, short *maxwidth,
                  short *effects);

/* raster (G4d) */
void vro_cpyfm(short handle, short mode, short *pxy, MFDB *src, MFDB *dst);
void vrt_cpyfm(short handle, short mode, short *pxy, MFDB *src, MFDB *dst, short *color_index);
void vr_trnfm(short handle, MFDB *src, MFDB *dst);
void v_cellarray(short handle, short *pxy, short row_length, short el_used, short num_rows,
                 short wrt_mode, short *colarray);
void vq_cellarray(short handle, short *pxy, short row_len, short num_rows, short *el_used,
                  short *rows_used, short *status, short *colarray);
void v_contourfill(short handle, short x, short y, short index);
void v_get_pixel(short handle, short x, short y, short *pel, short *index);

/* input (G4e).  The vectors vex_* exchange are called on a thread of
 * VDI.SLB, not in an interrupt (abi.md §8):
 *   int butv(int buttons)        the buttons, bit 0 left, 1 right: kept as returned
 *   void motv(short *x, short *y) where the mouse goes: may change it
 *   void curv(short x, short y)  the cursor drawn there (the VDI's own draws it)
 *   void timv(void)              each tick (vex_timv's tim_conv: its ms) */
#ifndef __MFORM                     /* <linea.h> has it too */
#define __MFORM
typedef struct {
    short mf_xhot, mf_yhot, mf_nplanes;
    short mf_fg;                    /* the mask's pen (GEM's intin[3]) */
    short mf_bg;                    /* the data's pen (intin[4]) */
    unsigned short mf_mask[16], mf_data[16];
} MFORM;
#endif

short vsin_mode(short handle, short dev_type, short mode);
void vqin_mode(short handle, short dev_type, short *input_mode);
void vrq_locator(short handle, short x, short y, short *xout, short *yout, short *term);
short vsm_locator(short handle, short x, short y, short *xout, short *yout, short *term);
void vrq_valuator(short handle, short in, short *out, short *term);
void vsm_valuator(short handle, short in, short *out, short *term, short *status);
void vrq_choice(short handle, short ch_in, short *ch_out);
short vsm_choice(short handle, short *choice);
void vrq_string(short handle, short max_length, short echo_mode, short *echo_xy, char *string);
short vsm_string(short handle, short max_length, short echo_mode, short *echo_xy, char *string);
void vsc_form(short handle, MFORM *form);
void v_show_c(short handle, short reset);
void v_hide_c(short handle);
void vq_mouse(short handle, short *status, short *x, short *y);
void vex_butv(short handle, void *new_vec, void **old_vec);
void vex_motv(short handle, void *new_vec, void **old_vec);
void vex_curv(short handle, void *new_vec, void **old_vec);
void vex_timv(short handle, void *new_vec, void **old_vec, short *tim_conv);
void vq_key_s(short handle, short *state);

/* the screen's escapes (G4e): its alpha mode, the cursor at a place */
void vq_chcells(short handle, short *rows, short *columns);
void v_exit_cur(short handle);
void v_enter_cur(short handle);
void v_curup(short handle);
void v_curdown(short handle);
void v_curright(short handle);
void v_curleft(short handle);
void v_curhome(short handle);
void v_eeos(short handle);
void v_eeol(short handle);
void vs_curaddress(short handle, short row, short column);
void v_curtext(short handle, const char *string);
void v_rvon(short handle);
void v_rvoff(short handle);
void vq_curaddress(short handle, short *row, short *column);
short vq_tabstatus(short handle);
void v_hardcopy(short handle);
void v_dspcur(short handle, short x, short y);
void v_rmcur(short handle);

/* the metafiles' escapes (G4f: META.SLB, device 31) */
void v_meta_extents(short handle, short min_x, short min_y, short max_x, short max_y);
void v_write_meta(short handle, short num_intin, short *intin, short num_ptsin, short *ptsin);
void vm_pagesize(short handle, short pgwidth, short pgheight);
void vm_coords(short handle, short llx, short lly, short urx, short ury);
void vm_filename(short handle, const char *filename);

/* GemX (N6c): GEM.PRG gives its screen's VDI the mouse it reads (wsmouse): a move by dx, dy, the
 * buttons' state (bit 0 left, bit 1 right) */
void vdi_mouse_moved(int dx, int dy);
void vdi_mouse_buttons(int b);
/* GemX (N9e): a VNC viewer's pointer, through GEM.PRG -- where it is, its buttons (bit 0 left, 1 right) */
void vdi_mouse_remote(int x, int y, int b);

/* ---- printing (D117) -------------------------------------------------------------
 * Devices 21-30 are the printers, always (no GEMVDI or ASSIGN.SYS line
 * needed): 21 the default printer, 22-30 the second to the tenth of
 * C:\USER\PRINTERS.INF's.  A printer's workstation is a page the VDI draws
 * with cairo as it draws the screen, at the printer's resolution; each
 * page ends at v_clrwk or v_form_adv, the last at v_clswk, and goes to the
 * print queue (C:\USER\SPOOL\) as PDF or PWG raster, which PRINTD.PRG
 * sends to the printer -- or, "Print to PDF" (D47: GemX's own printer,
 * always there, the default unless one of the machine's is), into a file.
 * v_opnprn opens one with what the print dialog (pdlg_*) chose. */

/* NVDI's printer settings, which MagiC's print dialog fills (PRN_SETTINGS) */
typedef struct _prn_settings {
    long magic, length, format, reserved, page_flags;   /* 'pset', its size, 1; PG_EVEN_PAGES | PG_ODD_PAGES */
    short first_page, last_page, no_copies, orientation;
    long scale;                                         /* 0x10000 100% */
    short driver_id, driver_type;                       /* the device (21-30) */
    long driver_mode, reserved1, reserved2, printer_id, mode_id;    /* printer_id 0: PDF file, n the nth */
    short mode_hdpi, mode_vdpi;
    long quality_id, color_mode, plane_flags, dither_mode, dither_value, size_id, type_id, input_id, output_id,
        contrast, brightness, reserved3, reserved4, reserved5, reserved6, reserved7, reserved8;
    char device[128];                                   /* the printer's name; PDF file: the file */
    struct {
        char inside[120];
    } mac_settings;
} PRN_SETTINGS;
#define PRN_SETTINGS_MAGIC  0x70736574L                 /* 'pset' */
#define prn_sides           reserved3                   /* GemX's: 0 one-sided, 1 long edge, 2 short edge */

typedef struct _prn_tray {
    struct _prn_tray *next;
    long tray_id;
    char name[32];
} PRN_TRAY;
typedef struct _media_size {
    struct _media_size *next;
    long size_id;
    char name[32];
} MEDIA_SIZE;
typedef struct _media_type {
    struct _media_type *next;
    long type_id;
    char name[32];
} MEDIA_TYPE;
typedef struct _prn_mode {
    struct _prn_mode *next;
    long mode_id;
    short hdpi, vdpi;
    long mode_capabilities, color_capabilities, dither_flags;
    MEDIA_TYPE *paper_types;
    long reserved;
    char name[32];
} PRN_MODE;
typedef struct _pdlg_sub PDLG_SUB;
typedef struct _drv_entry DRV_ENTRY;
struct _prn_entry;
typedef long (*PRN_SWITCH)(DRV_ENTRY *drivers, PRN_SETTINGS *settings, struct _prn_entry *old_printer,
                           struct _prn_entry *new_printer);
typedef struct _prn_entry {
    struct _prn_entry *next;
    long length, format, reserved;
    short driver_id, driver_type;
    long printer_id, printer_capabilities, reserved1, sub_flags;
    PDLG_SUB *sub_dialogs;
    PRN_SWITCH setup_panel, close_panel;
    PRN_MODE *modes;
    MEDIA_SIZE *papers;
    PRN_TRAY *input_trays, *output_trays;
    char name[32];
} PRN_ENTRY;
typedef struct _dither_mode {
    struct _dither_mode *next;
    long length, format, reserved, dither_id, color_modes, reserved1, reserved2;
    char name[32];
} DITHER_MODE;
typedef struct {
    long magic, length, format, reserved;
    short driver_id, driver_type;
    long reserved1, reserved2, reserved3;
    PRN_ENTRY *printers;
    DITHER_MODE *dither_modes;
    long reserved4, reserved5, reserved6, reserved7, reserved8, reserved9;
    char device[128];
} DRV_INFO;
struct _drv_entry {
    DRV_ENTRY *next;
};

DRV_INFO *v_create_driver_info(short handle, short driver_id);
short v_delete_driver_info(short handle, DRV_INFO *drv_info);
short v_opnprn(short aes_handle, PRN_SETTINGS *settings, short work_out[]);
short v_read_default_settings(short handle, PRN_SETTINGS *settings);
short v_write_default_settings(short handle, PRN_SETTINGS *settings);
void v_form_adv(short handle);                          /* the page ends: the next */
void v_clear_disp_list(short handle);                   /* the page's drawing forgotten */

/* GemX's: the page's cairo context (cairo_t *) and the workstation's
 * resolution, for a toolkit drawing a page with cairo itself (NAppGUI's
 * print) -- NULL: not a printer's */
void *v_page_cairo(short handle, short *dpi);

/* The printers, as C:\USER\PRINTERS.INF keeps them (Settings, PRINTD) */
#define VDI_PRN_MEDIA   12
typedef struct {
    char name[64];                  /* the person's name for it */
    char uri[256];                  /* ipp://, ipps://, socket://, usb://, file: */
    char make[96];                  /* its make and model, as it says */
    char pdl[64];                   /* what it takes: "pdf pwg urf pcl escp text", a word each */
    short dpi[4];                   /* resolutions, 0 after the last */
    short color, duplex, raw_text;  /* raw_text: PRN: and LPT1: bytes to it as they are */
    char media[VDI_PRN_MEDIA][40];  /* PWG's media names (iso_a4_210x297mm ...) */
    char media_default[40];
} VDI_PRINTER;
#define VDI_PRINTERS    9           /* devices 22-30 */
#define VDI_PRINT_TO_PDF "Print to PDF" /* D47: GemX's own printer, its name (printer_id 0, the default's -1) */
short vq_printers(VDI_PRINTER *list, short max, short *deflt);      /* how many; deflt the default's index, -1 Print
                                                                       * to PDF */
short vs_printers(const VDI_PRINTER *list, short n, short deflt);  /* written: 1, or 0 */
/* GemX (N11c): what vs_printers writes, as text, for the admin helper where the file is root's: its length, -1 */
long vs_printers_text(const VDI_PRINTER *list, short n, short deflt, char *buf, long size);

/* MagiC's/NVDI's constants */
#define PG_EVEN_PAGES   0x0001
#define PG_ODD_PAGES    0x0002
#define PG_MIN_PAGE     1
#define PG_MAX_PAGE     9999
#define PG_UNKNOWN      0x0000
#define PG_PORTRAIT     0x0001
#define PG_LANDSCAPE    0x0002
#define PAGE_DEFAULT    0
#define PAGE_A3         1
#define PAGE_A4         2
#define PAGE_A5         3
#define PAGE_B5         4
#define PAGE_LETTER     16
#define PAGE_HALF       17
#define PAGE_LEGAL      18
#define PAGE_DOUBLE     19
#define PAGE_BROAD      20
#define PAGE_A6         32          /* GemX's: the sizes NVDI had no number for */
#define PAGE_4X6        33
#define PAGE_USER       255
#define CC_MONO         0x0001
#define CC_4_GREY       0x0002
#define CC_8_GREY       0x0004
#define CC_16_GREY      0x0008
#define CC_256_GREY     0x0010
#define CC_32K_GREY     0x0020
#define CC_65K_GREY     0x0040
#define CC_16M_GREY     0x0080
#define CC_2_COLOR      0x0100
#define CC_4_COLOR      0x0200
#define CC_8_COLOR      0x0400
#define CC_16_COLOR     0x0800
#define CC_256_COLOR    0x1000
#define CC_32K_COLOR    0x2000
#define CC_65K_COLOR    0x4000
#define CC_16M_COLOR    0x8000

/* text effects */
#define TXT_NORMAL      0
#define TXT_THICKENED   1
#define TXT_LIGHT       2
#define TXT_SKEWED      4
#define TXT_UNDERLINED  8
#define TXT_OUTLINED    16

/* writing modes */
#define MD_REPLACE  1
#define MD_TRANS    2
#define MD_XOR      3
#define MD_ERASE    4

/* vro_cpyfm's logic operations: S the source, D the destination */
#define ALL_WHITE   0
#define S_AND_D     1
#define S_AND_NOTD  2
#define S_ONLY      3
#define NOTS_AND_D  4
#define D_ONLY      5
#define S_XOR_D     6
#define S_OR_D      7
#define NOT_SORD    8
#define NOT_SXORD   9
#define D_INVERT    10
#define NOT_D       10              /* = D_INVERT; mode 12 is NOT_S (D86) */
#define S_OR_NOTD   11
#define NOT_S       12
#define NOTS_OR_D   13
#define NOT_SANDD   14
#define ALL_BLACK   15

/* line types and ends */
#define SOLID       1
#define LONGDASH    2
#define DOT         3
#define DASHDOT     4
#define DASH        5
#define DASH2DOT    6
#define USERLINE    7
#define SQUARED     0
#define ARROWED     1
#define ROUNDED     2

/* interiors */
#define FIS_HOLLOW  0
#define FIS_SOLID   1
#define FIS_PATTERN 2
#define FIS_HATCH   3
#define FIS_USER    4

/* the first sixteen colours */
#define WHITE       0
#define BLACK       1
#define RED         2
#define GREEN       3
#define BLUE        4
#define CYAN        5
#define YELLOW      6
#define MAGENTA     7
#define LWHITE      8
#define LBLACK      9
#define LRED        10
#define LGREEN      11
#define LBLUE       12
#define LCYAN       13
#define LYELLOW     14
#define LMAGENTA    15

/* ---- the VDI's other dialects (vdix.c, tos.hyp coverage) ---------------------------------------------------- */

/* NVDI 5's colours: a colour space's entry; RGB's guns 0-65535 */
typedef struct { unsigned short reserved, red, green, blue; } COLOR_RGB;
typedef struct { unsigned short cyan, magenta, yellow, black; } COLOR_CMYK;
typedef union { COLOR_RGB rgb; COLOR_CMYK cmyk; } COLOR_ENTRY;
#define CSPACE_RGB      0x0001
#define CSPACE_ARGB     0x0002
#define CSPACE_CMYK     0x0004

/* a colour table: its entries after its header */
typedef struct {
    long magic, length, format, reserved;
    long map_id, color_space, flags, no_colors;
    long reserved1, reserved2, reserved3, reserved4;
    COLOR_ENTRY colors[];
} COLOR_TAB;
typedef COLOR_TAB *CTAB_PTR, *CTAB_REF;
typedef void *ITAB_REF;

/* a bitmap NVDI's vr_transfer_bits copies between: 1, 8 or 32 bits a pixel */
typedef struct {
    long magic, length, format, reserved;
    unsigned char *addr;
    long width, bits, px_format;
    long xmin, ymin, xmax, ymax;
    CTAB_REF ctab;
    ITAB_REF itab;
    long reserved0, reserved1;
} GCBITMAP;

typedef struct { short x1, y1, x2, y2; } RECT16;
typedef struct { long x1, y1, x2, y2; } RECT32;
#define PX_PREF32_GEMX  0x03420820L         /* GemX's screen: xRGB, 32 bits (gem.h's PX_PREF32) */

/* NVDI 5's colours by attribute: fg/bg, the queries; values, tables, inverse tables */
short vst_fg_color(short h, long color_space, COLOR_ENTRY *fg);
short vsf_fg_color(short h, long color_space, COLOR_ENTRY *fg);
short vsl_fg_color(short h, long color_space, COLOR_ENTRY *fg);
short vsm_fg_color(short h, long color_space, COLOR_ENTRY *fg);
short vsr_fg_color(short h, long color_space, COLOR_ENTRY *fg);
short vst_bg_color(short h, long color_space, COLOR_ENTRY *bg);
short vsf_bg_color(short h, long color_space, COLOR_ENTRY *bg);
short vsl_bg_color(short h, long color_space, COLOR_ENTRY *bg);
short vsm_bg_color(short h, long color_space, COLOR_ENTRY *bg);
short vsr_bg_color(short h, long color_space, COLOR_ENTRY *bg);
long vqt_fg_color(short h, COLOR_ENTRY *fg);
long vqf_fg_color(short h, COLOR_ENTRY *fg);
long vql_fg_color(short h, COLOR_ENTRY *fg);
long vqm_fg_color(short h, COLOR_ENTRY *fg);
long vqr_fg_color(short h, COLOR_ENTRY *fg);
long vqt_bg_color(short h, COLOR_ENTRY *bg);
long vqf_bg_color(short h, COLOR_ENTRY *bg);
long vql_bg_color(short h, COLOR_ENTRY *bg);
long vqm_bg_color(short h, COLOR_ENTRY *bg);
long vqr_bg_color(short h, COLOR_ENTRY *bg);
unsigned long v_color2value(short h, long color_space, COLOR_ENTRY *color);
long v_value2color(short h, unsigned long value, COLOR_ENTRY *color);
long v_color2nearest(short h, long color_space, COLOR_ENTRY *color, COLOR_ENTRY *nearest);
long vq_px_format(short h, unsigned long *px_format);
short vs_ctab(short h, COLOR_TAB *ctab);
short vs_ctab_entry(short h, short index, long color_space, COLOR_ENTRY *color);
short vs_dflt_ctab(short h);
short vq_ctab(short h, long ctab_length, COLOR_TAB *ctab);
long vq_ctab_entry(short h, short index, COLOR_ENTRY *color);
long vq_ctab_id(short h);
short v_ctab_idx2vdi(short h, short index);
short v_ctab_vdi2idx(short h, short vdi_index);
unsigned long v_ctab_idx2value(short h, short index);
long v_get_ctab_id(short h);
short vq_dflt_ctab(short h, long ctab_length, COLOR_TAB *ctab);
COLOR_TAB *v_create_ctab(short h, long color_space, unsigned long px_format);
short v_delete_ctab(short h, COLOR_TAB *ctab);
short vs_hilite_color(short h, long color_space, COLOR_ENTRY *c);
short vs_min_color(short h, long color_space, COLOR_ENTRY *c);
short vs_max_color(short h, long color_space, COLOR_ENTRY *c);
short vs_weight_color(short h, long color_space, COLOR_ENTRY *c);
long vq_hilite_color(short h, COLOR_ENTRY *c);
long vq_min_color(short h, COLOR_ENTRY *c);
long vq_max_color(short h, COLOR_ENTRY *c);
long vq_weight_color(short h, COLOR_ENTRY *c);
ITAB_REF v_create_itab(short h, COLOR_TAB *ctab, short bits);
short v_delete_itab(short h, ITAB_REF itab);
void v_setrgb(short h, short type, short r, short g, short b);
void vr_transfer_bits(short h, GCBITMAP *src_bm, GCBITMAP *dst_bm, short *src_rect, short *dst_rect, short mode);
short vr_clip_rects_by_dst(short h, RECT16 *dst_clip, RECT16 *src_rect, RECT16 *dst_rect, RECT16 *clipped_src,
                           RECT16 *clipped_dst);
short vr_clip_rects_by_src(short h, RECT16 *src_clip, RECT16 *src_rect, RECT16 *dst_rect, RECT16 *clipped_src,
                           RECT16 *clipped_dst);
short vr_clip_rects32_by_dst(short h, RECT32 *dst_clip, RECT32 *src_rect, RECT32 *dst_rect, RECT32 *clipped_src,
                             RECT32 *clipped_dst);
short vr_clip_rects32_by_src(short h, RECT32 *src_clip, RECT32 *src_rect, RECT32 *dst_rect, RECT32 *clipped_src,
                             RECT32 *clipped_dst);
/* MATRIX's true colour (guns 0-1000) */
void vsf_rgb(short h, short r, short g, short b);
void vst_rgb(short h, short r, short g, short b);
void vsl_rgb(short h, short r, short g, short b);
void vrf_rgb(short h, short r, short g, short b);
void vrt_rgb(short h, short r, short g, short b);
void vrl_rgb(short h, short r, short g, short b);
void vs_pixcol(short h, short x, short y, short color);
short vq_pixcol(short h, short x, short y);
void vs_pixrgb(short h, short x, short y, short r, short g, short b);
void vq_pixrgb(short h, short x, short y, short *r, short *g, short *b);
void vrun_rect(short h, short *pxy);
void vrun_parallel(short h, short *pxy);
void vrun_triangle(short h, short *pxy);
void vs_colors(short h, short first, short count, const short *rgb);
void vq_colors(short h, short first, short count, short *rgb);
/* EdDI's off-screen bitmaps */
void v_opnbm(short *work_in, MFDB *bitmap, short *handle, short *work_out);
short v_resize_bm(short h, short width, short height, long byte_width, unsigned char *addr);
short v_open_bm(short base_handle, GCBITMAP *bitmap, short zero, short flags, short pixel_width, short pixel_height);
void v_clsbm(short h);
/* NVDI's Bezier curves: bezarr's bytes, bit 0 a curve starts (the point, two controls, its end), bit 1 a jump */
void v_bez(short h, short count, short *xyarr, char *bezarr, short *extent, short *totpts, short *totmoves);
void v_bez_fill(short h, short count, short *xyarr, char *bezarr, short *extent, short *totpts, short *totmoves);
short v_bez_on(short h);
void v_bez_off(short h);
short v_bez_qual(short h, short percent, short *actual);
/* GEM/3's, PC-GEM's, TOS's and GDOS's escapes */
void v_output_window(short h, short *pxy);
void v_bit_image(short h, const char *filename, short aspect, short x_scale, short y_scale, short h_align,
                 short v_align, short *pxy);
void vq_scan(short h, short *g_slice, short *g_page, short *a_slice, short *a_page, short *div_fac);
void v_alpha_text(short h, const char *string);
short v_orient(short h, short orientation);
short v_copies(short h, short copies);
short v_tray(short h, short input, short output, short *set_input, short *set_output);
short v_ps_halftone(short h, short index, short angle, short frequency);
short vq_tray_names(short h, char *input_name, char *output_name, short *input, short *output);
short v_page_size(short h, short page_id);
short vq_page_name(short h, short page_id, char *page_name, long *page_width, long *page_height);
long vq_prn_scaling(short h);
void vs_palette(short h, short palette);
void v_sound(short h, short frequency, short duration);
short vs_mute(short h, short action);
void vs_calibrate(short h, short flag, short *rgb);
short vq_calibrate(short h, short *flag);
void vt_resolution(short h, short xres, short yres, short *xset, short *yset);
void v_offset(short h, short offset);
void v_xbit_image(short h, const char *filename, short aspect, short x_scale, short y_scale, short h_align,
                  short v_align, short rotate, short background, short foreground, short *xy);
void v_fontinit(short h, const void *font_header);
void vs_bkcolor(short h, short color);
void vs_document_info(short h, short type, const char *s, short wchar);
void v_setrgbi(short h, short primtype, short r, short g, short b, short i);
void v_topbot(short h, short height, short *char_width, short *char_height, short *cell_width, short *cell_height);
void v_etext(short h, short x, short y, const char *string, short *offsets);
void vsf_xperimeter(short h, short on, short style);
short vst_ex_load_fonts(short h, short select, short font_max, short font_free);
short vqt_justified(short h, short x, short y, const char *string, short length, short word_space,
                    short char_space, short *offsets);
short vs_grayoverride(short h, short grayval);
void vex_wheelv(short h, void *new_vec, void **old_vec);
short v_pat_rotate(short h, short angle);
short v_set_app_buff(short h, void *address, short nparagraphs);
short v_get_driver_info(short device_id, short info_select, char *info_string);
/* NVDI's and SpeedoGDOS's fonts */
short vqt_char_index(short h, short src_index, short src_mode, short dst_mode);
short vs_backmap(short h, short mode);
short vs_outmode(short h, short mode);
short vs_use_fonts(short h, short mode);
short vqt_drv_avail(short h);
short v_set_cachedir(short h, const char *path);
short v_get_cachedir(short h, char *path);
short v_def_cachedir(short h);
short v_clr_cachedir(short h);
short v_delete_cache(short h);
short v_save_cache(short h, const char *file);
short v_load_cache(short h, const char *file, short mode);
short vst_name(short h, short font_format, const char *font_name, char *ret_name);
short vst_width(short h, short width, short *char_width, short *char_height, short *cell_width, short *cell_height);
void v_mono_ftext(short h, short x, short y, const char *string);
void vqt_trackkern(short h, long *x, long *y);
void vqt_pairkern(short h, short ch1, short ch2, long *x, long *y);
short vst_charmap(short h, short mode);
short vst_map_mode(short h, short mode);
void vst_kern(short h, short tmode, short pmode, short *tracks, short *pairs);
void vst_track_offset(short h, long offset, short pairmode, short *tracks, short *pairs);
void v_getbitmap_info(short h, short ch, long *advx, long *advy, long *xoff, long *yoff, short *width, short *height,
                      short **bitmap);
void vqt_real_extent_unicode(short h, short x, short y, const short *string, short n, short *extent);
void v_killoutline(short h, void *component);
short v_getoutline(short h, short ch, short *xyarray, char *bezarray, short maxverts, short *numverts);
short v_get_outline(short h, short index, short x_offset, short y_offset, short *pts, char *flags, short max_pts);
short v_fgetoutline(short h, short ch, short x_offset, short y_offset, short *pts, char *flags, short max_pts);
short vst_error(short h, short mode, short *errorvar);
void vqt_advance(short h, short ch, short *advx, short *advy, short *xrem, short *yrem);
void vqt_advance32(short h, short ch, long *advx, long *advy);
short vq_devinfo(short h, short device, short *dev_exists, char *file_name, char *device_name);
short vq_ext_devinfo(short h, short device, short *dev_exists, char *file_path, char *file_name, char *name);
void v_flushcache(short h);
short vst_skew(short h, short skew);
void vqt_get_table(short h, short **map);
void vqt_cachesize(short h, short which_cache, long *size);
short vqt_cacheinfo(short h, short which_cache, long *size, long *used, long *free_, long *largest);

#ifdef __cplusplus
}
#endif

#endif
