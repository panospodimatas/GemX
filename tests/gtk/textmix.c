/* textmix.c - the gem0m gate's GTK half of the text check (D19, N8d)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * A GTK window, "GTK" its title, at x 40, y 300, 720 x 120, with the line
 * tests/gem/textmix.c draws with libvdi -- a Greek line holding an Arabic
 * word -- in a GtkLabel, Pango's: Noto Sans at 20 pixels, fontconfig
 * choosing the Arabic's face, HarfBuzz shaping it, FriBidi ordering it.
 * Says "TEXTMIX-GTK: shown" once mapped, then quits when /tmp/textmix.done
 * is there (a minute at most).
 */
#include <gtk/gtk.h>
#include <stdio.h>
#include <unistd.h>
#include <locale.h>
#include <time.h>

#define LINE "\xCE\x9A\xCE\xB1\xCE\xBB\xCE\xB7\xCE\xBC\xCE\xAD\xCF\x81\xCE\xB1 \xCE\xBA\xCF\x8C\xCF\x83\xCE\xBC\xCE\xB5: " \
             "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 2026"      /* "Καλημέρα κόσμε: مرحبا 2026" */

static int ticks;

static gboolean
tick (gpointer data)
{
  if (access ("/tmp/textmix.done", F_OK) == 0 || ++ticks > 600)
    {
      gtk_main_quit ();
      return G_SOURCE_REMOVE;
    }
  return G_SOURCE_CONTINUE;
}

static void
mapped (GtkWidget *w, gpointer data)
{
  /* N7j (D19): the formats LANG gives a GTK program -- C's number and date, the locale's (GTK set it) */
  struct tm day = { .tm_mday = 9, .tm_mon = 10, .tm_year = 126 };
  char date[64];

  strftime (date, sizeof (date), "%x", &day);
  printf ("TEXTMIX-GTK: formats %s: %'.2f, %s\n", setlocale (LC_ALL, NULL), 1234567.5, date);
  printf ("TEXTMIX-GTK: shown\n");
  fflush (stdout);
}

int
main (int argc, char **argv)
{
  gtk_init (&argc, &argv);
  GtkWidget *win = gtk_window_new (GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title (GTK_WINDOW (win), "GTK");
  gtk_window_set_default_size (GTK_WINDOW (win), 720, 120);
  gtk_window_move (GTK_WINDOW (win), 40, 300);
  GtkWidget *label = gtk_label_new (LINE);
  PangoAttrList *attrs = pango_attr_list_new ();
  PangoFontDescription *fd = pango_font_description_from_string ("Noto Sans 20px");
  pango_attr_list_insert (attrs, pango_attr_font_desc_new (fd));
  gtk_label_set_attributes (GTK_LABEL (label), attrs);
  pango_attr_list_unref (attrs);
  pango_font_description_free (fd);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_widget_set_margin_start (label, 16);
  gtk_container_add (GTK_CONTAINER (win), label);
  g_signal_connect (win, "map", G_CALLBACK (mapped), NULL);
  g_signal_connect (win, "destroy", G_CALLBACK (gtk_main_quit), NULL);
  gtk_widget_show_all (win);
  g_timeout_add (100, tick, NULL);
  gtk_main ();
  return 0;
}
