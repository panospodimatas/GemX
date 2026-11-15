/* Gem-X -- GEM.PRG's display on DRM/KMS (GemBSD's N12; X5): every Linux display, a GPU's
 * driver or simpledrm on the firmware's frame buffer.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG is the DRM master: the first connected output at its preferred mode, two dumb buffers
 * of XRGB8888 scanned out in turn.  The marked tiles of the screen are copied into the buffer not
 * shown, with the tiles marked the frame before (the other buffer missed those), and the CRTC
 * flipped to it at the next vertical blank: no tearing, no copy while the display reads.  The
 * flip's end comes back as an event on the DRM descriptor, which GEM.PRG's loop waits on with its
 * other descriptors (display_fd, display_event); a copy waits for it.  When GEM.PRG ends, the
 * CRTC is given back as it was and the master dropped: the console comes back.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>
#include "display.h"
#include "display_kms.h"

struct kbuf {
    uint32_t handle, fb, pitch;
    uint64_t size;
    uint8_t *map;
};

static int fd = -1;
static uint32_t crtc_id, conn_id;
static drmModeModeInfo mode;
static drmModeCrtcPtr saved;            /* the CRTC as it was: given back at the end */
static struct kbuf buf[2];
static int front;                       /* the buffer shown */
static int pending;                     /* a flip asked, its event not yet come */
static int flips = 1;                   /* page flips work (else: one buffer, written as shown) */
static uint8_t *prev;                   /* the tiles copied into the front buffer last frame */
static size_t prev_n;

static int make_buffer(struct kbuf *b, unsigned w, unsigned h)
{
    struct drm_mode_create_dumb cd = { .width = w, .height = h, .bpp = 32 };
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) < 0)
        return -1;
    b->handle = cd.handle;
    b->pitch = cd.pitch;
    b->size = cd.size;
    uint32_t handles[4] = { cd.handle }, pitches[4] = { cd.pitch }, offsets[4] = { 0 };
    if (drmModeAddFB2(fd, w, h, DRM_FORMAT_XRGB8888, handles, pitches, offsets, &b->fb, 0) < 0 &&
        drmModeAddFB(fd, w, h, 24, 32, cd.pitch, cd.handle, &b->fb) < 0)
        return -1;
    struct drm_mode_map_dumb md = { .handle = cd.handle };
    if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0)
        return -1;
    b->map = mmap(NULL, (size_t)cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, (off_t)md.offset);
    if (b->map == MAP_FAILED) {
        b->map = NULL;
        return -1;
    }
    memset(b->map, 0, (size_t)cd.size);
    return 0;
}

static void free_buffer(struct kbuf *b)
{
    if (b->map)
        munmap(b->map, (size_t)b->size);
    if (b->fb)
        drmModeRmFB(fd, b->fb);
    if (b->handle) {
        struct drm_mode_destroy_dumb dd = { .handle = b->handle };
        drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
    }
    memset(b, 0, sizeof(*b));
}

/* the output: the first connected connector with modes, its preferred mode, a CRTC that can drive it */
static int choose(drmModeResPtr res)
{
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c)
            continue;
        if (c->connection != DRM_MODE_CONNECTED || c->count_modes == 0) {
            drmModeFreeConnector(c);
            continue;
        }
        mode = c->modes[0];
        for (int m = 0; m < c->count_modes; m++)
            if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED) {
                mode = c->modes[m];
                break;
            }
        conn_id = c->connector_id;
        crtc_id = 0;
        drmModeEncoderPtr e = c->encoder_id ? drmModeGetEncoder(fd, c->encoder_id) : NULL;
        if (e) {
            crtc_id = e->crtc_id;
            drmModeFreeEncoder(e);
        }
        for (int k = 0; !crtc_id && k < c->count_encoders; k++) {
            e = drmModeGetEncoder(fd, c->encoders[k]);
            if (!e)
                continue;
            for (int j = 0; j < res->count_crtcs; j++)
                if (e->possible_crtcs & (1u << j)) {
                    crtc_id = res->crtcs[j];
                    break;
                }
            drmModeFreeEncoder(e);
        }
        drmModeFreeConnector(c);
        if (crtc_id)
            return 0;
    }
    return -1;
}

int kms_open(const char *dev, unsigned *w, unsigned *h)
{
    fd = open(dev, O_RDWR | O_CLOEXEC);
    if (fd < 0)
        return -1;
    uint64_t dumb = 0;
    /* the first to open the device is its master; asking for it is root's alone on NetBSD's DRM (Linux 5.6's) */
    if (drmGetCap(fd, DRM_CAP_DUMB_BUFFER, &dumb) < 0 || !dumb || (!drmIsMaster(fd) && drmSetMaster(fd) < 0)) {
        printf("GEM: %s: no dumb buffers or not the DRM master (%s): not used\n", dev, strerror(errno));
        goto fail;
    }
    drmModeResPtr res = drmModeGetResources(fd);
    if (!res || choose(res) < 0) {
        printf("GEM: %s: no connected output\n", dev);
        if (res)
            drmModeFreeResources(res);
        goto fail;
    }
    drmModeFreeResources(res);
    *w = mode.hdisplay;
    *h = mode.vdisplay;
    if (make_buffer(&buf[0], *w, *h) < 0 || make_buffer(&buf[1], *w, *h) < 0) {
        printf("GEM: %s: no scan-out buffers of %ux%u (%s)\n", dev, *w, *h, strerror(errno));
        goto fail;
    }
    saved = drmModeGetCrtc(fd, crtc_id);
    if (drmModeSetCrtc(fd, crtc_id, buf[0].fb, 0, 0, &conn_id, 1, &mode) < 0) {
        printf("GEM: %s: the mode not set (%s)\n", dev, strerror(errno));
        goto fail;
    }
    front = 0;
    char *v = getenv("GEM_KMS_FLIP");
    flips = !(v && *v == '0');
    printf("GEM: display %s (DRM/KMS), %ux%u %uHz, connector %u, CRTC %u, %s\n", dev, *w, *h, mode.vrefresh,
           conn_id, crtc_id, flips ? "page flips" : "one buffer");
    return 0;
fail:
    kms_close();
    return -1;
}

void kms_close(void)
{
    if (fd < 0)
        return;
    if (saved) {
        if (saved->buffer_id)
            drmModeSetCrtc(fd, saved->crtc_id, saved->buffer_id, saved->x, saved->y, &conn_id, 1, &saved->mode);
        drmModeFreeCrtc(saved);
        saved = NULL;
    }
    free_buffer(&buf[0]);
    free_buffer(&buf[1]);
    drmDropMaster(fd);
    close(fd);
    fd = -1;
    free(prev);
    prev = NULL;
}

int kms_active(void)
{
    return fd >= 0 && buf[0].map != NULL;
}

int kms_fd(void)
{
    return fd;
}

static void flipped(int f, unsigned seq, unsigned sec, unsigned usec, void *data)
{
    (void)f; (void)seq; (void)sec; (void)usec; (void)data;
    pending = 0;
}

void kms_event(void)
{
    drmEventContext ev = { .version = 2, .page_flip_handler = flipped };
    drmHandleEvent(fd, &ev);
}

static void copy_rect(struct kbuf *b, const uint8_t *src, unsigned pitch, unsigned x0, unsigned y0, unsigned x1,
                      unsigned y1)
{
    for (unsigned y = y0; y < y1; y++)
        memcpy(b->map + (size_t)y * b->pitch + (size_t)x0 * 4, src + (size_t)y * pitch + (size_t)x0 * 4,
               (size_t)(x1 - x0) * 4);
}

int kms_copy(const uint8_t *src, unsigned w, unsigned h, unsigned pitch, struct gem_dirty *d, int all)
{
    if (!kms_active())
        return 0;
    if (pending)
        return 0;                           /* the last flip not yet shown: the tiles wait, marked */
    unsigned cw = w < mode.hdisplay ? w : mode.hdisplay, ch = h < mode.vdisplay ? h : mode.vdisplay;
    struct kbuf *b = &buf[flips ? !front : front];
    size_t n = d ? (size_t)d->cols * d->rows : 0;
    if (d && prev_n != n) {
        free(prev);
        prev = calloc(n ? n : 1, 1);
        prev_n = n;
        all = 1;
    }
    if (!all && d && __atomic_load_n(&d->hold, __ATOMIC_ACQUIRE))
        return 0;                           /* a program holds the screen: shown when it lets go, whole */
    int count = 0;
    if (all || !d) {
        copy_rect(b, src, pitch, 0, 0, cw, ch);
        if (d) {
            memset(d->tile, 0, n);
            memset(prev, 1, n);             /* the other buffer: all of it next time */
        }
        count = 1;
    } else {
        for (unsigned r = 0; r < d->rows; r++)
            for (unsigned c = 0; c < d->cols; c++) {
                size_t i = (size_t)r * d->cols + c;
                uint8_t now = __atomic_load_n(&d->tile[i], __ATOMIC_ACQUIRE);
                if (now)
                    __atomic_store_n(&d->tile[i], 0, __ATOMIC_RELEASE);
                if (!now && !(flips && prev[i])) {
                    prev[i] = 0;
                    continue;
                }
                prev[i] = now;              /* this frame's, for the other buffer next frame */
                unsigned x0 = c * d->tile_w, y0 = r * d->tile_h;
                unsigned x1 = x0 + d->tile_w < cw ? x0 + d->tile_w : cw;
                unsigned y1 = y0 + d->tile_h < ch ? y0 + d->tile_h : ch;
                if (x0 < x1 && y0 < y1)
                    copy_rect(b, src, pitch, x0, y0, x1, y1);
                if (now)
                    count++;
            }
        if (!count) {
            /* nothing new: the other buffer brought up to date with the last frame's tiles, no flip */
            return 0;
        }
    }
    if (flips) {
        if (drmModePageFlip(fd, crtc_id, b->fb, DRM_MODE_PAGE_FLIP_EVENT, NULL) == 0) {
            pending = 1;
            front = !front;
        } else {
            printf("GEM: page flip refused (%s): one buffer from now on\n", strerror(errno));
            flips = 0;
            copy_rect(&buf[front], src, pitch, 0, 0, cw, ch);
        }
    }
    return count;
}
