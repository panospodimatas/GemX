/*
 * nsembed_nap.h - NAppGUI's events as NETSURF.SLB's (nsembed.h)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * For the hosts that are NAppGUI's views -- NETSURF.PRG and NAppGUI's
 * web view (osgui/gemx/osweb.c): a key (EvKey's key, modifiers and,
 * the bare-metal edition's, ch) as nsembed_key()'s number, and a mouse's button and
 * modifiers as nsembed_mouse()'s.  Header only: the library itself
 * knows nothing of NAppGUI.
 */

#ifndef GEMX_NSEMBED_NAP_H
#define GEMX_NSEMBED_NAP_H

#include "nsembed.h"

/* 0: no key of NetSurf's (the host may scroll with it) */
static inline uint32_t nsembed_nap_key(vkey_t key, uint32_t modifiers, uint32_t ch)
{
	const int ctrl = (modifiers & ekMKEY_CONTROL) != 0, shift = (modifiers & ekMKEY_SHIFT) != 0;

	switch (key) {
	case ekKEY_LEFT:	return ctrl ? NSEMBED_KEY_WORD_LEFT : NSEMBED_KEY_LEFT;
	case ekKEY_RIGHT:	return ctrl ? NSEMBED_KEY_WORD_RIGHT : NSEMBED_KEY_RIGHT;
	case ekKEY_UP:		return NSEMBED_KEY_UP;
	case ekKEY_DOWN:	return NSEMBED_KEY_DOWN;
	case ekKEY_HOME:	return ctrl ? NSEMBED_KEY_TEXT_START : NSEMBED_KEY_LINE_START;
	case ekKEY_END:		return ctrl ? NSEMBED_KEY_TEXT_END : NSEMBED_KEY_LINE_END;
	case ekKEY_PAGEUP:	return NSEMBED_KEY_PAGE_UP;
	case ekKEY_PAGEDOWN:	return NSEMBED_KEY_PAGE_DOWN;
	case ekKEY_BACK:	return NSEMBED_KEY_DELETE_LEFT;
	case ekKEY_SUPR:	return NSEMBED_KEY_DELETE_RIGHT;
	case ekKEY_TAB:		return shift ? NSEMBED_KEY_SHIFT_TAB : NSEMBED_KEY_TAB;
	case ekKEY_RETURN:
	case ekKEY_NUMRET:	return NSEMBED_KEY_CR;
	case ekKEY_ESCAPE:	return NSEMBED_KEY_ESCAPE;
	default:		break;
	}
	if (ctrl) {
		switch (key) {
		case ekKEY_A:	return NSEMBED_KEY_SELECT_ALL;
		case ekKEY_C:	return NSEMBED_KEY_COPY;
		case ekKEY_V:	return NSEMBED_KEY_PASTE;
		case ekKEY_X:	return NSEMBED_KEY_CUT;
		case ekKEY_Z:	return NSEMBED_KEY_UNDO;
		case ekKEY_Y:	return NSEMBED_KEY_REDO;
		default:	return 0;
		}
	}
	return ch >= 32 && ch != 127 ? ch : 0;
}

static inline int nsembed_nap_buttons(gui_mouse_t button, uint32_t modifiers)
{
	return (button == ekGUI_MOUSE_RIGHT ? NSEMBED_BUTTON2 : NSEMBED_BUTTON1) |
	       (modifiers & ekMKEY_SHIFT ? NSEMBED_SHIFT : 0) | (modifiers & ekMKEY_CONTROL ? NSEMBED_CTRL : 0) |
	       (modifiers & ekMKEY_ALT ? NSEMBED_ALT : 0);
}

static inline gui_cursor_t nsembed_nap_cursor(enum nsembed_pointer p)
{
	switch (p) {
	case NSEMBED_POINTER_POINT:	return ekGUI_CURSOR_HAND;
	case NSEMBED_POINTER_CARET:	return ekGUI_CURSOR_IBEAM;
	case NSEMBED_POINTER_CROSS:
	case NSEMBED_POINTER_MOVE:	return ekGUI_CURSOR_CROSS;
	default:			return ekGUI_CURSOR_ARROW;
	}
}

#endif
