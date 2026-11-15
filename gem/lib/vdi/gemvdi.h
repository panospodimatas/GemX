/* OpenTOS -- GEMVDI.PRG's state, which every program's VDI.SLB reads
 * (G4f, design.md D41).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The named shared memory GEMVDI_SHM, while GEMVDI.PRG is resident: what
 * ASSIGN.SYS said.  No pointers: each process maps it where it may.
 */
#ifndef GEMVDI_H
#define GEMVDI_H

#include <stdint.h>

#define GEMVDI_SHM      "GEMVDI"
#define GEMVDI_QUIT     "GEMVDI QUIT"       /* the event "GEMVDI /U" sets */
#define GEMVDI_MAGIC    "GEMVDI2"
#define GEMVDI_DRIVERS  16

struct gemvdi_state {
    char     magic[8];                      /* GEMVDI_MAGIC */
    uint32_t size;                          /* sizeof(struct gemvdi_state) */
    uint32_t ndrivers;
    struct {
        int16_t id;                         /* the device: 1-10 screens, 21-30 printers, 31-40 metafiles */
        char    name[14];                   /* its driver: "SCREEN" (VDI.SLB's own) or an .SLB */
    } driver[GEMVDI_DRIVERS];
    char     driver_dir[128];               /* the drivers' directory: GEMVDI.PRG's */
    char     font_path[256];                /* PATH: directories, ';' between */
    uint32_t width, height;                 /* MODE: the screen's (0: left as it was) */
    char     screen[32];                    /* a memory screen's shared memory, width x
                                               height XRGB (a remote desktop's, G5h);
                                               "": DISPLAY$ */
};

#endif
