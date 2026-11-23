/* GemX -- what kind of program a file is: whether it uses the AES.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * appinfo_gem: whether a program uses the AES, as its file says -- an ELF
 * whose DT_NEEDED names AES.SLB (the bare-metal edition's kernel told it, 241h); here
 * one that needs GEM's libaes, or a library that draws on GEM: libgem,
 * GTK's libgtk-3 (gdk/gemx), libnappgui (over GTK), libSDL3 (its gem
 * driver).  The Desktop and Install application ask it.
 *
 * C9b5d3: the application's note (.note.gemx.app, the bare-metal edition's
 * .note.gemx.app) is gone, as the user asked ("Drop apps info inside the
 * .PRG or folder in APPS folder"): a program's name is its file's, its
 * picture and the documents it opens Install application's (DESKTOP.INF).
 */
#ifndef APPINFO_H
#define APPINFO_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* a field of the ELF's own width: 4 bytes in a 32-bit one (32-bit ARM's, X18), 8 in a 64-bit one */
static inline uint64_t appinfo_word(const unsigned char *p, int w)
{
    uint32_t a;
    uint64_t b;
    if (w == 4) {
        memcpy(&a, p, 4);
        return a;
    }
    memcpy(&b, p, 8);
    return b;
}

/* whether prog uses the AES, as its file says (C9b5a): 1 an ELF that needs AES.SLB (DT_NEEDED), 0 an
 * ELF that does not, -1 not an ELF (an Atari ST program) or not read */
static inline int appinfo_gem(const char *prog)
{
    FILE *f = fopen(prog, "rb");
    if (!f)
        return -1;
    unsigned char eh[64], *sh = NULL, *dyn = NULL, *str = NULL;
    int kind = -1;
    uint64_t shoff;
    uint16_t shentsize, shnum;
    if (fread(eh, 1, 64, f) != 64 || memcmp(eh, "\177ELF", 4) || (eh[4] != 1 && eh[4] != 2))
        goto out;
    kind = 0;
    const int w = eh[4] == 2 ? 8 : 4;                               /* ELFCLASS64; ELFCLASS32 */
    const unsigned es = w == 8 ? 64 : 40, ds = 2 * w;               /* a section header's size, a dynamic entry's */
    shoff = appinfo_word(eh + (w == 8 ? 0x28 : 0x20), w);
    memcpy(&shentsize, eh + (w == 8 ? 0x3A : 0x2E), 2);
    memcpy(&shnum, eh + (w == 8 ? 0x3C : 0x30), 2);
    if (shentsize != es || !shoff || !shnum || !(sh = malloc((size_t)shnum * es)) ||
        fseek(f, (long)shoff, SEEK_SET) || fread(sh, es, shnum, f) != shnum)
        goto out;
    for (unsigned i = 0; i < shnum && kind == 0; i++) {
        uint32_t type, link;
        uint64_t off, size, so, ss;
        const unsigned char *h = sh + es * i;
        memcpy(&type, h + 4, 4);
        off = appinfo_word(h + (w == 8 ? 24 : 16), w);
        size = appinfo_word(h + (w == 8 ? 32 : 20), w);
        memcpy(&link, h + (w == 8 ? 40 : 24), 4);
        if (type != 6 || link >= shnum || size > 65536)            /* SHT_DYNAMIC; its strings', sh_link */
            continue;
        so = appinfo_word(sh + es * link + (w == 8 ? 24 : 16), w);
        ss = appinfo_word(sh + es * link + (w == 8 ? 32 : 20), w);
        if (!ss || ss > 1024 * 1024 || !(dyn = malloc(size)) || !(str = malloc(ss + 1)) ||
            fseek(f, (long)off, SEEK_SET) || fread(dyn, 1, size, f) != size ||
            fseek(f, (long)so, SEEK_SET) || fread(str, 1, ss, f) != ss)
            goto out;
        str[ss] = 0;
        for (uint64_t k = 0; k + ds <= size; k += ds) {
            uint64_t tag = appinfo_word(dyn + k, w), val = appinfo_word(dyn + k + w, w);
            if (!tag)
                break;
            if (tag == 1 && val < ss) {                             /* DT_NEEDED */
                static const char *const gem_libs[] = { "libaes.so", "libgem.so", "libgtk-3.so", "libnappgui.so",
                                                        "libSDL3.so" };     /* the NetBSD edition's (N8b) */
                const char *need = (const char *)str + val;
                if (!strcasecmp(need, "aes.slb"))
                    kind = 1;
                for (size_t g = 0; g < sizeof(gem_libs) / sizeof(gem_libs[0]); g++)
                    if (!strncmp(need, gem_libs[g], strlen(gem_libs[g])))
                        kind = 1;
            }
        }
        break;                                                      /* a program has one */
    }
out:
    free(sh);
    free(dyn);
    free(str);
    fclose(f);
    return kind;
}

#endif
