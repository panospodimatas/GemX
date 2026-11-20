/*
 * NAppGUI's osgui on GEM (G13): what every control shares.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: oscontrol_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

/* a control made: its kind, behaviour and nobjs objects (0: none), zeroed,
 * the root's sibling and children none, LASTOB on the last */
void _oscontrol_init(OSControl *control, const gui_type_t type, const OSCtrlVt *vt, const uint32_t nobjs);

void _oscontrol_destroy(OSControl *control);

void _oscontrol_attach(OSControl *control, OSPanel *panel);

void _oscontrol_detach(OSControl *control, OSPanel *panel);

void _oscontrol_set_visible(OSControl *control, const bool_t visible);

void _oscontrol_set_enabled(OSControl *control, const bool_t enabled);

void _oscontrol_get_origin(const OSControl *control, real32_t *x, real32_t *y);

void _oscontrol_get_size(const OSControl *control, real32_t *width, real32_t *height);

void _oscontrol_set_frame(OSControl *control, const real32_t x, const real32_t y, const real32_t width, const real32_t height);

/* its top left on the screen */
void _oscontrol_screen(const OSControl *control, int16_t *x, int16_t *y);

/* its rectangle on the screen */
void _oscontrol_screen_rect(const OSControl *control, GRECT *rect);

/* its window (NULL: in none) */
OSWindow *_oscontrol_window(const OSControl *control);

/* shown: visible, and its parents, in a window that is open */
bool_t _oscontrol_shown(const OSControl *control);

/* drawn again where it is */
void _oscontrol_redraw(OSControl *control);

/* its tree's root placed where it is on the screen, as large as it */
void _oscontrol_place_tree(OSControl *control);

/* its root's (and every object's) DISABLED as it is */
void _oscontrol_tree_state(OSControl *control, const uint16_t obj, const uint16_t state, const bool_t on);

/* objc_draw of its tree, placed, clipped */
void _oscontrol_draw_tree(OSControl *control, const GRECT *clip);

/* a over b -> FALSE if they do not meet */
bool_t _oscontrol_intersect(const GRECT *a, const GRECT *b, GRECT *out);

/* the point in the rectangle */
bool_t _oscontrol_inside(const GRECT *rect, const int16_t x, const int16_t y);

/* a string of the control's own, freed with _oscontrol_free_str */
char_t *_oscontrol_dup_str(const char_t *text);

void _oscontrol_free_str(char_t **text);

__END_C
