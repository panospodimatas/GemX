/*
 * nsembed.h - NETSURF.SLB, NetSurf's engine (first the bare-metal edition's), for the programs that show pages
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * NETSURF.SLB is NetSurf's core with its libraries, libcurl (mbedTLS)
 * and the bare-metal edition's frontend (this folder): fetching, parsing, layout,
 * and drawing on a cairo context a host gives it.  A host is whatever
 * shows a page in a window -- NETSURF.PRG (apps/netsurf), NAppGUI's
 * web view (nappgui/src/osgui/gemx/osweb.c) -- and it is asked
 * through struct nsembed_host's calls: to redraw part of the page, to
 * learn its size (scroll bars), to scroll, and of its title, address,
 * status line and pointer.  The host gives back its window's events:
 * nsembed_draw() in its draw event, nsembed_mouse() and nsembed_key()
 * as the person acts, nsembed_resized() when the view's size changed,
 * and nsembed_poll() often (every 10..50 ms): NetSurf's timers and
 * fetches run in it.
 *
 * Coordinates are the page's, in pixels: (0, 0) is its top-left
 * corner, whatever the view's scroll.  A host that loads the library
 * at run time (dlopen) takes nsembed_api(), a table of these calls.
 */

#ifndef GEMX_NSEMBED_H
#define GEMX_NSEMBED_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NSEMBED_VERSION 1

typedef struct nsembed nsembed;
struct _cairo;

/* the pointer shapes a page asks for (NetSurf's gui_pointer_shape, fewer) */
enum nsembed_pointer {
	NSEMBED_POINTER_DEFAULT, NSEMBED_POINTER_POINT, NSEMBED_POINTER_CARET, NSEMBED_POINTER_MOVE,
	NSEMBED_POINTER_WAIT, NSEMBED_POINTER_HELP, NSEMBED_POINTER_NO, NSEMBED_POINTER_CROSS
};

/* nsembed_mouse()'s what */
enum nsembed_mouse { NSEMBED_MOUSE_DOWN, NSEMBED_MOUSE_UP, NSEMBED_MOUSE_MOVE };

/* buttons and modifiers, nsembed_mouse()'s and nsembed_key()'s */
#define NSEMBED_BUTTON1 1		/* the left */
#define NSEMBED_BUTTON2 2		/* the right */
#define NSEMBED_SHIFT   0x100
#define NSEMBED_CTRL    0x200
#define NSEMBED_ALT     0x400

/* nsembed_key()'s keys that are not characters: NetSurf's own codes (desktop's keypress.h) */
enum nsembed_key {
	NSEMBED_KEY_SELECT_ALL = 1, NSEMBED_KEY_COPY = 3, NSEMBED_KEY_DELETE_LEFT = 8,
	NSEMBED_KEY_TAB = 9, NSEMBED_KEY_NL = 10, NSEMBED_KEY_SHIFT_TAB = 11, NSEMBED_KEY_CR = 13,
	NSEMBED_KEY_PASTE = 22, NSEMBED_KEY_CUT = 24, NSEMBED_KEY_ESCAPE = 27, NSEMBED_KEY_LEFT = 28,
	NSEMBED_KEY_RIGHT = 29, NSEMBED_KEY_UP = 30, NSEMBED_KEY_DOWN = 31, NSEMBED_KEY_DELETE_RIGHT = 127,
	NSEMBED_KEY_LINE_START = 128, NSEMBED_KEY_LINE_END = 129, NSEMBED_KEY_TEXT_START = 130,
	NSEMBED_KEY_TEXT_END = 131, NSEMBED_KEY_WORD_LEFT = 132, NSEMBED_KEY_WORD_RIGHT = 134,
	NSEMBED_KEY_PAGE_UP = 136, NSEMBED_KEY_PAGE_DOWN = 137, NSEMBED_KEY_UNDO = 140, NSEMBED_KEY_REDO = 141
};
/* a character is its Unicode value, from 32 up: keys and characters share nsembed_key()'s number,
 * as NetSurf's own codes and Unicode share theirs (keys 128..141 are C1 controls, never typed) */

struct nsembed_host {
	void *data;					/* each call's first argument */
	/* the page's part (x0, y0)-(x1, y1) to be drawn again: nsembed_draw() soon */
	void (*redraw)(void *data, int x0, int y0, int x1, int y1);
	/* the page's whole size: the scroll bars' range */
	void (*extent)(void *data, int width, int height);
	/* where the view's top-left corner is on the page, and to put it at (x, y) */
	void (*get_scroll)(void *data, int *x, int *y);
	void (*set_scroll)(void *data, int x, int y);
	/* the view's size, its scroll bars not counted */
	void (*get_size)(void *data, int *width, int *height);
	/* the page's title, its address, the status line: UTF-8 */
	void (*title)(void *data, const char *title);
	void (*url)(void *data, const char *url);
	void (*status)(void *data, const char *text);
	/* fetching started (1) or ended (0) */
	void (*busy)(void *data, int busy);
	void (*pointer)(void *data, enum nsembed_pointer shape);
	/* the scrap's text (malloc'd, UTF-8), and text for it; NULL: none */
	char *(*clip_get)(void *data, size_t *length);
	void (*clip_put)(void *data, const char *text, size_t length);
};

struct nsembed_api {
	int version;					/* NSEMBED_VERSION */
	int (*init)(const char *resources, const char *home);
	void (*poll)(void);
	void (*fini)(void);
	nsembed *(*create)(const struct nsembed_host *host, const char *url);
	void (*destroy)(nsembed *ns);
	int (*navigate)(nsembed *ns, const char *url);
	void (*back)(nsembed *ns);
	void (*forward)(nsembed *ns);
	void (*reload)(nsembed *ns);
	void (*stop)(nsembed *ns);
	int (*can_back)(nsembed *ns);
	int (*can_forward)(nsembed *ns);
	void (*draw)(nsembed *ns, struct _cairo *cr, int x0, int y0, int x1, int y1);
	void (*resized)(nsembed *ns);
	void (*mouse)(nsembed *ns, enum nsembed_mouse what, int buttons, int x, int y);
	int (*key)(nsembed *ns, uint32_t key);
	void (*focus)(nsembed *ns, int on);
	const char *(*get_url)(nsembed *ns);
	const char *(*get_title)(nsembed *ns);
};

/* NETSURF.SLB's calls -- nsembed_api() has them all */
int nsembed_init(const char *resources, const char *home);	/* 0, or an error's number */
void nsembed_poll(void);
void nsembed_fini(void);
nsembed *nsembed_create(const struct nsembed_host *host, const char *url);
void nsembed_destroy(nsembed *ns);
int nsembed_navigate(nsembed *ns, const char *url);		/* 0: on its way */
void nsembed_back(nsembed *ns);
void nsembed_forward(nsembed *ns);
void nsembed_reload(nsembed *ns);
void nsembed_stop(nsembed *ns);
int nsembed_can_back(nsembed *ns);
int nsembed_can_forward(nsembed *ns);
void nsembed_draw(nsembed *ns, struct _cairo *cr, int x0, int y0, int x1, int y1);
void nsembed_resized(nsembed *ns);
void nsembed_mouse(nsembed *ns, enum nsembed_mouse what, int buttons, int x, int y);
int nsembed_key(nsembed *ns, uint32_t key);			/* 1: the page took it */
void nsembed_focus(nsembed *ns, int on);
const char *nsembed_get_url(nsembed *ns);
const char *nsembed_get_title(nsembed *ns);
const struct nsembed_api *nsembed_api(void);

#ifdef __cplusplus
}
#endif

#endif
