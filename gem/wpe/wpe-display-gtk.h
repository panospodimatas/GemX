/* wpe-display-gtk.h - WPE WebKit's views inside a GTK 3 program's widgets (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Gem-X's platform module (wpe-platform-gemx.c) gives each view a GEM window of its own.  A GTK program
 * that shows pages in its own windows -- NetsurfWPE, NetSurf's GTK 3 front end with WPE as its engine --
 * takes this display instead: made in the program (not a GIO module), the program's primary display, each
 * view drawn into a widget the program chooses, its input from that widget's GDK events.
 *
 *   WPEDisplay *d = wpe_gtk_display();                         the program's display, connected
 *   WebKitWebView *v = g_object_new(WEBKIT_TYPE_WEB_VIEW, "display", d, ...);
 *   wpe_gtk_view_attach(webkit_web_view_get_wpe_view(v), widget);
 *   ... in the widget's draw: wpe_gtk_view_draw(view, cr);
 *
 * Frames come as WebKit renders them on the CPU (Skia into shared memory, as with the GEM windows); each is
 * copied into a cairo image the widget draws, and the widget is asked to redraw.
 */
#ifndef GEMX_WPE_DISPLAY_GTK_H
#define GEMX_WPE_DISPLAY_GTK_H

#include <gtk/gtk.h>
#include <wpe/wpe-platform.h>

G_BEGIN_DECLS

/* the program's display: made, connected and set as WPE's primary one on the first call */
WPEDisplay *wpe_gtk_display(void);

/* view drawn in widget and its input taken from widget's events (motion, buttons, scrolling, keys, focus,
 * size); the widget must be able to take the focus.  Button 3 is not given to the page when the program
 * takes it (wpe_gtk_view_set_context_menu) */
void wpe_gtk_view_attach(WPEView *view, GtkWidget *widget);

/* the view's last frame painted at the origin of cr (the widget's draw); FALSE if there is none yet */
gboolean wpe_gtk_view_draw(WPEView *view, cairo_t *cr);

/* the program's own context menu: button 3 calls menu(view, x, y, data) instead of going to the page */
void wpe_gtk_view_set_context_menu(WPEView *view, void (*menu)(WPEView *view, double x, double y, gpointer data),
                                   gpointer data);

/* the clipboard: WebKit's copies are GTK's CLIPBOARD (so GEM's scrap folder's text too), and WebKit pastes
 * whatever GTK's clipboard has; a program's own Paste calls this first (a key, a view's focus do) -- whether
 * WebKit's copy is still the clipboard, or another program's or widget's has taken its place */
void wpe_gtk_clipboard_sync(void);

G_END_DECLS

#endif
