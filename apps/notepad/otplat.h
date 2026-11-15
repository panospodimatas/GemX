/*
 * otplat.h - Scintilla on NAppGUI: what NOTEPAD.PRG's C and Scintilla's
 * C++ say to each other
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * A SciView is Scintilla's editor (ScintillaOT.cxx, its platform
 * PlatOpenTOS.cxx) in a NAppGUI View of its own, which it draws and whose
 * mouse, keys, wheel and scroll bars it takes.  The program speaks to it
 * with Scintilla's messages (Scintilla.h's SCI_*) and hears it through
 * one function, Scintilla's notifications (SCN_*).
 */
#ifndef OTPLAT_H
#define OTPLAT_H

#include <stdint.h>
#include <stddef.h>
#include "Scintilla.h"

/* NAppGUI's (<nappgui.h>), named here alone: Scintilla's C++ has a Window,
 * a Font and a Menu of its own */
typedef float real32_t;
typedef struct _view_t View;
typedef struct _window_t Window;

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _sciview_t SciView;
typedef void (*FPtr_scinotify)(void *data, SciView *sci, const SCNotification *scn);

/* an editor in a View of its own (sciview_view), to be put in a layout; it
 * ends with its View (the window's, destroyed with it) */
SciView *sciview_create(void);

View *sciview_view(SciView *sci);

/* a Scintilla message: SCI_*, Scintilla's own meaning */
intptr_t sciview_send(SciView *sci, unsigned int msg, uintptr_t wparam, intptr_t lparam);

/* its notifications, func(data, sci, scn) */
void sciview_OnNotify(SciView *sci, void *data, FPtr_scinotify func);

/* the time passed: the caret's blink, the scroll while dragging past an edge,
 * the idle styling -- called often (osmain_sync's update) */
void sciview_tick(SciView *sci);

/* the keyboard's focus to the editor */
void sciview_focus(SciView *sci, Window *window);

/* the platform's own: the part of the view the editor draws in (its scroll
 * bars off), for Scintilla's Window (PlatOpenTOS.cxx) */
void otplat_client_size(View *view, real32_t *width, real32_t *height);

/* the platform's own: the view to be drawn again once the editor's work is done */
void otplat_invalidate(View *view);

/* the clipboard, GEM's scrap (SCRAP.TXT, otclip.c): put text there; the
 * text there, malloc'd, its length in *len, or NULL */
void otplat_clip_put(const char *text, size_t len);
char *otplat_clip_get(size_t *len);

#ifdef __cplusplus
}
#endif

#endif
