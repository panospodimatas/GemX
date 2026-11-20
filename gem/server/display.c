/* GemX -- GEM.PRG's display: the screen every program draws in, shown through DRM/KMS (X5;
 * the NetBSD edition's display.c, N6b, plan D16).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The screen is a memfd of XRGB8888 (gemsys.c) with a page of dirty tiles after it: each
 * program's libvdi marks the tiles it draws in (vdi_mark), the cursor's too.  GEM.PRG copies the
 * marked tiles to the display (display_kms.c).  On Linux every display is a DRM device: a GPU's
 * driver, or simpledrm on the firmware's frame buffer (QEMU's, a machine before its GPU driver
 * loads) -- so there is one way, KMS, where the NetBSD edition had wscons' frame buffer beside it.  While GEM
 * runs, the Linux console of the terminal it runs on is in graphics mode (KD_GRAPHICS: fbcon
 * draws no text and no cursor over the screen) and gets text mode back when it ends.
 * $GEM_DISPLAY names a DRM device; none (a machine without one, the device not the person's, or
 * GEM_DISPLAY=none): the screen is drawn all the same, shown nowhere.
 */
#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "display.h"
#include "display_kms.h"

static int tty = -1;                /* the console in graphics mode while GEM shows the screen */

int display_open(unsigned *w, unsigned *h)
{
    const char *dev = getenv("GEM_DISPLAY");
    if (dev && !strcmp(dev, "none"))
        return -1;
    char name[32];
    if (!dev || !*dev) {
        /* the first card that modesets: the firmware's frame buffer (simpledrm) is card0 until a GPU's
         * driver takes the screen over, and that driver's card then has the next number (the Mac mini's
         * i915 is card1, mac0) */
        dev = "/dev/dri/card0";
        for (int n = 0; n < 8; n++) {
            snprintf(name, sizeof(name), "/dev/dri/card%d", n);
            if (access(name, F_OK) == 0 && kms_open(name, w, h) == 0) {
                dev = name;
                goto opened;
            }
        }
    }
    if (kms_open(dev, w, h) != 0) {
        printf("GEM: no display (%s): the screen is drawn, not shown\n", dev);
        return -1;
    }
opened:
    printf("GEM: display %s, %ux%u\n", dev, *w, *h);
    tty = open("/dev/tty", O_RDWR | O_CLOEXEC | O_NOCTTY);
    if (tty >= 0 && ioctl(tty, KDSETMODE, KD_GRAPHICS) < 0) {
        close(tty);                 /* not a virtual console (a pty, SSH): nothing to quiet */
        tty = -1;
    }
    return 0;
}

void display_close(void)
{
    kms_close();
    if (tty >= 0) {
        ioctl(tty, KDSETMODE, KD_TEXT);     /* the text console back */
        close(tty);
        tty = -1;
    }
}

int display_active(void)
{
    return kms_active();
}

int display_fd(void)
{
    return kms_fd();
}

void display_event(void)
{
    kms_event();
}

int display_copy(const uint8_t *src, unsigned w, unsigned h, unsigned pitch, struct gem_dirty *d, int all)
{
    return kms_active() ? kms_copy(src, w, h, pitch, d, all) : 0;
}
