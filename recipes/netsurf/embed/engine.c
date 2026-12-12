/*
 * engine.c - NetSurf's embedding: NETSURF.SLB's calls (nsembed.h)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * NetSurf's core asks its frontend through tables of calls (the
 * window's, the misc ones ...); here each asks the host that shows the
 * page (struct nsembed_host), and the host's events become the core's
 * (nsembed_draw, nsembed_mouse ...).  One nsembed is one browser
 * window, its host one view.  Links with a target open in the same
 * view (target_blank off): a host has one page.
 */

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <cairo.h>

#include "utils/utils.h"
#include "utils/log.h"
#include "utils/messages.h"
#include "utils/nsoption.h"
#include "utils/nsurl.h"
#include "utils/file.h"
#include "utils/filepath.h"
#include "netsurf/netsurf.h"
#include "netsurf/misc.h"
#include "netsurf/window.h"
#include "netsurf/browser.h"
#include "netsurf/browser_window.h"
#include "netsurf/clipboard.h"
#include "netsurf/bitmap.h"
#include "netsurf/layout.h"
#include "netsurf/fetch.h"
#include "netsurf/keypress.h"
#include "netsurf/mouse.h"
#include "netsurf/plotters.h"
#include "netsurf/url_db.h"
#include "netsurf/cookie_db.h"
#include "desktop/searchweb.h"
#include "desktop/browser_history.h"

#include "ot.h"
#include "nsembed.h"

#define API __attribute__((visibility("default")))

struct gui_window {
	struct nsembed *ns;
};

struct nsembed {
	struct nsembed_host host;
	struct gui_window gw;
	struct browser_window *bw;
	/* the caret: where, and whether shown */
	int caret_x, caret_y, caret_h;
	/* the mouse: NetSurf's state, where a press was, whether it became a drag */
	browser_mouse_state mouse;
	int press_x, press_y;
	bool drag;
	char url[2048];
};

static bool started;
static struct nsembed *creating;	/* the one browser_window_create() is making a window for */
static struct nsembed *focused;		/* the scrap's host */

#define HOST(ns, call) ((ns) != NULL && (ns)->host.call != NULL)

/* ---- the window table ---------------------------------------------------------------------------- */

static struct gui_window *ot_window_create(struct browser_window *bw, struct gui_window *existing,
					   gui_window_create_flags flags)
{
	(void)existing;
	(void)flags;
	if (creating == NULL) {
		/* a window the page asks for (window.open, a target): not here */
		return NULL;
	}
	creating->bw = bw;
	creating->gw.ns = creating;
	return &creating->gw;
}

static void ot_window_destroy(struct gui_window *gw)
{
	if (gw != NULL && gw->ns != NULL)
		gw->ns->bw = NULL;
}

static nserror ot_window_invalidate(struct gui_window *gw, const struct rect *r)
{
	struct nsembed *ns = gw->ns;

	if (!HOST(ns, redraw))
		return NSERROR_OK;
	if (r == NULL) {
		int x = 0, y = 0, w = 0, h = 0;

		if (HOST(ns, get_scroll))
			ns->host.get_scroll(ns->host.data, &x, &y);
		if (HOST(ns, get_size))
			ns->host.get_size(ns->host.data, &w, &h);
		ns->host.redraw(ns->host.data, x, y, x + w, y + h);
	} else {
		ns->host.redraw(ns->host.data, r->x0, r->y0, r->x1, r->y1);
	}
	return NSERROR_OK;
}

static bool ot_window_get_scroll(struct gui_window *gw, int *sx, int *sy)
{
	*sx = *sy = 0;
	if (HOST(gw->ns, get_scroll))
		gw->ns->host.get_scroll(gw->ns->host.data, sx, sy);
	return true;
}

static nserror ot_window_set_scroll(struct gui_window *gw, const struct rect *r)
{
	if (HOST(gw->ns, set_scroll))
		gw->ns->host.set_scroll(gw->ns->host.data, r->x0 < 0 ? 0 : r->x0, r->y0 < 0 ? 0 : r->y0);
	return NSERROR_OK;
}

static nserror ot_window_get_dimensions(struct gui_window *gw, int *width, int *height)
{
	*width = 800;
	*height = 600;
	if (HOST(gw->ns, get_size))
		gw->ns->host.get_size(gw->ns->host.data, width, height);
	return NSERROR_OK;
}

static void caret_off(struct nsembed *ns)
{
	if (ns->caret_h > 0) {
		struct rect r = { ns->caret_x, ns->caret_y, ns->caret_x + 1, ns->caret_y + ns->caret_h };

		ns->caret_h = 0;
		ot_window_invalidate(&ns->gw, &r);
	}
}

static nserror ot_window_event(struct gui_window *gw, enum gui_window_event event)
{
	struct nsembed *ns = gw->ns;
	int w, h;

	switch (event) {
	case GW_EVENT_UPDATE_EXTENT:
		if (ns->bw != NULL && browser_window_get_extents(ns->bw, true, &w, &h) == NSERROR_OK &&
		    HOST(ns, extent))
			ns->host.extent(ns->host.data, w, h);
		break;
	case GW_EVENT_REMOVE_CARET:
		caret_off(ns);
		break;
	case GW_EVENT_START_THROBBER:
		if (HOST(ns, busy))
			ns->host.busy(ns->host.data, 1);
		break;
	case GW_EVENT_STOP_THROBBER:
		if (HOST(ns, busy))
			ns->host.busy(ns->host.data, 0);
		break;
	default:
		break;
	}
	return NSERROR_OK;
}

static void ot_window_set_title(struct gui_window *gw, const char *title)
{
	if (HOST(gw->ns, title))
		gw->ns->host.title(gw->ns->host.data, title);
}

static nserror ot_window_set_url(struct gui_window *gw, struct nsurl *url)
{
	struct nsembed *ns = gw->ns;

	snprintf(ns->url, sizeof(ns->url), "%s", nsurl_access(url));
	if (HOST(ns, url))
		ns->host.url(ns->host.data, ns->url);
	return NSERROR_OK;
}

static void ot_window_set_status(struct gui_window *gw, const char *text)
{
	if (HOST(gw->ns, status))
		gw->ns->host.status(gw->ns->host.data, text != NULL ? text : "");
}

static void ot_window_set_pointer(struct gui_window *gw, enum gui_pointer_shape shape)
{
	enum nsembed_pointer p;

	switch (shape) {
	case GUI_POINTER_POINT:
		p = NSEMBED_POINTER_POINT;
		break;
	case GUI_POINTER_CARET:
		p = NSEMBED_POINTER_CARET;
		break;
	case GUI_POINTER_MOVE:
		p = NSEMBED_POINTER_MOVE;
		break;
	case GUI_POINTER_WAIT:
	case GUI_POINTER_PROGRESS:
		p = NSEMBED_POINTER_WAIT;
		break;
	case GUI_POINTER_HELP:
		p = NSEMBED_POINTER_HELP;
		break;
	case GUI_POINTER_NO_DROP:
	case GUI_POINTER_NOT_ALLOWED:
		p = NSEMBED_POINTER_NO;
		break;
	case GUI_POINTER_CROSS:
		p = NSEMBED_POINTER_CROSS;
		break;
	default:
		p = NSEMBED_POINTER_DEFAULT;
		break;
	}
	if (HOST(gw->ns, pointer))
		gw->ns->host.pointer(gw->ns->host.data, p);
}

static void ot_window_place_caret(struct gui_window *gw, int x, int y, int height, const struct rect *clip)
{
	struct nsembed *ns = gw->ns;
	struct rect r = { x, y, x + 1, y + height };

	(void)clip;
	caret_off(ns);
	ns->caret_x = x;
	ns->caret_y = y;
	ns->caret_h = height;
	ot_window_invalidate(gw, &r);
}

static struct gui_window_table ot_window_table = {
	.create = ot_window_create,
	.destroy = ot_window_destroy,
	.invalidate = ot_window_invalidate,
	.get_scroll = ot_window_get_scroll,
	.set_scroll = ot_window_set_scroll,
	.get_dimensions = ot_window_get_dimensions,
	.event = ot_window_event,
	.set_title = ot_window_set_title,
	.set_url = ot_window_set_url,
	.set_status = ot_window_set_status,
	.set_pointer = ot_window_set_pointer,
	.place_caret = ot_window_place_caret,
};

/* ---- the misc and clipboard tables --------------------------------------------------------------- */

static nserror ot_launch_url(struct nsurl *url)
{
	(void)url;
	return NSERROR_NO_FETCH_HANDLER;
}

static nserror ot_login(struct nsurl *url, const char *realm, const char *username, const char *password,
			nserror (*cb)(struct nsurl *, const char *, const char *, const char *, void *), void *cbpw)
{
	(void)url, (void)realm, (void)username, (void)password, (void)cb, (void)cbpw;
	return NSERROR_NOT_IMPLEMENTED;		/* no login dialogue yet: the page's 401 is shown */
}

static struct gui_misc_table ot_misc_table = {
	.schedule = ot_schedule,
	.launch_url = ot_launch_url,
	.login = ot_login,
};

static void ot_clip_get(char **buffer, size_t *length)
{
	*buffer = NULL;
	*length = 0;
	if (HOST(focused, clip_get))
		*buffer = focused->host.clip_get(focused->host.data, length);
	if (*buffer == NULL)
		*length = 0;
}

static void ot_clip_set(const char *buffer, size_t length, nsclipboard_styles styles[], int n_styles)
{
	(void)styles;
	(void)n_styles;
	if (HOST(focused, clip_put) && buffer != NULL)
		focused->host.clip_put(focused->host.data, buffer, length);
}

static struct gui_clipboard_table ot_clipboard_table = {
	.get = ot_clip_get,
	.set = ot_clip_set,
};

/* ---- start and end ------------------------------------------------------------------------------- */

/* the certificate authorities curl checks a site against: the system's bundle, GemX's
 * (/etc/ssl/certs/ca-certificates.crt, /etc/ssl/cert.pem linked to it) before the NetBSD edition's (N8c) */
static const char *system_ca_bundle(void)
{
	static const char *const paths[] = {
		"/etc/ssl/certs/ca-certificates.crt", "/etc/ssl/cert.pem", "/etc/openssl/cert.pem",
	};
	for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
		if (access(paths[i], R_OK) == 0)
			return paths[i];
	return paths[0];
}

static nserror set_defaults(struct nsoption_s *defaults)
{
	char path[512];

	(void)defaults;
	snprintf(path, sizeof(path), "%sCookies", ot_home);
	nsoption_setnull_charp(cookie_file, strdup(path));
	nsoption_setnull_charp(cookie_jar, strdup(path));
	nsoption_setnull_charp(ca_bundle, strdup(system_ca_bundle()));
	nsoption_set_charp(font_sans, strdup("Noto Sans"));
	nsoption_set_charp(font_serif, strdup("Noto Sans"));
	nsoption_set_charp(font_mono, strdup("Fira Code"));
	nsoption_set_charp(font_cursive, strdup("Noto Sans"));
	nsoption_set_charp(font_fantasy, strdup("Noto Sans"));
	nsoption_set_bool(target_blank, false);
	nsoption_set_bool(animate_images, true);
	return NSERROR_OK;
}

static bool log_unbuffered(FILE *f)
{
	setvbuf(f, NULL, _IONBF, 0);
	return true;
}

static void folder(char *dst, size_t n, const char *src, const char *dflt)
{
	size_t l;

	snprintf(dst, n, "%s", src != NULL && *src ? src : dflt);
	for (char *s = dst; *s; s++)
		if (*s == '\\')
			*s = '/';
	l = strlen(dst);
	if (l > 0 && dst[l - 1] != '/' && l + 1 < n) {
		dst[l] = '/';
		dst[l + 1] = 0;
	}
}

API int nsembed_init(const char *resources, const char *home)
{
	static struct netsurf_table table = {
		.misc = &ot_misc_table,
		.window = &ot_window_table,
		.clipboard = &ot_clipboard_table,
		.fetch = &ot_fetch_table,
		.bitmap = &ot_bitmap_table,
		.layout = &ot_layout_table,
	};
	char path[512];
	nserror e;

	if (started)
		return 0;
	{
		/* NetBSD edition (N8c): NetSurf's files where netsurf-gtk3 has them, and what it keeps in the person's
		 * ~/.config/netsurf, the GTK front end's too (its Choices, cookies, addresses) */
		char dflt[256];
		const char *h = getenv("HOME");

		snprintf(dflt, sizeof(dflt), "%s/.config/netsurf/", h != NULL && h[0] == '/' ? h : "/tmp");
		folder(ot_resources, sizeof(ot_resources), resources, "/System/share/netsurf/");
		folder(ot_home, sizeof(ot_home), home, dflt);
	}
	e = netsurf_register(&table);
	if (e != NSERROR_OK)
		return (int)e;
	{
		/* NETSURF_LOG in the environment: what NetSurf says, in C:\USER\APPDATA\NETSURF\LOG.TXT -- all of
		 * it ("1"), or what the value's filter lets through (libnslog's syntax: "(level:INFO &&
		 * cat:netsurf)"); unbuffered, so that what was said is there whatever happens next */
		static char a0[] = "netsurf", a1[] = "-V", a2[300];
		char *argv[] = { a0, a1, a2, NULL };
		const char *log = getenv("NETSURF_LOG");
		int argc = log != NULL ? 3 : 1;

		snprintf(a2, sizeof(a2), "%sLOG.TXT", ot_home);
		if (log != NULL)
			netsurf_mkdir_all(a2);
		nslog_init(log_unbuffered, &argc, argv);
		if (log != NULL && strcmp(log, "1") != 0)
			nslog_set_filter(log);
	}
	e = nsoption_init(set_defaults, &nsoptions, &nsoptions_default);
	if (e != NSERROR_OK)
		return (int)e;
	snprintf(path, sizeof(path), "%sChoices", ot_home);
	nsoption_read(path, nsoptions);
	if (getenv("NETSURF_LOG") != NULL)
		nsoption_set_bool(suppress_curl_debug, false);	/* and curl's own words */
	{
		/* NetSurf's words in the language LANG names (de/Messages ..., the NetBSD edition's folders; "hsb" of
		 * "hsb_DE.UTF-8" too, GemX's languages of 2026-11-22), else English */
		const char *lang = getenv("LANG");
		char ll[8] = { 0 };

		for (int k = 0; lang != NULL && k < 7 && lang[k] && lang[k] != '_' && lang[k] != '.' && lang[k] != '@'; k++)
			ll[k] = (char)(lang[k] | 0x20);
		snprintf(path, sizeof(path), "%s%s/Messages", ot_resources, ll);
		if (!ll[0] || access(path, R_OK) != 0)
			snprintf(path, sizeof(path), "%sMessages", ot_resources);
		messages_add_from_file(path);
	}
	browser_set_dpi(96);
	bitmap_set_format(&(bitmap_fmt_t){ .layout = BITMAP_LAYOUT_ARGB8888, .pma = true });
	e = netsurf_init(NULL);
	if (e != NSERROR_OK)
		return (int)e;
	/* PNG and JPEG: stb_image's handler, registered by the core's image_init (the NetBSD edition's patch) */
	snprintf(path, sizeof(path), "%sURLs", ot_home);
	netsurf_mkdir_all(path);	/* C:\USER\APPDATA\NETSURF, for the cookies */
	urldb_load(path);
	urldb_load_cookies(nsoption_charp(cookie_file));
	started = true;
	return 0;
}

API void nsembed_poll(void)
{
	if (started)
		ot_schedule_run();
}

API void nsembed_fini(void)
{
	char path[512];

	if (!started)
		return;
	snprintf(path, sizeof(path), "%sURLs", ot_home);
	netsurf_mkdir_all(path);
	urldb_save(path);
	urldb_save_cookies(nsoption_charp(cookie_jar));
	netsurf_exit();
	nsoption_finalise(nsoptions, nsoptions_default);
	ot_font_fini();
	started = false;
}

/* ---- a page -------------------------------------------------------------------------------------- */

static nserror make_url(const char *text, struct nsurl **url)
{
	/* a GEMDOS name -- GemX: or a path from the root, "/home/name/page.html" (NetSurf.prg's argument, its
	 * file selector's choice) -- is a file: address, the rest NetSurf's own guess (search_web_omni) */
	if ((((text[0] >= 'A' && text[0] <= 'Z') || (text[0] >= 'a' && text[0] <= 'z')) && text[1] == ':' &&
	     (text[2] == '\\' || text[2] == '/')) || text[0] == '/')
		return netsurf_path_to_nsurl(text, url);
	if (nsurl_create(text, url) == NSERROR_OK && strchr(text, ':') != NULL)
		return NSERROR_OK;
	return search_web_omni(text, SEARCH_WEB_OMNI_NONE, url);
}

API nsembed *nsembed_create(const struct nsembed_host *host, const char *url)
{
	struct nsembed *ns;
	struct nsurl *u = NULL;
	nserror e;

	if (!started || host == NULL)
		return NULL;
	ns = calloc(1, sizeof(*ns));
	if (ns == NULL)
		return NULL;
	ns->host = *host;
	if (url != NULL && *url && make_url(url, &u) != NSERROR_OK)
		u = NULL;
	creating = ns;
	e = browser_window_create(BW_CREATE_HISTORY | BW_CREATE_FOREGROUND, u, NULL, NULL, &ns->bw);
	creating = NULL;
	if (u != NULL)
		nsurl_unref(u);
	if (e != NSERROR_OK || ns->bw == NULL) {
		free(ns);
		return NULL;
	}
	focused = ns;
	return ns;
}

API void nsembed_destroy(nsembed *ns)
{
	if (ns == NULL)
		return;
	if (ns->bw != NULL)
		browser_window_destroy(ns->bw);
	if (focused == ns)
		focused = NULL;
	free(ns);
}

API int nsembed_navigate(nsembed *ns, const char *url)
{
	struct nsurl *u;
	nserror e;

	if (ns == NULL || ns->bw == NULL || url == NULL)
		return NSERROR_BAD_PARAMETER;
	e = make_url(url, &u);
	if (e != NSERROR_OK)
		return (int)e;
	e = browser_window_navigate(ns->bw, u, NULL, BW_NAVIGATE_HISTORY, NULL, NULL, NULL);
	nsurl_unref(u);
	return (int)e;
}

API void nsembed_back(nsembed *ns)
{
	if (ns != NULL && ns->bw != NULL && browser_window_back_available(ns->bw))
		browser_window_history_back(ns->bw, false);
}

API void nsembed_forward(nsembed *ns)
{
	if (ns != NULL && ns->bw != NULL && browser_window_forward_available(ns->bw))
		browser_window_history_forward(ns->bw, false);
}

API void nsembed_reload(nsembed *ns)
{
	if (ns != NULL && ns->bw != NULL)
		browser_window_reload(ns->bw, true);
}

API void nsembed_stop(nsembed *ns)
{
	if (ns != NULL && ns->bw != NULL)
		browser_window_stop(ns->bw);
}

API int nsembed_can_back(nsembed *ns)
{
	return ns != NULL && ns->bw != NULL && browser_window_back_available(ns->bw);
}

API int nsembed_can_forward(nsembed *ns)
{
	return ns != NULL && ns->bw != NULL && browser_window_forward_available(ns->bw);
}

API void nsembed_draw(nsembed *ns, cairo_t *cr, int x0, int y0, int x1, int y1)
{
	struct redraw_context ctx = { .interactive = true, .background_images = true, .plot = &ot_plotters };
	struct rect clip = { x0, y0, x1, y1 };
	double cx0, cy0, cx1, cy1;

	if (ns == NULL || ns->bw == NULL || cr == NULL)
		return;
	/* no more than the host's clip: a host's view draws only the part the window lost */
	cairo_clip_extents(cr, &cx0, &cy0, &cx1, &cy1);
	clip.x0 = max(clip.x0, (int)floor(cx0));
	clip.y0 = max(clip.y0, (int)floor(cy0));
	clip.x1 = min(clip.x1, (int)ceil(cx1));
	clip.y1 = min(clip.y1, (int)ceil(cy1));
	if (clip.x1 <= clip.x0 || clip.y1 <= clip.y0)
		return;
	ctx.priv = cr;
	/* the host's state kept twice: once for the end, once for the plotters' clips (plot.c) */
	cairo_save(cr);
	cairo_save(cr);
	browser_window_redraw(ns->bw, 0, 0, &clip, &ctx);
	cairo_restore(cr);
	if (ns->caret_h > 0)
		ot_plot_caret(cr, ns->caret_x, ns->caret_y, ns->caret_h);
	cairo_restore(cr);
}

API void nsembed_resized(nsembed *ns)
{
	if (ns != NULL && ns->bw != NULL)
		browser_window_schedule_reformat(ns->bw);
}

static browser_mouse_state mods(int buttons)
{
	return (buttons & NSEMBED_SHIFT ? BROWSER_MOUSE_MOD_1 : 0) | (buttons & NSEMBED_CTRL ? BROWSER_MOUSE_MOD_2 : 0) |
	       (buttons & NSEMBED_ALT ? BROWSER_MOUSE_MOD_3 : 0);
}

API void nsembed_mouse(nsembed *ns, enum nsembed_mouse what, int buttons, int x, int y)
{
	bool two = (buttons & NSEMBED_BUTTON2) != 0;

	if (ns == NULL || ns->bw == NULL)
		return;
	focused = ns;
	switch (what) {
	case NSEMBED_MOUSE_DOWN:
		ns->mouse = (two ? BROWSER_MOUSE_PRESS_2 : BROWSER_MOUSE_PRESS_1) | mods(buttons);
		ns->press_x = x;
		ns->press_y = y;
		ns->drag = false;
		browser_window_mouse_click(ns->bw, ns->mouse, x, y);
		break;
	case NSEMBED_MOUSE_MOVE:
		if (ns->mouse & (BROWSER_MOUSE_PRESS_1 | BROWSER_MOUSE_PRESS_2)) {
			/* a press that has moved five pixels is a drag */
			if (abs(x - ns->press_x) > 5 || abs(y - ns->press_y) > 5) {
				bool first = (ns->mouse & BROWSER_MOUSE_PRESS_1) != 0;

				browser_window_mouse_click(ns->bw, (first ? BROWSER_MOUSE_DRAG_1 : BROWSER_MOUSE_DRAG_2) |
							   mods(buttons), ns->press_x, ns->press_y);
				ns->mouse = (first ? BROWSER_MOUSE_HOLDING_1 : BROWSER_MOUSE_HOLDING_2) |
					    BROWSER_MOUSE_DRAG_ON | mods(buttons);
				ns->drag = true;
			}
		}
		browser_window_mouse_track(ns->bw, ns->drag ? ns->mouse : mods(buttons), x, y);
		break;
	case NSEMBED_MOUSE_UP:
		if (ns->drag) {
			browser_window_mouse_track(ns->bw, 0, x, y);
		} else if (ns->mouse & BROWSER_MOUSE_PRESS_1) {
			browser_window_mouse_click(ns->bw, BROWSER_MOUSE_CLICK_1 | mods(buttons), x, y);
		} else if (ns->mouse & BROWSER_MOUSE_PRESS_2) {
			browser_window_mouse_click(ns->bw, BROWSER_MOUSE_CLICK_2 | mods(buttons), x, y);
		}
		ns->mouse = 0;
		ns->drag = false;
		break;
	}
}

API int nsembed_key(nsembed *ns, uint32_t key)
{
	if (ns == NULL || ns->bw == NULL)
		return 0;
	focused = ns;
	return browser_window_key_press(ns->bw, key) ? 1 : 0;
}

API void nsembed_focus(nsembed *ns, int on)
{
	if (on)
		focused = ns;
	else if (ns != NULL)
		caret_off(ns);
}

API const char *nsembed_get_url(nsembed *ns)
{
	return ns != NULL ? ns->url : "";
}

API const char *nsembed_get_title(nsembed *ns)
{
	const char *t = ns != NULL && ns->bw != NULL ? browser_window_get_title(ns->bw) : NULL;

	return t != NULL ? t : "";
}

API const struct nsembed_api *nsembed_api(void)
{
	static const struct nsembed_api api = {
		NSEMBED_VERSION, nsembed_init, nsembed_poll, nsembed_fini, nsembed_create, nsembed_destroy,
		nsembed_navigate, nsembed_back, nsembed_forward, nsembed_reload, nsembed_stop, nsembed_can_back,
		nsembed_can_forward, nsembed_draw, nsembed_resized, nsembed_mouse, nsembed_key, nsembed_focus,
		nsembed_get_url, nsembed_get_title,
	};

	return &api;
}
