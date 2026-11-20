/* gtkgemx.c - GTK's side of GEM: its start, and the clipboard's text in
 * GEM's scrap folder (N7f)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7f).  GTK calls _gtk_gemx_init once it is initialised
 * (GemX's patch to gtk/gtkmain.c), before the display is opened: what
 * GTK's programs need of GEM beyond GDK's backend starts here.  The menu
 * bridge (gtkgemx-menu.c) shows GTK's menu bars in GEM's menu bar; a
 * window's main scrolled part is scrolled by the AES window's sliders
 * (gtkgemx-sliders.c, N7h).  GTK's theme
 * is the GEM theme's pair (D18, N7g): the AES theme in force names it
 * (gtk-theme = TOS-X4), set when the display opens and again on AP_THEME;
 * so is the text font the person chose in the settings (THEME.INF's font,
 * gtk-font-name, D19, N8d).
 *
 * The language (D19, N8d): on AP_LANG libaes has set LANG; the C library's
 * locale follows (setlocale), and whoever asked is told --
 * gtk_gemx_language_connect, which NAppGUI's GTK backend finds by dlsym
 * and answers with gui_language: its menus and windows relabelled at once.
 * GTK's own words and a plain GTK program's are gettext's, read at its
 * start: they follow at the program's next start.
 *
 * The clipboard: GDK's backend owns the selections and reads GEM's scrap
 * folder for a program that asks for CLIPBOARD nobody in it owns
 * (gdkselection-gemx.c).  The other way round needs GTK: when a window
 * of the program takes CLIPBOARD, GDK calls the hook registered here, and
 * once the program is back in its main loop -- GTK has then given the
 * clipboard its data -- GTK is asked for the clipboard's text, which GDK
 * writes to the scrap folder's SCRAP.TXT for GEM's programs.  A clipboard
 * without text (an image alone) leaves the scrap folder as it is.
 */
#include "config.h"
#include <gtk/gtk.h>
#include <locale.h>
#include <stdio.h>
#include <stdlib.h>

#include "gdkgemx.h"
#include "gtkgemx.h"
#include "look.h"           /* the AES's theme in force (gem/lib/aes, gem/lib/theme) */

static guint scrap_idle;

static void
text_received (GtkClipboard *clipboard,
               const gchar  *text,
               gpointer      data)
{
  if (text)
    _gdk_gemx_scrap_put_text (text, -1);
}

static gboolean
scrap_put (gpointer data)
{
  GdkDisplay *display = gdk_display_get_default ();

  scrap_idle = 0;
  if (display)
    gtk_clipboard_request_text (gtk_clipboard_get_for_display (display, GDK_SELECTION_CLIPBOARD),
                                text_received, NULL);
  return G_SOURCE_REMOVE;
}

/* GDK's hook: a window of the program took CLIPBOARD -- its data comes after */
static void
clipboard_taken (void)
{
  if (!scrap_idle)
    scrap_idle = g_idle_add (scrap_put, NULL);
}

/* GTK's theme: the GEM theme's pair (D18) -- the AES theme in force names it (gtk-theme = TOS-X4); a theme
 * that names none leaves GTK's own.  GTK_THEME, the person's override for one program, wins as in GTK. */
static void
font_follow (GtkSettings *settings)
{
  char font[128];
  gchar *now = NULL;

  theme_chosen_font (font, sizeof (font));
  if (!font[0])
    snprintf (font, sizeof (font), "Sans 10");          /* GTK's own default: fontconfig's Sans, Noto Sans */
  g_object_get (settings, "gtk-font-name", &now, NULL);
  if (g_strcmp0 (now, font) != 0)
    {
      g_object_set (settings, "gtk-font-name", font, NULL);
      if (g_getenv ("GTK_GEMX_MENU_TRACE"))
        {
          g_print ("GTKGEM: font %s\n", font);
          fflush (stdout);
        }
    }
  g_free (now);
}

/* N7j (D19): the double-click time and the cursor's blink, INPUT.INF's -- at the start and on AP_INPUT */
static void
input_follow (GtkSettings *settings)
{
  gint ms = THEME_DCLICK_MS (theme_input_choice ("dclick", 3));
  gboolean blink = theme_input_choice ("blink", 1) != 0;
  gint now_ms = 0;
  gboolean now_blink = TRUE;

  g_object_get (settings, "gtk-double-click-time", &now_ms, "gtk-cursor-blink", &now_blink, NULL);
  if (now_ms != ms || now_blink != blink)
    {
      g_object_set (settings, "gtk-double-click-time", ms, "gtk-cursor-blink", blink, NULL);
      if (g_getenv ("GTK_GEMX_MENU_TRACE"))
        {
          g_print ("GTKGEM: double click %d ms, cursor blink %s\n", ms, blink ? "on" : "off");
          fflush (stdout);
        }
    }
}

static gboolean
input_again (gpointer data)
{
  GtkSettings *settings = gtk_settings_get_default ();

  if (settings)
    input_follow (settings);
  return G_SOURCE_REMOVE;
}

/* GDK's hook: AP_INPUT */
static void
input_changed (void)
{
  g_idle_add (input_again, NULL);
}

static void
theme_follow (void)
{
  const struct theme *t = look ();
  GtkSettings *settings = gtk_settings_get_default ();
  gchar *now = NULL;

  if (settings)
    {
      font_follow (settings);
      input_follow (settings);
    }
  if (!settings || !t || !t->gtk_theme[0] || g_getenv ("GTK_THEME"))
    return;
  g_object_get (settings, "gtk-theme-name", &now, NULL);
  if (g_strcmp0 (now, t->gtk_theme) != 0)
    {
      g_object_set (settings, "gtk-theme-name", t->gtk_theme,
                    "gtk-application-prefer-dark-theme", t->scheme == THEME_SCHEME_DARK, NULL);
      if (g_getenv ("GTK_GEMX_MENU_TRACE"))
        {
          g_print ("GTKGEM: theme %s\n", t->gtk_theme);
          fflush (stdout);                /* a program's stdout in a file is not flushed by line */
        }
    }
  g_free (now);
}

static guint theme_idle;

static gboolean
theme_again (gpointer data)
{
  theme_idle = 0;
  theme_follow ();
  return G_SOURCE_REMOVE;
}

/* GDK's hook: AP_THEME -- GTK's theme follows once the program is back in its loop */
static void
theme_changed (void)
{
  if (!theme_idle)
    theme_idle = g_idle_add (theme_again, NULL);
}

/* the language (D19, N8d): who asked to be told, NAppGUI's backend */
typedef void (*LangFunc) (const char *lang, void *data);
static struct { LangFunc fn; void *data; } lang_told[8];
static int lang_n;

__attribute__ ((visibility ("default"))) void
gtk_gemx_language_connect (LangFunc fn, void *data)
{
  if (lang_n < (int) G_N_ELEMENTS (lang_told))
    {
      lang_told[lang_n].fn = fn;
      lang_told[lang_n].data = data;
      lang_n++;
    }
}

static guint lang_idle;

static gboolean
lang_again (gpointer data)
{
  const char *lang = g_getenv ("LANG");

  gchar *numeric = g_strdup (setlocale (LC_NUMERIC, NULL));

  lang_idle = 0;
  setlocale (LC_ALL, "");
  setlocale (LC_NUMERIC, numeric);      /* as the program had it: NAppGUI keeps "C", for printf's decimal point */
  g_free (numeric);
  if (g_getenv ("GTK_GEMX_MENU_TRACE"))
    {
      g_print ("GTKGEM: language %s, %d told\n", lang ? lang : "C", lang_n);
      fflush (stdout);
    }
  for (int k = 0; k < lang_n; k++)
    lang_told[k].fn (lang ? lang : "C", lang_told[k].data);
  return G_SOURCE_REMOVE;
}

/* GDK's hook: AP_LANG -- the program's side follows once it is back in its loop */
static void
lang_changed (void)
{
  if (!lang_idle)
    lang_idle = g_idle_add (lang_again, NULL);
}

static void
display_opened (GdkDisplayManager *manager, GParamSpec *pspec, gpointer data)
{
  if (gdk_display_manager_get_default_display (manager))
    theme_follow ();
}

void
_gtk_gemx_init (void)
{
  GdkDisplayManager *manager = gdk_display_manager_get ();

  _gdk_gemx_set_clipboard_hook (clipboard_taken);
  _gdk_gemx_set_theme_hook (theme_changed);
  _gdk_gemx_set_lang_hook (lang_changed);
  _gdk_gemx_set_input_hook (input_changed);
  _gtk_gemx_menu_init ();
  _gtk_gemx_sliders_init ();
  /* the display is opened after this: GTK's settings exist then */
  if (gdk_display_manager_get_default_display (manager))
    theme_follow ();
  else
    g_signal_connect (manager, "notify::default-display", G_CALLBACK (display_opened), NULL);
}
