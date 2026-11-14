/* asm/types.h - the Linux UAPI integer types for host programs on Windows (Gem-X)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * On a Linux host this comes from the installed kernel headers
 * (asm-generic/int-ll64.h); the kernel's tools/include builds on it.
 */
#ifndef GEMX_ASM_TYPES_H
#define GEMX_ASM_TYPES_H

typedef signed char __s8;
typedef unsigned char __u8;
typedef signed short __s16;
typedef unsigned short __u16;
typedef signed int __s32;
typedef unsigned int __u32;
typedef signed long long __s64;
typedef unsigned long long __u64;

#endif
