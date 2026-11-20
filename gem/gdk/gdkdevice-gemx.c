/* gdkdevice-gemx.c -- GemX's devices: the core pointer and keyboard,
 * their seat, the pointer's state and grabs.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  GEM has one mouse and one keyboard, so the backend has
 * GDK's two master devices and a seat for them, as Broadway does.  The
 * pointer's position, buttons and shift keys are graf_mkstate's (screen
 * coordinates; GEM's bit 0 the left button, GDK's button 1, and bit 1
 * the right, GDK's button 3; GEM's shift state bits 1 and 2 Shift, 4
 * Control, 8 Alternate, 16 Caps Lock).  The window under the pointer is
 * wind_find's, if it is one of the program's and the pointer is in its
 * work area.
 *
 * A grab is the program's own affair: GEM sends a press to whoever owns
 * the window it was in.  So grabbing only notes the grab's native window,
 * and the event source sends the pointer's events there (with
 * coordinates relative to it, inside it or not) while the grab lasts, as
 * a window system would; GDK does the rest.  A keyboard grab sends the
 * keys to its window.  Setting a window's cursor sets graf_mouse's shape.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkwindow.h"
#include "gdkseatdefaultprivate.h"

#include <stdlib.h>

#include <aes.h>

#ifndef K_RSHIFT                        /* evnt_multi's and graf_mkstate's shift state */
#define K_RSHIFT    0x0001
#define K_LSHIFT    0x0002
#define K_CTRL      0x0004
#define K_ALT       0x0008
#endif

struct _GdkGemxDevice
{
  GdkDevice parent_instance;
};

struct _GdkGemxDeviceClass
{
  GdkDeviceClass parent_class;
};

G_DEFINE_TYPE (GdkGemxDevice, gdk_gemx_device, GDK_TYPE_DEVICE)

GdkModifierType
_gdk_gemx_state (gint buttons,
                   gint kstate)
{
  GdkModifierType state = 0;

  if (kstate & (K_RSHIFT | K_LSHIFT))
    state |= GDK_SHIFT_MASK;
  if (kstate & K_CTRL)
    state |= GDK_CONTROL_MASK;
  if (kstate & K_ALT)
    state |= GDK_MOD1_MASK;
  if (kstate & 0x10)
    state |= GDK_LOCK_MASK;
  if (buttons & 1)
    state |= GDK_BUTTON1_MASK;
  if (buttons & 2)
    state |= GDK_BUTTON3_MASK;
  return state;
}

static gboolean
gdk_gemx_device_get_history (GdkDevice      *device,
                               GdkWindow      *window,
                               guint32         start,
                               guint32         stop,
                               GdkTimeCoord ***events,
                               gint           *n_events)
{
  return FALSE;
}

static void
gdk_gemx_device_get_state (GdkDevice       *device,
                             GdkWindow       *window,
                             gdouble         *axes,
                             GdkModifierType *mask)
{
  gdouble x, y;

  gdk_window_get_device_position_double (window, device, &x, &y, mask);
  if (axes)
    {
      axes[0] = x;
      axes[1] = y;
    }
}

static void
gdk_gemx_device_set_window_cursor (GdkDevice *device,
                                     GdkWindow *window,
                                     GdkCursor *cursor)
{
  _gdk_gemx_set_shape (gdk_device_get_display (device), _gdk_gemx_cursor_shape (cursor));
}

static void
gdk_gemx_device_warp (GdkDevice *device,
                        GdkScreen *screen,
                        gdouble    x,
                        gdouble    y)
{
}

/* the program's toplevel whose work area has the screen point, if any */
static GdkWindow *
toplevel_at (GdkDisplay *display,
             gint        x,
             gint        y)
{
  GdkWindow *window = _gdk_gemx_window_for_handle (display, wind_find ((short) x, (short) y));

  if (window && x >= window->x && y >= window->y &&
      x < window->x + window->width && y < window->y + window->height)
    return window;
  return NULL;
}

static void
gdk_gemx_device_query_state (GdkDevice        *device,
                               GdkWindow        *window,
                               GdkWindow       **root_window,
                               GdkWindow       **child_window,
                               gdouble          *root_x,
                               gdouble          *root_y,
                               gdouble          *win_x,
                               gdouble          *win_y,
                               GdkModifierType  *mask)
{
  GdkDisplay *display = gdk_device_get_display (device);
  GdkScreen *screen = gdk_display_get_default_screen (display);
  GdkWindow *toplevel;
  short mx, my, mb, ks;

  graf_mkstate (&mx, &my, &mb, &ks);
  toplevel = window ? window->impl_window : gdk_screen_get_root_window (screen);

  if (root_window)
    *root_window = gdk_screen_get_root_window (screen);
  if (root_x)
    *root_x = mx;
  if (root_y)
    *root_y = my;
  if (win_x)
    *win_x = mx - toplevel->x;
  if (win_y)
    *win_y = my - toplevel->y;
  if (mask)
    *mask = _gdk_gemx_state (mb, ks);
  if (child_window)
    {
      if (gdk_window_get_window_type (toplevel) == GDK_WINDOW_ROOT)
        *child_window = toplevel_at (display, mx, my);
      else
        *child_window = toplevel;       /* no native children */
    }
}

static GdkGrabStatus
gdk_gemx_device_grab (GdkDevice    *device,
                        GdkWindow    *window,
                        gboolean      owner_events,
                        GdkEventMask  event_mask,
                        GdkWindow    *confine_to,
                        GdkCursor    *cursor,
                        guint32       time_)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (gdk_device_get_display (device));

  if (gdk_device_get_source (device) == GDK_SOURCE_KEYBOARD)
    gd->keyboard_grab = window;
  else
    {
      gd->pointer_grab = window;
      gd->grab_owner_events = owner_events;
      if (cursor)
        _gdk_gemx_set_shape (GDK_DISPLAY (gd), _gdk_gemx_cursor_shape (cursor));
    }
  return GDK_GRAB_SUCCESS;
}

#define TIME_IS_LATER(time1, time2)                                \
  ( (( time1 > time2 ) && ( time1 - time2 < ((guint32)-1)/2 )) ||  \
    (( time1 < time2 ) && ( time2 - time1 > ((guint32)-1)/2 ))     \
  )

static void
gdk_gemx_device_ungrab (GdkDevice *device,
                          guint32    time_)
{
  GdkDisplay *display = gdk_device_get_display (device);
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkDeviceGrabInfo *grab;

  if (gdk_device_get_source (device) == GDK_SOURCE_KEYBOARD)
    gd->keyboard_grab = NULL;
  else
    gd->pointer_grab = NULL;

  grab = _gdk_display_get_last_device_grab (display, device);
  if (grab && (time_ == GDK_CURRENT_TIME || grab->time == GDK_CURRENT_TIME || !TIME_IS_LATER (grab->time, time_)))
    grab->serial_end = gd->serial;
}

static GdkWindow *
gdk_gemx_device_window_at_position (GdkDevice       *device,
                                      gdouble         *win_x,
                                      gdouble         *win_y,
                                      GdkModifierType *mask,
                                      gboolean         get_toplevel)
{
  GdkDisplay *display = gdk_device_get_display (device);
  GdkWindow *window;
  short mx, my, mb, ks;

  graf_mkstate (&mx, &my, &mb, &ks);
  window = toplevel_at (display, mx, my);
  if (win_x)
    *win_x = window ? mx - window->x : mx;
  if (win_y)
    *win_y = window ? my - window->y : my;
  if (mask)
    *mask = _gdk_gemx_state (mb, ks);
  return window;
}

static void
gdk_gemx_device_select_window_events (GdkDevice    *device,
                                        GdkWindow    *window,
                                        GdkEventMask  event_mask)
{
}

static void
gdk_gemx_device_class_init (GdkGemxDeviceClass *klass)
{
  GdkDeviceClass *device_class = GDK_DEVICE_CLASS (klass);

  device_class->get_history = gdk_gemx_device_get_history;
  device_class->get_state = gdk_gemx_device_get_state;
  device_class->set_window_cursor = gdk_gemx_device_set_window_cursor;
  device_class->warp = gdk_gemx_device_warp;
  device_class->query_state = gdk_gemx_device_query_state;
  device_class->grab = gdk_gemx_device_grab;
  device_class->ungrab = gdk_gemx_device_ungrab;
  device_class->window_at_position = gdk_gemx_device_window_at_position;
  device_class->select_window_events = gdk_gemx_device_select_window_events;
}

static void
gdk_gemx_device_init (GdkGemxDevice *device_core)
{
  GdkDevice *device = GDK_DEVICE (device_core);

  _gdk_device_add_axis (device, GDK_NONE, GDK_AXIS_X, 0, 0, 1);
  _gdk_device_add_axis (device, GDK_NONE, GDK_AXIS_Y, 0, 0, 1);
}

/* ---- grabs ending with their window ---- */

void
_gdk_gemx_window_grab_check_unmap (GdkWindow *window,
                                     gulong     serial)
{
  GdkDisplay *display = gdk_window_get_display (window);
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkDevice *devices[2];
  gint i;

  devices[0] = _gdk_gemx_core_pointer (display);
  devices[1] = _gdk_gemx_core_keyboard (display);
  for (i = 0; i < 2; i++)
    if (devices[i])
      _gdk_display_end_device_grab (display, devices[i], serial, window, TRUE);
  if (gd->pointer_grab == window)
    gd->pointer_grab = NULL;
  if (gd->keyboard_grab == window)
    gd->keyboard_grab = NULL;
}

void
_gdk_gemx_window_grab_check_destroy (GdkWindow *window)
{
  GdkDisplay *display = gdk_window_get_display (window);
  GdkDevice *devices[2];
  gint i;

  devices[0] = _gdk_gemx_core_pointer (display);
  devices[1] = _gdk_gemx_core_keyboard (display);
  for (i = 0; i < 2; i++)
    {
      GdkDeviceGrabInfo *grab = devices[i] ? _gdk_display_get_last_device_grab (display, devices[i]) : NULL;

      if (grab && grab->native_window == window)
        {
          grab->serial_end = grab->serial_start;
          grab->implicit_ungrab = TRUE;
        }
    }
}

/* ---- the device manager: the two devices and their seat ---- */

G_DEFINE_TYPE (GdkGemxDeviceManager, gdk_gemx_device_manager, GDK_TYPE_DEVICE_MANAGER)

static GdkDevice *
create_device (GdkDeviceManager *device_manager,
               GdkDisplay       *display,
               const gchar      *name,
               GdkInputSource    source,
               gboolean          has_cursor)
{
  return g_object_new (GDK_TYPE_GEMX_DEVICE,
                       "name", name,
                       "type", GDK_DEVICE_TYPE_MASTER,
                       "input-source", source,
                       "input-mode", GDK_MODE_SCREEN,
                       "has-cursor", has_cursor,
                       "display", display,
                       "device-manager", device_manager,
                       NULL);
}

static void
gdk_gemx_device_manager_init (GdkGemxDeviceManager *device_manager)
{
}

static void
gdk_gemx_device_manager_finalize (GObject *object)
{
  GdkGemxDeviceManager *dm = GDK_GEMX_DEVICE_MANAGER (object);

  g_clear_object (&dm->core_pointer);
  g_clear_object (&dm->core_keyboard);

  G_OBJECT_CLASS (gdk_gemx_device_manager_parent_class)->finalize (object);
}

static void
gdk_gemx_device_manager_constructed (GObject *object)
{
  GdkGemxDeviceManager *dm = GDK_GEMX_DEVICE_MANAGER (object);
  GdkDisplay *display = gdk_device_manager_get_display (GDK_DEVICE_MANAGER (object));
  GdkSeat *seat;

  dm->core_pointer = create_device (GDK_DEVICE_MANAGER (dm), display, "Core Pointer", GDK_SOURCE_MOUSE, TRUE);
  dm->core_keyboard = create_device (GDK_DEVICE_MANAGER (dm), display, "Core Keyboard", GDK_SOURCE_KEYBOARD, FALSE);
  _gdk_device_set_associated_device (dm->core_pointer, dm->core_keyboard);
  _gdk_device_set_associated_device (dm->core_keyboard, dm->core_pointer);

  seat = gdk_seat_default_new_for_master_pair (dm->core_pointer, dm->core_keyboard);
  gdk_display_add_seat (display, seat);
  g_object_unref (seat);
}

static GList *
gdk_gemx_device_manager_list_devices (GdkDeviceManager *device_manager,
                                        GdkDeviceType     type)
{
  GdkGemxDeviceManager *dm = (GdkGemxDeviceManager *) device_manager;
  GList *devices = NULL;

  if (type == GDK_DEVICE_TYPE_MASTER)
    {
      devices = g_list_prepend (devices, dm->core_keyboard);
      devices = g_list_prepend (devices, dm->core_pointer);
    }
  return devices;
}

static GdkDevice *
gdk_gemx_device_manager_get_client_pointer (GdkDeviceManager *device_manager)
{
  return ((GdkGemxDeviceManager *) device_manager)->core_pointer;
}

static void
gdk_gemx_device_manager_class_init (GdkGemxDeviceManagerClass *klass)
{
  GdkDeviceManagerClass *device_manager_class = GDK_DEVICE_MANAGER_CLASS (klass);
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->finalize = gdk_gemx_device_manager_finalize;
  object_class->constructed = gdk_gemx_device_manager_constructed;
  device_manager_class->list_devices = gdk_gemx_device_manager_list_devices;
  device_manager_class->get_client_pointer = gdk_gemx_device_manager_get_client_pointer;
}

GdkDeviceManager *
_gdk_gemx_device_manager_new (GdkDisplay *display)
{
  return g_object_new (GDK_TYPE_GEMX_DEVICE_MANAGER, "display", display, NULL);
}

GdkDevice *
_gdk_gemx_core_pointer (GdkDisplay *display)
{
  return display->device_manager ? GDK_GEMX_DEVICE_MANAGER (display->device_manager)->core_pointer : NULL;
}

GdkDevice *
_gdk_gemx_core_keyboard (GdkDisplay *display)
{
  return display->device_manager ? GDK_GEMX_DEVICE_MANAGER (display->device_manager)->core_keyboard : NULL;
}
