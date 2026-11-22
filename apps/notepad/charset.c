/*
 * charset.c - NOTEPAD.PRG's encodings: UTF-8, GemX's PC code pages and the Atari programs' sets
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * Text is UTF-8 (D20).  A document can be shown in, and converted to, an eight-bit set as Notepad++ does
 * (the user, 2026-11-22): GemX's PC code pages (D33: 858 Western Europe, 437 the United States, 737 Greek, 866
 * Russian, 852 Central Europe, 857 Turkish, 720 Arabic, 1125 Ukrainian, 1131 Belarusian, 855 Cyrillic, 775
 * Baltic, 861 Icelandic, 862 Hebrew, 853 South Europe) and the Atari programs' sets (ST, GR, RU, L2, TR).  The
 * tables are GemX's one copy, gem/lib/vdi/codepages.h.  A file that is not UTF-8 is read in its default set:
 * one in ~/Atari (the Atari C:) the Atari programs' (ATARICP), any other GemX's PC code page (CODEPAGE).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "charset.h"
#include "../../gem/lib/vdi/codepages.h"

static const struct {
    const char *id;
    unsigned pc;
    const char *atari;
    int region;
} i_SETS[] = {
    { "UTF-8", 0, NULL, CSR_NONE },
    { "CP858", 858, NULL, CSR_WESTERN }, { "CP437", 437, NULL, CSR_US }, { "CP737", 737, NULL, CSR_GREEK },
    { "CP866", 866, NULL, CSR_RUSSIAN }, { "CP852", 852, NULL, CSR_CENTRAL }, { "CP857", 857, NULL, CSR_TURKISH },
    { "CP720", 720, NULL, CSR_ARABIC },
    { "CP1125", 1125, NULL, CSR_UKRAINIAN }, { "CP1131", 1131, NULL, CSR_BELARUSIAN },
    { "CP855", 855, NULL, CSR_CYRILLIC }, { "CP775", 775, NULL, CSR_BALTIC }, { "CP861", 861, NULL, CSR_ICELANDIC },
    { "CP862", 862, NULL, CSR_HEBREW }, { "CP853", 853, NULL, CSR_SOUTH },
    { "ATARI-ST", 0, "ST", CSR_NONE }, { "ATARI-GR", 0, "GR", CSR_GREEK }, { "ATARI-RU", 0, "RU", CSR_RUSSIAN },
    { "ATARI-L2", 0, "L2", CSR_LATIN2 }, { "ATARI-TR", 0, "TR", CSR_TURKISH },
};
#define NSETS   (int)(sizeof(i_SETS) / sizeof(i_SETS[0]))

int charset_count(void)
{
    return NSETS;
}

const char *charset_id(int k)
{
    return k >= 0 && k < NSETS ? i_SETS[k].id : "UTF-8";
}

unsigned charset_pc(int k)
{
    return k > 0 && k < NSETS ? i_SETS[k].pc : 0;
}

const char *charset_atari(int k)
{
    return k > 0 && k < NSETS ? i_SETS[k].atari : NULL;
}

int charset_region(int k)
{
    return k > 0 && k < NSETS ? i_SETS[k].region : CSR_NONE;
}

int charset_of_id(const char *id)
{
    for (int k = 0; k < NSETS; k++)
        if (!strcmp(i_SETS[k].id, id))
            return k;
    return -1;
}

/* k's table of 80h-FFh, NULL for UTF-8 */
static const uint16_t *i_table(int k)
{
    if (k <= 0 || k >= NSETS)
        return NULL;
    return i_SETS[k].pc ? codepage_high(i_SETS[k].pc) : atari_set_high(i_SETS[k].atari);
}

int charset_default(const char *path)
{
    const char *home = getenv("HOME"), *v;
    size_t n = home ? strlen(home) : 0;
    if (n && path && !strncmp(path, home, n) && !strncmp(path + n, "/Atari/", 7)) {
        v = getenv("ATARICP");
        for (int k = 1; k < NSETS; k++)
            if (i_SETS[k].atari && !strcmp(i_SETS[k].atari, v && *v ? v : "ST"))
                return k;
        return charset_of_id("ATARI-ST");
    }
    v = getenv("CODEPAGE");
    unsigned pc = v && *v ? (unsigned)atoi(v) : 858;
    for (int k = 1; k < NSETS; k++)
        if (i_SETS[k].pc == pc)
            return k;
    return charset_of_id("CP858");
}

char *charset_decode(int k, const char *text, size_t len, size_t *outlen)
{
    const uint16_t *tab = i_table(k);
    char *out = malloc(len * 3 + 1), *o = out;
    if (!out)
        return NULL;
    if (!tab) {                             /* UTF-8: as it is */
        memcpy(out, text, len);
        out[len] = '\0';
        *outlen = len;
        return out;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned c = (unsigned char)text[i];
        if (c >= 0x80)
            c = tab[c - 0x80] ? tab[c - 0x80] : 0xFFFD;
        if (c < 0x80) {
            *o++ = (char)c;
        } else if (c < 0x800) {
            *o++ = (char)(0xC0 | (c >> 6));
            *o++ = (char)(0x80 | (c & 0x3F));
        } else {
            *o++ = (char)(0xE0 | (c >> 12));
            *o++ = (char)(0x80 | ((c >> 6) & 0x3F));
            *o++ = (char)(0x80 | (c & 0x3F));
        }
    }
    *o = '\0';
    *outlen = (size_t)(o - out);
    return out;
}

char *charset_encode(int k, const char *utf8, size_t len, size_t *outlen, long *lost)
{
    const uint16_t *tab = i_table(k);
    const unsigned char *s = (const unsigned char *)utf8;
    char *out = malloc(len + 1), *o = out;
    *lost = 0;
    if (!out)
        return NULL;
    if (!tab) {
        memcpy(out, utf8, len);
        out[len] = '\0';
        *outlen = len;
        return out;
    }
    for (size_t i = 0; i < len;) {
        unsigned c = s[i], n = c < 0x80 ? 0 : c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (n) {
            c &= 0x3F >> n;
            for (unsigned j = 1; j <= n && i + j < len; j++)
                c = c << 6 | (s[i + j] & 0x3F);
        }
        i += n + 1;
        int b = codepage_byte(tab, c);
        if (!b && c) {
            b = '?';
            (*lost)++;
        }
        *o++ = (char)b;
    }
    *o = '\0';
    *outlen = (size_t)(o - out);
    return out;
}

int charset_is_utf8(const char *text, size_t len)
{
    const unsigned char *s = (const unsigned char *)text;
    size_t i = 0;
    while (i < len) {
        unsigned c = s[i];
        size_t n;
        if (c < 0x80) {
            i++;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF)
            n = 1;
        else if (c >= 0xE0 && c <= 0xEF)
            n = 2;
        else if (c >= 0xF0 && c <= 0xF4)
            n = 3;
        else
            return 0;
        for (size_t k = 1; k <= n; k++)
            if (i + k >= len || (s[i + k] & 0xC0) != 0x80)
                return 0;
        i += n + 1;
    }
    return 1;
}
