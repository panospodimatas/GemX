/*
 * NAppGUI's osgui on GEM (G13): scroll bars, as panels and views use them.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osscroll_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

/* drawn where osscrolls placed it in its control, clipped */
void _osscroll_draw(OSScroll *scroll, const GRECT *clip);

/* the point on it (the screen's) */
bool_t _osscroll_hit(const OSScroll *scroll, const int16_t x, const int16_t y);

/* the left button pressed on it: its arrows, track and knob worked, the
 * control's scrolls told (_osscrolls_event) */
void _osscroll_press(OSScroll *scroll, OSScrolls *scrolls, const EVNT *ev);

/* shown (visible, and placed with room) */
bool_t _osscroll_shown(const OSScroll *scroll);

/* its bar is the window's slider (D84): not drawn nor reserved in its control; the window shows
 * it, and tells what is done to it (_oswindow_slider_set, _osscroll_track and _osscrolls_event) */
void _osscroll_window(OSScroll *scroll, OSWindow *window);

/* the knob's position as the window's slider says it */
void _osscroll_track(OSScroll *scroll, const uint32_t pos);

uint32_t _osscroll_max(const OSScroll *scroll);

uint32_t _osscroll_page(const OSScroll *scroll);

__END_C
