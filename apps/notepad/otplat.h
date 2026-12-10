/*
 * otplat.h - Scintilla on AESXCL: what NOTEPAD.PRG's C and Scintilla's C++ say to each other
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * A SciView is Scintilla's editor (ScintillaOT.cxx, its platform PlatGemX.cxx) in an AESXCL paint box
 * (AX_PAINTBOX) of its own with two scroll bars (AX_SCROLLBAR) beside it: Scintilla draws with cairo into a
 * picture of the paint box's size, which the paint box's OnPaint puts on its canvas.  The program gives it the
 * keys (its form's KeyPreview: sciview_key, sciview_char) and the time (a TTimer: sciview_tick); the mouse is
 * the paint box's own.  The program speaks to it with Scintilla's messages (Scintilla.h's SCI_*) and hears it
 * through one function, Scintilla's notifications (SCN_*).
 */
#ifndef OTPLAT_H
#define OTPLAT_H

#include <stdint.h>
#include <stddef.h>
#include "aesxcl.h"
#include "Scintilla.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct _sciview_t SciView;
typedef void (*FPtr_scinotify)(void *data, SciView *sci, const SCNotification *scn);
typedef void (*FPtr_scipaint)(void *data, SciView *sci);

/* an editor in parent (a form, a panel, a tab control's pane): its paint box alClient, its scroll bars at the
 * right and the bottom, named name ("Editor"), name "VBar", name "HBar" */
SciView *sciview_create(AxControl *parent, const char *name);

/* the editor's end (before ax_done) */
void sciview_destroy(SciView *sci);

/* its paint box */
AxControl *sciview_control(SciView *sci);

/* a Scintilla message: SCI_*, Scintilla's own meaning; what it changes is drawn at the next tick */
intptr_t sciview_send(SciView *sci, unsigned int msg, uintptr_t wparam, intptr_t lparam);

/* its notifications, func(data, sci, scn) */
void sciview_OnNotify(SciView *sci, void *data, FPtr_scinotify func);

/* func is called as the paint box is about to be drawn (the form drawn again: AESXCL does so for every form on
 * AP_THEME, the theme chosen again), before Scintilla paints: what it changes there (the styles' colours) is in
 * this picture */
void sciview_OnPaint(SciView *sci, void *data, FPtr_scipaint func);

/* the time passed: the caret's blink, the idle styling, what the program's messages changed drawn -- called often
 * (a TTimer's OnTimer) */
void sciview_tick(SciView *sci);

/* the editor has the keyboard (its caret shown and blinking), or not */
void sciview_focus(SciView *sci, int on);

/* a key (GEM's: scan << 8 | ASCII, AESXCL's OnKeyDown) with the shift state (AX_SS*): 1 when it is the editor's
 * (the arrows, Home, End, Page Up and Down, Delete, Backspace, Return, Tab, Escape, Insert; with Shift, Ctrl, Alt)
 * and done; 0 for any other (a character, a menu's shortcut) */
int sciview_key(SciView *sci, uint16_t key, unsigned shift);

/* a character typed (Unicode, AESXCL's OnKeyPress): put in the text; 1 done */
int sciview_char(SciView *sci, uint32_t ch);

/* the platform's own (PlatGemX.cxx's Window): the size of the part the editor draws in, and what is to be drawn
 * again once the editor's work is done (all of it, or a rectangle) */
void otplat_client_size(void *wid, double *width, double *height);
void otplat_invalidate(void *wid);
void otplat_invalidate_rect(void *wid, double left, double top, double right, double bottom);

/* the clipboard, AESXCL's (GEM's scrap, otclip.c): put text there; the text there, malloc'd, its length in
 * *len, or NULL */
void otplat_clip_put(const char *text, size_t len);
char *otplat_clip_get(size_t *len);

/* the AES's double click's time (otclip.c): a press of one click is told that long after it was made (ms) */
unsigned int otplat_dclick_ms(void);

#ifdef __cplusplus
}
#endif

#endif
