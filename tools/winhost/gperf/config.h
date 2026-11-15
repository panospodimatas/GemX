/* gperf_config.h - GNU gperf 3.3's config.h for its Windows build (tools\hosttools.py gperf, N12b)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What gperf's configure finds with llvm-mingw's clang++; its gnulib replacements are not
 * needed (getopt_long is mingw-w64's, fread_file tools\host\gperf_readfile.c's).
 */
#define HAVE_DYNAMIC_ARRAY 1
#define PACKAGE_BUGREPORT "bug-gperf@gnu.org"
#define PACKAGE_NAME "GNU gperf"
#define PACKAGE_STRING "GNU gperf 3.3"
#define PACKAGE_TARNAME "gperf"
#define PACKAGE_URL "https://www.gnu.org/software/gperf/"
#define PACKAGE_VERSION "3.3"
/* gnulib's: its headers (read-file.h) check config.h came first and use these attributes */
#define _GL_CONFIG_H_INCLUDED 1
#define _GL_ATTRIBUTE_MALLOC __attribute__((__malloc__))
#define _GL_ATTRIBUTE_DEALLOC_FREE
#define _GL_ATTRIBUTE_DEALLOC(f, i)
#define _GL_ATTRIBUTE_ALLOC_SIZE(args) __attribute__((__alloc_size__ args))
#define _GL_ATTRIBUTE_RETURNS_NONNULL __attribute__((__returns_nonnull__))
#define _GL_ATTRIBUTE_NODISCARD
#define _GL_ATTRIBUTE_PURE __attribute__((__pure__))
#define _GL_ATTRIBUTE_CONST __attribute__((__const__))
#define _GL_ATTRIBUTE_MAYBE_UNUSED __attribute__((__unused__))
#define _GL_ARG_NONNULL(params) __attribute__((__nonnull__ params))
/* gnulib's inline functions (gl_map.h, gl_xmap.h, xalloc.h): static in each file that uses them */
#define _GL_INLINE static inline
#define _GL_EXTERN_INLINE static inline
#define _GL_INLINE_HEADER_BEGIN
#define _GL_INLINE_HEADER_END
#define GNULIB_XALLOC_DIE 1
#define _GL_CMP(n1, n2) (((n1) > (n2)) - ((n1) < (n2)))
#ifndef __cplusplus
#include <stdbool.h>
#endif
