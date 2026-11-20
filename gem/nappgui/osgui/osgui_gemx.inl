/*
 * NAppGUI's osgui on GEM (G13): what the whole library shares.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: osgui_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

/* the library's VDI workstation (a virtual one of the AES's screen) */
short _osgui_vh(void);

/* Bare-metal edition: the program's ap_id (appl_init's) */
short _osgui_ap_id(void);

/* a text's size in the AES's own font (Noto Sans, 10 points, D53): the
 * widest of its lines, their height together */
void _osgui_text_extents(const char_t *text, int16_t *width, int16_t *height);

/* a line of the AES's text, in pixels */
int16_t _osgui_line_height(void);

/* rect filled with color, clipped (the screen's coordinates) */
void _osgui_fill(const GRECT *rect, const color_t color, const GRECT *clip);

/* Bare-metal edition: rect filled with color but where holes are (screen rectangles
 * that are drawn whole by what is there: a view, a panel) -- no colour
 * shown under them while they are drawn, which a slow view's render would
 * leave on the screen for a while */
void _osgui_fill_around(const GRECT *rect, const color_t color, const GRECT *holes, const uint32_t nholes);

/* rect's outline, a pixel wide, in color */
void _osgui_frame(const GRECT *rect, const color_t color, const GRECT *clip);

/* text drawn in the AES's font at x, y (its top left), clipped */
void _osgui_text(const char_t *text, const int16_t x, const int16_t y, const color_t color, const GRECT *clip);

/* 32-bit pixels (cairo's ARGB32 rows, stride bytes, a multiple of 64)
 * copied to the screen at x, y, clipped */
void _osgui_blit(const uint32_t *pixels, const int32_t stride, const int16_t width, const int16_t height, const int16_t x, const int16_t y, const GRECT *clip);

/* the key of GEM's key word (scan code << 8 | character) */
vkey_t _osgui_vkey(const int16_t key);

/* NAppGUI's modifiers of GEM's shift state */
uint32_t _osgui_modifiers(const int16_t kstate);

/* Bare-metal edition: the character (Unicode) of GEM's key word, 0 none (oskeychar.c) */
uint32_t _osgui_key_char(const int16_t key, const int16_t kstate);

/* one round of events: wait up to ms for one, take it where it goes */
void _osgui_dispatch(const uint32_t ms);

/* called every round of events, modal loops' too: osapp's timer */
typedef void (*FPtr_osgui_idle)(void *data);

void _osgui_set_idle(FPtr_osgui_idle func, void *data);

/* Bare-metal edition: called on AP_LANG, the person's language chosen again (LANG the
 * new one, the AES's): osapp's, which gives NAppGUI the language again */
typedef void (*FPtr_osgui_lang)(void *data);

void _osgui_set_lang(FPtr_osgui_lang func, void *data);

/* the left button followed until let go: the mouse's position each time
 * it moves -- func(data, x, y) -> FALSE to stop -- the mouse held */
typedef bool_t (*FPtr_osgui_drag)(void *data, const int16_t x, const int16_t y);

void _osgui_track(FPtr_osgui_drag func, void *data);

/* a modal loop's end asked (oswindow_stop_modal) */
void _osgui_quit_loop(void);

bool_t _osgui_loop_quit(void);

void _osgui_reset_loop(void);

__END_C
