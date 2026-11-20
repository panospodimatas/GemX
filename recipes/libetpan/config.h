/* config.h - libetpan 1.9.4's configuration for GemX (X11c; the NetBSD edition's N17c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * libetpan's archive is a git tag without configure (and the Windows host has no autoreconf), so configure.ac's
 * answers are written here by hand, as its run would give them on Linux with musl and the options GemX takes:
 * OpenSSL (the system's) for its streams' TLS, zlib (IMAP COMPRESS), IPv6, threads, iconv (musl's); no SASL,
 * Berkeley DB cache, curl or expat (the feed driver: Claws' RSS plugin is not built).
 * tools/mail.py build_etpan compiles with it and makes libetpan-config.h from it as libetpan's make does.
 */
#ifdef _FEATURES_H
#  error  config.h must be first file included
#endif

#define PACKAGE "libetpan"
#define PACKAGE_NAME "libetpan"
#define PACKAGE_TARNAME "libetpan"
#define PACKAGE_VERSION "1.9.4"
#define PACKAGE_STRING "libetpan 1.9.4"
#define PACKAGE_BUGREPORT "libetpan-devel@lists.sourceforge.net"
#define PACKAGE_URL ""
#define VERSION "1.9.4"

#define LIBETPAN_VERSION "1.9.4"
#define LIBETPAN_VERSION_MAJOR 1
#define LIBETPAN_VERSION_MINOR 9
#define LIBETPAN_VERSION_MICRO 4

/* AC_HEADER_STDC and autoconf's default headers */
#define STDC_HEADERS 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_STRINGS_H 1
#define HAVE_MEMORY_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_DLFCN_H 1
#define LT_OBJDIR ".libs/"

/* its own header checks (no winsock2.h) */
#define HAVE_FCNTL_H 1
#define HAVE_CTYPE_H 1
#define HAVE_SYS_MMAN_H 1
#define HAVE_LIMITS_H 1
#define HAVE_NETDB_H 1
#define HAVE_NETINET_IN_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_ARPA_INET_H 1
#define HAVE_PTHREAD_H 1

/* AC_FUNC_MMAP; setenv; getopt_long is found, and configure.ac's test of it never defines HAVE_GETOPT_LONG */
#define HAVE_GETPAGESIZE 1
#define HAVE_MMAP 1
#define HAVE_SETENV 1

/* the default (no --enable-unstrict-syntax given defines it) */
#define UNSTRICT_SYNTAX 1

/* OpenSSL */
#define USE_SSL 1

/* iconv in libc; NetBSD 11's prototype is POSIX's (char **), not the const one */
#define HAVE_ICONV 1

/* no Berkeley DB, no lmdb */
#define DBVERS 0

/* threads */
#define LIBETPAN_REENTRANT 1

/* IPv6: getaddrinfo and freeaddrinfo are there */
#define HAVE_IPV6 1

/* zlib 1.2.0.4 or later (the base's) */
#define HAVE_ZLIB 1
