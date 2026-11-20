/*
 * NAppGUI's osgui on GEM (G13): panels, as the other controls see them.
 * A port from the bare-metal edition, MIT (as NAppGUI's).
 *
 * File: ospanel_gemx.inl
 *
 */

#include "osgui_gemx.ixx"

__EXTERN_C

void _ospanel_attach_control(OSPanel *panel, OSControl *control);

void _ospanel_detach_control(OSPanel *panel, OSControl *control);

/* the scroll: how far its content is moved up and left */
void _ospanel_scroll_pos(const OSPanel *panel, int32_t *x, int32_t *y);

/* drawn, its children too, clipped to clip (the screen's) */
void _ospanel_draw(OSPanel *panel, const GRECT *clip);

/* the topmost control at x, y (the screen's) in the panel, visible and
 * enabled or not: the panel itself if no child; NULL if not in it */
OSControl *_ospanel_find(OSPanel *panel, const int16_t x, const int16_t y);

/* every control in it, its sub-panels' too */
void _ospanel_find_all(OSPanel *panel, ArrPt(OSControl) *controls);

/* each control's objects moved after the window or a parent did */
void _ospanel_placed(OSPanel *panel);

/* the control capturing the panel's mouse (a split view's divider) */
void _ospanel_set_capture(OSPanel *panel, OSControl *control);

void _ospanel_release_capture(OSPanel *panel);

/* its scrolls (NULL: none) */
OSScrolls *_ospanel_scrolls(OSPanel *panel);

/* the control that is the window's whole content and scrolls -- the panel itself, or its only
 * child, a scrolled panel or view -- whose bars the window shows as its own sliders (D84);
 * NULL where there is none */
OSControl *_ospanel_slider_candidate(OSPanel *panel);

/* destroyed with its children */
void _ospanel_destroy(OSPanel **panel);

/* a split view's two children (ossplit.c; NULL where none) */
void _ossplit_children(OSSplit *split, OSControl **child1, OSControl **child2);

__END_C
