/*
 * otclip.c - NOTEPAD.PRG's clipboard: AESXCL's (TClipboard), GEM's scrap; GEM's double click
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The system's clipboard as AESXCL keeps it (ax_clipboard_*: on GemX the scrap directory's SCRAP.TXT, the one
 * every AESXCL and GEM program uses), so that text goes between NOTEPAD.PRG and the rest; UTF-8, as all text
 * (D20), its lines' ends \n (Scintilla's paste makes them the document's).  And the AES's double click's time,
 * for Scintilla's clicks (ScintillaOT.cxx).
 */
#include <stdlib.h>
#include <string.h>
#include "otplat.h"

short evnt_dclick(short speed, short set);      /* (the AES's, libaes; <aes.h> kept apart from aesxcl.h) */

unsigned int otplat_dclick_ms(void)
{
    int speed = evnt_dclick(0, 0);
    if (speed < 0 || speed > 4)
        speed = 3;
    return (unsigned int)(150 + (4 - speed) * 80);  /* (gem/server/gem.c's) */
}

void otplat_clip_put(const char *text, size_t len)
{
    char *s = malloc(len + 1);
    if (!s)
        return;
    memcpy(s, text, len);
    s[len] = '\0';
    ax_clipboard_set_text(s);
    free(s);
}

char *otplat_clip_get(size_t *len)
{
    char *text = ax_clipboard_has(AX_CFTEXT) ? ax_clipboard_text() : NULL;
    *len = text ? strlen(text) : 0;
    return text;
}
