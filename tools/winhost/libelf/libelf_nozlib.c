/* libelf_nozlib.c - elfutils' compression entry points without zlib (Gem-X, Windows host)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * objtool never compresses or decompresses sections, and the kernel build
 * makes none.  These stand in for elf_compress.c and elf_compress_gnu.c so
 * the host libelf needs no zlib; every call reports an unknown compression
 * type.
 */
#include <config.h>
#include <libelf.h>
#include "libelfP.h"

void *internal_function
__libelf_compress (Elf_Scn *scn, size_t hsize, int ei_data, size_t *orig_size,
		   size_t *orig_addralign, size_t *new_size, bool force, bool use_zstd)
{
  (void)scn; (void)hsize; (void)ei_data; (void)orig_size; (void)orig_addralign;
  (void)new_size; (void)force; (void)use_zstd;
  __libelf_seterrno (ELF_E_UNKNOWN_COMPRESSION_TYPE);
  return NULL;
}

void *internal_function
__libelf_decompress (int chtype, void *buf_in, size_t size_in, size_t size_out)
{
  (void)chtype; (void)buf_in; (void)size_in; (void)size_out;
  __libelf_seterrno (ELF_E_UNKNOWN_COMPRESSION_TYPE);
  return NULL;
}

void *internal_function
__libelf_decompress_elf (Elf_Scn *scn, size_t *size_out, size_t *addralign)
{
  (void)scn; (void)size_out; (void)addralign;
  __libelf_seterrno (ELF_E_UNKNOWN_COMPRESSION_TYPE);
  return NULL;
}

void internal_function
__libelf_reset_rawdata (Elf_Scn *scn, void *buf, size_t size, size_t align, Elf_Type type)
{
  (void)scn; (void)buf; (void)size; (void)align; (void)type;
}

int
elf_compress (Elf_Scn *scn, int type, unsigned int flags)
{
  (void)scn; (void)type; (void)flags;
  __libelf_seterrno (ELF_E_UNKNOWN_COMPRESSION_TYPE);
  return -1;
}

int
elf_compress_gnu (Elf_Scn *scn, int inflate, unsigned int flags)
{
  (void)scn; (void)inflate; (void)flags;
  __libelf_seterrno (ELF_E_UNKNOWN_COMPRESSION_TYPE);
  return -1;
}
