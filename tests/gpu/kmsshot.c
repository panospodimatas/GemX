/* kmsshot - the NetBSD edition's N12: the picture a CRTC is scanning out, as a PPM on stdout (root: the
 * framebuffer's handle is given to the master or to root alone).  What the display really shows,
 * whoever drew it: GEM.PRG's KMS buffers, NetBSD's console.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   kmsshot [/dev/dri/card0] > shot.ppm
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(int argc, char **argv)
{
    const char *dev = argc > 1 ? argv[1] : "/dev/dri/card0";
    int fd = open(dev, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        fprintf(stderr, "kmsshot: %s: %s\n", dev, strerror(errno));
        return 1;
    }
    drmModeResPtr res = drmModeGetResources(fd);
    if (!res) {
        fprintf(stderr, "kmsshot: no KMS resources\n");
        return 1;
    }
    for (int i = 0; i < res->count_crtcs; i++) {
        drmModeCrtcPtr c = drmModeGetCrtc(fd, res->crtcs[i]);
        if (!c || !c->buffer_id || !c->mode_valid)
            continue;
        drmModeFBPtr fb = drmModeGetFB(fd, c->buffer_id);
        if (!fb || !fb->handle) {
            fprintf(stderr, "kmsshot: framebuffer %u: no handle (%s)\n", c->buffer_id, strerror(errno));
            return 1;
        }
        struct drm_mode_map_dumb md = { .handle = fb->handle };
        if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0) {
            fprintf(stderr, "kmsshot: framebuffer %u: not a dumb buffer (%s)\n", c->buffer_id, strerror(errno));
            return 1;
        }
        size_t size = (size_t)fb->pitch * fb->height;
        uint8_t *p = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, (off_t)md.offset);
        if (p == MAP_FAILED) {
            fprintf(stderr, "kmsshot: not mapped: %s\n", strerror(errno));
            return 1;
        }
        fprintf(stderr, "kmsshot: CRTC %u, framebuffer %u, %ux%u, %u bits\n", c->crtc_id, fb->fb_id, fb->width,
                fb->height, fb->bpp);
        printf("P6\n%u %u\n255\n", fb->width, fb->height);
        uint8_t *row = malloc((size_t)fb->width * 3);
        for (unsigned y = 0; y < fb->height; y++) {
            const uint32_t *s = (const uint32_t *)(const void *)(p + (size_t)y * fb->pitch);
            for (unsigned x = 0; x < fb->width; x++) {
                row[x * 3] = (uint8_t)(s[x] >> 16);
                row[x * 3 + 1] = (uint8_t)(s[x] >> 8);
                row[x * 3 + 2] = (uint8_t)s[x];
            }
            fwrite(row, 3, fb->width, stdout);
        }
        return 0;
    }
    fprintf(stderr, "kmsshot: no CRTC scanning out\n");
    return 1;
}
