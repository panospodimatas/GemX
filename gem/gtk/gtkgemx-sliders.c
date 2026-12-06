/* gtkgemx-sliders.c - a window's main scrolled part scrolled by its AES
 * window's sliders (N7h)
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7h).  A GEM window scrolls its work area with the sliders in
 * its frame: an arrow at each end and a knob in a track, at the right and
 * at the bottom.  A GTK window has scrollbars inside it, round each part
 * that scrolls.  As the bare-metal edition's toolkit did (D84), the part of a toplevel
 * that is clearly its main content gives its scrollbars to the frame:
 *
 *   - Which part: of what scrolls in the window -- a GtkScrolledWindow, or
 *     a widget with GtkScrollbars of its own (Scintilla's editor; a toolkit's
 *     view, whose bars are its panel's), each of them counted shown or not,
 *     so that the frame has both sliders while the content fits -- and
 *     would be drawn (shown, not a notebook's hidden page), the largest,
 *     if it is at least a quarter of the window and half as large again
 *     as the next.  Two alike (two lists side by side) keep their own
 *     scrollbars: a GEM window has one pair of sliders.  The choice is
 *     made again when something that scrolls is mapped or unmapped and
 *     when the window's size changes -- the first time before the AES
 *     window is opened, so that its frame has its sliders from the start.
 *     Only a decorated toplevel (a window, a dialog) has a frame for them.
 *   - Its scrollbars go: a GtkScrolledWindow's policy becomes EXTERNAL (it
 *     scrolls, without a scrollbar) in each direction that was not NEVER;
 *     a widget's own scrollbars get the style class gemx-slider, which
 *     makes them take no room and draw nothing (they stay, for the widget
 *     that lays them out).  A part that stops being the main one gets them
 *     back; a policy the program set meanwhile is left as it set it.
 *   - The frame gets its sliders in the directions the part scrolls in
 *     (gdkgemx.h), and each knob follows the part's GtkAdjustment: its
 *     length the page's share of the whole, its place the value's share
 *     of what is left.
 *   - The AES's messages, which GDK's hook hands over, scroll the part
 *     from an idle callback: WM_VSLID and WM_HSLID put the value where the
 *     knob was let go; WM_ARROWED moves it a line (the adjustment's step
 *     increment) or a page (its page increment).
 *
 * With GTK_GEMX_MENU_TRACE set (the traces of GTK's side of GEM), for
 * the gates, once the window is on the screen:
 *   GTKGEM: sliders TYPE DIRS in X,Y,W,H    (DIRS h, v or hv; the frame's box)
 *   GTKGEM: sliders none
 *   GTKGEM: scrolled h|v VALUE of UPPER
 */
#include "config.h"
#include <gtk/gtk.h>

#include "gdkgemx.h"
#include "gtkgemx.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <aes.h>

typedef struct
{
  GtkWidget *part;              /* a GtkScrolledWindow, or a widget with scrollbars of its own; NULL: none */
  GtkWidget *bar[2];            /* the widget's own scrollbars, horizontal and vertical */
  GtkAdjustment *adj[2];        /* NULL where it does not scroll */
  GtkPolicyType policy[2];      /* a GtkScrolledWindow's own, given back */
  gint64 area;
} Part;

typedef struct
{
  GtkWidget *window;
  Part now;
  gboolean external[2];         /* EXTERNAL set here */
  gulong handler[2][2];
  guint scan_idle, move_idle;
  GArray *moves;                /* the AES's messages to apply, pairs of gints */
  GdkRectangle traced;          /* the frame last traced */
  gboolean traced_none;
} Sliders;

static GQuark sliders_quark;
static gboolean trace;
static gboolean styled;

/* a trace line, out at once (a program's stdout in a file is not flushed at each line) */
static void G_GNUC_PRINTF (1, 2)
say (const char *fmt, ...)
{
  va_list ap;

  va_start (ap, fmt);
  vprintf (fmt, ap);
  va_end (ap);
  fflush (stdout);
}

/* ---- what scrolls in a window ---- */

static gboolean
drawn (GtkWidget *w)
{
  return gtk_widget_get_visible (w) && gtk_widget_get_child_visible (w);
}

typedef struct
{
  Sliders *s;
  GArray *parts;
} Walk;

static Part *
part_for (GArray *parts, GtkWidget *w)
{
  Part p;
  guint i;

  for (i = 0; i < parts->len; i++)
    if (g_array_index (parts, Part, i).part == w)
      return &g_array_index (parts, Part, i);
  memset (&p, 0, sizeof p);
  p.part = w;
  p.area = (gint64) gtk_widget_get_allocated_width (w) * gtk_widget_get_allocated_height (w);
  g_array_append_val (parts, p);
  return &g_array_index (parts, Part, parts->len - 1);
}

static void
walk (GtkWidget *w, gpointer data)
{
  Walk *k = data;

  if (GTK_IS_SCROLLBAR (w))
    {
      /* a widget's own scrollbar, shown or not: a program hides one while its content fits (a toolkit's view,
       * Notepad's editor), and the frame's two sliders are a GEM window's whatever the content (N8b) */
      GtkWidget *parent = gtk_widget_get_parent (w);

      if (parent && !GTK_IS_SCROLLED_WINDOW (parent) && gtk_widget_get_child_visible (w))
        {
          Part *q = part_for (k->parts, parent);
          gint d = gtk_orientable_get_orientation (GTK_ORIENTABLE (w)) == GTK_ORIENTATION_VERTICAL;

          q->bar[d] = w;
          q->adj[d] = gtk_range_get_adjustment (GTK_RANGE (w));
        }
      return;
    }
  if (!drawn (w))
    return;
  if (GTK_IS_SCROLLED_WINDOW (w))
    {
      GtkScrolledWindow *sw = GTK_SCROLLED_WINDOW (w);
      GtkPolicyType pol[2];
      Part p;
      gint d;

      memset (&p, 0, sizeof p);
      gtk_scrolled_window_get_policy (sw, &pol[0], &pol[1]);
      for (d = 0; d < 2; d++)
        {
          if (k->s->now.part == w && k->s->external[d] && pol[d] == GTK_POLICY_EXTERNAL)
            pol[d] = k->s->now.policy[d];       /* EXTERNAL is the bridge's: the program's own */
          if (pol[d] == GTK_POLICY_NEVER || pol[d] == GTK_POLICY_EXTERNAL)
            continue;
          p.policy[d] = pol[d];
          p.adj[d] = d ? gtk_scrolled_window_get_vadjustment (sw) : gtk_scrolled_window_get_hadjustment (sw);
        }
      if (p.adj[0] || p.adj[1])
        {
          Part *q = part_for (k->parts, w);

          memcpy (q->policy, p.policy, sizeof p.policy);
          memcpy (q->adj, p.adj, sizeof p.adj);
        }
    }
  if (GTK_IS_CONTAINER (w))
    gtk_container_forall (GTK_CONTAINER (w), walk, data);
}

/* the window's main scrolled part, if it has one */
static gboolean
choose (Sliders *s, Part *out)
{
  Walk k = { s, g_array_new (FALSE, TRUE, sizeof (Part)) };
  gint64 window = (gint64) gtk_widget_get_allocated_width (s->window) * gtk_widget_get_allocated_height (s->window);
  gint64 second = 0;
  gint best = -1;
  guint i;

  gtk_container_forall (GTK_CONTAINER (s->window), walk, &k);
  for (i = 0; i < k.parts->len; i++)
    {
      Part *p = &g_array_index (k.parts, Part, i);

      if (!p->adj[0] && !p->adj[1])
        continue;
      if (best < 0 || p->area > g_array_index (k.parts, Part, best).area)
        {
          if (best >= 0)
            second = MAX (second, g_array_index (k.parts, Part, best).area);
          best = (gint) i;
        }
      else
        second = MAX (second, p->area);
    }
  if (best >= 0)
    *out = g_array_index (k.parts, Part, best);
  g_array_free (k.parts, TRUE);
  return best >= 0 && window > 0 && out->area * 4 >= window && out->area * 2 >= second * 3;
}

/* ---- the knobs ---- */

static void
knobs (Sliders *s)
{
  GdkWindow *gw = gtk_widget_get_window (s->window);
  gint d;

  if (!gw || !s->now.part)
    return;
  for (d = 0; d < 2; d++)
    {
      GtkAdjustment *a = s->now.adj[d];
      gdouble lower, total, page, room;
      gint pos = 0, size = 1000;

      if (!a)
        continue;
      lower = gtk_adjustment_get_lower (a);
      total = gtk_adjustment_get_upper (a) - lower;
      page = gtk_adjustment_get_page_size (a);
      room = total - page;
      if (page > 0 && room > 0.5)
        {
          size = (gint) (page * 1000 / total);
          pos = (gint) ((gtk_adjustment_get_value (a) - lower) * 1000 / room + 0.5);
        }
      _gdk_gemx_window_set_slider (gw, d, pos, MAX (size, 1));
    }
}

static void
adj_changed (GtkAdjustment *a, gpointer data)
{
  knobs (data);
}

/* ---- taking a part's scrollbars, giving them back ---- */

static void
give_back (Sliders *s)
{
  Part *p = &s->now;
  gint d;

  if (!p->part)
    return;
  if (GTK_IS_SCROLLED_WINDOW (p->part) && !gtk_widget_in_destruction (p->part))
    {
      GtkPolicyType pol[2];

      gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (p->part), &pol[0], &pol[1]);
      for (d = 0; d < 2; d++)
        if (s->external[d] && pol[d] == GTK_POLICY_EXTERNAL)
          pol[d] = p->policy[d];
      gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (p->part), pol[0], pol[1]);
    }
  for (d = 0; d < 2; d++)
    {
      if (p->bar[d])
        {
          gtk_style_context_remove_class (gtk_widget_get_style_context (p->bar[d]), "gemx-slider");
          g_object_unref (p->bar[d]);
        }
      if (p->adj[d])
        {
          g_signal_handler_disconnect (p->adj[d], s->handler[d][0]);
          g_signal_handler_disconnect (p->adj[d], s->handler[d][1]);
          g_object_unref (p->adj[d]);
        }
      s->external[d] = FALSE;
    }
  g_object_unref (p->part);
  memset (p, 0, sizeof *p);
}

static void
style_once (void)
{
  GtkCssProvider *css;

  if (styled)
    return;
  styled = TRUE;
  css = gtk_css_provider_new ();
  gtk_css_provider_load_from_data (css,
    "scrollbar.gemx-slider, scrollbar.gemx-slider * {"
    " min-width: 0; min-height: 0; margin: 0; padding: 0; border-width: 0;"
    " opacity: 0; background: none; box-shadow: none; }"
    "scrollbar.gemx-slider {"
    " -GtkScrollbar-has-backward-stepper: false; -GtkScrollbar-has-forward-stepper: false;"
    " -GtkScrollbar-has-secondary-backward-stepper: false; -GtkScrollbar-has-secondary-forward-stepper: false; }",
    -1, NULL);
  gtk_style_context_add_provider_for_screen (gdk_screen_get_default (), GTK_STYLE_PROVIDER (css),
                                             GTK_STYLE_PROVIDER_PRIORITY_USER);
  g_object_unref (css);
}

static void
take (Sliders *s, const Part *p)
{
  gint d;

  s->now = *p;
  g_object_ref (p->part);
  if (GTK_IS_SCROLLED_WINDOW (p->part))
    {
      GtkPolicyType pol[2];

      gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (p->part), &pol[0], &pol[1]);
      for (d = 0; d < 2; d++)
        if (p->adj[d])
          pol[d] = GTK_POLICY_EXTERNAL, s->external[d] = TRUE;
      gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (p->part), pol[0], pol[1]);
    }
  for (d = 0; d < 2; d++)
    {
      if (p->bar[d])
        {
          style_once ();
          g_object_ref (p->bar[d]);
          gtk_style_context_add_class (gtk_widget_get_style_context (p->bar[d]), "gemx-slider");
        }
      if (p->adj[d])
        {
          g_object_ref (p->adj[d]);
          s->handler[d][0] = g_signal_connect (p->adj[d], "changed", G_CALLBACK (adj_changed), s);
          s->handler[d][1] = g_signal_connect (p->adj[d], "value-changed", G_CALLBACK (adj_changed), s);
        }
    }
}

static gboolean
same (const Sliders *s, const Part *p)
{
  gint d;

  if (s->now.part != p->part)
    return FALSE;
  for (d = 0; d < 2; d++)
    if (s->now.bar[d] != p->bar[d] || s->now.adj[d] != p->adj[d])
      return FALSE;
  if (GTK_IS_SCROLLED_WINDOW (p->part))
    {
      GtkPolicyType pol[2];

      gtk_scrolled_window_get_policy (GTK_SCROLLED_WINDOW (p->part), &pol[0], &pol[1]);
      for (d = 0; d < 2; d++)
        if (p->adj[d] && pol[d] != GTK_POLICY_EXTERNAL)
          return FALSE;                 /* the program set its policy again */
    }
  return TRUE;
}

static void
trace_now (Sliders *s)
{
  GdkWindow *gw = gtk_widget_get_window (s->window);
  GdkRectangle r;

  if (!trace || !gw || !gtk_widget_get_mapped (s->window))
    return;
  if (!s->now.part)
    {
      if (!s->traced_none)
        say ("GTKGEM: sliders none\n");
      s->traced_none = TRUE;
      return;
    }
  gdk_window_get_frame_extents (gw, &r);
  if (!s->traced_none && r.x == s->traced.x && r.y == s->traced.y &&
      r.width == s->traced.width && r.height == s->traced.height)
    return;
  s->traced = r;
  s->traced_none = FALSE;
  say ("GTKGEM: sliders %s %s in %d,%d,%d,%d\n", G_OBJECT_TYPE_NAME (s->now.part),
           s->now.adj[0] && s->now.adj[1] ? "hv" : s->now.adj[0] ? "h" : "v",
           r.x, r.y, r.width, r.height);
}

/* the window's main part chosen again */
static void
scan (Sliders *s)
{
  GdkWindow *gw = gtk_widget_get_window (s->window);
  Part p;
  gboolean main;

  if (!gw || gtk_widget_in_destruction (s->window))
    return;
  memset (&p, 0, sizeof p);
  main = gtk_window_get_decorated (GTK_WINDOW (s->window)) && choose (s, &p);
  if (main && same (s, &p))
    {
      trace_now (s);
      return;
    }
  if (s->now.part)
    {
      give_back (s);
      if (!main)
        _gdk_gemx_window_set_sliders (gw, FALSE, FALSE);
    }
  if (main)
    {
      take (s, &p);
      if (!_gdk_gemx_window_set_sliders (gw, p.adj[0] != NULL, p.adj[1] != NULL))
        give_back (s);                  /* no frame for them */
      else
        {
          s->traced_none = TRUE;        /* traced again */
          knobs (s);
        }
    }
  trace_now (s);
}

static gboolean
scan_again (gpointer data)
{
  Sliders *s = data;

  s->scan_idle = 0;
  scan (s);
  return G_SOURCE_REMOVE;
}

static void
scan_later (Sliders *s)
{
  if (!s->scan_idle)
    s->scan_idle = g_idle_add_full (G_PRIORITY_DEFAULT_IDLE, scan_again, s, NULL);
}

/* ---- the AES's messages ---- */

static gboolean
move (gpointer data)
{
  Sliders *s = data;
  guint i;

  s->move_idle = 0;
  for (i = 0; i + 1 < s->moves->len; i += 2)
    {
      gint m = g_array_index (s->moves, gint, i), v = g_array_index (s->moves, gint, i + 1);
      gint d = m == WM_VSLID, dir = 0;
      gboolean page = FALSE;
      GtkAdjustment *a;
      gdouble lower, room, step;

      if (m == WM_ARROWED)
        {
          d = v < WA_LFPAGE;
          page = (v & 2) == 0;          /* WA_UPPAGE 0, WA_DNPAGE 1, WA_UPLINE 2, WA_DNLINE 3; then left, right */
          dir = (v & 1) ? 1 : -1;
        }
      a = s->now.adj[d];
      if (!a)
        continue;
      lower = gtk_adjustment_get_lower (a);
      room = gtk_adjustment_get_upper (a) - lower - gtk_adjustment_get_page_size (a);
      if (m != WM_ARROWED)
        gtk_adjustment_set_value (a, room > 0 ? lower + room * CLAMP (v, 0, 1000) / 1000 : lower);
      else
        {
          step = page ? gtk_adjustment_get_page_increment (a) : gtk_adjustment_get_step_increment (a);
          if (step <= 0)
            step = page ? gtk_adjustment_get_page_size (a) * 0.9 : gtk_adjustment_get_page_size (a) / 10;
          gtk_adjustment_set_value (a, gtk_adjustment_get_value (a) + dir * MAX (step, 1));
        }
      if (trace)
        say ("GTKGEM: scrolled %s %.0f of %.0f\n", d ? "v" : "h",
                 gtk_adjustment_get_value (a), gtk_adjustment_get_upper (a));
    }
  g_array_set_size (s->moves, 0);
  return G_SOURCE_REMOVE;
}

/* GDK's hook: called from the AES's poll -- the work is left to an idle callback */
static void
slider_message (GdkWindow *gw, gint message, gint value)
{
  gpointer w = NULL;
  Sliders *s;

  gdk_window_get_user_data (gw, &w);
  if (!GTK_IS_WINDOW (w) || !(s = g_object_get_qdata (w, sliders_quark)) || !s->now.part)
    return;
  g_array_append_val (s->moves, message);
  g_array_append_val (s->moves, value);
  if (!s->move_idle)
    s->move_idle = g_idle_add (move, s);
}

/* ---- each toplevel's ---- */

static void
sliders_free (gpointer data)
{
  Sliders *s = data;

  if (s->scan_idle)
    g_source_remove (s->scan_idle);
  if (s->move_idle)
    g_source_remove (s->move_idle);
  give_back (s);
  g_array_free (s->moves, TRUE);
  g_free (s);
}

static void
window_allocated (GtkWidget *w, GdkRectangle *a, gpointer data)
{
  scan_later (data);
}

static Sliders *
sliders_of (GtkWidget *window)
{
  Sliders *s = g_object_get_qdata (G_OBJECT (window), sliders_quark);

  if (s)
    return s;
  s = g_new0 (Sliders, 1);
  s->window = window;
  s->moves = g_array_new (FALSE, FALSE, sizeof (gint));
  s->traced_none = TRUE;
  g_object_set_qdata_full (G_OBJECT (window), sliders_quark, s, sliders_free);
  g_signal_connect_after (window, "size-allocate", G_CALLBACK (window_allocated), s);
  return s;
}

/* "map" and "unmap" of anything that scrolls: its window's main part chosen again -- at once if the
 * window is not on the screen yet (GTK maps its children first), so that it opens with its sliders */
static gboolean
map_hook (GSignalInvocationHint *hint, guint n, const GValue *values, gpointer data)
{
  GtkWidget *w = g_value_get_object (&values[0]);
  GtkWidget *top;

  if (!GTK_IS_SCROLLED_WINDOW (w) && !GTK_IS_SCROLLBAR (w))
    return TRUE;
  top = gtk_widget_get_toplevel (w);
  if (!GTK_IS_WINDOW (top) || !gtk_widget_is_toplevel (top) ||
      gtk_window_get_window_type (GTK_WINDOW (top)) != GTK_WINDOW_TOPLEVEL ||
      !gtk_widget_get_realized (top))
    return TRUE;
  if (gtk_widget_get_mapped (top) || hint->signal_id != g_signal_lookup ("map", GTK_TYPE_WIDGET))
    scan_later (sliders_of (top));
  else
    scan (sliders_of (top));
  return TRUE;
}

void
_gtk_gemx_sliders_init (void)
{
  if (!g_strcmp0 (g_getenv ("GTK_GEMX_SLIDERS"), "0"))
    return;                             /* GTK's own scrollbars kept: the person's (or a test's) choice */
  sliders_quark = g_quark_from_static_string ("gtk-gemx-sliders");
  trace = g_getenv ("GTK_GEMX_MENU_TRACE") != NULL;
  _gdk_gemx_set_slider_hook (slider_message);
  g_signal_add_emission_hook (g_signal_lookup ("map", GTK_TYPE_WIDGET), 0, map_hook, NULL, NULL);
  g_signal_add_emission_hook (g_signal_lookup ("unmap", GTK_TYPE_WIDGET), 0, map_hook, NULL, NULL);
}
