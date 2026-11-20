/* GemX -- what FlyDials took from Pure C's libraries and its own once
 * (D86), in its Pure C ints: vqt_devinfo knows the screen; vq_gdos says
 * GDOS is there (the fonts at any size).  The bare-metal edition (C9b6g): vst_arbpt and
 * stricmp are the Pure C profile's now (<vdi.h>, <string.h>).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <string.h>
#include <strings.h>
#include <time.h>
#include <vdi.h>

/* TOS's _hz_200 (0x4BA), which FlyDials' popups and list manager read:
 * the system's clock in 200ths of a second */
long __fd_hz200(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 200 + t.tv_nsec / 5000000;
}

int vq_gdos(void)
{
    return 1;
}

void vqt_devinfo(int handle, int devnum, int *devexists, char *devstr)
{
    (void)handle;
    *devexists = devnum == 1;
    strcpy(devstr, devnum == 1 ? "SCREEN" : "");
}
