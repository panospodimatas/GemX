/* config.h - elfutils 0.193's libelf built for the Windows host (tools/hostw.py), by hand
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Only libelf is built (objtool's ELF reader and writer): no NLS, no locks,
 * no symbol versions, no compressed sections (elf_compress.c is replaced by
 * libelf_nozlib.c).
 */
#define PACKAGE_NAME "elfutils"
#define PACKAGE_VERSION "0.193"
#define PACKAGE_URL "https://sourceware.org/elfutils"
#define PACKAGE_BUGREPORT "https://sourceware.org/bugzilla"
#define VERSION "0.193"
#define LOCALEDIR "/usr/share/locale"
#define HAVE_GCC_STRUCT 1
#define HAVE_DECL_POWEROF2 0
#define HAVE_DECL_MEMPCPY 0
#define HAVE_DECL_REALLOCARRAY 0
#define HAVE_DECL_MEMRCHR 0
#define HAVE_DECL_RAWMEMCHR 0
#define HAVE_DECL_STRERROR_R 0
#define HAVE_STDATOMIC_H 1
#define HAVE_ERR_H 1
#define _GNU_SOURCE 1
#include "winhost.h"
#include <eu-config.h>
