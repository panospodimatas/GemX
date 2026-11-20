/*
 * NAppGUI's osgui on GEM (G13): windows, as the controls and the loop
 * see them.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oswindow_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

/* its work area on the screen */
void _oswindow_work(const OSWindow *window, GRECT *work);

/* its AES window's handle (-1: not made yet) */
short _oswindow_handle(const OSWindow *window);

bool_t _oswindow_is_open(const OSWindow *window);

/* the part of the work area in rect drawn again, every visible rectangle */
void _oswindow_redraw_rect(OSWindow *window, const GRECT *rect);

/* Bare-metal edition: every open window drawn again, whole (the language chosen again:
 * the views' own words too) */
void _oswindow_redraw_all(void);

/* the window of an AES handle (NULL: none of osgui's) */
OSWindow *_oswindow_from_handle(const short handle);

/* the topmost of osgui's open windows (NULL: none) */
OSWindow *_oswindow_top(void);

/* an AES message for the window: msg[0] what, msg[4..7] a rectangle */
void _oswindow_message(OSWindow *window, const short *msg);

/* the left button pressed at ev->mx, ev->my over the window */
void _oswindow_press(OSWindow *window, const EVNT *ev);

/* a key for the window, the topmost */
void _oswindow_key(OSWindow *window, const EVNT *ev);

/* the mouse at x, y with no button held (views' enter, move, exit) */
void _oswindow_mouse(OSWindow *window, const int16_t x, const int16_t y);

/* the wheel at x, y */
void _oswindow_wheel(OSWindow *window, const int16_t x, const int16_t y, const int16_t delta);

/* the window shown modally now (NULL: none) */
OSWindow *_oswindow_modal(void);

/* the focus moved to control (a press on it) */
void _oswindow_set_focus_control(OSWindow *window, OSControl *control);

/* the menu bar: the AES's, of the window's menu (osmenu.c) */
void _oswindow_set_menubar(OSWindow *window, OSMenu *menu);

void _oswindow_unset_menubar(OSWindow *window, OSMenu *menu);

OSMenu *_oswindow_menu(const OSWindow *window);

void _oswindow_quit_request(OSWindow *window);

/* a bar that is the window's slider (D84) as it is: the knob's place and the page's share of the
 * range; needed FALSE where the content fits (the slider whole) */
void _oswindow_slider_set(OSWindow *window, const gui_orient_t orient, const uint32_t pos, const uint32_t max, const uint32_t page, const bool_t needed);

const char_t *_oswindow_title(const OSWindow *window);

void _oswindow_store_menu(OSWindow *window, OSMenu *menu);

void _oswindow_unset_focus(OSWindow *window);

/* a press on control: the focus moved to it if it takes it -> FALSE refused */
bool_t _oswindow_mouse_down(OSControl *control);

void _oswindow_release_transient_focus(OSControl *control);

__END_C
