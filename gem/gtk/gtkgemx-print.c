/* gtkgemx-print.c - GTK's printing through GEM's: the print dialog and the VDI's printers (N12b6)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition.  GTK's print operation has a platform's part (gtkprintoperation-unix.c's, -win32.c's): the
 * dialog, then a cairo context for each page.  GemX's patch to gtkprintoperation-unix.c sends it here,
 * as the clipboard goes to GEM's scrap folder: GTK's programs print as GEM's do --
 *   the dialog    the AES's print dialog (pdlg_do: the printers PRINTERS.INF keeps and "PDF file", the
 *                 pages, copies, paper, orientation, colour, quality, sides), what was chosen kept as the
 *                 next default (v_write_default_settings); no dialog: the last settings;
 *   the pages     a VDI printer workstation by those settings (v_opnprn), each page drawn by the program
 *                 with cairo on the workstation's page (v_page_cairo, at the printer's resolution) and
 *                 ended by v_form_adv; v_clswk at the end puts the job in PRINTD.PRG's queue (PDF or PWG
 *                 raster, /var/spool/gem) or writes the PDF file.
 * The page GTK lays out is the workstation's: its paper and orientation the dialog's, as
 * gtk_print_settings' paper size (portrait, the page's own shape); the margins the program's page setup's.
 * Copies are the job's (the printer makes them), so GTK draws each page once.  GTK's page setup dialog,
 * its preview and "export to PDF" stay GTK's own.
 */
#include "config.h"
#include <gtk/gtk.h>
#include <string.h>

#include "gtkprintoperation-private.h"
#include "gtkgemx.h"
#include <aes.h>
#include <vdi.h>

typedef struct {
  short handle;                         /* the printer's workstation */
  short dpi;
} GemPrint;

static void
gem_print_free (gpointer data)
{
  GemPrint *p = data;

  if (p->handle > 0)
    v_clswk (p->handle);
  g_free (p);
}

/* each page on the workstation's page: its cairo context, at the printer's resolution */
static void
gem_start_page (GtkPrintOperation *op,
                GtkPrintContext   *print_context,
                GtkPageSetup      *page_setup)
{
  GemPrint *p = op->priv->platform_data;
  short dpi = p->dpi;
  cairo_t *cr = v_page_cairo (p->handle, &dpi);

  (void) page_setup;
  if (cr)
    {
      cairo_set_antialias (cr, CAIRO_ANTIALIAS_DEFAULT);    /* the VDI's own drawing is aliased, GTK's not */
      gtk_print_context_set_cairo_context (print_context, cr, dpi, dpi);
    }
}

/* the dialog's loop took the AES's redraw messages for the program's windows: they are drawn again */
static void
redraw_all (void)
{
  GList *l, *tops = gtk_window_list_toplevels ();

  for (l = tops; l; l = l->next)
    if (gtk_widget_get_visible (l->data))
      gtk_widget_queue_draw (l->data);
  g_list_free (tops);
}

static void
gem_end_page (GtkPrintOperation *op,
              GtkPrintContext   *print_context)
{
  GemPrint *p = op->priv->platform_data;

  (void) print_context;
  v_form_adv (p->handle);               /* the page goes into the job; the next is a new one */
}

static void
gem_end_run (GtkPrintOperation *op,
             gboolean           wait,
             gboolean           cancelled)
{
  GemPrint *p = op->priv->platform_data;

  (void) wait;
  if (cancelled)
    v_clear_disp_list (p->handle);      /* the page being drawn forgotten */
  _gtk_print_operation_set_status (op, GTK_PRINT_STATUS_SENDING_DATA, NULL);
  v_clswk (p->handle);                  /* the job into the queue, or the PDF file written */
  p->handle = 0;
  _gtk_print_operation_set_status (op, cancelled ? GTK_PRINT_STATUS_FINISHED_ABORTED : GTK_PRINT_STATUS_FINISHED,
                                   NULL);
}

/* the program's page setup's orientation as the dialog's first choice */
static void
settings_from_program (GtkPrintOperation *op,
                       PRN_SETTINGS      *s)
{
  GtkPageSetup *ps = op->priv->default_page_setup;
  GtkPageOrientation o = ps ? gtk_page_setup_get_orientation (ps) : GTK_PAGE_ORIENTATION_PORTRAIT;

  if (op->priv->print_settings && gtk_print_settings_has_key (op->priv->print_settings, GTK_PRINT_SETTINGS_ORIENTATION))
    o = gtk_print_settings_get_orientation (op->priv->print_settings);
  s->orientation = (o == GTK_PAGE_ORIENTATION_LANDSCAPE || o == GTK_PAGE_ORIENTATION_REVERSE_LANDSCAPE)
                   ? PG_LANDSCAPE : PG_PORTRAIT;
  s->first_page = PG_MIN_PAGE;          /* all pages, whatever the last document's range was */
  s->last_page = PG_MAX_PAGE;
}

/* what the dialog chose, as GTK's settings: the pages, even or odd ones, the paper as the workstation's page */
static void
settings_to_gtk (GtkPrintOperation *op,
                 const PRN_SETTINGS *s,
                 const short        *wo,
                 short               dpi)
{
  GtkPrintOperationPrivate *priv = op->priv;
  GtkPrintSettings *gs;
  GtkPaperSize *paper;
  double w_mm = (wo[0] + 1) * 25.4 / dpi, h_mm = (wo[1] + 1) * 25.4 / dpi;

  if (!priv->print_settings)
    priv->print_settings = gtk_print_settings_new ();
  gs = priv->print_settings;
  gtk_print_settings_set_printer (gs, s->device);
  paper = gtk_paper_size_new_custom ("gemx", s->orientation == PG_LANDSCAPE ? "Landscape" : "Portrait",
                                     w_mm, h_mm, GTK_UNIT_MM);
  gtk_print_settings_set_paper_size (gs, paper);
  gtk_paper_size_free (paper);
  gtk_print_settings_set_orientation (gs, GTK_PAGE_ORIENTATION_PORTRAIT);    /* the page is already turned */
  gtk_print_settings_set_n_copies (gs, s->no_copies > 0 ? s->no_copies : 1);
  gtk_print_settings_set_resolution (gs, dpi);
  if (s->first_page > PG_MIN_PAGE || s->last_page < PG_MAX_PAGE)
    {
      GtkPageRange r = { s->first_page - 1, s->last_page - 1 };

      gtk_print_settings_set_print_pages (gs, GTK_PRINT_PAGES_RANGES);
      gtk_print_settings_set_page_ranges (gs, &r, 1);
    }
  else
    gtk_print_settings_set_print_pages (gs, GTK_PRINT_PAGES_ALL);

  priv->print_pages = gtk_print_settings_get_print_pages (gs);
  priv->num_page_ranges = 0;
  g_free (priv->page_ranges);
  priv->page_ranges = NULL;
  if (priv->print_pages == GTK_PRINT_PAGES_RANGES)
    priv->page_ranges = gtk_print_settings_get_page_ranges (gs, &priv->num_page_ranges);
  priv->manual_num_copies = 1;          /* the job's copies, the printer's to make */
  priv->manual_collation = FALSE;
  priv->manual_reverse = FALSE;
  priv->manual_orientation = FALSE;
  priv->manual_scale = 1.0;
  priv->manual_page_set = GTK_PAGE_SET_ALL;
  if ((s->page_flags & (PG_EVEN_PAGES | PG_ODD_PAGES)) == PG_EVEN_PAGES)
    priv->manual_page_set = GTK_PAGE_SET_EVEN;
  else if ((s->page_flags & (PG_EVEN_PAGES | PG_ODD_PAGES)) == PG_ODD_PAGES)
    priv->manual_page_set = GTK_PAGE_SET_ODD;
  priv->manual_number_up = 1;
  priv->manual_number_up_layout = GTK_NUMBER_UP_LAYOUT_LEFT_TO_RIGHT_TOP_TO_BOTTOM;
}

GtkPrintOperationResult
_gtk_gemx_print_run_dialog (GtkPrintOperation *op,
                              gboolean           show_dialog,
                              GtkWindow         *parent,
                              gboolean          *do_print)
{
  GtkPrintOperationPrivate *priv = op->priv;
  PRN_SETTINGS s;
  GemPrint *p;
  GtkPageSetup *page_setup;
  short wo[57], dpi = 0;
  cairo_t *cr;

  (void) parent;
  *do_print = FALSE;
  memset (&s, 0, sizeof (s));
  v_read_default_settings (0, &s);      /* the last ones, the default printer */
  settings_from_program (op, &s);
  if (priv->job_name)
    g_strlcpy (s.mac_settings.inside, priv->job_name, sizeof (s.mac_settings.inside));
  if (show_dialog)
    {
      PRN_DIALOG *d = pdlg_create (PDLG_3D);
      short button;

      if (!d)
        {
          g_set_error_literal (&priv->error, GTK_PRINT_ERROR, GTK_PRINT_ERROR_INTERNAL_ERROR,
                               "GEM's print dialog could not be made");
          return GTK_PRINT_OPERATION_RESULT_ERROR;
        }
      button = pdlg_do (d, &s, priv->job_name ? priv->job_name : "", PDLG_PRINT);
      pdlg_delete (d);
      redraw_all ();
      g_print ("GTKPRINT: dialog %s, printer %ld \"%s\"\n", button == PDLG_OK ? "print" : "cancel",
               (long) s.printer_id, s.device);
      if (button != PDLG_OK)
        return GTK_PRINT_OPERATION_RESULT_CANCEL;
      v_write_default_settings (0, &s); /* the next time's */
    }

  p = g_new0 (GemPrint, 1);
  p->handle = v_opnprn (0, &s, wo);
  if (p->handle <= 0 || !(cr = v_page_cairo (p->handle, &dpi)) || dpi <= 0)
    {
      g_free (p);
      g_set_error (&priv->error, GTK_PRINT_ERROR, GTK_PRINT_ERROR_GENERAL,
                   "The printer \"%s\" could not be opened", s.device);
      return GTK_PRINT_OPERATION_RESULT_ERROR;
    }
  p->dpi = dpi;
  priv->platform_data = p;
  priv->free_platform_data = gem_print_free;

  settings_to_gtk (op, &s, wo, dpi);
  priv->print_context = _gtk_print_context_new (op);
  page_setup = priv->default_page_setup ? gtk_page_setup_copy (priv->default_page_setup) : gtk_page_setup_new ();
  {
    GtkPaperSize *paper = gtk_print_settings_get_paper_size (priv->print_settings);

    gtk_page_setup_set_paper_size (page_setup, paper);
    gtk_paper_size_free (paper);
  }
  gtk_page_setup_set_orientation (page_setup, GTK_PAGE_ORIENTATION_PORTRAIT);
  _gtk_print_context_set_page_setup (priv->print_context, page_setup);
  g_object_unref (page_setup);
  gtk_print_context_set_cairo_context (priv->print_context, cr, dpi, dpi);
  _gtk_print_context_set_hard_margins (priv->print_context, 0, 0, 0, 0);
  priv->start_page = gem_start_page;
  priv->end_page = gem_end_page;
  priv->end_run = gem_end_run;
  g_print ("GTKPRINT: printing on %s, %dx%d at %d dpi\n", s.printer_id ? s.device : "a PDF file",
           wo[0] + 1, wo[1] + 1, dpi);
  *do_print = TRUE;
  return GTK_PRINT_OPERATION_RESULT_APPLY;
}

void
_gtk_gemx_print_run_dialog_async (GtkPrintOperation          *op,
                                    gboolean                    show_dialog,
                                    GtkWindow                  *parent,
                                    GtkPrintOperationPrintFunc  print_cb)
{
  gboolean do_print;
  GtkPrintOperationResult result = _gtk_gemx_print_run_dialog (op, show_dialog, parent, &do_print);

  print_cb (op, parent, do_print, result);
}
