/* gdkgemx.h -- GemX's GDK backend: what GTK's side of GEM calls in it.
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * From the NetBSD edition (N7f).  GTK's side of GEM (gem/gtk, compiled into libgtk-3)
 * shows a window's GtkMenuBar as the program's GEM menu bar and keeps
 * GEM's scrap folder in step with GTK's clipboard.  GDK hears what the
 * AES says and owns the selections, so it hands GTK's side two things
 * through hooks GTK's side registers: MN_SELECTED, the bar's title, the
 * item chosen and the item's box as GEM.PRG numbers it, and the moment a
 * window of the program takes the CLIPBOARD selection.  GTK's side gives
 * GDK the clipboard's text to put in the scrap folder.  A window's main
 * scrolled content is scrolled by its AES window's sliders (N7h): GTK's
 * side asks GDK for the frame's arrows and sliders and says where the
 * knobs are, and GDK hands it WM_ARROWED, WM_HSLID and WM_VSLID.  The
 * calls taking a GdkWindow want gdk.h (or GDK's own headers) first.
 *
 * These are libgdk's own exports for libgtk, not GDK's API: no program
 * should call them.  The hooks are called on the main thread, from the
 * event source's poll of the AES, so they must not run GTK there; they
 * only note what happened and leave the work to an idle callback.
 */
#ifndef __GDK_GEMX_H__
#define __GDK_GEMX_H__

#include <glib.h>

#ifndef _GDK_EXTERN
#define _GDK_EXTERN extern
#endif

G_BEGIN_DECLS

/* MN_SELECTED: msg[3] the title, msg[4] the item (in its own tree), msg[7] the box (GEM.PRG's numbering) */
typedef void (*GdkGemxMenuHook) (gint title,
                                   gint item,
                                   gint box);

/* a window of the program took the CLIPBOARD selection */
typedef void (*GdkGemxClipboardHook) (void);

/* AP_THEME: GEM's theme chosen again (the AES has read it already) -- GTK's follows (D18, N7g) */
typedef void (*GdkGemxThemeHook) (void);
/* NetBSD edition (D19, N8d): the language chosen again (AP_LANG) -- libaes has set LANG */
typedef void (*GdkGemxLangHook) (void);
/* NetBSD edition (N7j): the double-click speed or the cursor's blink chosen again (AP_INPUT) */
typedef void (*GdkGemxInputHook) (void);

#ifdef __GDK_TYPES_H__
/* WM_ARROWED (value: WA_*), WM_HSLID, WM_VSLID (value: 0-1000) for a toplevel with sliders (N7h) */
typedef void (*GdkGemxSliderHook) (GdkWindow *window,
                                     gint       message,
                                     gint       value);

_GDK_EXTERN void     _gdk_gemx_set_slider_hook    (GdkGemxSliderHook    hook);
/* the window's frame with GEM's sliders -- an arrow at each end and a knob in the track -- at the
 * bottom (horizontal) and at the right (vertical); FALSE if the window has no frame for them */
_GDK_EXTERN gboolean _gdk_gemx_window_set_sliders (GdkWindow *window,
                                                     gboolean   horizontal,
                                                     gboolean   vertical);
/* a slider's knob: where in the track (0-1000) and how long (1-1000, 1000 the whole track) */
_GDK_EXTERN void     _gdk_gemx_window_set_slider  (GdkWindow *window,
                                                     gboolean   vertical,
                                                     gint       position,
                                                     gint       size);
#endif

_GDK_EXTERN void     _gdk_gemx_set_menu_hook      (GdkGemxMenuHook      hook);
_GDK_EXTERN void     _gdk_gemx_set_theme_hook     (GdkGemxThemeHook     hook);
_GDK_EXTERN void     _gdk_gemx_set_lang_hook      (GdkGemxLangHook      hook);
_GDK_EXTERN void     _gdk_gemx_set_input_hook     (GdkGemxInputHook     hook);
_GDK_EXTERN void     _gdk_gemx_set_clipboard_hook (GdkGemxClipboardHook hook);
_GDK_EXTERN gboolean _gdk_gemx_scrap_put_text     (const gchar *text,
                                                     gssize       length);

G_END_DECLS

#endif /* __GDK_GEMX_H__ */
