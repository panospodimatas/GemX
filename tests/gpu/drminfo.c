/* drminfo - the NetBSD edition's N12: what the kernel's DRM gives on this machine: the driver, the connectors and
 * their modes, the CRTCs and planes, whether dumb buffers, PRIME and page flips are there.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   drminfo [/dev/dri/card0]
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>

static const char *conn_name(uint32_t t)
{
    static const char *n[] = {"Unknown", "VGA", "DVI-I", "DVI-D", "DVI-A", "Composite", "S-Video", "LVDS",
                              "Component", "9PinDIN", "DisplayPort", "HDMI-A", "HDMI-B", "TV", "eDP", "Virtual",
                              "DSI", "DPI", "Writeback", "SPI", "USB"};
    return t < sizeof n / sizeof n[0] ? n[t] : "?";
}

int main(int argc, char **argv)
{
    const char *dev = argc > 1 ? argv[1] : "/dev/dri/card0";
    int fd = open(dev, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        printf("drminfo: %s: %s\n", dev, strerror(errno));
        return 1;
    }
    drmVersionPtr v = drmGetVersion(fd);
    if (!v) {
        printf("drminfo: %s: no DRM version (%s)\n", dev, strerror(errno));
        return 1;
    }
    printf("driver %s %d.%d.%d (%s, %s)\n", v->name, v->version_major, v->version_minor,
           v->version_patchlevel, v->date, v->desc);
    drmFreeVersion(v);
    char *bus = drmGetBusid(fd);
    printf("bus id %s\n", bus ? bus : "-");
    drmDevicePtr devp;
    if (drmGetDevice2(fd, 0, &devp) == 0) {
        if (devp->bustype == DRM_BUS_PCI)
            printf("PCI %04x:%04x at %02x:%02x.%d\n", devp->deviceinfo.pci->vendor_id,
                   devp->deviceinfo.pci->device_id, devp->businfo.pci->bus, devp->businfo.pci->dev,
                   devp->businfo.pci->func);
        else
            printf("device: bus type %d\n", devp->bustype);
        drmFreeDevice(&devp);
    } else
        printf("drmGetDevice2: %s\n", strerror(errno));
    static const struct { uint64_t cap; const char *name; } caps[] = {
        {DRM_CAP_DUMB_BUFFER, "dumb buffers"}, {DRM_CAP_VBLANK_HIGH_CRTC, "vblank high crtc"},
        {DRM_CAP_DUMB_PREFERRED_DEPTH, "dumb preferred depth"}, {DRM_CAP_DUMB_PREFER_SHADOW, "dumb prefer shadow"},
        {DRM_CAP_PRIME, "PRIME"}, {DRM_CAP_TIMESTAMP_MONOTONIC, "monotonic timestamps"},
        {DRM_CAP_ASYNC_PAGE_FLIP, "async page flip"}, {DRM_CAP_CURSOR_WIDTH, "cursor width"},
        {DRM_CAP_CURSOR_HEIGHT, "cursor height"}, {DRM_CAP_ADDFB2_MODIFIERS, "addfb2 modifiers"},
        {DRM_CAP_SYNCOBJ, "syncobj"}, {DRM_CAP_CRTC_IN_VBLANK_EVENT, "crtc in vblank event"}};
    for (unsigned i = 0; i < sizeof caps / sizeof caps[0]; i++) {
        uint64_t val = 0;
        int r = drmGetCap(fd, caps[i].cap, &val);
        printf("cap %-22s %s%llu\n", caps[i].name, r ? "(error) " : "", (unsigned long long)val);
    }
    printf("set master: %s\n", drmSetMaster(fd) == 0 ? "yes" : strerror(errno));
    printf("universal planes: %s, atomic: %s\n",
           drmSetClientCap(fd, DRM_CLIENT_CAP_UNIVERSAL_PLANES, 1) == 0 ? "yes" : strerror(errno),
           drmSetClientCap(fd, DRM_CLIENT_CAP_ATOMIC, 1) == 0 ? "yes" : strerror(errno));
    drmModeResPtr res = drmModeGetResources(fd);
    if (!res) {
        printf("drmModeGetResources: %s\n", strerror(errno));
        return 1;
    }
    printf("%d CRTCs, %d encoders, %d connectors, %d framebuffers; size %ux%u..%ux%u\n", res->count_crtcs,
           res->count_encoders, res->count_connectors, res->count_fbs, res->min_width, res->min_height,
           res->max_width, res->max_height);
    for (int i = 0; i < res->count_connectors; i++) {
        drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
        if (!c)
            continue;
        printf("connector %u %s-%u: %s, %umm x %umm, encoder %u, %d modes\n", c->connector_id,
               conn_name(c->connector_type), c->connector_type_id,
               c->connection == DRM_MODE_CONNECTED ? "connected" :
               c->connection == DRM_MODE_DISCONNECTED ? "disconnected" : "unknown",
               c->mmWidth, c->mmHeight, c->encoder_id, c->count_modes);
        for (int m = 0; m < c->count_modes && m < 6; m++)
            printf("   %s %uHz%s\n", c->modes[m].name, c->modes[m].vrefresh,
                   c->modes[m].type & DRM_MODE_TYPE_PREFERRED ? " preferred" : "");
        drmModeFreeConnector(c);
    }
    for (int i = 0; i < res->count_crtcs; i++) {
        drmModeCrtcPtr c = drmModeGetCrtc(fd, res->crtcs[i]);
        if (c) {
            printf("crtc %u: fb %u, %ux%u at %u,%u%s\n", c->crtc_id, c->buffer_id, c->width, c->height, c->x, c->y,
                   c->mode_valid ? " (mode set)" : "");
            drmModeFreeCrtc(c);
        }
    }
    drmModePlaneResPtr pr = drmModeGetPlaneResources(fd);
    if (pr) {
        printf("%u planes\n", pr->count_planes);
        drmModeFreePlaneResources(pr);
    }
    /* a dumb buffer, mapped */
    struct drm_mode_create_dumb cd = {.width = 1920, .height = 1080, .bpp = 32};
    if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) == 0) {
        printf("dumb buffer: handle %u, pitch %u, size %llu\n", cd.handle, cd.pitch, (unsigned long long)cd.size);
        uint32_t fb;
        uint32_t handles[4] = {cd.handle}, pitches[4] = {cd.pitch}, offsets[4] = {0};
        printf("addfb2 XRGB8888: %s\n", drmModeAddFB2(fd, 1920, 1080, DRM_FORMAT_XRGB8888, handles, pitches, offsets,
                                                       &fb, 0) == 0 ? "yes" : strerror(errno));
        int prime = -1;
        printf("PRIME export: %s\n", drmPrimeHandleToFD(fd, cd.handle, DRM_CLOEXEC | DRM_RDWR, &prime) == 0 ?
               "yes" : strerror(errno));
        struct drm_mode_map_dumb md = {.handle = cd.handle};
        printf("map dumb: %s\n", drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md) == 0 ? "yes" : strerror(errno));
    } else
        printf("create dumb: %s\n", strerror(errno));
    drmModeFreeResources(res);
    return 0;
}
