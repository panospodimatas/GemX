/* gtkgemx.h -- GTK's side of GEM: the calls its files make of each other.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7f).  gtkgemx.c starts GTK's side of GEM once GTK is
 * initialised (GemX's patch to gtk/gtkmain.c calls _gtk_gemx_init)
 * and keeps the scrap folder in step with the clipboard;
 * gtkgemx-menu.c is the menu bridge, a window's GtkMenuBar shown as the
 * program's GEM menu bar; gtkgemx-sliders.c gives a window's main
 * scrolled part the AES window's sliders (N7h).  Like gdkprivate-gemx.h, this header names no
 * AES type: aes.h's short macros stay in the .c files that include it.
 */
#ifndef __GTK_GEMX_H__
#define __GTK_GEMX_H__

#include <glib.h>

G_BEGIN_DECLS

void _gtk_gemx_init      (void);
void _gtk_gemx_menu_init (void);
void _gtk_gemx_sliders_init (void);
/* gtkgemx-print.c (N12b6): GTK's print operation's dialog and pages, GEM's -- declared where GTK's
 * private types are, gtkprintoperation-unix.c (GemX's patch) */

G_END_DECLS

#endif /* __GTK_GEMX_H__ */
