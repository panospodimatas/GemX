/* gdkcursor-gemx.c -- GemX's cursors: GDK's cursor types and names as
 * graf_mouse's shapes.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  The AES has eight mouse forms: the arrow, the text
 * cursor, the busy bee, the pointing and the flat hand, and three
 * crosses.  A GdkCursor here is one of them: a GdkCursorType or a CSS
 * cursor name is mapped to the nearest (the text cursor for text, the
 * bee for waiting, the pointing hand for links, the flat hand for moving
 * and grabbing, the thin cross for crosshairs, the outlined cross for
 * the resize cursors), anything else -- a cursor made of an image among
 * them -- is the arrow.  The shape is set with graf_mouse when GDK sets a
 * window's cursor, which it does as the pointer comes into the window;
 * the event source puts the arrow back as the pointer leaves the
 * program's windows.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkcursor.h"

#include <string.h>

#include <aes.h>

struct _GdkGemxCursor
{
  GdkCursor cursor;
  gint shape;
};

struct _GdkGemxCursorClass
{
  GdkCursorClass cursor_class;
};

G_DEFINE_TYPE (GdkGemxCursor, gdk_gemx_cursor, GDK_TYPE_CURSOR)

static cairo_surface_t *
gdk_gemx_cursor_get_surface (GdkCursor *cursor,
                               gdouble   *x_hot,
                               gdouble   *y_hot)
{
  return NULL;
}

static void
gdk_gemx_cursor_class_init (GdkGemxCursorClass *klass)
{
  GDK_CURSOR_CLASS (klass)->get_surface = gdk_gemx_cursor_get_surface;
}

static void
gdk_gemx_cursor_init (GdkGemxCursor *cursor)
{
  cursor->shape = ARROW;
}

static GdkCursor *
new_cursor (GdkDisplay    *display,
            GdkCursorType  type,
            gint           shape)
{
  GdkGemxCursor *cursor = g_object_new (GDK_TYPE_GEMX_CURSOR,
                                          "cursor-type", type,
                                          "display", display,
                                          NULL);
  cursor->shape = shape;
  return GDK_CURSOR (cursor);
}

static gint
shape_for_type (GdkCursorType type)
{
  switch (type)
    {
    case GDK_XTERM:
      return TEXT_CRSR;
    case GDK_WATCH:
    case GDK_CLOCK:
      return BUSYBEE;
    case GDK_HAND1:
    case GDK_HAND2:
      return POINT_HAND;
    case GDK_FLEUR:
      return FLAT_HAND;
    case GDK_CROSSHAIR:
    case GDK_CROSS:
    case GDK_TCROSS:
    case GDK_DIAMOND_CROSS:
      return THIN_CROSS;
    case GDK_PLUS:
      return THICK_CROSS;
    case GDK_SIZING:
    case GDK_SB_H_DOUBLE_ARROW:
    case GDK_SB_V_DOUBLE_ARROW:
    case GDK_TOP_SIDE:
    case GDK_BOTTOM_SIDE:
    case GDK_LEFT_SIDE:
    case GDK_RIGHT_SIDE:
    case GDK_TOP_LEFT_CORNER:
    case GDK_TOP_RIGHT_CORNER:
    case GDK_BOTTOM_LEFT_CORNER:
    case GDK_BOTTOM_RIGHT_CORNER:
      return OUTLN_CROSS;
    default:
      return ARROW;
    }
}

static const struct { const char *name; gint shape; } names[] = {
  { "text", TEXT_CRSR }, { "vertical-text", TEXT_CRSR }, { "xterm", TEXT_CRSR }, { "ibeam", TEXT_CRSR },
  { "wait", BUSYBEE }, { "progress", BUSYBEE }, { "watch", BUSYBEE }, { "left_ptr_watch", BUSYBEE },
  { "pointer", POINT_HAND }, { "hand", POINT_HAND }, { "hand1", POINT_HAND }, { "hand2", POINT_HAND },
  { "pointing_hand", POINT_HAND },
  { "grab", FLAT_HAND }, { "grabbing", FLAT_HAND }, { "move", FLAT_HAND }, { "all-scroll", FLAT_HAND },
  { "fleur", FLAT_HAND }, { "dnd-move", FLAT_HAND },
  { "crosshair", THIN_CROSS }, { "cross", THIN_CROSS }, { "tcross", THIN_CROSS }, { "cell", THICK_CROSS },
  { "plus", THICK_CROSS }, { "copy", THICK_CROSS },
  { "col-resize", OUTLN_CROSS }, { "row-resize", OUTLN_CROSS }, { "sizing", OUTLN_CROSS },
};

GdkCursor *
_gdk_gemx_display_get_cursor_for_type (GdkDisplay    *display,
                                         GdkCursorType  cursor_type)
{
  return new_cursor (display, cursor_type, shape_for_type (cursor_type));
}

GdkCursor *
_gdk_gemx_display_get_cursor_for_name (GdkDisplay  *display,
                                         const gchar *name)
{
  gint shape = ARROW;
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (names); i++)
    if (strcmp (name, names[i].name) == 0)
      {
        shape = names[i].shape;
        break;
      }
  if (i == G_N_ELEMENTS (names) && g_str_has_suffix (name, "-resize"))
    shape = OUTLN_CROSS;                /* n-resize, nwse-resize ... */
  return new_cursor (display, GDK_CURSOR_IS_PIXMAP, shape);
}

GdkCursor *
_gdk_gemx_display_get_cursor_for_surface (GdkDisplay      *display,
                                            cairo_surface_t *surface,
                                            gdouble          x,
                                            gdouble          y)
{
  return new_cursor (display, GDK_CURSOR_IS_PIXMAP, ARROW);
}

void
_gdk_gemx_display_get_default_cursor_size (GdkDisplay *display,
                                             guint      *width,
                                             guint      *height)
{
  *width = *height = 16;
}

void
_gdk_gemx_display_get_maximal_cursor_size (GdkDisplay *display,
                                             guint      *width,
                                             guint      *height)
{
  *width = *height = 16;
}

gint
_gdk_gemx_cursor_shape (GdkCursor *cursor)
{
  if (cursor && G_TYPE_CHECK_INSTANCE_TYPE (cursor, GDK_TYPE_GEMX_CURSOR))
    return ((GdkGemxCursor *) cursor)->shape;
  return ARROW;
}

/* graf_mouse's shape, if it is another than the one in force */
void
_gdk_gemx_set_shape (GdkDisplay *display,
                       gint        shape)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  if (gd->cursor_shape == shape)
    return;
  gd->cursor_shape = shape;
  graf_mouse ((short) shape, NULL);
}
