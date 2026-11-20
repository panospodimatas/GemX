/* gdkdisplay-gemx.c -- GemX's GdkDisplay: the program as a GEM
 * program, its one screen and monitor.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  Opening the display makes the program a GEM program:
 * appl_init, then a virtual workstation of the VDI's on the AES's own
 * (graf_handle's), whose size is the screen's.  If the AES does not answer
 * appl_init there is no GEM to open and GDK is told so (NULL), as any
 * backend does when its server is not there.  The display then has its
 * screen and root window, its devices, the event source that asks the AES
 * for events, and one monitor: the screen, its work area the desktop's
 * (wind_get(0, WF_WORKXYWH): below the menu bar).
 *
 * Events the backend makes are queued here: each gets the next serial,
 * by which GDK tells which events came after a grab began, and goes
 * through GDK's own handling of native events (_gdk_windowing_got_event),
 * as Broadway's do.  Flushing the display copies every toplevel's newly
 * painted pixels to the screen.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkdisplay.h"
#include "gdkscreen.h"

#include <glib.h>
#include <string.h>

#include <aes.h>
#include <vdi.h>

short _gdk_gemx_vh = -1;
GdkRectangle _gdk_gemx_desk;
gint _gdk_gemx_screen_w = 640, _gdk_gemx_screen_h = 480;
GdkDisplay *_gdk_gemx_display;

static short ap_id = -1;

/* ---- the monitor: the screen, its work area the desktop's ---- */

G_DEFINE_TYPE (GdkGemxMonitor, gdk_gemx_monitor, GDK_TYPE_MONITOR)

static void
gdk_gemx_monitor_get_workarea (GdkMonitor   *monitor,
                                 GdkRectangle *dest)
{
  *dest = _gdk_gemx_desk;
}

static void
gdk_gemx_monitor_init (GdkGemxMonitor *monitor)
{
}

static void
gdk_gemx_monitor_class_init (GdkGemxMonitorClass *class)
{
  GDK_MONITOR_CLASS (class)->get_workarea = gdk_gemx_monitor_get_workarea;
}

/* ---- the display ---- */

G_DEFINE_TYPE (GdkGemxDisplay, gdk_gemx_display, GDK_TYPE_DISPLAY)

static void
gdk_gemx_display_init (GdkGemxDisplay *display)
{
  display->mx = display->my = -1;
  display->cursor_shape = -1;
}

guint32
_gdk_gemx_time (void)
{
  return (guint32) (g_get_monotonic_time () / 1000);
}

/* An event of the backend's: given the next serial and handled as GDK
 * handles a native event (grabs, the pointer's window, crossings). */
void
_gdk_gemx_display_queue_event (GdkDisplay *display,
                                 GdkEvent   *event)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GList *node;

  node = _gdk_event_queue_append (display, event);
  _gdk_windowing_got_event (display, node, event, gd->serial++);
}

GdkDisplay *
_gdk_gemx_display_open (const gchar *display_name)
{
  GdkDisplay *display;
  GdkGemxDisplay *gd;
  short wc, hc, wb, hb, vh;
  short wi[11] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2 }, wo[57];
  short x, y, w, h;

  if (_gdk_gemx_display)
    return NULL;                        /* one GEM program, one display */

  ap_id = appl_init ();
  if (ap_id < 0)
    return NULL;                        /* no AES: no GEM to open */

  vh = graf_handle (&wc, &hc, &wb, &hb);
  memset (wo, 0, sizeof (wo));
  v_opnvwk (wi, &vh, wo);
  _gdk_gemx_vh = vh;
  if (wo[0] > 0 && wo[1] > 0)
    {
      _gdk_gemx_screen_w = wo[0] + 1;
      _gdk_gemx_screen_h = wo[1] + 1;
    }
  wind_get (0, WF_WORKXYWH, &x, &y, &w, &h);
  _gdk_gemx_desk.x = x;
  _gdk_gemx_desk.y = y;
  _gdk_gemx_desk.width = w > 0 ? w : _gdk_gemx_screen_w;
  _gdk_gemx_desk.height = h > 0 ? h : _gdk_gemx_screen_h;

  display = g_object_new (GDK_TYPE_GEMX_DISPLAY, NULL);
  gd = GDK_GEMX_DISPLAY (display);
  _gdk_gemx_display = display;

  gd->monitor = g_object_new (GDK_TYPE_GEMX_MONITOR, "display", display, NULL);
  gdk_monitor_set_manufacturer (gd->monitor, "GemX");
  gdk_monitor_set_model (gd->monitor, "GEM");
  gdk_monitor_set_position (gd->monitor, 0, 0);
  gdk_monitor_set_size (gd->monitor, _gdk_gemx_screen_w, _gdk_gemx_screen_h);
  gdk_monitor_set_physical_size (gd->monitor, _gdk_gemx_screen_w * 25.4 / 96,
                                 _gdk_gemx_screen_h * 25.4 / 96);
  gdk_monitor_set_scale_factor (gd->monitor, 1);

  gd->screen = _gdk_gemx_screen_new (display);
  display->device_manager = _gdk_gemx_device_manager_new (display);
  gd->event_source = _gdk_gemx_event_source_new (display);

  graf_mouse (ARROW, NULL);
  gd->cursor_shape = ARROW;

  g_signal_emit_by_name (display, "opened");

  return display;
}

static const gchar *
gdk_gemx_display_get_name (GdkDisplay *display)
{
  return "GEM";
}

static GdkScreen *
gdk_gemx_display_get_default_screen (GdkDisplay *display)
{
  return GDK_GEMX_DISPLAY (display)->screen;
}

static void
gdk_gemx_display_beep (GdkDisplay *display)
{
}

/* Every toplevel's newly painted pixels onto the screen. */
void
_gdk_gemx_display_flush_all (GdkDisplay *display)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GList *l;

  for (l = gd->toplevels; l; l = l->next)
    _gdk_gemx_window_flush (l->data);
}

static void
gdk_gemx_display_sync (GdkDisplay *display)
{
  _gdk_gemx_display_flush_all (display);
}

static void
gdk_gemx_display_flush (GdkDisplay *display)
{
  _gdk_gemx_display_flush_all (display);
}

static gboolean
gdk_gemx_display_has_pending (GdkDisplay *display)
{
  return _gdk_event_queue_find_first (display) != NULL;
}

static GdkWindow *
gdk_gemx_display_get_default_group (GdkDisplay *display)
{
  return NULL;
}

/* A window going away: nothing of the display's points at it after. */
void
_gdk_gemx_display_forget_window (GdkDisplay *display,
                                   GdkWindow  *window)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  gd->toplevels = g_list_remove (gd->toplevels, window);
  if (gd->under == window)
    gd->under = NULL;
  if (gd->press_window == window)
    gd->press_window = NULL;
  if (gd->pointer_grab == window)
    gd->pointer_grab = NULL;
  if (gd->keyboard_grab == window)
    gd->keyboard_grab = NULL;
  if (gd->focus == window)
    gd->focus = NULL;
}

static void
gdk_gemx_display_dispose (GObject *object)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (object);

  if (gd->screen)
    _gdk_screen_close (gd->screen);

  if (gd->event_source)
    {
      g_source_destroy (gd->event_source);
      g_source_unref (gd->event_source);
      gd->event_source = NULL;
    }
  if (gd->flush_id)
    {
      g_source_remove (gd->flush_id);
      gd->flush_id = 0;
    }

  G_OBJECT_CLASS (gdk_gemx_display_parent_class)->dispose (object);
}

static void
gdk_gemx_display_finalize (GObject *object)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (object);

  g_clear_object (&gd->keymap);
  g_clear_object (&gd->screen);
  g_clear_object (&gd->monitor);
  g_list_free (gd->toplevels);

  if (_gdk_gemx_display == GDK_DISPLAY (object))
    {
      _gdk_gemx_display = NULL;
      if (_gdk_gemx_vh >= 0)
        v_clsvwk (_gdk_gemx_vh);
      _gdk_gemx_vh = -1;
      if (ap_id >= 0)
        appl_exit ();
      ap_id = -1;
    }

  G_OBJECT_CLASS (gdk_gemx_display_parent_class)->finalize (object);
}

static void
gdk_gemx_display_notify_startup_complete (GdkDisplay  *display,
                                            const gchar *startup_id)
{
}

static gboolean
gdk_gemx_display_false (GdkDisplay *display)
{
  return FALSE;
}

static gboolean
gdk_gemx_display_request_selection_notification (GdkDisplay *display,
                                                   GdkAtom     selection)
{
  return FALSE;
}

static void
gdk_gemx_display_store_clipboard (GdkDisplay    *display,
                                    GdkWindow     *clipboard_window,
                                    guint32        time_,
                                    const GdkAtom *targets,
                                    gint           n_targets)
{
}

static gboolean
gdk_gemx_display_supports_cursor (GdkDisplay *display)
{
  return FALSE;                         /* graf_mouse's shapes only */
}

static gulong
gdk_gemx_display_get_next_serial (GdkDisplay *display)
{
  return GDK_GEMX_DISPLAY (display)->serial;
}

static void
gdk_gemx_display_before_process_all_updates (GdkDisplay *display)
{
}

static void
gdk_gemx_display_after_process_all_updates (GdkDisplay *display)
{
  _gdk_gemx_display_flush_all (display);
}

static int
gdk_gemx_display_get_n_monitors (GdkDisplay *display)
{
  return 1;
}

static GdkMonitor *
gdk_gemx_display_get_monitor (GdkDisplay *display,
                                int         monitor_num)
{
  return monitor_num == 0 ? GDK_GEMX_DISPLAY (display)->monitor : NULL;
}

static GdkMonitor *
gdk_gemx_display_get_primary_monitor (GdkDisplay *display)
{
  return GDK_GEMX_DISPLAY (display)->monitor;
}

static GdkMonitor *
gdk_gemx_display_get_monitor_at_window (GdkDisplay *display,
                                          GdkWindow  *window)
{
  return GDK_GEMX_DISPLAY (display)->monitor;
}

static void
gdk_gemx_display_class_init (GdkGemxDisplayClass *class)
{
  GObjectClass *object_class = G_OBJECT_CLASS (class);
  GdkDisplayClass *display_class = GDK_DISPLAY_CLASS (class);

  object_class->dispose = gdk_gemx_display_dispose;
  object_class->finalize = gdk_gemx_display_finalize;

  display_class->window_type = GDK_TYPE_GEMX_WINDOW;

  display_class->get_name = gdk_gemx_display_get_name;
  display_class->get_default_screen = gdk_gemx_display_get_default_screen;
  display_class->beep = gdk_gemx_display_beep;
  display_class->sync = gdk_gemx_display_sync;
  display_class->flush = gdk_gemx_display_flush;
  display_class->has_pending = gdk_gemx_display_has_pending;
  display_class->queue_events = _gdk_gemx_display_queue_events;
  display_class->get_default_group = gdk_gemx_display_get_default_group;
  display_class->supports_selection_notification = gdk_gemx_display_false;
  display_class->request_selection_notification = gdk_gemx_display_request_selection_notification;
  display_class->supports_clipboard_persistence = gdk_gemx_display_false;
  display_class->store_clipboard = gdk_gemx_display_store_clipboard;
  display_class->supports_shapes = gdk_gemx_display_false;
  display_class->supports_input_shapes = gdk_gemx_display_false;
  display_class->supports_composite = gdk_gemx_display_false;
  display_class->supports_cursor_alpha = gdk_gemx_display_supports_cursor;
  display_class->supports_cursor_color = gdk_gemx_display_supports_cursor;
  display_class->get_cursor_for_type = _gdk_gemx_display_get_cursor_for_type;
  display_class->get_cursor_for_name = _gdk_gemx_display_get_cursor_for_name;
  display_class->get_cursor_for_surface = _gdk_gemx_display_get_cursor_for_surface;
  display_class->get_default_cursor_size = _gdk_gemx_display_get_default_cursor_size;
  display_class->get_maximal_cursor_size = _gdk_gemx_display_get_maximal_cursor_size;

  display_class->before_process_all_updates = gdk_gemx_display_before_process_all_updates;
  display_class->after_process_all_updates = gdk_gemx_display_after_process_all_updates;
  display_class->get_next_serial = gdk_gemx_display_get_next_serial;
  display_class->notify_startup_complete = gdk_gemx_display_notify_startup_complete;
  display_class->create_window_impl = _gdk_gemx_display_create_window_impl;
  display_class->get_keymap = _gdk_gemx_display_get_keymap;
  display_class->get_selection_owner = _gdk_gemx_display_get_selection_owner;
  display_class->set_selection_owner = _gdk_gemx_display_set_selection_owner;
  display_class->send_selection_notify = _gdk_gemx_display_send_selection_notify;
  display_class->get_selection_property = _gdk_gemx_display_get_selection_property;
  display_class->convert_selection = _gdk_gemx_display_convert_selection;
  display_class->text_property_to_utf8_list = _gdk_gemx_display_text_property_to_utf8_list;
  display_class->utf8_to_string_target = _gdk_gemx_display_utf8_to_string_target;

  display_class->get_n_monitors = gdk_gemx_display_get_n_monitors;
  display_class->get_monitor = gdk_gemx_display_get_monitor;
  display_class->get_primary_monitor = gdk_gemx_display_get_primary_monitor;
  display_class->get_monitor_at_window = gdk_gemx_display_get_monitor_at_window;
}
