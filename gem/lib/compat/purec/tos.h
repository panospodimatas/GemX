/* GemX -- Pure C's <tos.h>: GEMDOS, BIOS and XBIOS by Pure C's names
 * (C9b6d; the bare-metal edition's).  The bindings are <osbind.h>'s.
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef _COMPAT_PUREC_TOS_H
#define _COMPAT_PUREC_TOS_H

#include <osbind.h>
#include <basepage.h>

/* Fsfirst's DTA by Pure C's names, laid out as the bare-metal edition's kernel filled it
 * (<osbind.h>'s _DTA: its long names, UTF-8) */
#ifndef _DTA_DEFINED
#define _DTA_DEFINED
typedef struct {
    char d_reserved[23];
    unsigned char d_attrib;
    unsigned short d_time, d_date;
    unsigned int d_length;
    char d_fname[96];
} __attribute__((packed)) DTA;
#endif

typedef struct {
    unsigned short time, date;
} DOSTIME;

/* Keytbl's tables: three pointers, the kernel's KEYTAB (C9b6c) */
typedef struct {
    char *unshift, *shift, *capslock;
} KEYTAB;

/* TOS's own header (_sysbase, 0x4F2): its type, so that sources that name
 * it build; GemX has no TOS in memory to point at */
typedef struct _syshdr {
    unsigned short os_entry, os_version;
    void *os_start;
    struct _syshdr *os_base;
    void *os_membot, *os_rsv;
    long *os_magic;
    long os_gendat;
    short os_palmode, os_gendatg;
    void *_root, *kbshift, *_run, *p_rsv2;
} SYSHDR;

/* C9b6g (found with BIG2): the YM's sound and the Falcon's screen modes,
 * XBIOS 32, 88 and 91.  Dosound takes its list and plays nothing (there
 * is no YM2149); GemX's screen is no Falcon's, and Vsetmode and
 * VgetSize answer EINVFN. */
#define Dosound(p)      ((void)xbios(32, (long)(p), 0, 0, 0))
#define Vsetmode(m)     ((int)xbios(88, (short)(m), 0, 0, 0))
#define VgetSize(m)     xbios(91, (short)(m), 0, 0, 0)

/* Fopen's modes by Pure C's names */
#define FO_READ     0
#define FO_WRITE    1
#define FO_RW       2

#define FA_READONLY 0x01
#define FA_HIDDEN   0x02
#define FA_SYSTEM   0x04
#define FA_VOLUME   0x08
#define FA_SUBDIR   0x10
#define FA_ARCHIVE  0x20

#endif
