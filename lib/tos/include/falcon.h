/*
 * falcon.h - the Falcon's sound calls by their lower-case names, as MiNTLib's <mint/falcon.h> gives them
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * <osbind.h> has them as Locksnd .. Buffptr; Falcon programs call them locksnd .. buffptr.
 */
#ifndef _FALCON_H
#define _FALCON_H

#include <osbind.h>

#define locksnd                 Locksnd
#define unlocksnd               Unlocksnd
#define soundcmd                Soundcmd
#define setbuffer               Setbuffer
#define setmode                 Setmode
#define settracks               Settracks
#define setmontracks            Setmontracks
#define setinterrupt            Setinterrupt
#define buffoper                Buffoper
#define dsptristate             Dsptristate
#define gpio                    Gpio
#define devconnect              Devconnect
#define sndstatus               Sndstatus
#define buffptr                 Buffptr

#endif
