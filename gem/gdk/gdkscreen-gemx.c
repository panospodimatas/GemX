/* gdkscreen-gemx.c -- GemX's GdkScreen and its visuals.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  The one screen is the VDI's: its size is the virtual
 * workstation's (v_opnvwk's work_out), its root window the whole of it
 * at (0, 0), so that root coordinates are the screen's own.  Its pixels
 * are XRGB8888, as GemX's 32-plane memory forms have them, so there is
 * one TrueColor visual of 24 bits -- cairo's RGB24, the system visual --
 * and one of 32 for windows that ask for alpha (cairo's ARGB32, the same
 * pixels; the alpha is not shown, as nothing is composited).  As
 * Broadway's, the screen keeps no settings of its own: GTK's defaults and
 * its settings.ini files stand.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkscreen.h"
#include "gdkdisplay.h"

#include <glib.h>
#include <stdlib.h>
#include <string.h>

/* ---- the visuals ---- */

struct _GdkGemxVisual
{
  GdkVisual visual;
};

struct _GdkGemxVisualClass
{
  GdkVisualClass parent_class;
};

G_DEFINE_TYPE (GdkGemxVisual, gdk_gemx_visual, GDK_TYPE_VISUAL)

static void
gdk_gemx_visual_class_init (GdkGemxVisualClass *klass)
{
}

static void
gdk_gemx_visual_init (GdkGemxVisual *visual)
{
}

static GdkVisual *
make_visual (GdkScreen *screen,
             gint       depth)
{
  GdkVisual *v = g_object_new (GDK_TYPE_GEMX_VISUAL, NULL);

  v->screen = screen;
  v->type = GDK_VISUAL_TRUE_COLOR;
  v->depth = depth;
  v->byte_order = (G_BYTE_ORDER == G_LITTLE_ENDIAN) ? GDK_LSB_FIRST : GDK_MSB_FIRST;
  v->red_mask = 0xff0000;
  v->green_mask = 0xff00;
  v->blue_mask = 0xff;
  v->colormap_size = 256;
  v->bits_per_rgb = 8;
  return v;
}

/* ---- the screen ---- */

G_DEFINE_TYPE (GdkGemxScreen, gdk_gemx_screen, GDK_TYPE_SCREEN)

static void
gdk_gemx_screen_init (GdkGemxScreen *screen)
{
}

static GdkDisplay *
gdk_gemx_screen_get_display (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->display;
}

static gint
gdk_gemx_screen_get_width (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->width;
}

static gint
gdk_gemx_screen_get_height (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->height;
}

static gint
gdk_gemx_screen_get_width_mm (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->width * 25.4 / 96;
}

static gint
gdk_gemx_screen_get_height_mm (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->height * 25.4 / 96;
}

static gint
gdk_gemx_screen_get_number (GdkScreen *screen)
{
  return 0;
}

static GdkWindow *
gdk_gemx_screen_get_root_window (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->root_window;
}

static void
gdk_gemx_screen_dispose (GObject *object)
{
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (object);

  if (gs->root_window)
    _gdk_window_destroy (gs->root_window, TRUE);

  G_OBJECT_CLASS (gdk_gemx_screen_parent_class)->dispose (object);
}

static void
gdk_gemx_screen_finalize (GObject *object)
{
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (object);

  g_clear_object (&gs->root_window);
  g_clear_object (&gs->system_visual);
  g_clear_object (&gs->rgba_visual);

  G_OBJECT_CLASS (gdk_gemx_screen_parent_class)->finalize (object);
}

GdkScreen *
_gdk_gemx_screen_new (GdkDisplay *display)
{
  GdkScreen *screen = g_object_new (GDK_TYPE_GEMX_SCREEN, NULL);
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (screen);

  gs->display = display;
  gs->width = _gdk_gemx_screen_w;
  gs->height = _gdk_gemx_screen_h;
  gs->system_visual = make_visual (screen, 24);
  gs->rgba_visual = make_visual (screen, 32);
  gs->depths[0] = 32;
  gs->depths[1] = 24;
  gs->types[0] = GDK_VISUAL_TRUE_COLOR;
  _gdk_gemx_screen_init_root_window (screen);

  return screen;
}

static gboolean
gdk_gemx_screen_is_composited (GdkScreen *screen)
{
  return FALSE;
}

static gchar *
gdk_gemx_screen_make_display_name (GdkScreen *screen)
{
  return g_strdup ("GEM");
}

static GdkWindow *
gdk_gemx_screen_get_active_window (GdkScreen *screen)
{
  return NULL;
}

static GList *
gdk_gemx_screen_get_window_stack (GdkScreen *screen)
{
  return NULL;
}

static void
gdk_gemx_screen_broadcast_client_message (GdkScreen *screen,
                                            GdkEvent  *event)
{
}

static gboolean
gdk_gemx_screen_get_setting (GdkScreen   *screen,
                               const gchar *name,
                               GValue      *value)
{
  return FALSE;
}

static GdkVisual *
gdk_gemx_screen_get_rgba_visual (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->rgba_visual;
}

static GdkVisual *
gdk_gemx_screen_get_system_visual (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->system_visual;
}

static gint
gdk_gemx_screen_visual_get_best_depth (GdkScreen *screen)
{
  return 32;
}

static GdkVisualType
gdk_gemx_screen_visual_get_best_type (GdkScreen *screen)
{
  return GDK_VISUAL_TRUE_COLOR;
}

static GdkVisual *
gdk_gemx_screen_visual_get_best (GdkScreen *screen)
{
  return GDK_GEMX_SCREEN (screen)->rgba_visual;
}

static GdkVisual *
gdk_gemx_screen_visual_get_best_with_depth (GdkScreen *screen,
                                              gint       depth)
{
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (screen);

  return depth == 32 ? gs->rgba_visual : depth == 24 ? gs->system_visual : NULL;
}

static GdkVisual *
gdk_gemx_screen_visual_get_best_with_type (GdkScreen     *screen,
                                             GdkVisualType  visual_type)
{
  return visual_type == GDK_VISUAL_TRUE_COLOR ? GDK_GEMX_SCREEN (screen)->rgba_visual : NULL;
}

static GdkVisual *
gdk_gemx_screen_visual_get_best_with_both (GdkScreen     *screen,
                                             gint           depth,
                                             GdkVisualType  visual_type)
{
  if (visual_type != GDK_VISUAL_TRUE_COLOR)
    return NULL;
  return gdk_gemx_screen_visual_get_best_with_depth (screen, depth);
}

static void
gdk_gemx_screen_query_depths (GdkScreen  *screen,
                                gint      **depths,
                                gint       *count)
{
  *count = 2;
  *depths = GDK_GEMX_SCREEN (screen)->depths;
}

static void
gdk_gemx_screen_query_visual_types (GdkScreen      *screen,
                                      GdkVisualType **visual_types,
                                      gint           *count)
{
  *count = 1;
  *visual_types = GDK_GEMX_SCREEN (screen)->types;
}

static GList *
gdk_gemx_screen_list_visuals (GdkScreen *screen)
{
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (screen);

  return g_list_append (g_list_append (NULL, gs->rgba_visual), gs->system_visual);
}

static void
gdk_gemx_screen_class_init (GdkGemxScreenClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GdkScreenClass *screen_class = GDK_SCREEN_CLASS (klass);

  object_class->dispose = gdk_gemx_screen_dispose;
  object_class->finalize = gdk_gemx_screen_finalize;

  screen_class->get_display = gdk_gemx_screen_get_display;
  screen_class->get_width = gdk_gemx_screen_get_width;
  screen_class->get_height = gdk_gemx_screen_get_height;
  screen_class->get_width_mm = gdk_gemx_screen_get_width_mm;
  screen_class->get_height_mm = gdk_gemx_screen_get_height_mm;
  screen_class->get_number = gdk_gemx_screen_get_number;
  screen_class->get_root_window = gdk_gemx_screen_get_root_window;
  screen_class->is_composited = gdk_gemx_screen_is_composited;
  screen_class->make_display_name = gdk_gemx_screen_make_display_name;
  screen_class->get_active_window = gdk_gemx_screen_get_active_window;
  screen_class->get_window_stack = gdk_gemx_screen_get_window_stack;
  screen_class->broadcast_client_message = gdk_gemx_screen_broadcast_client_message;
  screen_class->get_setting = gdk_gemx_screen_get_setting;
  screen_class->get_rgba_visual = gdk_gemx_screen_get_rgba_visual;
  screen_class->get_system_visual = gdk_gemx_screen_get_system_visual;
  screen_class->visual_get_best_depth = gdk_gemx_screen_visual_get_best_depth;
  screen_class->visual_get_best_type = gdk_gemx_screen_visual_get_best_type;
  screen_class->visual_get_best = gdk_gemx_screen_visual_get_best;
  screen_class->visual_get_best_with_depth = gdk_gemx_screen_visual_get_best_with_depth;
  screen_class->visual_get_best_with_type = gdk_gemx_screen_visual_get_best_with_type;
  screen_class->visual_get_best_with_both = gdk_gemx_screen_visual_get_best_with_both;
  screen_class->query_depths = gdk_gemx_screen_query_depths;
  screen_class->query_visual_types = gdk_gemx_screen_query_visual_types;
  screen_class->list_visuals = gdk_gemx_screen_list_visuals;
}
