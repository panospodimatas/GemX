/* gdkwindow-gemx.c -- GemX's GdkWindow implementation: toplevels as
 * AES windows, their pixels copied to the screen by the VDI.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  As in Broadway, only toplevel and temporary windows are
 * native; child windows are GDK's own, drawn into their toplevel.  A
 * native window gets its AES window when it is first shown (an invisible
 * window GTK keeps for the clipboard never takes one of the AES's few
 * handles; an input-only window never gets one).  A decorated toplevel's
 * frame is NAME|MOVER|CLOSER|FULLER|SIZER (without the fuller and the
 * sizer if its size is fixed); a popup, menu, tooltip, override-redirect
 * or undecorated window is borderless (kind 0).  A toplevel's GDK
 * position and size are its AES work area's, in screen coordinates;
 * wind_calc turns them into the frame's and back.  A decorated window
 * shown the first time somewhere its frame would not fit the desktop is
 * centred on it, as SDL's GEM driver does, and one the program placed
 * (a program's own window origin) is moved in until it fits; the AES has the last word on
 * where a window goes (it keeps frames below the menu bar), so what it
 * made of a request is read back and told to GTK as a GDK_CONFIGURE, the
 * answer GTK waits for after each move or resize of a toplevel.
 *
 * Each native window owns a cairo image surface the size of its work
 * area, its rows a multiple of 16 pixels (64 bytes) as GemX's 32-plane
 * memory forms want them: cairo's RGB24 and ARGB32 are XRGB8888 in
 * memory, the VDI's own pixels.  GDK paints straight into it (begin_paint
 * says no intermediate surface is needed); end_paint adds what was
 * painted to the window's dirty region, and the frame clock's after-paint
 * signal (or an idle, for paints outside a frame) copies the dirty region
 * to the screen with vro_cpyfm, clipped to each of the window's visible
 * rectangles (WF_FIRSTXYWH/WF_NEXTXYWH) inside wind_update(BEG_UPDATE),
 * the mouse hidden.  The AES's WM_REDRAW copies the rectangle it names
 * from the same surface.  A resize makes a new surface, the old pixels
 * kept in it until GTK paints again.
 *
 * GTK's side of GEM may ask for a toplevel's arrows and sliders (N7h,
 * gdkgemx.h): the frame is made again with them, and the knobs are set
 * as GTK's side says, again when the AES window is made.
 *
 * Maximizing fills the desktop's work area (the fuller does the same);
 * a move or resize GTK starts itself (a header bar's) is the AES's own
 * graf_dragbox or graf_rubberbox, which follow the mouse until the button
 * is let go.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkgemx.h"
#include "gdkwindow.h"
#include "gdkdisplay.h"
#include "gdkframeclock.h"

#include <stdlib.h>
#include <string.h>

#include <aes.h>
#include <vdi.h>

#define FRAME_KIND (NAME | MOVER | CLOSER | FULLER | SIZER)

#define WINDOW_IS_TOPLEVEL(window)                    \
  (GDK_WINDOW_TYPE (window) != GDK_WINDOW_CHILD &&    \
   GDK_WINDOW_TYPE (window) != GDK_WINDOW_FOREIGN &&  \
   GDK_WINDOW_TYPE (window) != GDK_WINDOW_OFFSCREEN)

struct _GdkGemxWindow
{
  GdkWindow parent;
};

struct _GdkGemxWindowClass
{
  GdkWindowClass parent_class;
};

G_DEFINE_TYPE (GdkGemxWindow, gdk_gemx_window, GDK_TYPE_WINDOW)

static void
gdk_gemx_window_class_init (GdkGemxWindowClass *klass)
{
}

static void
gdk_gemx_window_init (GdkGemxWindow *window)
{
}

G_DEFINE_TYPE (GdkWindowImplGemx, gdk_window_impl_gemx, GDK_TYPE_WINDOW_IMPL)

static const cairo_user_data_key_t pixels_key;

static void
gdk_window_impl_gemx_init (GdkWindowImplGemx *impl)
{
  impl->type_hint = GDK_WINDOW_TYPE_HINT_NORMAL;
}

static void
gdk_window_impl_gemx_finalize (GObject *object)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (object);

  g_clear_object (&impl->cursor);
  g_clear_pointer (&impl->surface, cairo_surface_destroy);
  g_clear_pointer (&impl->dirty, cairo_region_destroy);
  g_free (impl->title);

  G_OBJECT_CLASS (gdk_window_impl_gemx_parent_class)->finalize (object);
}

/* ---- frames, work areas and the AES's answers ---- */

gboolean
_gdk_gemx_window_is_temp (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (window->window_type == GDK_WINDOW_TEMP || impl->override_redirect)
    return TRUE;
  switch (impl->type_hint)
    {
    case GDK_WINDOW_TYPE_HINT_MENU:
    case GDK_WINDOW_TYPE_HINT_DROPDOWN_MENU:
    case GDK_WINDOW_TYPE_HINT_POPUP_MENU:
    case GDK_WINDOW_TYPE_HINT_TOOLTIP:
    case GDK_WINDOW_TYPE_HINT_COMBO:
    case GDK_WINDOW_TYPE_HINT_NOTIFICATION:
    case GDK_WINDOW_TYPE_HINT_DND:
      return TRUE;
    default:
      return FALSE;
    }
}

/* the frame the window should have */
static short
wanted_kind (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  short kind = FRAME_KIND;

  if (_gdk_gemx_window_is_temp (window))
    return 0;
  if (impl->decorations_set && !(impl->decorations & (GDK_DECOR_ALL | GDK_DECOR_TITLE | GDK_DECOR_BORDER)))
    return 0;
  if ((impl->geometry_mask & GDK_HINT_MIN_SIZE) && (impl->geometry_mask & GDK_HINT_MAX_SIZE) &&
      impl->geometry_hints.min_width == impl->geometry_hints.max_width &&
      impl->geometry_hints.min_height == impl->geometry_hints.max_height)
    kind &= ~(FULLER | SIZER);          /* a fixed size: nothing to size it with */
  return kind | impl->sliders;
}

/* the knobs where GTK's side put them */
static void
put_sliders (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (!impl->handle)
    return;
  if (impl->kind & HSLIDE)
    {
      wind_set (impl->handle, WF_HSLSIZE, impl->slide_size[0], 0, 0, 0);
      wind_set (impl->handle, WF_HSLIDE, impl->slide[0], 0, 0, 0);
    }
  if (impl->kind & VSLIDE)
    {
      wind_set (impl->handle, WF_VSLSIZE, impl->slide_size[1], 0, 0, 0);
      wind_set (impl->handle, WF_VSLIDE, impl->slide[1], 0, 0, 0);
    }
}

static void outer_of (short kind, gint x, gint y, gint w, gint h, GRECT *o);

/* a work area at x, y moved until its frame fits the desktop (a frame larger than it: its top-left corner in it) */
static void
fit_frame (short kind, gint *x, gint *y, gint w, gint h)
{
  GdkRectangle *d = &_gdk_gemx_desk;
  GRECT o;

  outer_of (kind, *x, *y, w, h, &o);
  if (o.g_x + o.g_w > d->x + d->width)
    *x -= o.g_x + o.g_w - (d->x + d->width), o.g_x = (short) (d->x + d->width - o.g_w);
  if (o.g_x < d->x)
    *x += d->x - o.g_x;
  if (o.g_y + o.g_h > d->y + d->height)
    *y -= o.g_y + o.g_h - (d->y + d->height), o.g_y = (short) (d->y + d->height - o.g_h);
  if (o.g_y < d->y)
    *y += d->y - o.g_y;
}

/* the frame round a work area */
static void
outer_of (short kind, gint x, gint y, gint w, gint h, GRECT *o)
{
  if (!kind)
    {
      o->g_x = (short) x, o->g_y = (short) y, o->g_w = (short) w, o->g_h = (short) h;
      return;
    }
  wind_calc (WC_BORDER, kind, (short) x, (short) y, (short) w, (short) h,
             &o->g_x, &o->g_y, &o->g_w, &o->g_h);
}

/* the work area inside a frame */
static void
work_of (short kind, const GRECT *o, GRECT *wk)
{
  if (!kind)
    {
      *wk = *o;
      return;
    }
  wind_calc (WC_WORK, kind, o->g_x, o->g_y, o->g_w, o->g_h, &wk->g_x, &wk->g_y, &wk->g_w, &wk->g_h);
}

static void
send_configure (GdkWindow *window)
{
  GdkEvent *event = gdk_event_new (GDK_CONFIGURE);

  event->configure.window = g_object_ref (window);
  event->configure.x = window->x;
  event->configure.y = window->y;
  event->configure.width = window->width;
  event->configure.height = window->height;
  _gdk_gemx_display_queue_event (gdk_window_get_display (window), event);
}

/* ---- the surface ---- */

static cairo_surface_t *
make_surface (GdkWindow *window, gint w, gint h)
{
  cairo_format_t format;
  cairo_surface_t *surface;
  guchar *pixels;
  gint stride;

  w = MAX (w, 1);
  h = MAX (h, 1);
  format = (window->visual && gdk_visual_get_depth (window->visual) == 32) ? CAIRO_FORMAT_ARGB32
                                                                            : CAIRO_FORMAT_RGB24;
  stride = ((w + 15) & ~15) * 4;        /* a multiple of 16 pixels, as the VDI's forms */
  pixels = g_malloc0 ((gsize) stride * h);
  surface = cairo_image_surface_create_for_data (pixels, format, w, h, stride);
  cairo_surface_set_user_data (surface, &pixels_key, pixels, g_free);
  return surface;
}

static void
resize_surface (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (impl->surface)
    {
      cairo_surface_t *old = impl->surface;
      cairo_t *cr;

      impl->surface = make_surface (window, window->width, window->height);
      cr = cairo_create (impl->surface);  /* the old pixels until GTK paints the new size */
      cairo_set_source_surface (cr, old, 0, 0);
      cairo_set_operator (cr, CAIRO_OPERATOR_SOURCE);
      cairo_paint (cr);
      cairo_destroy (cr);
      cairo_surface_destroy (old);
    }
  if (impl->dirty)
    {
      cairo_rectangle_int_t all = { 0, 0, window->width, window->height };
      cairo_region_intersect_rectangle (impl->dirty, &all);
    }
  gdk_window_invalidate_rect (window, NULL, TRUE);
}

/* the window as the AES has it now: its work area GDK's geometry, GTK told */
static void
take_work (GdkWindow *window, const GRECT *wk, gboolean configure)
{
  gboolean resized = wk->g_w != window->width || wk->g_h != window->height;
  gboolean moved = wk->g_x != window->x || wk->g_y != window->y;

  window->x = wk->g_x;
  window->y = wk->g_y;
  if (resized && wk->g_w > 0 && wk->g_h > 0)
    {
      window->width = wk->g_w;
      window->height = wk->g_h;
      _gdk_window_update_size (window);
      resize_surface (window);
    }
  if (configure && (resized || moved))
    send_configure (window);
}

static cairo_surface_t *
gdk_window_gemx_ref_cairo_surface (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (GDK_WINDOW_DESTROYED (impl->wrapper))
    return NULL;
  if (!impl->surface)
    impl->surface = make_surface (impl->wrapper, impl->wrapper->width, impl->wrapper->height);
  return cairo_surface_reference (impl->surface);
}

/* ---- the pixels onto the screen ---- */

void
_gdk_gemx_window_blit (GdkWindow            *window,
                         const cairo_region_t *region)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  cairo_rectangle_int_t r;
  gint n, i, sw, sh, stride;
  MFDB src, scr;
  GRECT v;
  short none[4] = { 0, 0, 0, 0 };

  if (!impl->open || !impl->surface || !impl->handle || _gdk_gemx_vh < 0)
    return;
  n = cairo_region_num_rectangles (region);
  if (n <= 0)
    return;
  cairo_surface_flush (impl->surface);
  sw = cairo_image_surface_get_width (impl->surface);
  sh = cairo_image_surface_get_height (impl->surface);
  stride = cairo_image_surface_get_stride (impl->surface);
  memset (&src, 0, sizeof (src));
  memset (&scr, 0, sizeof (scr));
  src.fd_addr = cairo_image_surface_get_data (impl->surface);
  src.fd_w = (short) (stride / 4);
  src.fd_h = (short) sh;
  src.fd_wdwidth = (short) (stride / 64);
  src.fd_stand = 0;
  src.fd_nplanes = 32;

  wind_update (BEG_UPDATE);
  graf_mouse (M_OFF, NULL);
  wind_get (impl->handle, WF_FIRSTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
  while (v.g_w > 0 && v.g_h > 0)
    {
      for (i = 0; i < n; i++)
        {
          gint x1, y1, x2, y2;

          cairo_region_get_rectangle (region, i, &r);
          x1 = MAX (r.x, 0);                /* the surface's part of it ... */
          y1 = MAX (r.y, 0);
          x2 = MIN (r.x + r.width, sw);
          y2 = MIN (r.y + r.height, sh);
          x1 += window->x, x2 += window->x; /* ... on the screen ... */
          y1 += window->y, y2 += window->y;
          x1 = MAX (x1, v.g_x);             /* ... and in this visible rectangle */
          y1 = MAX (y1, v.g_y);
          x2 = MIN (x2, v.g_x + v.g_w) - 1;
          y2 = MIN (y2, v.g_y + v.g_h) - 1;
          if (x1 <= x2 && y1 <= y2)
            {
              short clip[4] = { (short) x1, (short) y1, (short) x2, (short) y2 };
              short pxy[8] = { (short) (x1 - window->x), (short) (y1 - window->y),
                               (short) (x2 - window->x), (short) (y2 - window->y),
                               (short) x1, (short) y1, (short) x2, (short) y2 };

              vs_clip (_gdk_gemx_vh, 1, clip);
              vro_cpyfm (_gdk_gemx_vh, S_ONLY, pxy, &src, &scr);
            }
        }
      wind_get (impl->handle, WF_NEXTXYWH, &v.g_x, &v.g_y, &v.g_w, &v.g_h);
    }
  vs_clip (_gdk_gemx_vh, 0, none);
  graf_mouse (M_ON, NULL);
  wind_update (END_UPDATE);
}

/* what was painted since the last time onto the screen */
void
_gdk_gemx_window_flush (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (!impl->dirty || cairo_region_is_empty (impl->dirty))
    return;
  if (impl->open)
    _gdk_gemx_window_blit (window, impl->dirty);
  cairo_region_destroy (impl->dirty);
  impl->dirty = NULL;
}

static gboolean
flush_idle (gpointer data)
{
  GdkDisplay *display = data;

  GDK_GEMX_DISPLAY (display)->flush_id = 0;
  _gdk_gemx_display_flush_all (display);
  return G_SOURCE_REMOVE;
}

/* a paint outside the frame clock's cycle still reaches the screen */
static void
queue_flush (GdkWindow *window)
{
  GdkDisplay *display = gdk_window_get_display (window);
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  if (!gd->flush_id)
    {
      gd->flush_id = gdk_threads_add_idle_full (G_PRIORITY_DEFAULT_IDLE, flush_idle, display, NULL);
      g_source_set_name_by_id (gd->flush_id, "[gtk+] gemx flush");
    }
}

static gboolean
gdk_window_gemx_begin_paint (GdkWindow *window)
{
  return FALSE;                         /* painted into the surface itself, an offscreen one already */
}

static void
gdk_window_gemx_end_paint (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  cairo_region_t *painted = window->current_paint.region;

  if (!painted)
    return;
  if (!impl->dirty)
    impl->dirty = cairo_region_copy (painted);
  else
    cairo_region_union (impl->dirty, painted);
  queue_flush (window);
}

static void
on_frame_clock_after_paint (GdkFrameClock *clock,
                            GdkWindow     *window)
{
  _gdk_gemx_window_flush (window);
}

/* ---- the root window and new windows ---- */

void
_gdk_gemx_screen_init_root_window (GdkScreen *screen)
{
  GdkGemxScreen *gs = GDK_GEMX_SCREEN (screen);
  GdkWindowImplGemx *impl;
  GdkWindow *window;

  window = gs->root_window = g_object_new (GDK_TYPE_GEMX_WINDOW, NULL);
  window->impl = g_object_new (GDK_TYPE_WINDOW_IMPL_GEMX, NULL);
  window->impl_window = window;
  window->visual = gdk_screen_get_system_visual (screen);

  impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  impl->screen = screen;
  impl->wrapper = window;

  window->window_type = GDK_WINDOW_ROOT;
  window->depth = 24;
  window->x = window->y = window->abs_x = window->abs_y = 0;
  window->width = gs->width;
  window->height = gs->height;
  window->viewable = TRUE;

  _gdk_window_update_size (window);
}

void
_gdk_gemx_display_create_window_impl (GdkDisplay    *display,
                                        GdkWindow     *window,
                                        GdkWindow     *real_parent,
                                        GdkScreen     *screen,
                                        GdkEventMask   event_mask,
                                        GdkWindowAttr *attributes,
                                        gint           attributes_mask)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindowImplGemx *impl;

  impl = g_object_new (GDK_TYPE_WINDOW_IMPL_GEMX, NULL);
  window->impl = (GdkWindowImpl *) impl;
  impl->wrapper = window;
  impl->screen = screen;
  if (attributes_mask & GDK_WA_NOREDIR)
    impl->override_redirect = attributes->override_redirect != FALSE;
  if (attributes_mask & GDK_WA_TYPE_HINT)
    impl->type_hint = attributes->type_hint;
  if ((attributes_mask & GDK_WA_TITLE) && attributes->title)
    impl->title = g_strdup (attributes->title);

  gd->toplevels = g_list_append (gd->toplevels, window);

  if (WINDOW_IS_TOPLEVEL (window))
    g_signal_connect_object (gdk_window_get_frame_clock (window), "after-paint",
                             G_CALLBACK (on_frame_clock_after_paint), window, 0);
}

GdkWindow *
_gdk_gemx_window_for_handle (GdkDisplay *display,
                               short       handle)
{
  GList *l;

  if (handle <= 0)
    return NULL;
  for (l = GDK_GEMX_DISPLAY (display)->toplevels; l; l = l->next)
    {
      GdkWindow *window = l->data;

      if (GDK_WINDOW_IMPL_GEMX (window->impl)->handle == handle && !GDK_WINDOW_DESTROYED (window))
        return window;
    }
  return NULL;
}

/* the frame made again after it changed (decorations, type hint, size hints) */
static void
update_kind (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  short kind = wanted_kind (window);
  GRECT o, wk;

  if (!impl->handle || kind == impl->kind)
    {
      if (!impl->handle)
        impl->kind = kind;
      return;
    }
  impl->kind = kind;
  wind_set (impl->handle, WF_KIND, kind, 0, 0, 0);
  put_sliders (window);
  if (kind && impl->title)
    wind_set_str (impl->handle, WF_NAME, impl->title);
  {
    gint x = window->x, y = window->y;

    if (kind && impl->open)             /* a frame grown (the sliders' bars): kept on the desktop (N8c) */
      fit_frame (kind, &x, &y, window->width, window->height);
    outer_of (kind, x, y, window->width, window->height, &o);
  }
  wind_set (impl->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
  if (impl->open)
    {
      wind_get (impl->handle, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
      take_work (window, &wk, TRUE);
    }
}

/* GTK's side of GEM: the frame's arrows and sliders (N7h, gdkgemx.h) */
gboolean
_gdk_gemx_window_set_sliders (GdkWindow *window,
                                gboolean   horizontal,
                                gboolean   vertical)
{
  GdkWindowImplGemx *impl;
  short sliders = (horizontal ? LFARROW | RTARROW | HSLIDE : 0) | (vertical ? UPARROW | DNARROW | VSLIDE : 0);

  if (!GDK_IS_WINDOW (window) || GDK_WINDOW_DESTROYED (window) || !WINDOW_IS_TOPLEVEL (window))
    return FALSE;
  impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  if (sliders != impl->sliders)
    {
      short was = impl->sliders;
      gint k;

      impl->sliders = sliders;
      if (sliders && wanted_kind (window) == sliders)
        {
          impl->sliders = was;          /* borderless: no frame to put them in */
          return FALSE;
        }
      for (k = 0; k < 2; k++)
        impl->slide[k] = 0, impl->slide_size[k] = 1000;
      update_kind (window);
    }
  return TRUE;
}

void
_gdk_gemx_window_set_slider (GdkWindow *window,
                               gboolean   vertical,
                               gint       position,
                               gint       size)
{
  GdkWindowImplGemx *impl;
  gint k = vertical ? 1 : 0;

  if (!GDK_IS_WINDOW (window) || GDK_WINDOW_DESTROYED (window) || !WINDOW_IS_TOPLEVEL (window))
    return;
  impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  position = CLAMP (position, 0, 1000);
  size = CLAMP (size, 1, 1000);
  if (impl->slide[k] == position && impl->slide_size[k] == size)
    return;
  impl->slide[k] = (short) position;
  impl->slide_size[k] = (short) size;
  if (impl->handle && (impl->kind & (vertical ? VSLIDE : HSLIDE)))
    {
      wind_set (impl->handle, vertical ? WF_VSLSIZE : WF_HSLSIZE, (short) size, 0, 0, 0);
      wind_set (impl->handle, vertical ? WF_VSLIDE : WF_HSLIDE, (short) position, 0, 0, 0);
    }
}

/* ---- showing and hiding ---- */

static void
gdk_window_gemx_show (GdkWindow *window,
                        gboolean   already_mapped)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GdkDisplay *display = gdk_window_get_display (window);
  GRECT o, wk;
  gint x, y, w, h;

  if (window->event_mask & GDK_STRUCTURE_MASK)
    _gdk_make_event (window, GDK_MAP, NULL, FALSE);
  if (window->parent && window->parent->event_mask & GDK_SUBSTRUCTURE_MASK)
    _gdk_make_event (window, GDK_MAP, NULL, FALSE);

  if (window->input_only)
    return;                             /* nothing to see: no AES window */

  if (impl->open)
    {
      wind_set (impl->handle, WF_TOP, 0, 0, 0, 0);
      return;
    }

  if (!impl->handle)
    {
      GdkRectangle *d = &_gdk_gemx_desk;

      impl->kind = wanted_kind (window);
      impl->handle = wind_create (impl->kind, (short) d->x, (short) d->y, (short) d->width, (short) d->height);
      if (impl->handle <= 0)
        {
          impl->handle = 0;
          g_warning ("GDK (gemx): no AES window left");
          return;
        }
      wind_set (impl->handle, WF_WHEEL, 1, WHEEL_MESAG, 0, 0);   /* the wheel GTK's: its scroll events */
    }
  if (impl->kind)
    wind_set_str (impl->handle, WF_NAME, impl->title ? impl->title : g_get_prgname () ? g_get_prgname () : "");
  put_sliders (window);

  x = window->x, y = window->y, w = window->width, h = window->height;
  if (impl->kind && !impl->placed)
    {
      GdkRectangle *d = &_gdk_gemx_desk;

      outer_of (impl->kind, 0, 0, w, h, &o);
      if (o.g_w > d->width)               /* larger than the desktop: as large as it, frame and all */
        w -= o.g_w - d->width, o.g_w = (short) d->width;
      if (o.g_h > d->height)
        h -= o.g_h - d->height, o.g_h = (short) d->height;
      if (x + o.g_x < d->x || x + o.g_x + o.g_w > d->x + d->width ||
          y + o.g_y < d->y || y + o.g_y + o.g_h > d->y + d->height)
        {
          x = d->x + (d->width - o.g_w) / 2 - o.g_x;
          y = d->y + (d->height - o.g_h) / 2 - o.g_y;
        }
    }
  else if (impl->kind)
    fit_frame (impl->kind, &x, &y, w, h);  /* placed by the program: where it said, moved in to fit (N8) */
  impl->placed = TRUE;
  outer_of (impl->kind, x, y, w, h, &o);
  wind_open (impl->handle, o.g_x, o.g_y, o.g_w, o.g_h);
  impl->open = TRUE;
  wind_get (impl->handle, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
  take_work (window, &wk, TRUE);

  if (!_gdk_gemx_window_is_temp (window) && window->accept_focus && window->focus_on_map)
    _gdk_gemx_set_focus (display, window);
}

static void
gdk_window_gemx_hide (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GdkDisplay *display = gdk_window_get_display (window);
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  if (window->event_mask & GDK_STRUCTURE_MASK)
    _gdk_make_event (window, GDK_UNMAP, NULL, FALSE);
  if (window->parent && window->parent->event_mask & GDK_SUBSTRUCTURE_MASK)
    _gdk_make_event (window, GDK_UNMAP, NULL, FALSE);

  _gdk_gemx_window_grab_check_unmap (window, gd->serial);

  if (impl->open)
    {
      wind_close (impl->handle);
      impl->open = FALSE;
    }
  if (gd->focus == window)
    _gdk_gemx_set_focus (display, NULL);
  if (gd->under == window)
    gd->under = NULL;
  if (gd->press_window == window)
    gd->press_window = NULL;

  _gdk_window_clear_update_area (window);
}

static void
gdk_window_gemx_withdraw (GdkWindow *window)
{
  gdk_window_gemx_hide (window);
}

static void
gdk_window_gemx_destroy (GdkWindow *window,
                           gboolean   recursing,
                           gboolean   foreign_destroy)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GdkDisplay *display = gdk_window_get_display (window);

  _gdk_gemx_selection_window_destroyed (window);
  _gdk_gemx_window_grab_check_destroy (window);

  if (impl->handle)
    {
      if (impl->open)
        wind_close (impl->handle);
      wind_delete (impl->handle);
      impl->handle = 0;
      impl->open = FALSE;
    }
  g_clear_pointer (&impl->surface, cairo_surface_destroy);
  g_clear_pointer (&impl->dirty, cairo_region_destroy);

  _gdk_gemx_display_forget_window (display, window);     /* no focus-out for a window going away */

  if (WINDOW_IS_TOPLEVEL (window) && window->window_type != GDK_WINDOW_ROOT)
    {
      GdkFrameClock *clock = gdk_window_get_frame_clock (window);

      if (clock)
        g_signal_handlers_disconnect_by_func (clock, on_frame_clock_after_paint, window);
    }
}

static void
gdk_window_gemx_destroy_foreign (GdkWindow *window)
{
}

static void
gdk_window_gemx_destroy_notify (GdkWindow *window)
{
  if (!GDK_WINDOW_DESTROYED (window))
    _gdk_window_destroy (window, TRUE);
  g_object_unref (window);
}

/* ---- moving, sizing and stacking ---- */

static void
gdk_window_gemx_move_resize (GdkWindow *window,
                               gboolean   with_move,
                               gint       x,
                               gint       y,
                               gint       width,
                               gint       height)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GRECT o, wk;
  gint w = window->width, h = window->height;

  if (width > 0 || height > 0)
    {
      w = MAX (width, 1);
      h = MAX (height, 1);
    }
  if (!with_move)
    x = window->x, y = window->y;

  if (impl->open)
    {
      if (impl->kind)
        fit_frame (impl->kind, &x, &y, w, h);   /* a program's move or resize: the frame kept on the desktop (N8c) */
      outer_of (impl->kind, x, y, w, h, &o);
      wind_set (impl->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
      wind_get (impl->handle, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
    }
  else
    {
      wk.g_x = (short) x, wk.g_y = (short) y, wk.g_w = (short) w, wk.g_h = (short) h;
      if (with_move)
        impl->placed = TRUE;            /* placed by the program: not centred */
    }
  take_work (window, &wk, FALSE);
  if (window->window_type != GDK_WINDOW_ROOT)
    send_configure (window);            /* the answer GTK waits for */
}

/* the AES's WM_MOVED/WM_SIZED: the frame where the person put it */
void
_gdk_gemx_window_moved (GdkWindow *window,
                          short x, short y, short w, short h)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GRECT wk;

  if (!impl->handle)
    return;
  if (impl->maximized && (w != 0 || h != 0))
    {
      impl->maximized = FALSE;
      gdk_synthesize_window_state (window, GDK_WINDOW_STATE_MAXIMIZED, 0);
    }
  wind_set (impl->handle, WF_CURRXYWH, x, y, w, h);
  wind_get (impl->handle, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
  if (impl->geometry_mask && (wk.g_w != window->width || wk.g_h != window->height))
    {
      gint cw, ch;
      GRECT o;

      gdk_window_constrain_size (&impl->geometry_hints, impl->geometry_mask, wk.g_w, wk.g_h, &cw, &ch);
      if (cw != wk.g_w || ch != wk.g_h)   /* within the program's size hints */
        {
          outer_of (impl->kind, wk.g_x, wk.g_y, cw, ch, &o);
          wind_set (impl->handle, WF_CURRXYWH, o.g_x, o.g_y, o.g_w, o.g_h);
          wind_get (impl->handle, WF_WORKXYWH, &wk.g_x, &wk.g_y, &wk.g_w, &wk.g_h);
        }
    }
  take_work (window, &wk, TRUE);
}

/* the AES's WM_FULLED: the fuller maximizes, and puts back */
void
_gdk_gemx_window_fulled (GdkWindow *window)
{
  if (GDK_WINDOW_IMPL_GEMX (window->impl)->maximized)
    gdk_window_unmaximize (window);
  else
    gdk_window_maximize (window);
}

static gboolean
gdk_window_gemx_reparent (GdkWindow *window,
                            GdkWindow *new_parent,
                            gint       x,
                            gint       y)
{
  return FALSE;
}

static void
gdk_window_gemx_raise (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (impl->open)
    wind_set (impl->handle, WF_TOP, 0, 0, 0, 0);
}

static void
gdk_window_gemx_lower (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (impl->open)
    wind_set (impl->handle, WF_BOTTOM, 0, 0, 0, 0);
}

static void
gdk_window_gemx_restack_under (GdkWindow *window,
                                 GList     *native_siblings)
{
}

static void
gdk_window_gemx_restack_toplevel (GdkWindow *window,
                                    GdkWindow *sibling,
                                    gboolean   above)
{
  if (above)
    gdk_window_gemx_raise (window);
}

static void
gdk_window_gemx_focus (GdkWindow *window,
                         guint32    timestamp)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (GDK_WINDOW_DESTROYED (window) || !window->accept_focus)
    return;
  if (impl->open)
    wind_set (impl->handle, WF_TOP, 0, 0, 0, 0);
  if (!_gdk_gemx_window_is_temp (window))
    _gdk_gemx_set_focus (gdk_window_get_display (window), window);
}

/* ---- hints ---- */

static void
gdk_window_gemx_set_type_hint (GdkWindow         *window,
                                 GdkWindowTypeHint  hint)
{
  GDK_WINDOW_IMPL_GEMX (window->impl)->type_hint = hint;
  update_kind (window);
}

static GdkWindowTypeHint
gdk_window_gemx_get_type_hint (GdkWindow *window)
{
  return GDK_WINDOW_IMPL_GEMX (window->impl)->type_hint;
}

static void
gdk_window_gemx_set_modal_hint (GdkWindow *window,
                                  gboolean   modal)
{
}

static void
gdk_window_gemx_set_bool_hint (GdkWindow *window,
                                 gboolean   setting)
{
}

static void
gdk_window_gemx_set_geometry_hints (GdkWindow         *window,
                                      const GdkGeometry *geometry,
                                      GdkWindowHints     geom_mask)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  impl->geometry_hints = *geometry;
  impl->geometry_mask = geom_mask;
  if (geom_mask & (GDK_HINT_POS | GDK_HINT_USER_POS))
    impl->placed = TRUE;
  update_kind (window);
}

static void
gdk_window_gemx_set_title (GdkWindow   *window,
                             const gchar *title)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  g_free (impl->title);
  impl->title = g_strdup (title ? title : "");
  if (impl->handle && impl->kind)
    wind_set_str (impl->handle, WF_NAME, impl->title);
}

static void
gdk_window_gemx_set_string (GdkWindow   *window,
                              const gchar *string)
{
}

static void
gdk_window_gemx_set_transient_for (GdkWindow *window,
                                     GdkWindow *parent)
{
}

static void
gdk_window_gemx_set_background (GdkWindow       *window,
                                  cairo_pattern_t *pattern)
{
}

static void
gdk_window_gemx_set_override_redirect (GdkWindow *window,
                                         gboolean   override_redirect)
{
  GDK_WINDOW_IMPL_GEMX (window->impl)->override_redirect = override_redirect != FALSE;
  update_kind (window);
}

static void
gdk_window_gemx_set_accept_focus (GdkWindow *window,
                                    gboolean   accept_focus)
{
  window->accept_focus = accept_focus != FALSE;
}

static void
gdk_window_gemx_set_focus_on_map (GdkWindow *window,
                                    gboolean   focus_on_map)
{
  window->focus_on_map = focus_on_map != FALSE;
}

static void
gdk_window_gemx_set_icon_list (GdkWindow *window,
                                 GList     *pixbufs)
{
}

static void
gdk_window_gemx_set_icon_name (GdkWindow   *window,
                                 const gchar *name)
{
}

static void
gdk_window_gemx_nothing (GdkWindow *window)
{
}

static void
gdk_window_gemx_set_decorations (GdkWindow       *window,
                                   GdkWMDecoration  decorations)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  impl->decorations_set = TRUE;
  impl->decorations = decorations;
  update_kind (window);
}

static gboolean
gdk_window_gemx_get_decorations (GdkWindow       *window,
                                   GdkWMDecoration *decorations)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (!impl->decorations_set)
    return FALSE;
  if (decorations)
    *decorations = impl->decorations;
  return TRUE;
}

static void
gdk_window_gemx_set_functions (GdkWindow     *window,
                                 GdkWMFunction  functions)
{
}

static GdkWindow *
gdk_window_gemx_get_group (GdkWindow *window)
{
  if (GDK_WINDOW_DESTROYED (window) || !WINDOW_IS_TOPLEVEL (window))
    return NULL;
  return window;
}

static void
gdk_window_gemx_set_group (GdkWindow *window,
                             GdkWindow *leader)
{
}

static void
gdk_window_gemx_maximize (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GdkRectangle *d = &_gdk_gemx_desk;
  GRECT o = { (short) d->x, (short) d->y, (short) d->width, (short) d->height }, wk;

  if (GDK_WINDOW_DESTROYED (window) || !WINDOW_IS_TOPLEVEL (window) || impl->maximized)
    return;
  impl->pre_maximize.x = window->x;
  impl->pre_maximize.y = window->y;
  impl->pre_maximize.width = window->width;
  impl->pre_maximize.height = window->height;
  impl->maximized = TRUE;
  if (!impl->handle)
    impl->kind = wanted_kind (window);
  work_of (impl->kind, &o, &wk);
  gdk_window_move_resize (window, wk.g_x, wk.g_y, wk.g_w, wk.g_h);
  gdk_synthesize_window_state (window, 0, GDK_WINDOW_STATE_MAXIMIZED);
}

static void
gdk_window_gemx_unmaximize (GdkWindow *window)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (GDK_WINDOW_DESTROYED (window) || !WINDOW_IS_TOPLEVEL (window) || !impl->maximized)
    return;
  impl->maximized = FALSE;
  gdk_window_move_resize (window, impl->pre_maximize.x, impl->pre_maximize.y,
                          impl->pre_maximize.width, impl->pre_maximize.height);
  gdk_synthesize_window_state (window, GDK_WINDOW_STATE_MAXIMIZED, 0);
}

static void
gdk_window_gemx_set_keep (GdkWindow *window,
                            gboolean   setting)
{
}

/* ---- geometry questions ---- */

static void
gdk_window_gemx_get_geometry (GdkWindow *window,
                                gint      *x,
                                gint      *y,
                                gint      *width,
                                gint      *height)
{
  if (x)
    *x = window->x;
  if (y)
    *y = window->y;
  if (width)
    *width = window->width;
  if (height)
    *height = window->height;
}

static void
gdk_window_gemx_get_root_coords (GdkWindow *window,
                                   gint       x,
                                   gint       y,
                                   gint      *root_x,
                                   gint      *root_y)
{
  if (root_x)
    *root_x = x + window->x;
  if (root_y)
    *root_y = y + window->y;
}

static void
gdk_window_gemx_get_frame_extents (GdkWindow    *window,
                                     GdkRectangle *rect)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GRECT o;

  outer_of (impl->handle ? impl->kind : wanted_kind (window), window->x, window->y,
            window->width, window->height, &o);
  rect->x = o.g_x;
  rect->y = o.g_y;
  rect->width = o.g_w;
  rect->height = o.g_h;
}

static gboolean
gdk_window_gemx_get_device_state (GdkWindow       *window,
                                    GdkDevice       *device,
                                    gdouble         *x,
                                    gdouble         *y,
                                    GdkModifierType *mask)
{
  GdkWindow *child;

  if (GDK_WINDOW_DESTROYED (window))
    return FALSE;
  GDK_DEVICE_GET_CLASS (device)->query_state (device, window, NULL, &child, NULL, NULL, x, y, mask);
  return child != NULL;
}

static GdkEventMask
gdk_window_gemx_get_events (GdkWindow *window)
{
  return 0;
}

static void
gdk_window_gemx_set_events (GdkWindow    *window,
                              GdkEventMask  event_mask)
{
}

static void
gdk_window_gemx_shape_combine_region (GdkWindow            *window,
                                        const cairo_region_t *shape_region,
                                        gint                  offset_x,
                                        gint                  offset_y)
{
}

static cairo_region_t *
gdk_window_gemx_get_shape (GdkWindow *window)
{
  return NULL;
}

/* the cursor GDK chose for the pointer over this window, shown at once */
static void
gdk_window_gemx_set_device_cursor (GdkWindow *window,
                                     GdkDevice *device,
                                     GdkCursor *cursor)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  if (cursor)
    g_object_ref (cursor);
  g_clear_object (&impl->cursor);
  impl->cursor = cursor;
  if (!GDK_WINDOW_DESTROYED (window))
    GDK_DEVICE_GET_CLASS (device)->set_window_cursor (device, window, cursor);
}

/* ---- moves and resizes GTK starts: the AES's own drags ---- */

static void
gdk_window_gemx_begin_move_drag (GdkWindow *window,
                                   GdkDevice *device,
                                   gint       button,
                                   gint       root_x,
                                   gint       root_y,
                                   guint32    timestamp)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GdkRectangle *d = &_gdk_gemx_desk;
  GRECT o, wk;
  short fx, fy;

  if (GDK_WINDOW_DESTROYED (window) || !impl->open || impl->maximized)
    return;
  outer_of (impl->kind, window->x, window->y, window->width, window->height, &o);
  graf_dragbox (o.g_w, o.g_h, o.g_x, o.g_y, (short) d->x, (short) d->y, (short) d->width, (short) d->height,
                &fx, &fy);
  o.g_x = fx, o.g_y = fy;
  work_of (impl->kind, &o, &wk);
  gdk_window_move (window, wk.g_x, wk.g_y);
}

static void
gdk_window_gemx_begin_resize_drag (GdkWindow     *window,
                                     GdkWindowEdge  edge,
                                     GdkDevice     *device,
                                     gint           button,
                                     gint           root_x,
                                     gint           root_y,
                                     guint32        timestamp)
{
  GdkWindowImplGemx *impl = GDK_WINDOW_IMPL_GEMX (window->impl);
  GRECT o, wk;
  short lw, lh, minw = 16, minh = 16;
  gint cw, ch;

  if (GDK_WINDOW_DESTROYED (window) || !impl->open || impl->maximized)
    return;
  outer_of (impl->kind, window->x, window->y, window->width, window->height, &o);
  if (impl->geometry_mask & GDK_HINT_MIN_SIZE)
    {
      minw = (short) MAX (impl->geometry_hints.min_width, 1);
      minh = (short) MAX (impl->geometry_hints.min_height, 1);
    }
  graf_rubberbox (o.g_x, o.g_y, minw, minh, &lw, &lh);   /* the bottom right corner, whichever edge */
  o.g_w = lw, o.g_h = lh;
  work_of (impl->kind, &o, &wk);
  cw = wk.g_w, ch = wk.g_h;
  if (impl->geometry_mask)
    gdk_window_constrain_size (&impl->geometry_hints, impl->geometry_mask, wk.g_w, wk.g_h, &cw, &ch);
  gdk_window_resize (window, cw, ch);
}

static gboolean
gdk_window_gemx_beep (GdkWindow *window)
{
  return FALSE;
}

static void
gdk_window_gemx_set_opacity (GdkWindow *window,
                               gdouble    opacity)
{
}

static void
gdk_window_gemx_set_composited (GdkWindow *window,
                                  gboolean   composited)
{
}

/* ---- tests ---- */

static void
gdk_window_gemx_sync_rendering (GdkWindow *window)
{
  _gdk_gemx_window_flush (gdk_window_get_toplevel (window));
}

static gboolean
gdk_window_gemx_simulate_key (GdkWindow       *window,
                                gint             x,
                                gint             y,
                                guint            keyval,
                                GdkModifierType  modifiers,
                                GdkEventType     key_pressrelease)
{
  GdkDisplay *display = gdk_window_get_display (window);
  GdkKeymapKey *keys = NULL;
  gint n = 0;
  GdkEvent *event;

  g_return_val_if_fail (key_pressrelease == GDK_KEY_PRESS || key_pressrelease == GDK_KEY_RELEASE, FALSE);
  if (!GDK_WINDOW_IS_MAPPED (window))
    return FALSE;

  event = gdk_event_new (key_pressrelease);
  event->key.window = g_object_ref (gdk_window_get_toplevel (window));
  event->key.time = _gdk_gemx_time ();
  event->key.state = modifiers;
  event->key.keyval = keyval;
  if (gdk_keymap_get_entries_for_keyval (gdk_keymap_get_for_display (display), keyval, &keys, &n) && n > 0)
    event->key.hardware_keycode = (guint16) keys[0].keycode;
  g_free (keys);
  gdk_event_set_device (event, _gdk_gemx_core_keyboard (display));
  gdk_event_set_seat (event, gdk_device_get_seat (_gdk_gemx_core_keyboard (display)));
  _gdk_gemx_display_queue_event (display, event);
  return TRUE;
}

static gboolean
gdk_window_gemx_simulate_button (GdkWindow       *window,
                                   gint             x,
                                   gint             y,
                                   guint            button,
                                   GdkModifierType  modifiers,
                                   GdkEventType     button_pressrelease)
{
  GdkDisplay *display = gdk_window_get_display (window);
  GdkWindow *toplevel = gdk_window_get_toplevel (window);
  GdkEvent *event;
  gint rx, ry;

  g_return_val_if_fail (button_pressrelease == GDK_BUTTON_PRESS || button_pressrelease == GDK_BUTTON_RELEASE,
                        FALSE);
  if (!GDK_WINDOW_IS_MAPPED (window))
    return FALSE;

  gdk_window_get_root_coords (window, x, y, &rx, &ry);
  event = gdk_event_new (button_pressrelease);
  event->button.window = g_object_ref (toplevel);
  event->button.time = _gdk_gemx_time ();
  event->button.x = rx - toplevel->x;
  event->button.y = ry - toplevel->y;
  event->button.x_root = rx;
  event->button.y_root = ry;
  event->button.button = button;
  event->button.state = modifiers;
  gdk_event_set_device (event, _gdk_gemx_core_pointer (display));
  gdk_event_set_seat (event, gdk_device_get_seat (_gdk_gemx_core_pointer (display)));
  _gdk_gemx_display_queue_event (display, event);
  return TRUE;
}

static void
gdk_window_impl_gemx_class_init (GdkWindowImplGemxClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GdkWindowImplClass *impl_class = GDK_WINDOW_IMPL_CLASS (klass);

  object_class->finalize = gdk_window_impl_gemx_finalize;

  impl_class->ref_cairo_surface = gdk_window_gemx_ref_cairo_surface;
  impl_class->show = gdk_window_gemx_show;
  impl_class->hide = gdk_window_gemx_hide;
  impl_class->withdraw = gdk_window_gemx_withdraw;
  impl_class->set_events = gdk_window_gemx_set_events;
  impl_class->get_events = gdk_window_gemx_get_events;
  impl_class->raise = gdk_window_gemx_raise;
  impl_class->lower = gdk_window_gemx_lower;
  impl_class->restack_under = gdk_window_gemx_restack_under;
  impl_class->restack_toplevel = gdk_window_gemx_restack_toplevel;
  impl_class->move_resize = gdk_window_gemx_move_resize;
  impl_class->set_background = gdk_window_gemx_set_background;
  impl_class->reparent = gdk_window_gemx_reparent;
  impl_class->set_device_cursor = gdk_window_gemx_set_device_cursor;
  impl_class->get_geometry = gdk_window_gemx_get_geometry;
  impl_class->get_root_coords = gdk_window_gemx_get_root_coords;
  impl_class->get_device_state = gdk_window_gemx_get_device_state;
  impl_class->shape_combine_region = gdk_window_gemx_shape_combine_region;
  impl_class->input_shape_combine_region = gdk_window_gemx_shape_combine_region;
  impl_class->destroy = gdk_window_gemx_destroy;
  impl_class->destroy_foreign = gdk_window_gemx_destroy_foreign;
  impl_class->get_shape = gdk_window_gemx_get_shape;
  impl_class->get_input_shape = gdk_window_gemx_get_shape;
  impl_class->begin_paint = gdk_window_gemx_begin_paint;
  impl_class->end_paint = gdk_window_gemx_end_paint;
  impl_class->beep = gdk_window_gemx_beep;

  impl_class->focus = gdk_window_gemx_focus;
  impl_class->set_type_hint = gdk_window_gemx_set_type_hint;
  impl_class->get_type_hint = gdk_window_gemx_get_type_hint;
  impl_class->set_modal_hint = gdk_window_gemx_set_modal_hint;
  impl_class->set_skip_taskbar_hint = gdk_window_gemx_set_bool_hint;
  impl_class->set_skip_pager_hint = gdk_window_gemx_set_bool_hint;
  impl_class->set_urgency_hint = gdk_window_gemx_set_bool_hint;
  impl_class->set_geometry_hints = gdk_window_gemx_set_geometry_hints;
  impl_class->set_title = gdk_window_gemx_set_title;
  impl_class->set_role = gdk_window_gemx_set_string;
  impl_class->set_startup_id = gdk_window_gemx_set_string;
  impl_class->set_transient_for = gdk_window_gemx_set_transient_for;
  impl_class->get_frame_extents = gdk_window_gemx_get_frame_extents;
  impl_class->set_override_redirect = gdk_window_gemx_set_override_redirect;
  impl_class->set_accept_focus = gdk_window_gemx_set_accept_focus;
  impl_class->set_focus_on_map = gdk_window_gemx_set_focus_on_map;
  impl_class->set_icon_list = gdk_window_gemx_set_icon_list;
  impl_class->set_icon_name = gdk_window_gemx_set_icon_name;
  impl_class->iconify = gdk_window_gemx_nothing;
  impl_class->deiconify = gdk_window_gemx_nothing;
  impl_class->stick = gdk_window_gemx_nothing;
  impl_class->unstick = gdk_window_gemx_nothing;
  impl_class->maximize = gdk_window_gemx_maximize;
  impl_class->unmaximize = gdk_window_gemx_unmaximize;
  impl_class->fullscreen = gdk_window_gemx_nothing;
  impl_class->unfullscreen = gdk_window_gemx_nothing;
  impl_class->set_keep_above = gdk_window_gemx_set_keep;
  impl_class->set_keep_below = gdk_window_gemx_set_keep;
  impl_class->get_group = gdk_window_gemx_get_group;
  impl_class->set_group = gdk_window_gemx_set_group;
  impl_class->set_decorations = gdk_window_gemx_set_decorations;
  impl_class->get_decorations = gdk_window_gemx_get_decorations;
  impl_class->set_functions = gdk_window_gemx_set_functions;
  impl_class->begin_resize_drag = gdk_window_gemx_begin_resize_drag;
  impl_class->begin_move_drag = gdk_window_gemx_begin_move_drag;
  impl_class->set_opacity = gdk_window_gemx_set_opacity;
  impl_class->set_composited = gdk_window_gemx_set_composited;
  impl_class->destroy_notify = gdk_window_gemx_destroy_notify;
  impl_class->register_dnd = _gdk_gemx_window_register_dnd;
  impl_class->drag_begin = _gdk_gemx_window_drag_begin;
  impl_class->get_drag_protocol = _gdk_gemx_window_get_drag_protocol;
  impl_class->sync_rendering = gdk_window_gemx_sync_rendering;
  impl_class->simulate_key = gdk_window_gemx_simulate_key;
  impl_class->simulate_button = gdk_window_gemx_simulate_button;
  impl_class->get_property = _gdk_gemx_window_get_property;
  impl_class->change_property = _gdk_gemx_window_change_property;
  impl_class->delete_property = _gdk_gemx_window_delete_property;
}
