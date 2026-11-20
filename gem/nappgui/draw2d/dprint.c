/*
 * NAppGUI on GEM: printing (design.md D117).
 * The bare-metal edition's own, MIT (as NAppGUI's).
 *
 * File: dprint.c
 *
 * dprint_begin asks MagiC's print dialog (AES.SLB's pdlg_do) and opens the
 * printer it chose (VDI.SLB's v_opnprn); dprint_page hands the page's cairo
 * context (v_page_cairo), scaled to points, to a draw2d context
 * (dctx_set_gcontext, as a view's drawing is); the next page is v_form_adv's,
 * the end v_clswk's: the job queued for PRINTD.PRG, or the PDF file written.
 */

#include "../dprint.h"
#include "../dctxh.h"
#include <sewer/cassert.h>
#include <core/heap.h>
#include <aes.h>
#include <vdi.h>
#include <cairo.h>
#include <stdio.h>

struct _dprint_t
{
    short handle;
    short dpi;
    short work_out[57];
    cairo_t *cairo;
    DCtx *ctx;
    uint32_t pages;
};

/*---------------------------------------------------------------------------*/

DPrint *dprint_begin(const char_t *document)
{
    PRN_DIALOG *dialog = pdlg_create(PDLG_3D);
    PRN_SETTINGS settings;
    short button = PDLG_CANCEL;
    if (dialog == NULL)
        return NULL;
    v_read_default_settings(0, &settings);
    button = pdlg_do(dialog, &settings, document != NULL ? document : "", PDLG_PRINT);
    pdlg_delete(dialog);
    if (button == PDLG_OK)
    {
        DPrint *print = heap_new0(DPrint);
        if (document != NULL && settings.mac_settings.inside[0] == 0)
            snprintf(settings.mac_settings.inside, sizeof(settings.mac_settings.inside), "%s", document);
        print->handle = v_opnprn(0, &settings, print->work_out);
        if (print->handle > 0)
            return print;
        heap_delete(&print, DPrint);
    }
    return NULL;
}

/*---------------------------------------------------------------------------*/

static void i_end_page(DPrint *print)
{
    if (print->cairo != NULL)
    {
        dctx_unset_gcontext(print->ctx);
        cairo_restore(print->cairo);
        print->cairo = NULL;
    }
}

/*---------------------------------------------------------------------------*/

DCtx *dprint_page(DPrint *print, real32_t *width, real32_t *height)
{
    real32_t w, h;
    cassert_no_null(print);
    if (print->cairo != NULL)
    {
        i_end_page(print);
        v_form_adv(print->handle);
    }
    print->cairo = (cairo_t *)v_page_cairo(print->handle, &print->dpi);
    if (print->cairo == NULL)
        return NULL;
    w = (real32_t)(print->work_out[0] + 1) * 72.f / (real32_t)print->dpi;
    h = (real32_t)(print->work_out[1] + 1) * 72.f / (real32_t)print->dpi;
    cairo_save(print->cairo);
    cairo_set_antialias(print->cairo, CAIRO_ANTIALIAS_DEFAULT);
    cairo_scale(print->cairo, (double)print->dpi / 72., (double)print->dpi / 72.);
    if (print->ctx == NULL)
        print->ctx = dctx_create();
    dctx_set_gcontext(print->ctx, print->cairo, w, h, 72, 1.f, 0.f, 0.f, 0xFFFFFFFF, TRUE);
    print->pages += 1;
    if (width != NULL)
        *width = w;
    if (height != NULL)
        *height = h;
    return print->ctx;
}

/*---------------------------------------------------------------------------*/

uint32_t dprint_pages(const DPrint *print)
{
    cassert_no_null(print);
    return print->pages;
}

/*---------------------------------------------------------------------------*/

void dprint_end(DPrint **print)
{
    cassert_no_null(print);
    cassert_no_null(*print);
    i_end_page(*print);
    if ((*print)->ctx != NULL)
        dctx_destroy(&(*print)->ctx);
    v_clswk((*print)->handle);
    heap_delete(print, DPrint);
}
