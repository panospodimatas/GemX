/* screen.c - the XBIOS's screen calls, a shim over GEM's screen (X5e; the NetBSD edition's lib/libtos/xbios.c,
 * N6e, plan D16)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The screen is GEM.PRG's (a memfd every program under GEM maps, libvdi's gemsys_screen): Physbase,
 * Logbase and Milan's Vsetscreen(-1, &info, 'VN', CMD_GETINFO) are answered with it -- libvdi's own
 * if the program has it, else libvdi.so.0 loaded for them (dlopen).  A program that writes to the
 * screen through Physbase is said to the copier (the dirty tiles' page's "direct"), which then shows
 * the whole screen, as such a program marks nothing it draws.  Without GEM: no screen (0, and
 * Vsetscreen EINVFN).  Setscreen and Vsetscreen with an address stay refused.
 */
#include <dlfcn.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "tos.h"

struct gem_dirty_head {			/* gem/lib/sys/gemsys.h's struct gem_dirty, its head */
	uint32_t magic;
	uint16_t tile_w, tile_h, cols, rows;
	uint32_t hold;
	uint32_t direct;
};

typedef int (*screen_fn)(void **, unsigned *, unsigned *, unsigned *, size_t *);
typedef void *(*dirty_fn)(void);

static screen_fn screen;
static dirty_fn dirty;

static int find(void)
{
	if (screen)
		return 1;
	screen = (screen_fn)dlsym(RTLD_DEFAULT, "gemsys_screen");
	dirty = (dirty_fn)dlsym(RTLD_DEFAULT, "gemsys_dirty");
	if (!screen) {
		void *h = dlopen("libvdi.so.0", RTLD_NOW | RTLD_GLOBAL);

		if (h) {
			screen = (screen_fn)dlsym(h, "gemsys_screen");
			dirty = (dirty_fn)dlsym(h, "gemsys_dirty");
		}
	}
	return screen != NULL;
}

/* the screen's address, its size, bits and line; said to be written directly (direct): 0 or -1 */
static int gem_screen(void **fb, unsigned *w, unsigned *h, unsigned *bits, size_t *pitch, int direct)
{
	struct gem_dirty_head *d;

	if (!find() || screen(fb, w, h, bits, pitch))
		return -1;
	d = dirty ? dirty() : NULL;
	if (direct && d)
		__atomic_store_n(&d->direct, 1, __ATOMIC_RELEASE);
	return 0;
}

/* Milan's SCREENINFO, its fields 64 bits wide (the bare-metal edition's Vsetscreen) */
struct screeninfo {
	long size, devID;
	char name[64];
	long scrFlags, frameadr, scrHeight, scrWidth, virtHeight, virtWidth, scrPlanes, scrColors;
	long lineWrap, planeWarp, scrFormat, scrClut, redBits, greenBits, blueBits, alphaBits;
	long genlockBits, unusedBits, bitFlags, maxmem, pagemem, max_x, max_y;
};

/* XBIOS 2 Physbase, 3 Logbase, 5 Vsetscreen; anything else EINVFN */
/* GEM's screen for Line-A (linea.c): written directly, so the copier shows it whole */
int tos_screen(void **fb, unsigned *w, unsigned *h, unsigned *bits, size_t *pitch)
{
	return gem_screen(fb, w, h, bits, pitch, 1);
}

long tos_xbios_screen(const long *a)
{
	void *fb;
	unsigned w, h, bits;
	size_t pitch;
	struct screeninfo si;

	switch (a[0]) {
	case 2:				/* Physbase */
	case 3:				/* Logbase */
		return gem_screen(&fb, &w, &h, &bits, &pitch, 1) ? 0 : (long)fb;
	case 5:				/* Vsetscreen(-1, &info, 'VN', CMD_GETINFO): the screen's form */
		if (a[1] != -1 || (short)a[3] != 0x564E || (short)a[4] != 2 || !a[2] ||
		    gem_screen(&fb, &w, &h, &bits, &pitch, 0))
			return EINVFN;
		memset(&si, 0, sizeof(si));
		si.size = sizeof(si);
		strcpy(si.name, "GemX GEM screen");
		si.scrFlags = 1;		/* SCRINFO_OK */
		si.frameadr = (long)fb;
		si.scrWidth = si.virtWidth = w;
		si.scrHeight = si.virtHeight = h;
		si.scrPlanes = bits;
		si.scrColors = 1L << 24;
		si.lineWrap = (long)pitch;
		si.scrFormat = 2;		/* packed pixels */
		si.redBits = si.greenBits = si.blueBits = 8;
		si.unusedBits = 8;
		si.max_x = w - 1;
		si.max_y = h - 1;
		return tos_copyout(a[2], &si, sizeof(si)) ? EIMBA : 0;
	}
	return EINVFN;
}
