/* gdkeventsource-gemx.c -- GemX's event source: the AES's messages,
 * keys and mouse as GdkEvents.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7d).  A GSource on the default main context, as Broadway's
 * gdkeventsource.c, asks the AES what happened without waiting: an
 * evnt_multi with a timer of 0 (messages, keys, and the buttons -- bclicks
 * 0x101, mask 3, the last button state, so that each change of the
 * buttons is reported, a click let go before it was asked for among
 * them), again until nothing is left, then graf_mkstate for where the
 * mouse is now.  The source asks at most every 10 ms: its prepare gives
 * the main loop no longer a timeout than what is left of that, its check
 * asks when the time is up, and GDK asks too (queue_events) when it wants
 * an event.  The AES is not thread-safe, so all of this runs on the main
 * thread, in the main loop.
 *
 * What it hears becomes GDK's events, queued on the display:
 *   WM_REDRAW: the rectangle copied from the window's surface (an expose,
 *     if nothing was painted yet);
 *   WM_TOPPED: the window topped (wind_set WF_TOP) and given the keyboard;
 *     WM_ONTOP and WM_UNTOPPED: the keyboard follows the top window, kept
 *     by the program while one of its popups is on top;
 *   WM_CLOSED: GDK_DELETE; AP_TERM: GDK_DELETE to each window;
 *   MN_SELECTED: handed to GTK's side of GEM (gem/gtk, N7f), which made
 *     the bar, through the hook it registered (gdkgemx.h);
 *   WM_ARROWED, WM_HSLID, WM_VSLID: handed to GTK's side of GEM, which
 *     asked for the window's sliders (N7h);
 *   WM_MOVED, WM_SIZED: the frame set where it was put, a new surface if
 *     the size changed, a GDK_CONFIGURE; WM_FULLED: maximize or put back;
 *   a key: GDK_KEY_PRESS and GDK_KEY_RELEASE to the window that has the
 *     keyboard (gdkkeys-gemx.c makes the keyval), and a change of the
 *     shift keys their own presses and releases;
 *   the buttons: GDK_BUTTON_PRESS/RELEASE at the mouse, GEM's left button
 *     GDK's 1, the right GDK's 3, to the program's window whose work area
 *     has the mouse -- while the program is the one in front (the top
 *     window its own); a press in a frame is the AES's -- then, while a
 *     button is held, to the window it went down in;
 *   the mouse moving: GDK_MOTION_NOTIFY to the same window, and
 *     GDK_ENTER_NOTIFY/GDK_LEAVE_NOTIFY as it goes from one of the
 *     program's windows to another, or out of them (the arrow shape put
 *     back then).
 * While a grab lasts the pointer's events go to the grab's window,
 * relative to it, wherever the mouse is (to the window under it, if the
 * grab passes the program's own events on).  The wheel: GEM's WM_WHEEL
 * (the windows ask for it, WF_WHEEL), a GDK_SCROLL a notch -- up, down,
 * left or right -- to the window under the mouse (or the grab's), which
 * GDK gives to the child window there.
 */
#include "config.h"

#include "gdkprivate-gemx.h"
#include "gdkgemx.h"
#include "gdkkeysyms.h"

#include <stdlib.h>
#include <string.h>

#include <aes.h>

#define POLL_US     10000               /* the AES asked at most every 10 ms */

typedef struct
{
  GSource source;
  GdkDisplay *display;
} GdkGemxEventSource;

static void
put_device (GdkEvent  *event,
            GdkDevice *device)
{
  gdk_event_set_device (event, device);
  gdk_event_set_source_device (event, device);
  gdk_event_set_seat (event, gdk_device_get_seat (device));
}

/* ---- the keyboard ---- */

static GdkWindow *
key_window (GdkDisplay *display)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GList *l;

  if (gd->keyboard_grab)
    return gd->keyboard_grab;
  if (gd->focus)
    return gd->focus;
  for (l = gd->toplevels; l; l = l->next)  /* the program has the keys but no window said so */
    {
      GdkWindow *window = l->data;

      if (GDK_WINDOW_IMPL_GEMX (window->impl)->open && !_gdk_gemx_window_is_temp (window))
        return window;
    }
  return NULL;
}

static void
focus_event (GdkDisplay *display,
             GdkWindow  *window,
             gboolean    in)
{
  GdkEvent *event = gdk_event_new (GDK_FOCUS_CHANGE);

  event->focus_change.window = g_object_ref (window);
  event->focus_change.send_event = FALSE;
  event->focus_change.in = in;
  put_device (event, _gdk_gemx_core_keyboard (display));
  _gdk_gemx_display_queue_event (display, event);
}

/* the keyboard to window (NULL: none of the program's) */
void
_gdk_gemx_set_focus (GdkDisplay *display,
                       GdkWindow  *window)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *old = gd->focus;

  if (old == window)
    return;
  gd->focus = window;
  if (old && !GDK_WINDOW_DESTROYED (old))
    focus_event (display, old, FALSE);
  if (window && !GDK_WINDOW_DESTROYED (window))
    focus_event (display, window, TRUE);
}

static void
key_event (GdkDisplay   *display,
           GdkWindow    *window,
           GdkEventType  type,
           guint         keyval,
           guint16       keycode,
           GdkModifierType state,
           const gchar  *text,
           gboolean      is_modifier)
{
  GdkEvent *event = gdk_event_new (type);

  event->key.window = g_object_ref (window);
  event->key.time = _gdk_gemx_time ();
  event->key.state = state;
  event->key.keyval = keyval;
  event->key.hardware_keycode = keycode;
  event->key.is_modifier = is_modifier;
  event->key.string = g_strdup (text ? text : "");
  event->key.length = (gint) strlen (event->key.string);
  gdk_event_set_scancode (event, keycode);
  put_device (event, _gdk_gemx_core_keyboard (display));
  _gdk_gemx_display_queue_event (display, event);
}

/* GEM says the shift keys' state, not their presses: each change a
 * press or a release of the key, as a keyboard of a window system's */
static void
shift_keys (GdkDisplay *display,
            gint        ks)
{
  static const struct { gint bit; guint16 scan; guint keyval; } mods[] = {
    { 0x01, 0x36, GDK_KEY_Shift_R }, { 0x02, 0x2A, GDK_KEY_Shift_L },
    { 0x04, 0x1D, GDK_KEY_Control_L }, { 0x08, 0x38, GDK_KEY_Alt_L },
  };
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *window = key_window (display);
  gint was = gd->ks;
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (mods); i++)
    if ((ks ^ gd->ks) & mods[i].bit)
      {
        GdkModifierType state = _gdk_gemx_state (gd->mb, gd->ks);

        gd->ks ^= mods[i].bit;
        if (window)
          key_event (display, window, (ks & mods[i].bit) ? GDK_KEY_PRESS : GDK_KEY_RELEASE,
                     mods[i].keyval, mods[i].scan, state, NULL, TRUE);
      }
  gd->ks = ks;
  if ((ks ^ was) & 0x10 && gd->keymap)
    g_signal_emit_by_name (gd->keymap, "state-changed");     /* Caps Lock */
}

static void
key (GdkDisplay *display,
     gint        k,
     gint        ks)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *window = key_window (display);
  GdkModifierType state;
  guint16 keycode;
  gchar text[8];
  guint keyval;

  if (!window)
    return;
  keyval = _gdk_gemx_keyval_for_key (display, k, ks, &keycode, text, sizeof (text));
  if (!keyval)
    return;
  state = _gdk_gemx_state (gd->mb, ks);
  key_event (display, window, GDK_KEY_PRESS, keyval, keycode, state, text, FALSE);
  key_event (display, window, GDK_KEY_RELEASE, keyval, keycode, state, text, FALSE);
}

/* ---- the mouse ---- */

/* the program's toplevel whose work area has the mouse, if any */
static GdkWindow *
window_at (GdkDisplay *display,
           gint        x,
           gint        y)
{
  GdkWindow *window = _gdk_gemx_window_for_handle (display, wind_find ((short) x, (short) y));

  if (window && GDK_WINDOW_IMPL_GEMX (window->impl)->open &&
      x >= window->x && y >= window->y && x < window->x + window->width && y < window->y + window->height)
    return window;
  return NULL;
}

/* where the pointer's events go: a grab's window, the window a button went
 * down in, or the one under the mouse */
static GdkWindow *
pointer_target (GdkDisplay *display,
                GdkWindow  *at)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);

  if (gd->pointer_grab)
    return gd->grab_owner_events && at ? at : gd->pointer_grab;
  if (gd->press_window)
    return gd->press_window;
  return at;
}

/* a press GEM left to the program: the program is the one in front */
static gboolean
in_front (void)
{
  short top = 0, owner = -1, below = 0, none = 0;

  wind_get (0, WF_TOP, &top, &owner, &below, &none);
  return top > 0 && owner == gl_apid;
}

static void
crossing (GdkDisplay   *display,
          GdkEventType  type,
          GdkWindow    *window,
          gint          x,
          gint          y)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkEvent *event = gdk_event_new (type);

  event->crossing.window = g_object_ref (window);
  event->crossing.time = _gdk_gemx_time ();
  event->crossing.x = x - window->x;
  event->crossing.y = y - window->y;
  event->crossing.x_root = x;
  event->crossing.y_root = y;
  event->crossing.state = _gdk_gemx_state (gd->mb, gd->ks);
  event->crossing.mode = GDK_CROSSING_NORMAL;
  event->crossing.detail = GDK_NOTIFY_ANCESTOR;
  put_device (event, _gdk_gemx_core_pointer (display));
  _gdk_gemx_display_queue_event (display, event);
}

static void
motion (GdkDisplay *display,
        GdkWindow  *window,
        gint        x,
        gint        y)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkEvent *event = gdk_event_new (GDK_MOTION_NOTIFY);

  event->motion.window = g_object_ref (window);
  event->motion.time = _gdk_gemx_time ();
  event->motion.x = x - window->x;
  event->motion.y = y - window->y;
  event->motion.x_root = x;
  event->motion.y_root = y;
  event->motion.state = _gdk_gemx_state (gd->mb, gd->ks);
  put_device (event, _gdk_gemx_core_pointer (display));
  _gdk_gemx_display_queue_event (display, event);
}

static void
button (GdkDisplay   *display,
        GdkWindow    *window,
        GdkEventType  type,
        guint         number,
        gint          x,
        gint          y)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkEvent *event = gdk_event_new (type);

  event->button.window = g_object_ref (window);
  event->button.time = _gdk_gemx_time ();
  event->button.x = x - window->x;
  event->button.y = y - window->y;
  event->button.x_root = x;
  event->button.y_root = y;
  event->button.button = number;
  event->button.state = _gdk_gemx_state (gd->mb, gd->ks);   /* before the change, as X's */
  put_device (event, _gdk_gemx_core_pointer (display));
  _gdk_gemx_display_queue_event (display, event);
}

/* the wheel turned at (x, y): lines (three a notch) down or right positive, as WM_WHEEL says them */
static void
scroll (GdkDisplay *display,
        gint        x,
        gint        y,
        gint        lines,
        gint        kstate)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *window = pointer_target (display, window_at (display, x, y));
  gboolean across = (kstate & 0x100) != 0;
  gint notches = MAX (1, ABS (lines) / 3);

  if (!window || !lines)
    return;
  while (notches--)
    {
      GdkEvent *event = gdk_event_new (GDK_SCROLL);

      event->scroll.window = g_object_ref (window);
      event->scroll.time = _gdk_gemx_time ();
      event->scroll.x = x - window->x;
      event->scroll.y = y - window->y;
      event->scroll.x_root = x;
      event->scroll.y_root = y;
      event->scroll.state = _gdk_gemx_state (gd->mb, (gint) (kstate & 0xFF));
      event->scroll.direction = across ? (lines < 0 ? GDK_SCROLL_LEFT : GDK_SCROLL_RIGHT)
                                       : (lines < 0 ? GDK_SCROLL_UP : GDK_SCROLL_DOWN);
      put_device (event, _gdk_gemx_core_pointer (display));
      _gdk_gemx_display_queue_event (display, event);
    }
}

/* the mouse at (x, y) with these buttons: crossings, motion, presses */
static void
pointer (GdkDisplay *display,
         gint        x,
         gint        y,
         gint        buttons)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *at = window_at (display, x, y), *target;
  gint b;

  if (!gd->press_window && (!gd->pointer_grab || gd->grab_owner_events) && at != gd->under)
    {
      if (gd->under)
        crossing (display, GDK_LEAVE_NOTIFY, gd->under, x, y);
      if (at)
        crossing (display, GDK_ENTER_NOTIFY, at, x, y);
      else
        _gdk_gemx_set_shape (display, ARROW);
      gd->under = at;
    }

  if (x != gd->mx || y != gd->my)
    {
      target = pointer_target (display, at);
      gd->mx = x;
      gd->my = y;
      if (target)
        motion (display, target, x, y);
    }

  for (b = 0; b < 2; b++)
    {
      gint bit = 1 << b;
      guint number = b ? 3 : 1;

      if (!((buttons ^ gd->mb) & bit))
        continue;
      if (buttons & bit)
        {
          target = pointer_target (display, at);
          if (!gd->pointer_grab && !gd->press_window && !(at && in_front ()))
            target = NULL;              /* a frame's, the desktop's, or a window behind another's */
          if (target)
            {
              if (!gd->pointer_grab && !gd->press_window)
                gd->press_window = target;
              button (display, target, GDK_BUTTON_PRESS, number, x, y);
              gd->delivered |= bit;
            }
          gd->mb |= bit;
        }
      else
        {
          target = gd->pointer_grab ? pointer_target (display, at) : gd->press_window;
          if (target && (gd->delivered & bit || gd->pointer_grab))
            button (display, target, GDK_BUTTON_RELEASE, number, x, y);
          gd->delivered &= ~bit;
          gd->mb &= ~bit;
        }
    }
  if (!gd->mb)
    gd->press_window = NULL;
}

/* ---- the AES's messages ---- */

static GdkGemxMenuHook menu_hook;     /* GTK's side of GEM: the menu bar's (N7f) */

void
_gdk_gemx_set_menu_hook (GdkGemxMenuHook hook)
{
  menu_hook = hook;
}

static GdkGemxSliderHook slider_hook; /* GTK's side of GEM: the window's sliders (N7h) */

void
_gdk_gemx_set_slider_hook (GdkGemxSliderHook hook)
{
  slider_hook = hook;
}

static GdkGemxThemeHook theme_hook;   /* GTK's side of GEM: GTK's theme the AES theme's pair (D18) */

void
_gdk_gemx_set_theme_hook (GdkGemxThemeHook hook)
{
  theme_hook = hook;
}

static GdkGemxLangHook lang_hook;     /* GTK's side of GEM: the language chosen again (D19, N8d) */
static GdkGemxInputHook input_hook;   /* the double-click speed, the cursor's blink (N7j) */

void
_gdk_gemx_set_input_hook (GdkGemxInputHook hook)
{
  input_hook = hook;
}

void
_gdk_gemx_set_lang_hook (GdkGemxLangHook hook)
{
  lang_hook = hook;
}

static void
message (GdkDisplay  *display,
         const short *m)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  GdkWindow *window = _gdk_gemx_window_for_handle (display, m[3]);
  GdkWindowImplGemx *impl;
  GdkEvent *event;
  GList *l;

  if (m[0] == AP_TERM)                  /* the system going down: each window asked to close */
    {
      for (l = gd->toplevels; l; l = l->next)
        {
          GdkWindow *w = l->data;

          if (GDK_WINDOW_IMPL_GEMX (w->impl)->open && !_gdk_gemx_window_is_temp (w))
            {
              event = gdk_event_new (GDK_DELETE);
              event->any.window = g_object_ref (w);
              _gdk_gemx_display_queue_event (display, event);
            }
        }
      return;
    }
  if (m[0] == MN_SELECTED)              /* the bar's item chosen: msg[3] is a title, not a window */
    {
      if (menu_hook)
        menu_hook (m[3], m[4], m[7]);
      return;
    }
  if (m[0] == AP_THEME)                 /* GEM's theme chosen again: libaes has read it; GTK's to follow */
    {
      if (theme_hook)
        theme_hook ();
      return;
    }
  if (m[0] == AP_INPUT)                 /* N7j: the double-click speed or the blink chosen again */
    {
      if (input_hook)
        input_hook ();
      return;
    }
  if (m[0] == AP_LANG)                  /* the language chosen again: libaes has set LANG; GTK's side to follow */
    {
      if (lang_hook)
        lang_hook ();
      return;
    }
  if (!window)
    return;
  impl = GDK_WINDOW_IMPL_GEMX (window->impl);

  switch (m[0])
    {
    case WM_REDRAW:
      {
        cairo_rectangle_int_t r = { m[4] - window->x, m[5] - window->y, m[6], m[7] };

        if (impl->surface)
          {
            cairo_region_t *region = cairo_region_create_rectangle (&r);

            _gdk_gemx_window_blit (window, region);
            cairo_region_destroy (region);
          }
        else
          gdk_window_invalidate_rect (window, &r, TRUE);
      }
      break;
    case WM_TOPPED:
      wind_set (impl->handle, WF_TOP, 0, 0, 0, 0);
      /* fall through */
    case WM_ONTOP:
      if (!_gdk_gemx_window_is_temp (window) && window->accept_focus)
        _gdk_gemx_set_focus (display, window);
      break;
    case WM_UNTOPPED:
      if (gd->focus == window && !in_front ())
        _gdk_gemx_set_focus (display, NULL);   /* another program's window in front */
      break;
    case WM_BOTTOMED:
      wind_set (impl->handle, WF_BOTTOM, 0, 0, 0, 0);
      break;
    case WM_CLOSED:
      event = gdk_event_new (GDK_DELETE);
      event->any.window = g_object_ref (window);
      _gdk_gemx_display_queue_event (display, event);
      break;
    case WM_MOVED:
    case WM_SIZED:
      _gdk_gemx_window_moved (window, m[4], m[5], m[6], m[7]);
      break;
    case WM_FULLED:
      _gdk_gemx_window_fulled (window);
      break;
    case WM_WHEEL:
      scroll (display, m[4], m[5], m[7], m[6]);
      break;
    case WM_ARROWED:
    case WM_HSLID:
    case WM_VSLID:
      if (slider_hook && impl->sliders)
        slider_hook (window, m[0], m[4]);
      break;
    default:
      break;
    }
}

/* ---- asking the AES ---- */

static void
pump (GdkDisplay *display,
      gboolean    force)
{
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  gint64 now = g_get_monotonic_time ();
  short mx, my, mb, ks;
  gint n;

  if (!force && now - gd->last_pump < POLL_US)
    return;
  gd->last_pump = now;

  for (n = 0; n < 64; n++)
    {
      short m[8], k = 0, clicks = 0, ev;

      memset (m, 0, sizeof (m));
      ev = evnt_multi (MU_MESAG | MU_KEYBD | MU_BUTTON | MU_TIMER, 0x101, 3, (short) (gd->mb & 3),
                       0, 0, 0, 0, 0, 0, 0, 0, 0, 0, m, 0, &mx, &my, &mb, &ks, &k, &clicks);
      if (ev & MU_MESAG)
        message (display, m);
      if (ev & MU_KEYBD)
        {
          shift_keys (display, ks);
          key (display, k, ks);
        }
      if (ev & MU_BUTTON)
        pointer (display, mx, my, mb & 3);
      if (!(ev & (MU_MESAG | MU_KEYBD | MU_BUTTON)))
        break;
    }

  graf_mkstate (&mx, &my, &mb, &ks);
  shift_keys (display, ks);
  pointer (display, mx, my, mb & 3);
}

void
_gdk_gemx_display_queue_events (GdkDisplay *display)
{
  pump (display, FALSE);
}

static gboolean
gdk_event_source_prepare (GSource *source,
                          gint    *timeout)
{
  GdkDisplay *display = ((GdkGemxEventSource *) source)->display;
  GdkGemxDisplay *gd = GDK_GEMX_DISPLAY (display);
  gboolean retval;
  gint64 left;

  gdk_threads_enter ();

  retval = _gdk_event_queue_find_first (display) != NULL;
  left = gd->last_pump + POLL_US - g_get_monotonic_time ();
  *timeout = retval || left <= 0 ? 0 : (gint) ((left + 999) / 1000);

  gdk_threads_leave ();

  return retval;
}

static gboolean
gdk_event_source_check (GSource *source)
{
  GdkDisplay *display = ((GdkGemxEventSource *) source)->display;
  gboolean retval;

  gdk_threads_enter ();

  if (display->event_pause_count == 0)
    pump (display, FALSE);
  retval = _gdk_event_queue_find_first (display) != NULL;

  gdk_threads_leave ();

  return retval;
}

static gboolean
gdk_event_source_dispatch (GSource     *source,
                           GSourceFunc  callback,
                           gpointer     user_data)
{
  GdkDisplay *display = ((GdkGemxEventSource *) source)->display;
  GdkEvent *event;

  gdk_threads_enter ();

  event = gdk_display_get_event (display);
  if (event)
    {
      _gdk_event_emit (event);
      gdk_event_free (event);
    }

  gdk_threads_leave ();

  return TRUE;
}

static void
gdk_event_source_finalize (GSource *source)
{
}

static GSourceFuncs event_funcs = {
  gdk_event_source_prepare,
  gdk_event_source_check,
  gdk_event_source_dispatch,
  gdk_event_source_finalize
};

GSource *
_gdk_gemx_event_source_new (GdkDisplay *display)
{
  GSource *source = g_source_new (&event_funcs, sizeof (GdkGemxEventSource));

  g_source_set_name (source, "GDK GEM event source");
  ((GdkGemxEventSource *) source)->display = display;
  g_source_set_priority (source, GDK_PRIORITY_EVENTS);
  g_source_set_can_recurse (source, TRUE);
  g_source_attach (source, NULL);
  return source;
}
