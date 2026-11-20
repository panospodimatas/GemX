/*
 * stbimage.c - NetSurf (the NetBSD edition's N8c, the bare-metal edition's): PNG and JPEG images, by stb_image
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NetSurf's own PNG and JPEG handlers want libpng and libjpeg; the NetBSD edition
 * builds no libjpeg, and stb_image (public domain or MIT, the copy in
 * SDL3's pinned sources, src/video/stb_image.h) decodes both.  The core's
 * image_init calls stbimage_init (the NetBSD edition's patch to image.c).  The
 * handler is NetSurf's webp.c's shape: the size read at once, the
 * pixels decoded when the image cache wants them (and dropped when it
 * needs room), as RGBA bytes that the core turns into the bitmaps'
 * layout (bitmap_format_to_client).
 */

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

/* NetBSD edition: SDL's copy names SDL's integer types and a few of its calls -- given here, without SDL: no SIMD
 * (SDL_SSE2_INTRINSICS not defined), errors not kept */
#include <limits.h>
#include <math.h>
#include <stdint.h>
typedef uint8_t Uint8;
typedef uint16_t Uint16;
typedef uint32_t Uint32;
typedef int16_t Sint16;
typedef int32_t Sint32;
#define SDL_TARGETING(x)
#define SDL_HasSSE2() 0
#define SDL_HasNEON() 0
#define SDL_SetError(fmt, s) ((void)(s))

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_THREAD_LOCALS
#include "stb_image.h"

#include "utils/utils.h"
#include "utils/log.h"
#include "netsurf/bitmap.h"
#include "content/llcache.h"
#include "content/content_protected.h"
#include "content/content_factory.h"
#include "desktop/gui_internal.h"
#include "desktop/bitmap.h"
#include "image/image_cache.h"


static nserror stb_create(const content_handler *handler, lwc_string *imime_type, const struct http_parameter *params,
			  llcache_handle *llcache, const char *fallback_charset, bool quirks, struct content **c)
{
	struct content *sc = calloc(1, sizeof(struct content));
	nserror res;

	if (sc == NULL)
		return NSERROR_NOMEM;
	res = content__init(sc, handler, imime_type, params, llcache, fallback_charset, quirks);
	if (res != NSERROR_OK) {
		free(sc);
		return res;
	}
	*c = sc;
	return NSERROR_OK;
}

static struct bitmap *stb_cache_convert(struct content *c)
{
	const uint8_t *data;
	size_t size;
	int w, h, n, y;
	stbi_uc *px;
	struct bitmap *b;
	uint8_t *buf;
	size_t stride;
	bitmap_fmt_t fmt = { .layout = BITMAP_LAYOUT_R8G8B8A8, .pma = false };

	data = content__get_source_data(c, &size);
	px = stbi_load_from_memory(data, (int)size, &w, &h, &n, 4);
	if (px == NULL)
		return NULL;
	b = guit->bitmap->create(w, h, n == 4 || n == 2 ? BITMAP_NONE : BITMAP_OPAQUE);
	if (b == NULL) {
		stbi_image_free(px);
		return NULL;
	}
	buf = guit->bitmap->get_buffer(b);
	stride = guit->bitmap->get_rowstride(b);
	for (y = 0; y < h; y++)
		memcpy(buf + (size_t)y * stride, px + (size_t)y * w * 4, (size_t)w * 4);
	stbi_image_free(px);
	bitmap_format_to_client(b, &fmt);
	guit->bitmap->modified(b);
	return b;
}

/* NetBSD edition: an image's size from its header -- PNG's IHDR, JPEG's first frame (SOFn) marker -- as stbi_info would
 * give it, which SDL's copy leaves out: 1, or 0 when not read */
static int image_size(const uint8_t *d, size_t n, int *w, int *h)
{
	if (n >= 24 && memcmp(d, "\x89PNG\r\n\x1a\n", 8) == 0 && memcmp(d + 12, "IHDR", 4) == 0) {
		*w = (int)((uint32_t)d[16] << 24 | (uint32_t)d[17] << 16 | (uint32_t)d[18] << 8 | d[19]);
		*h = (int)((uint32_t)d[20] << 24 | (uint32_t)d[21] << 16 | (uint32_t)d[22] << 8 | d[23]);
		return *w > 0 && *h > 0;
	}
	if (n >= 4 && d[0] == 0xFF && d[1] == 0xD8) {
		size_t i = 2;
		while (i + 9 < n) {
			uint8_t m;
			if (d[i] != 0xFF)
				return 0;
			m = d[i + 1];
			if (m == 0xFF) {                        /* a fill byte */
				i++;
				continue;
			}
			if (m == 0x01 || (m >= 0xD0 && m <= 0xD8)) {    /* markers with no length */
				i += 2;
				continue;
			}
			if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
				*h = d[i + 5] << 8 | d[i + 6];
				*w = d[i + 7] << 8 | d[i + 8];
				return *w > 0 && *h > 0;
			}
			i += 2 + (size_t)(d[i + 2] << 8 | d[i + 3]);
		}
	}
	return 0;
}

static bool stb_convert(struct content *c)
{
	const uint8_t *data;
	size_t size;
	int w, h, n;

	data = content__get_source_data(c, &size);
	(void)n;
	if (!image_size(data, size, &w, &h)) {
		NSLOG(netsurf, INFO, "stb_image: no PNG or JPEG size");
		content_broadcast_error(c, NSERROR_PNG_ERROR, NULL);
		return false;
	}
	c->width = w;
	c->height = h;
	c->size = (size_t)w * h * 4;
	image_cache_add(c, NULL, stb_cache_convert);
	content_set_ready(c);
	content_set_done(c);
	return true;
}

static nserror stb_clone(const struct content *old, struct content **new_c)
{
	struct content *sc = calloc(1, sizeof(struct content));
	nserror res;

	if (sc == NULL)
		return NSERROR_NOMEM;
	res = content__clone(old, sc);
	if (res != NSERROR_OK) {
		content_destroy(sc);
		return res;
	}
	if ((old->status == CONTENT_STATUS_READY || old->status == CONTENT_STATUS_DONE) && !stb_convert(sc)) {
		content_destroy(sc);
		return NSERROR_CLONE_FAILED;
	}
	*new_c = sc;
	return NSERROR_OK;
}

static const content_handler stb_content_handler = {
	.create = stb_create,
	.data_complete = stb_convert,
	.destroy = image_cache_destroy,
	.redraw = image_cache_redraw,
	.clone = stb_clone,
	.get_internal = image_cache_get_internal,
	.type = image_cache_content_type,
	.is_opaque = image_cache_is_opaque,
	.no_share = false,
};

static const char *stb_types[] = {
	"image/png", "image/x-png", "image/jpeg", "image/jpg", "image/pjpeg",
};

CONTENT_FACTORY_REGISTER_TYPES(stbimage, stb_types, stb_content_handler);
