/*
 * NAppGUI on GEM: printing (design.md D117).
 * The bare-metal edition's own, MIT (as NAppGUI's).
 *
 * File: dprint.h
 *
 * NAppGUI has no printing of its own; on GEM a program prints its pages
 * with draw2d, as it draws a view:
 *
 *     DPrint *print = dprint_begin("Report.txt");   MagiC's print dialog; NULL: cancelled
 *     if (print != NULL)
 *     {
 *         real32_t w, h;
 *         DCtx *ctx = dprint_page(print, &w, &h);    the first page, w by h points
 *         draw_text(ctx, "Hello", 72, 72);
 *         ctx = dprint_page(print, &w, &h);          the next
 *         ...
 *         dprint_end(&print);                        the last ended, the job queued
 *     }
 *
 * A page's units are points (72 an inch), (0, 0) its top left corner; the
 * printer, the paper, its orientation, colour and resolution are what the
 * dialog chose (VDI.SLB's printer workstation draws the page with cairo).
 * The source stays portable behind #if defined(__GEMX__).
 */

#include "draw2d.hxx"

__EXTERN_C

typedef struct _dprint_t DPrint;

_draw2d_api DPrint *dprint_begin(const char_t *document);

_draw2d_api DCtx *dprint_page(DPrint *print, real32_t *width, real32_t *height);

_draw2d_api uint32_t dprint_pages(const DPrint *print);

_draw2d_api void dprint_end(DPrint **print);

__END_C
