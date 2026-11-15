/*
 * otclip.c - NOTEPAD.PRG's clipboard: GEM's scrap
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The scrap directory's SCRAP.TXT (scrp_read), the clipboard NappAES's
 * edit fields use (gem/lib/nappaes/edit.c), so that text goes between
 * NOTEPAD.PRG and every NAppGUI program; UTF-8, as all text (D20).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include "otplat.h"

/* SCRAP.TXT's path, or 0 when GEM has no scrap directory */
static int i_scrap(char *path, size_t size)
{
    char dir[128];
    size_t n;
    dir[0] = '\0';
    if (scrp_read(dir) == 0 || dir[0] == '\0')
        return 0;
    n = strlen(dir);
    if (n + 12 >= size)
        return 0;
    memcpy(path, dir, n);
    if (path[n - 1] != '/')
        path[n++] = '/';
    memcpy(path + n, "SCRAP.TXT", 10);
    return 1;
}

void otplat_clip_put(const char *text, size_t len)
{
    char path[160];
    FILE *f;
    if (!i_scrap(path, sizeof(path)))
        return;
    f = fopen(path, "wb");
    if (!f)
        return;
    fwrite(text, 1, len, f);
    fclose(f);
}

char *otplat_clip_get(size_t *len)
{
    char path[160];
    FILE *f;
    char *text = NULL;
    long n;
    *len = 0;
    if (!i_scrap(path, sizeof(path)))
        return NULL;
    f = fopen(path, "rb");
    if (!f)
        return NULL;
    if (fseek(f, 0, SEEK_END) == 0 && (n = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        text = malloc((size_t)n + 1);
        if (text) {
            *len = fread(text, 1, (size_t)n, f);
            text[*len] = '\0';
        }
    }
    fclose(f);
    return text;
}
