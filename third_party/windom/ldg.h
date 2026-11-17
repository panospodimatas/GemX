/* OpenTOS -- <ldg.h> for WinDom's build (D86): the Atari's LDG libraries,
 * which WinDom's user-defined object libraries would load, are not
 * OpenTOS's (its libraries are .SLBs); WinDom's own source has the loading
 * switched off, and these answer "none".
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _OPENTOS_LDG_H
#define _OPENTOS_LDG_H

typedef struct ldg LDG;

static __inline__ LDG *ldg_open(const char *name, short *global)
{
    (void)name, (void)global;
    return 0;
}

static __inline__ short ldg_close(LDG *ldg, short *global)
{
    (void)ldg, (void)global;
    return 0;
}

static __inline__ void *ldg_find(const char *name, LDG *ldg)
{
    (void)name, (void)ldg;
    return 0;
}

#define ldg_callback(f, ...) (((long (*)())(f))(__VA_ARGS__))

#endif
