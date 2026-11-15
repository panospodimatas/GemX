/* fieldt.c - the gem0n gate's: an AES dialog's editable field typed into
 * (D19, N7j's one keyboard path)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A dialog with one editable field (20 places) and an OK button, by
 * form_do: the keys go to the AES's objc_edit, which puts each character
 * the server made (a layout's, a dead key's or Compose's) into the field's
 * UTF-8 text.  Says "FIELDT: ready" when shown and, after Return, "FIELDT:
 * [TEXT] N characters" and ends.
 */
#include <stdio.h>
#include <string.h>
#include <aes.h>

static char text[64], tmpl[] = "Text: ____________________", valid[] = "XXXXXXXXXXXXXXXXXXXX";
static TEDINFO ted = { text, tmpl, valid, IBM, 0, TE_LEFT, 0x1180, 0, 1, 64, 27 };
static OBJECT tree[3] = {
    { -1, 1, 2, G_BOX, OF_NONE, OS_OUTLINED, { .index = 0x21100L }, 0, 0, 420, 110 },
    { 2, -1, -1, G_FTEXT, OF_EDITABLE, OS_NORMAL, { .tedinfo = &ted }, 20, 24, 380, 20 },
    { 0, -1, -1, G_BUTTON, OF_SELECTABLE | OF_DEFAULT | OF_EXIT | OF_LASTOB, OS_NORMAL, { .free_string = "OK" },
      310, 70, 90, 24 },
};

int main(void)
{
    if (appl_init() < 0) {
        printf("FIELDT: no GEM\n");
        return 1;
    }
    short x, y, w, h;
    form_center(tree, &x, &y, &w, &h);
    form_dial(FMD_START, 0, 0, 0, 0, x, y, w, h);
    objc_draw(tree, 0, 8, x, y, w, h);
    printf("FIELDT: ready\n");
    fflush(stdout);
    form_do(tree, 1);
    form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
    int n = 0;
    for (const char *p = text; *p; p++)
        n += (*p & 0xC0) != 0x80;
    printf("FIELDT: [%s] %d characters\n", text, n);
    fflush(stdout);
    appl_exit();
    return 0;
}
