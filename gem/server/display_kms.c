/* GemX -- GEM.PRG's display on DRM/KMS (the NetBSD edition's N12; X5): every Linux display, a GPU's
 * driver or simpledrm on the firmware's frame buffer.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GEM.PRG is the DRM master: the first connected output at the mode the person chose in Settings (SCREEN.INF)
 * or else its preferred one, never under 800x600; two dumb buffers
 * of XRGB8888 scanned out in turn.  The marked tiles of the screen are copied into the buffer not
 * shown, with the tiles marked the frame before (the other buffer missed those), and the CRTC
 * flipped to it at the next vertical blank: no tearing, no copy while the display reads.  The
 * flip's end comes back as an event on the DRM descriptor, which GEM.PRG's loop waits on with its
 * other descriptors (display_fd, display_event); a copy waits for it.  When GEM.PRG ends, the
 * CRTC is given back as it was and the master dropped: the console comes back.
 *
 * X7: atomic modesetting where the driver has it (every current one): the CRTC's primary plane
 * (universal planes), the mode set by one commit with a mode blob, each frame a non-blocking commit
 * of the plane's framebuffer; the legacy calls when not (GEM_KMS_ATOMIC=0 asks for them).  The
 * CRTC's cursor and overlay planes are counted: the GPU compositor's (D28) and a hardware cursor's.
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

/* what the CRTC shows now (the boot screen, init/bootscreen.c) copied into both buffers: the screen
 * stays as it was until GEM.PRG's first frame, no black one when the mode is set.  The master may
 * read another client's framebuffer (GETFB's handle); a format not XRGB/ARGB8888 is left black. */
static void keep_screen(unsigned w, unsigned h)
{
    if (!saved || !saved->buffer_id)
        return;
    drmModeFBPtr f = drmModeGetFB(fd, saved->buffer_id);
    if (!f)
        return;
    if (f->handle && f->bpp == 32 && f->depth >= 24) {
        struct drm_mode_map_dumb md = { .handle = f->handle };
        size_t len = (size_t)f->pitch * f->height;
        uint8_t *src = drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) < 0 ? MAP_FAILED :
                       mmap(NULL, len, PROT_READ, MAP_SHARED, fd, (off_t)md.offset);
        if (src != MAP_FAILED) {
            unsigned cw = f->width < w ? f->width : w, ch = f->height < h ? f->height : h;
            for (int k = 0; k < 2; k++)
                for (unsigned y = 0; y < ch; y++)
                    memcpy(buf[k].map + (size_t)y * buf[k].pitch, src + (size_t)y * f->pitch, (size_t)cw * 4);
            munmap(src, len);
        }
    }
    if (f->handle)
        drmCloseBufferHandle(fd, f->handle);
    drmModeFreeFB(f);
}

/* ---- atomic modesetting (X7): the CRTC's primary plane and the properties a commit sets ---------------- */

static int atomic;                      /* commits are atomic (else the legacy calls: SetCrtc, PageFlip) */
static uint32_t plane_id, mode_blob;
static struct { uint32_t conn_crtc, crtc_mode, crtc_active, fb, crtc, sx, sy, sw, sh, cx, cy, cw, ch; } prop;
static int planes_n[3];                 /* overlay, primary, cursor planes the CRTC may use */

/* the id of the property name of the object id (its type t); 0 when it has none */
static uint32_t prop_id(uint32_t id, uint32_t t, const char *name)
{
    drmModeObjectPropertiesPtr ps = drmModeObjectGetProperties(fd, id, t);
    uint32_t r = 0;
    for (uint32_t i = 0; ps && i < ps->count_props && !r; i++) {
        drmModePropertyPtr p = drmModeGetProperty(fd, ps->props[i]);
        if (p && !strcmp(p->name, name))
            r = p->prop_id;
        drmModeFreeProperty(p);
    }
    drmModeFreeObjectProperties(ps);
    return r;
}

/* the plane's type (DRM_PLANE_TYPE_*), -1 when not said */
static int plane_type(uint32_t id)
{
    drmModeObjectPropertiesPtr ps = drmModeObjectGetProperties(fd, id, DRM_MODE_OBJECT_PLANE);
    int r = -1;
    for (uint32_t i = 0; ps && i < ps->count_props && r < 0; i++) {
        drmModePropertyPtr p = drmModeGetProperty(fd, ps->props[i]);
        if (p && !strcmp(p->name, "type"))
            r = (int)ps->prop_values[i];
        drmModeFreeProperty(p);
    }
    drmModeFreeObjectProperties(ps);
    return r;
}

/* atomic commits possible: the client's caps, the CRTC's primary plane, every property found */
static int atomic_setup(drmModeResPtr res)
{
    int idx = -1;
    char *v = getenv("GEM_KMS_ATOMIC");
    if ((v && *v == '0') || drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) ||
        drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1))
        return 0;
    for (int j = 0; j < res->count_crtcs; j++)
        if (res->crtcs[j] == crtc_id)
            idx = j;
    drmModePlaneResPtr pr = drmModeGetPlaneResources(fd);
    for (uint32_t i = 0; pr && idx >= 0 && i < pr->count_planes; i++) {
        drmModePlanePtr p = drmModeGetPlane(fd, pr->planes[i]);
        if (p && (p->possible_crtcs & (1u << idx))) {
            int t = plane_type(p->plane_id);
            if (t >= 0 && t < 3)
                planes_n[t]++;
            if (t == DRM_PLANE_TYPE_PRIMARY && !plane_id)
                plane_id = p->plane_id;
        }
        drmModeFreePlane(p);
    }
    drmModeFreePlaneResources(pr);
    if (!plane_id)
        return 0;
    prop.conn_crtc = prop_id(conn_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID");
    prop.crtc_mode = prop_id(crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID");
    prop.crtc_active = prop_id(crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE");
    const char *names[] = { "FB_ID", "CRTC_ID", "SRC_X", "SRC_Y", "SRC_W", "SRC_H", "CRTC_X", "CRTC_Y", "CRTC_W", "CRTC_H" };
    uint32_t *ids[] = { &prop.fb, &prop.crtc, &prop.sx, &prop.sy, &prop.sw, &prop.sh, &prop.cx, &prop.cy, &prop.cw, &prop.ch };
    for (int k = 0; k < 10; k++)
        if (!(*ids[k] = prop_id(plane_id, DRM_MODE_OBJECT_PLANE, names[k])))
            return 0;
    return prop.conn_crtc && prop.crtc_mode && prop.crtc_active;
}

/* the plane shows fb: with the mode set (modeset) or a flip at the next vertical blank, its event asked */
static int atomic_commit(uint32_t fb, int modeset)
{
    drmModeAtomicReqPtr r = drmModeAtomicAlloc();
    if (!r)
        return -1;
    if (modeset) {
        drmModeAtomicAddProperty(r, conn_id, prop.conn_crtc, crtc_id);
        drmModeAtomicAddProperty(r, crtc_id, prop.crtc_mode, mode_blob);
        drmModeAtomicAddProperty(r, crtc_id, prop.crtc_active, 1);
        drmModeAtomicAddProperty(r, plane_id, prop.crtc, crtc_id);
        drmModeAtomicAddProperty(r, plane_id, prop.sx, 0);
        drmModeAtomicAddProperty(r, plane_id, prop.sy, 0);
        drmModeAtomicAddProperty(r, plane_id, prop.sw, (uint64_t)mode.hdisplay << 16);
        drmModeAtomicAddProperty(r, plane_id, prop.sh, (uint64_t)mode.vdisplay << 16);
        drmModeAtomicAddProperty(r, plane_id, prop.cx, 0);
        drmModeAtomicAddProperty(r, plane_id, prop.cy, 0);
        drmModeAtomicAddProperty(r, plane_id, prop.cw, mode.hdisplay);
        drmModeAtomicAddProperty(r, plane_id, prop.ch, mode.vdisplay);
    }
    drmModeAtomicAddProperty(r, plane_id, prop.fb, fb);
    int ret = drmModeAtomicCommit(fd, r, modeset ? DRM_MODE_ATOMIC_ALLOW_MODESET :
                                  DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_ATOMIC_NONBLOCK, NULL);
    drmModeAtomicFree(r);
    return ret;
}

/* the mode the person chose (the Desktop's Settings, Screen: ~/.config/gemx/SCREEN.INF's "mode = WxH"), or
 * GEM_MODE's (WxH, the gates'); 0 when none */
static int wanted(unsigned *w, unsigned *h)
{
    const char *v = getenv("GEM_MODE");
    if (v && sscanf(v, "%ux%u", w, h) == 2)
        return 1;
    char path[512], l[128];
    const char *home = getenv("HOME");
    snprintf(path, sizeof(path), "%s/.config/gemx/SCREEN.INF", home && *home ? home : "");
    FILE *f = fopen(path, "r");
    int r = 0;
    while (f && !r && fgets(l, sizeof(l), f)) {
        char *e = strchr(l, '=');
        if (!strncmp(l, "mode", 4) && e && sscanf(e + 1, " %ux%u", w, h) == 2)
            r = 1;
    }
    if (f)
        fclose(f);
    return r;
}

/* the connector's mode: the one chosen when the output has it, else its preferred; never smaller than
 * 800x600 (the user, 2026-11-23), the smallest of the output's modes at least that size taking its place */
#define MODE_MIN_W      800
#define MODE_MIN_H      600
static void pick_mode(drmModeConnectorPtr c)
{
    mode = c->modes[0];
    for (int m = 0; m < c->count_modes; m++)
        if (c->modes[m].type & DRM_MODE_TYPE_PREFERRED) {
            mode = c->modes[m];
            break;
        }
    unsigned w, h;
    if (wanted(&w, &h)) {
        int m = 0;
        while (m < c->count_modes && (c->modes[m].hdisplay != w || c->modes[m].vdisplay != h))
            m++;
        if (m < c->count_modes)             /* the modes come preferred first, then the higher refresh */
            mode = c->modes[m];
        else
            printf("GEM: the chosen mode %ux%u not among the output's %d: its preferred\n", w, h, c->count_modes);
    }
    if (mode.hdisplay < MODE_MIN_W || mode.vdisplay < MODE_MIN_H) {
        int best = -1;
        for (int m = 0; m < c->count_modes; m++)
            if (c->modes[m].hdisplay >= MODE_MIN_W && c->modes[m].vdisplay >= MODE_MIN_H &&
                (best < 0 || (unsigned)c->modes[m].hdisplay * c->modes[m].vdisplay <
                             (unsigned)c->modes[best].hdisplay * c->modes[best].vdisplay))
                best = m;
        if (best >= 0) {
            printf("GEM: %ux%u under the least, %ux%u: %ux%u\n", mode.hdisplay, mode.vdisplay, MODE_MIN_W,
                   MODE_MIN_H, c->modes[best].hdisplay, c->modes[best].vdisplay);
            mode = c->modes[best];
        }
    }
}

/* the output: the first connected connector with modes, its mode (pick_mode), a CRTC that can drive it */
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
        pick_mode(c);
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
    /* the first to open the device is its master; asking for it is root's alone on older kernels' DRM (Linux 5.6's) */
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
    atomic = atomic_setup(res);
    drmModeFreeResources(res);
    *w = mode.hdisplay;
    *h = mode.vdisplay;
    if (make_buffer(&buf[0], *w, *h) < 0 || make_buffer(&buf[1], *w, *h) < 0) {
        printf("GEM: %s: no scan-out buffers of %ux%u (%s)\n", dev, *w, *h, strerror(errno));
        goto fail;
    }
    saved = drmModeGetCrtc(fd, crtc_id);
    keep_screen(*w, *h);
    if (atomic && (drmModeCreatePropertyBlob(fd, &mode, sizeof(mode), &mode_blob) || atomic_commit(buf[0].fb, 1))) {
        printf("GEM: %s: the atomic mode set refused (%s): the legacy calls\n", dev, strerror(errno));
        atomic = 0;
    }
    if (!atomic && drmModeSetCrtc(fd, crtc_id, buf[0].fb, 0, 0, &conn_id, 1, &mode) < 0) {
        printf("GEM: %s: the mode not set (%s)\n", dev, strerror(errno));
        goto fail;
    }
    front = 0;
    char *v = getenv("GEM_KMS_FLIP");
    flips = !(v && *v == '0');
    printf("GEM: display %s (DRM/KMS), %ux%u %uHz, connector %u, CRTC %u, %s\n", dev, *w, *h, mode.vrefresh,
           conn_id, crtc_id, flips ? "page flips" : "one buffer");
    if (atomic)
        printf("GEM: atomic modesetting, primary plane %u; the CRTC's planes: %d primary, %d overlay, %d cursor\n",
               plane_id, planes_n[DRM_PLANE_TYPE_PRIMARY], planes_n[DRM_PLANE_TYPE_OVERLAY],
               planes_n[DRM_PLANE_TYPE_CURSOR]);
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
    if (mode_blob)
        drmModeDestroyPropertyBlob(fd, mode_blob);
    mode_blob = plane_id = 0;
    atomic = 0;
    memset(planes_n, 0, sizeof(planes_n));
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
        if ((atomic ? atomic_commit(b->fb, 0) : drmModePageFlip(fd, crtc_id, b->fb, DRM_MODE_PAGE_FLIP_EVENT, NULL)) == 0) {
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
