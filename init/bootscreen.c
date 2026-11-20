/*
 * bootscreen.c - GemX's boot screen: /System/share/boot/boot.img on the display while the machine starts
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * INIT starts it once the modules are in (the GPU's driver loaded: i915's card1 on the Mac mini, after
 * simpledrm's card0 went) and ends it with SIGTERM at "ready" when GEM is off.  With GEM on, GEM.PRG
 * takes the display from it: bootscreen gives up DRM's master as soon as the image is up -- the image
 * stays on the screen, and the next program to open the card (GEM.PRG, the person's) becomes master --
 * and it ends by itself once the CRTC shows another framebuffer, or after BOOTSCREEN_SECS.
 *
 *   bootscreen [IMAGE]          (IMAGE: tools/bootimage.py's form; default the one in the slot)
 *
 * The card: the first of /dev/dri/card0..7 with a connected connector, its preferred mode, the CRTC
 * already driving it (else one its encoders can use).  The image fitted to the mode, its aspect kept,
 * nearest pixels (the image is pixel art), centred on black.  The kernel's DRM calls alone, no
 * libdrm (bootscreen is in the core system, before GEM's libraries); zlib for the image.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <zlib.h>

#define IMAGE		"/System/share/boot/boot.img"
#define BOOTSCREEN_SECS	180		/* at most: GEM.PRG normally takes the screen well before */

static volatile sig_atomic_t stop;

static void on_term(int sig)
{
	(void)sig;
	stop = 1;
}

static int drm(int fd, unsigned long req, void *arg)
{
	int r;

	do
		r = ioctl(fd, req, arg);
	while (r < 0 && (errno == EINTR || errno == EAGAIN));
	return r;
}

/* the image: width, height and its XRGB8888 pixels, or NULL */
static uint32_t *load(const char *path, unsigned *w, unsigned *h)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	struct stat st;
	unsigned char *buf = NULL;
	uint32_t *px = NULL;

	if (fd < 0 || fstat(fd, &st) < 0 || st.st_size < 16)
		goto out;
	buf = malloc((size_t)st.st_size);
	if (!buf || read(fd, buf, (size_t)st.st_size) != st.st_size || memcmp(buf, "GXBOOT1", 8))
		goto out;
	*w = buf[8] | buf[9] << 8 | buf[10] << 16 | (unsigned)buf[11] << 24;
	*h = buf[12] | buf[13] << 8 | buf[14] << 16 | (unsigned)buf[15] << 24;
	if (!*w || !*h || *w > 8192 || *h > 8192)
		goto out;
	uLongf n = (uLongf)*w * *h * 4;
	px = malloc(n);
	if (px && (uncompress((Bytef *)px, &n, buf + 16, (uLong)(st.st_size - 16)) != Z_OK ||
		   n != (uLongf)*w * *h * 4)) {
		free(px);
		px = NULL;
	}
out:
	free(buf);
	if (fd >= 0)
		close(fd);
	return px;
}

struct output {
	uint32_t conn, crtc;
	struct drm_mode_modeinfo mode;
};

/* the first connected connector with modes: its preferred mode and a CRTC for it */
static int find_output(int fd, struct output *o)
{
	struct drm_mode_card_res res = { 0 };
	uint32_t conns[32], crtcs[32], encs[32];

	if (drm(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
		return -1;
	if (res.count_connectors > 32 || res.count_crtcs > 32 || res.count_encoders > 32)
		return -1;
	res.connector_id_ptr = (uintptr_t)conns;
	res.crtc_id_ptr = (uintptr_t)crtcs;
	res.encoder_id_ptr = (uintptr_t)encs;
	res.count_fbs = 0;
	if (drm(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0)
		return -1;
	for (unsigned i = 0; i < res.count_connectors; i++) {
		struct drm_mode_get_connector c = { .connector_id = conns[i] };
		struct drm_mode_modeinfo modes[64];
		uint32_t cencs[16];

		if (drm(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0 || c.connection != 1 || !c.count_modes)
			continue;
		if (c.count_modes > 64)
			c.count_modes = 64;
		if (c.count_encoders > 16)
			c.count_encoders = 16;
		c.modes_ptr = (uintptr_t)modes;
		c.encoders_ptr = (uintptr_t)cencs;
		c.count_props = 0;
		if (drm(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0 || !c.count_modes)
			continue;
		o->conn = c.connector_id;
		o->mode = modes[0];
		for (unsigned m = 0; m < c.count_modes; m++)
			if (modes[m].type & DRM_MODE_TYPE_PREFERRED) {
				o->mode = modes[m];
				break;
			}
		o->crtc = 0;
		if (c.encoder_id) {		/* the CRTC already driving it (the firmware's, fbcon's) */
			struct drm_mode_get_encoder e = { .encoder_id = c.encoder_id };
			if (drm(fd, DRM_IOCTL_MODE_GETENCODER, &e) == 0)
				o->crtc = e.crtc_id;
		}
		for (unsigned k = 0; !o->crtc && k < c.count_encoders; k++) {
			struct drm_mode_get_encoder e = { .encoder_id = cencs[k] };
			if (drm(fd, DRM_IOCTL_MODE_GETENCODER, &e) < 0)
				continue;
			for (unsigned j = 0; j < res.count_crtcs; j++)
				if (e.possible_crtcs & (1u << j)) {
					o->crtc = crtcs[j];
					break;
				}
		}
		if (o->crtc)
			return 0;
	}
	return -1;
}

/* the image fitted into W x H (aspect kept, nearest pixels, centred, black round it) */
static void draw(uint32_t *dst, unsigned pitch, unsigned w, unsigned h, const uint32_t *img, unsigned iw, unsigned ih)
{
	unsigned dw = w, dh = (unsigned)((uint64_t)ih * w / iw);

	if (dh > h) {
		dh = h;
		dw = (unsigned)((uint64_t)iw * h / ih);
	}
	unsigned ox = (w - dw) / 2, oy = (h - dh) / 2;
	for (unsigned y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)((char *)dst + (size_t)y * pitch);
		if (y < oy || y >= oy + dh) {
			memset(row, 0, (size_t)w * 4);
			continue;
		}
		const uint32_t *src = img + (size_t)((uint64_t)(y - oy) * ih / dh) * iw;
		for (unsigned x = 0; x < w; x++)
			row[x] = x < ox || x >= ox + dw ? 0 : src[(uint64_t)(x - ox) * iw / dw];
	}
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : IMAGE;
	unsigned iw, ih;
	uint32_t *img = load(path, &iw, &ih);
	char dev[32];
	int fd = -1;
	struct output o;

	if (!img) {
		fprintf(stderr, "bootscreen: no image (%s)\n", path);
		return 1;
	}
	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	for (int i = 0; i < 8 && fd < 0; i++) {
		snprintf(dev, sizeof(dev), "/dev/dri/card%d", i);
		fd = open(dev, O_RDWR | O_CLOEXEC);
		if (fd >= 0 && find_output(fd, &o) != 0) {
			close(fd);
			fd = -1;
		}
	}
	if (fd < 0) {
		fprintf(stderr, "bootscreen: no display\n");
		return 1;
	}
	unsigned w = o.mode.hdisplay, h = o.mode.vdisplay;
	struct drm_mode_create_dumb cd = { .width = w, .height = h, .bpp = 32 };
	if (drm(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) < 0) {
		fprintf(stderr, "bootscreen: %s: no buffer: %s\n", dev, strerror(errno));
		return 1;
	}
	struct drm_mode_fb_cmd fb = { .width = w, .height = h, .pitch = cd.pitch, .bpp = 32, .depth = 24,
				      .handle = cd.handle };
	struct drm_mode_map_dumb md = { .handle = cd.handle };
	void *map = MAP_FAILED;
	if (drm(fd, DRM_IOCTL_MODE_ADDFB, &fb) < 0 || drm(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0 ||
	    (map = mmap(NULL, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)md.offset)) == MAP_FAILED) {
		fprintf(stderr, "bootscreen: %s: no framebuffer: %s\n", dev, strerror(errno));
		return 1;
	}
	draw(map, cd.pitch, w, h, img, iw, ih);
	free(img);
	struct drm_mode_crtc sc = { .crtc_id = o.crtc, .fb_id = fb.fb_id, .set_connectors_ptr = (uintptr_t)&o.conn,
				    .count_connectors = 1, .mode = o.mode, .mode_valid = 1 };
	if (drm(fd, DRM_IOCTL_MODE_SETCRTC, &sc) < 0) {
		fprintf(stderr, "bootscreen: %s: the mode %ux%u refused: %s\n", dev, w, h, strerror(errno));
		return 1;
	}
	/* the image stays; the display is free for GEM.PRG (its open makes it master) */
	int dropped = ioctl(fd, DRM_IOCTL_DROP_MASTER, 0) == 0;
	fprintf(stderr, "bootscreen: %s %ux%u%s\n", dev, w, h, dropped ? "" : " (master kept)");

	/* until SIGTERM, another framebuffer on the CRTC (GEM.PRG's), or the time's up */
	struct timespec t = { 0, 250 * 1000 * 1000 };
	for (int n = 0; !stop && n < BOOTSCREEN_SECS * 4; n++) {
		struct drm_mode_crtc gc = { .crtc_id = o.crtc };
		if (drm(fd, DRM_IOCTL_MODE_GETCRTC, &gc) == 0 && gc.fb_id != fb.fb_id)
			break;
		nanosleep(&t, NULL);
	}
	return 0;				/* (the kernel frees the buffer; fbcon comes back if no one else is there) */
}
