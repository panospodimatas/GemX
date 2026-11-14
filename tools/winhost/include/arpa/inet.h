/* arpa/inet.h - byte order conversions for host programs on Windows (Gem-X); little-endian host */
#ifndef GEMX_ARPA_INET_H
#define GEMX_ARPA_INET_H

#include <stdint.h>

static inline uint32_t gemx_htonl(uint32_t x) { return __builtin_bswap32(x); }
static inline uint16_t gemx_htons(uint16_t x) { return __builtin_bswap16(x); }
#define htonl(x) gemx_htonl(x)
#define ntohl(x) gemx_htonl(x)
#define htons(x) gemx_htons(x)
#define ntohs(x) gemx_htons(x)

#endif
