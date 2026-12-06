/*
 * scrap.c - NETSURF.PRG's side of GEM: the clipboard (GEM's scrap), the mouse and its pointer
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The scrap directory's SCRAP.TXT (scrp_read), as the AES's edit fields
 * and NOTEPAD.PRG have it (apps/notepad/otclip.c): UTF-8, as all text.
 * The mouse where it rests (graf_mkstate: AESXCL's paint box hears of it
 * only with a button held) and the pointer's shape (graf_mouse), for the
 * page's links (webview.c).  Apart from the rest, as <aes.h> is the AES's
 * own and aesxcl.h is kept free of it.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <aes.h>
#include <netsurf/nsembed.h>

char *ns_clip_get(void *data, size_t *len);
void ns_clip_put(void *data, const char *text, size_t len);
int ns_gem_mouse(short win, int *mx, int *my, int *wx, int *wy);
void ns_gem_pointer(enum nsembed_pointer shape);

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
        path[n++] = '/';                    /* GemX: the scrap folder a Linux path */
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

/* the mouse on the screen and the origin of win's work area: 1 when win is the top window, the mouse over it
 * and no button held */
int ns_gem_mouse(short win, int *mx, int *my, int *wx, int *wy)
{
    short top = 0, d1, d2, d3, x, y, b, k, ox, oy, ow, oh;
    if (win <= 0 || !wind_get(0, WF_TOP, &top, &d1, &d2, &d3) || top != win)
        return 0;
    graf_mkstate(&x, &y, &b, &k);
    if (b != 0 || wind_find(x, y) != win || !wind_get(win, WF_WORKXYWH, &ox, &oy, &ow, &oh))
        return 0;
    *mx = x, *my = y, *wx = ox, *wy = oy;
    return 1;
}

void ns_gem_pointer(enum nsembed_pointer shape)
{
    short form;
    switch (shape) {
    case NSEMBED_POINTER_POINT:
        form = POINT_HAND;
        break;
    case NSEMBED_POINTER_CARET:
        form = TEXT_CRSR;
        break;
    case NSEMBED_POINTER_CROSS:
    case NSEMBED_POINTER_MOVE:
        form = THIN_CROSS;
        break;
    case NSEMBED_POINTER_WAIT:
        form = BUSYBEE;
        break;
    default:
        form = ARROW;
        break;
    }
    graf_mouse(form, NULL);
}
