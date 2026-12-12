/* config.h - elfutils 0.193's libelf built for GemX (musl), by hand (tools/pkg.py's libelf, X26a)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Only libelf: Mesa's radeonsi and radv read and write their shader binaries with it.  Compressed sections
 * with zlib (no zstd), locks on (Mesa's threads), no NLS, no symbol versions (one soname, libelf.so.1).
 */
#define PACKAGE_NAME "elfutils"
#define PACKAGE_VERSION "0.193"
#define PACKAGE_URL "https://sourceware.org/elfutils"
#define PACKAGE_BUGREPORT "https://sourceware.org/bugzilla"
#define VERSION "0.193"
#define LOCALEDIR "/usr/share/locale"
#define HAVE_GCC_STRUCT 1
#define HAVE_DECL_POWEROF2 0
#define HAVE_DECL_MEMPCPY 1
#define HAVE_DECL_REALLOCARRAY 1
#define HAVE_DECL_MEMRCHR 1
#define HAVE_DECL_RAWMEMCHR 0
#define HAVE_DECL_STRERROR_R 1
#define HAVE_STDATOMIC_H 1
#define HAVE_ERR_H 1
#define HAVE_VISIBILITY 1
#define USE_LOCKS 1
#define _GNU_SOURCE 1
/* glibc's assert_perror, which musl has not: the lock calls' results unchecked, as with NDEBUG */
#define assert_perror(errnum) ((void)(errnum))
#include <eu-config.h>
