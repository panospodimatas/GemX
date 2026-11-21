/*
 * bootscreen.c - GemX's boot screen: /System/share/boot/boot.img on the display while the machine starts
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * INIT starts it first thing (its /dev and /proc up), on the firmware's framebuffer (simpledrm's card0);
 * when the GPU's driver takes the display over (i915's card1 on the Mac mini, virtio-gpu on QEMU: simpledrm
 * unplugged), bootscreen draws again on the new card.  With fbcon's deferred takeover and no text on the
 * screen (mkdisk.screen_options), the firmware's picture stays until GemX's is up.  INIT ends it with
 * SIGTERM at "ready" when GEM is off.  With GEM on, GEM.PRG takes the display from it: bootscreen gives
 * up DRM's master as soon as the image is up -- the image stays on the screen, and the next program to
 * open the card (GEM.PRG, the person's) becomes master -- and it ends by itself once the CRTC shows
 * another framebuffer, or after BOOTSCREEN_SECS.  At INIT's start it also says on the console what GemX's
 * boot program did before the kernel (boot/gemxboot.c's variable GemXBoot: the picture's screen, the kernel).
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
#include <sys/mount.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <zlib.h>

#define IMAGE		"/System/share/boot/boot.img"
#define BOOTSCREEN_SECS	180		/* at most: GEM.PRG normally takes the screen well before */
#define WAIT_SECS	30		/* for a card at start, and for the GPU's after the firmware's went */
#define TICKS		50		/* looks per second: for a card, at the screen */
#define EFIVARS		"/sys/firmware/efi/efivars"
#define BOOT_NOTE	EFIVARS "/GemXBoot-8a3c51e2-4d6b-4f0e-9b27-31c6e45a70d8"	/* boot/gemxboot.c's */

/* the boot program's word (boot/gemxboot.c: the picture drawn before the kernel, the kernel it started)
 * on the console; efivarfs mounted as the updater mounts it when it is not yet */
static void boot_note(void)
{
	char buf[320];
	int fd = open(BOOT_NOTE, O_RDONLY | O_CLOEXEC);

	if (fd < 0 && errno == ENOENT &&
	    mount("efivarfs", EFIVARS, "efivarfs", MS_NOSUID | MS_NODEV | MS_NOEXEC, NULL) == 0)
		fd = open(BOOT_NOTE, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		fprintf(stderr, "bootscreen: no word from GemX's boot program (%s)\n", strerror(errno));
		return;
	}
	ssize_t n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n > 4) {				/* (efivarfs: the attributes' 4 bytes, then the data) */
		buf[n] = 0;
		fprintf(stderr, "bootscreen: the boot program: %s\n", buf + 4);
	}
}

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
	/* first the CRTC already lit -- the firmware's mode, which simpledrm shows and the GPU's driver keeps
	 * (i915 reads it back) -- and a connector on it, asked without a probe (count_modes 1: the kernel
	 * answers from what it knows; 0 would make it read every port's EDID, hundreds of ms on the Mac
	 * mini's DisplayPort and HDMI): the picture then goes up as a new buffer in the same mode, no mode set
	 * and so no black frame, as soon as the card is there */
	for (unsigned j = 0; j < res.count_crtcs; j++) {
		struct drm_mode_crtc gc = { .crtc_id = crtcs[j] };
		if (drm(fd, DRM_IOCTL_MODE_GETCRTC, &gc) < 0 || !gc.mode_valid || !gc.mode.hdisplay || !gc.mode.vdisplay)
			continue;
		for (unsigned i = 0; i < res.count_connectors; i++) {
			struct drm_mode_modeinfo one;
			struct drm_mode_get_connector c = { .connector_id = conns[i], .count_modes = 1,
							    .modes_ptr = (uintptr_t)&one };
			if (drm(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c) < 0 || !c.encoder_id)
				continue;
			struct drm_mode_get_encoder e = { .encoder_id = c.encoder_id };
			if (drm(fd, DRM_IOCTL_MODE_GETENCODER, &e) == 0 && e.crtc_id == crtcs[j]) {
				o->conn = c.connector_id;
				o->crtc = crtcs[j];
				o->mode = gc.mode;
				return 0;
			}
		}
	}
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
	unsigned *col = malloc((size_t)dw * sizeof(*col));	/* each column's source column, once (no division per pixel) */

	for (unsigned x = 0; col && x < dw; x++)
		col[x] = (unsigned)((uint64_t)x * iw / dw);
	for (unsigned y = 0; y < h; y++) {
		uint32_t *row = (uint32_t *)((char *)dst + (size_t)y * pitch);
		if (y < oy || y >= oy + dh) {
			memset(row, 0, (size_t)w * 4);
			continue;
		}
		const uint32_t *src = img + (size_t)((uint64_t)(y - oy) * ih / dh) * iw;
		memset(row, 0, (size_t)ox * 4);
		for (unsigned x = 0; x < dw; x++)
			row[ox + x] = src[col ? col[x] : (unsigned)((uint64_t)x * iw / dw)];
		memset(row + ox + dw, 0, (size_t)(w - ox - dw) * 4);
	}
	free(col);
}

struct shown {
	int fd;
	uint32_t crtc, fb;
	char dev[32];
};

/* the image on the first card with a display: 0, or -1 (none now) */
static int show(const uint32_t *img, unsigned iw, unsigned ih, struct shown *sh)
{
	struct output o;
	int fd = -1;

	for (int i = 0; i < 8 && fd < 0; i++) {
		snprintf(sh->dev, sizeof(sh->dev), "/dev/dri/card%d", i);
		fd = open(sh->dev, O_RDWR | O_CLOEXEC);
		if (fd >= 0 && find_output(fd, &o) != 0) {
			close(fd);
			fd = -1;
		}
	}
	if (fd < 0)
		return -1;
	unsigned w = o.mode.hdisplay, h = o.mode.vdisplay;
	struct drm_mode_create_dumb cd = { .width = w, .height = h, .bpp = 32 };
	struct drm_mode_fb_cmd fb = { .width = w, .height = h, .bpp = 32, .depth = 24 };
	struct drm_mode_map_dumb md = { 0 };
	void *map = MAP_FAILED;
	if (drm(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) < 0)
		goto fail;
	fb.pitch = cd.pitch;
	fb.handle = md.handle = cd.handle;
	if (drm(fd, DRM_IOCTL_MODE_ADDFB, &fb) < 0 || drm(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0 ||
	    (map = mmap(NULL, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)md.offset)) == MAP_FAILED)
		goto fail;
	draw(map, cd.pitch, w, h, img, iw, ih);
	munmap(map, cd.size);
	struct drm_mode_crtc sc = { .crtc_id = o.crtc, .fb_id = fb.fb_id, .set_connectors_ptr = (uintptr_t)&o.conn,
				    .count_connectors = 1, .mode = o.mode, .mode_valid = 1 };
	if (drm(fd, DRM_IOCTL_MODE_SETCRTC, &sc) < 0)
		goto fail;
	/* the image stays; the display is free for GEM.PRG (its open makes it master) */
	int dropped = ioctl(fd, DRM_IOCTL_DROP_MASTER, 0) == 0;
	fprintf(stderr, "bootscreen: %s %ux%u%s\n", sh->dev, w, h, dropped ? "" : " (master kept)");
	sh->fd = fd;
	sh->crtc = o.crtc;
	sh->fb = fb.fb_id;
	return 0;
fail:
	if (errno == ENODEV)	/* unplugged while drawing: simpledrm gave way to the GPU's driver (the next card) */
		fprintf(stderr, "bootscreen: %s gave way to the GPU's driver\n", sh->dev);
	else
		fprintf(stderr, "bootscreen: %s %ux%u refused: %s\n", sh->dev, w, h, strerror(errno));
	close(fd);
	return -1;
}

int main(int argc, char **argv)
{
	const char *path = argc > 1 ? argv[1] : IMAGE;
	unsigned iw, ih;
	uint32_t *img = load(path, &iw, &ih);
	struct shown sh = { .fd = -1 };
	struct timespec tick = { 0, 1000 * 1000 * 1000 / TICKS };	/* (a new card seen within 20 ms) */
	int waited = 0;

	if (!img) {
		fprintf(stderr, "bootscreen: no image (%s)\n", path);
		return 1;
	}
	signal(SIGTERM, on_term);
	signal(SIGINT, on_term);
	if (argc < 2 && getuid() == 0)		/* INIT's start (a person's run: the picture alone) */
		boot_note();
	for (int n = 0; !stop && n < BOOTSCREEN_SECS * TICKS; n++) {
		if (sh.fd < 0) {
			/* no card yet, or the firmware's went (the GPU's driver taking over): the next one */
			if (show(img, iw, ih, &sh) != 0) {
				if (++waited > WAIT_SECS * TICKS)
					break;
				nanosleep(&tick, NULL);
				continue;
			}
			waited = 0;
		}
		struct drm_mode_crtc gc = { .crtc_id = sh.crtc };
		if (drm(sh.fd, DRM_IOCTL_MODE_GETCRTC, &gc) < 0) {
			if (errno == ENODEV) {		/* unplugged: simpledrm gave way to the GPU's driver */
				close(sh.fd);
				sh.fd = -1;
				continue;
			}
		} else if (gc.fb_id != sh.fb) {
			break;				/* GEM.PRG's (or the console's) on the screen now */
		}
		nanosleep(&tick, NULL);
	}
	if (sh.fd < 0 && !stop)
		fprintf(stderr, "bootscreen: no display\n");
	free(img);
	return 0;				/* (the kernel frees the buffer; fbcon comes back if no one else is there) */
}
