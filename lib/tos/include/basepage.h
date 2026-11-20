/*
 * basepage.h - a GemX program's basepage (libtos, X3)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The bare-metal edition's 64-bit basepage.  A GemX program is a Linux program:
 * libtos builds its basepage when it loads (basepage.c), from what Linux
 * gives a program: its segments (dl_iterate_phdr), its arguments as TOS's
 * command line, its environment as TOS's block of strings.  p_dta is the
 * command line, as on TOS, and the DTA at the start; p_parent and
 * p_images are NULL (musl's loader loads the libraries).
 */

#ifndef _BASEPAGE_H
#define _BASEPAGE_H

#ifdef __cplusplus
extern "C" {
#endif

/* The image list (C9b1): the program and its libraries, libraries before
 * the programs that need them, with each image's constructors and
 * destructors (bios/rpi64_elf.c writes it, start.c runs them). */
struct ot_image
{
    unsigned long   next;           /* the next entry's address, or 0 */
    unsigned long   name;           /* its file's name, upper case */
    unsigned long   base;           /* where it is */
    unsigned long   init_array, init_count, fini_array, fini_count;
    unsigned long   path;           /* C9b4: its file's whole path, "/dir/NAME.PRG" */
};

typedef struct basepage
{
    char           *p_lowtpa;       /* the basepage's block */
    char           *p_hitpa;
    char           *p_tbase;        /* code */
    long            p_tlen;
    char           *p_dbase;        /* data */
    long            p_dlen;
    char           *p_bbase;        /* bss */
    long            p_blen;
    void           *p_dta;          /* the DTA, at first p_cmdlin */
    struct basepage *p_parent;      /* the parent's, in the parent's memory */
    unsigned int    p_flags;
    unsigned int    p_reserved;
    char           *p_env;          /* the environment: strings, an empty one last */
    const struct ot_image *p_images;   /* the loaded images (C9b1), or NULL */
    char            p_ad64[0x38];   /* zero, but from 0x28 16 random bytes, a new 16
                                     * each process (H2: the stack protector's guard) */
    char            p_cmdlin[128];  /* the command line: its length, then it */
} BASEPAGE;

extern BASEPAGE *_base;

#ifdef __cplusplus
}
#endif

#endif
