/* drmt.c - what the DRM device says to GEM.PRG's display code, step by step (X5b diagnosis)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * drmt [DEVICE]: opens it, asks for dumb buffers, whether this is the master, and the resources
 * (connectors, CRTCs); one line each, with errno where a call fails.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

int main(int argc, char **argv)
{
	const char *dev = argc > 1 ? argv[1] : "/dev/dri/card0";
	int fd = open(dev, O_RDWR | O_CLOEXEC);
	uint64_t dumb = 0;

	printf("DRMT open %s: %d (%s)\n", dev, fd, fd < 0 ? strerror(errno) : "ok");
	if (fd < 0)
		return 1;
	drmVersionPtr v = drmGetVersion(fd);
	printf("DRMT driver %s\n", v ? v->name : "(none)");
	errno = 0;
	int r = drmGetCap(fd, DRM_CAP_DUMB_BUFFER, &dumb);
	printf("DRMT dumb buffers: %d, value %llu (%s)\n", r, (unsigned long long)dumb, r ? strerror(errno) : "ok");
	errno = 0;
	printf("DRMT master: %d (%s)\n", drmIsMaster(fd), strerror(errno));
	errno = 0;
	r = drmSetMaster(fd);
	printf("DRMT set master: %d (%s)\n", r, r ? strerror(errno) : "ok");
	drmModeResPtr res = drmModeGetResources(fd);
	printf("DRMT resources: %s, %d connectors, %d crtcs\n", res ? "yes" : strerror(errno), res ? res->count_connectors : 0,
	       res ? res->count_crtcs : 0);
	for (int i = 0; res && i < res->count_connectors; i++) {
		drmModeConnectorPtr c = drmModeGetConnector(fd, res->connectors[i]);
		printf("DRMT connector %d: %s, %d modes\n", i, c && c->connection == DRM_MODE_CONNECTED ? "connected" : "not connected",
		       c ? c->count_modes : 0);
	}
	return 0;
}
