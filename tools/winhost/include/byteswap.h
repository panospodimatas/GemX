/* byteswap.h - bswap_16/32/64 for host programs on Windows (Gem-X)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_BYTESWAP_H
#define GEMX_BYTESWAP_H

#include <stdint.h>

#define bswap_16(x) __builtin_bswap16(x)
#define bswap_32(x) __builtin_bswap32(x)
#define bswap_64(x) __builtin_bswap64(x)

#endif
