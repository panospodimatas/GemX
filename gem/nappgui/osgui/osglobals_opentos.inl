/*
 * NAppGUI's osgui on OpenTOS (G13): the system's colours and metrics.
 * OpenTOS port, MIT (as NAppGUI's).
 *
 * File: osglobals_opentos.inl
 *
 */

#include "osgui_opentos.ixx"

__EXTERN_C

void _osglobals_init(void);

void _osglobals_finish(void);

/* a window's and a panel's background: the AES's (GEM's theme, white) */
color_t _osglobals_back_color(void);

color_t _osglobals_view_color(void);

color_t _osglobals_text_color(void);

color_t _osglobals_border_color(void);

/* a list's chosen row, and its text */
color_t _osglobals_sel_color(void);

color_t _osglobals_seltext_color(void);

/* the idle listeners waiting: called, each once */
void _osglobals_run_idle(void);

/* graf_mouse's form of a cursor (ARROW none) */
short _osglobals_cursor_form(const Cursor *cursor);

__END_C
