/* GemX / AES Everywhere (A6b) -- an object's own font and colours: objc_draw asks for each object it draws (a
 * label's, a button's, a panel's), the native look too (look_win.c); AESXCL answers for its controls (their Font
 * and Color).  No hook, or 0 from it: the AES's own font and colours, as before.  (To go back into GemX at A7.)
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef AES_OBFONT_H
#define AES_OBFONT_H

struct aes_obfont {
    const char *family;     /* the font's family ("Segoe UI"); NULL: the AES's */
    short font;             /* its VDI font id; 0: the AES's */
    short points;           /* its size */
    short effects;          /* the VDI's: 1 bold, 4 italic, 8 underlined */
    short style;            /* AESXCL's: 1 bold, 2 italic, 4 underline, 8 strike out */
    short ink;              /* the text's VDI pen; -1 the AES's */
    long ink_rgb;           /* the text's 0xRRGGBB; -1 the AES's */
    short back;             /* the ground's VDI pen; -1 the AES's */
    long back_rgb;          /* the ground's 0xRRGGBB, its own or what it stands on (a group's title); -1 the AES's */
};
#define AES_OBFONT_NONE { NULL, 0, 0, 0, 0, -1, -1, -1, -1 }

/* 1: the object has a font or colour of its own (in *f) */
extern int (*aes_obfont_hook)(void *tree, short obj, struct aes_obfont *f);

#endif
