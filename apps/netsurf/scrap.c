/*
 * scrap.c - NETSURF.PRG's clipboard: GEM's scrap
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The scrap directory's SCRAP.TXT (scrp_read), as NappAES's edit fields
 * and NOTEPAD.PRG have it (apps/notepad/otclip.c): UTF-8, as all text.
 * Apart from netsurf.c, as <aes.h> and <nappgui.h> name things alike.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>

char *ns_clip_get(void *data, size_t *len);
void ns_clip_put(void *data, const char *text, size_t len);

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
    if (path[n - 1] != '\\' && path[n - 1] != '/')
        path[n++] = '/';                    /* Gem-X: the scrap folder a Linux path */
    memcpy(path + n, "SCRAP.TXT", 10);
    return 1;
}

char *ns_clip_get(void *data, size_t *len)
{
    char path[160];
    char *text = NULL;
    FILE *f;
    long n;
    (void)data;
    *len = 0;
    if (!i_scrap(path, sizeof(path)) || (f = fopen(path, "rb")) == NULL)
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

void ns_clip_put(void *data, const char *text, size_t len)
{
    char path[160];
    FILE *f;
    (void)data;
    if (i_scrap(path, sizeof(path)) && (f = fopen(path, "wb")) != NULL) {
        fwrite(text, 1, len, f);
        fclose(f);
    }
}

