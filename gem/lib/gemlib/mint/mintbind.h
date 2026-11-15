/* OpenTOS -- <mint/mintbind.h>, for programs written for MiNT's library:
 * OpenTOS's (D86), on OpenTOS's <mintbind.h> (C9b6a).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * <mint/osbind.h>'s calls and OpenTOS's FreeMiNT ones -- Fselect is GEMDOS's
 * own here (0x11D), which OpenTOS made of poll(); Psignal, which OpenTOS's
 * kernel has not, is the C library's signal(), as OpenTOS's was.
 */
#ifndef _MINT_MINTBIND_H
#define _MINT_MINTBIND_H

#include <mint/osbind.h>
#include <mintbind.h>
#include <signal.h>

#ifndef Psignal
static __inline__ long Psignal(short sig, void *handler)
{
    return (long)signal(sig, (void (*)(int))handler);
}
#endif

#endif
