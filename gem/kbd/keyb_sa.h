/*
 * keyb_sa.h - Arabic keyboard layout definition (bare-metal edition, C6)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * The standard Arabic (101) layout on a US keyboard: the letters
 * unshifted, the vowel marks and the punctuation shifted, the digits
 * and the rest as on the US layout.  The bytes are the AR charset's
 * (ISO-8859-6, tools/mkunicode.py); key_to_utf8() makes them Unicode.
 * The B key gives the lam-alef ligature (0xFB), which the shaping
 * (util/arabic.c) takes apart again.  The keys Shift gives no single
 * character for -- the lam-hamza ligatures, the division and
 * multiplication signs -- give nothing.
 *
 * Caps Lock gives the Latin capitals (the US layout's), so that a
 * command and a file name can be typed without another keyboard.
 */

static const UBYTE keytbl_sa_norm[] = {
        0,  0x1b,   '1',   '2',   '3',   '4',   '5',   '6',
      '7',   '8',   '9',   '0',   '-',   '=',     8,  0x09,
     0xd6,  0xd5,  0xcb,  0xe2,  0xe1,  0xda,  0xd9,  0xe7,
     0xce,  0xcd,  0xcc,  0xcf,  0x0d,     0,  0xd4,  0xd3,
     0xea,  0xc8,  0xe4,  0xc7,  0xca,  0xe6,  0xe5,  0xe3,
     0xd7,  0xd0,     0,  '\\',  0xc6,  0xc1,  0xc4,  0xd1,
     0xfb,  0xe9,  0xc9,  0xe8,  0xd2,  0xd8,     0,     0,
        0,   ' ',     0,     0,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,     0,
        0,     0,   '-',     0,     0,     0,   '+',     0,
        0,     0,     0,  0x7f,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,     0,
        0,     0,     0,   '(',   ')',   '/',   '*',   '7',
      '8',   '9',   '4',   '5',   '6',   '1',   '2',   '3',
      '0',   '.',  0x0d,     0,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,     0,
};

static const UBYTE keytbl_sa_shft[] = {
        0,  0x1b,   '!',   '@',   '#',   '$',   '%',   '^',
      '&',   '*',   '(',   ')',   '_',   '+',     8,  0x09,
     0xee,  0xeb,  0xef,  0xec,  0x00,  0xc5,   '`',  0x00,
     0x00,  0xbb,   '<',   '>',  0x0d,     0,  0xf0,  0xed,
      ']',   '[',  0x00,  0xc3,  0xe0,  0xac,   '/',   ':',
     '\"',  0xf1,     0,   '|',   '~',  0xf2,   '}',   '{',
     0x00,  0xc2,  '\'',   ',',   '.',  0xbf,     0,     0,
        0,   ' ',     0,     0,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,   '7',
      '8',     0,   '-',   '4',     0,   '6',   '+',     0,
      '2',     0,   '0',  0x7f,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,     0,
        0,     0,     0,   '(',   ')',   '/',   '*',   '7',
      '8',   '9',   '4',   '5',   '6',   '1',   '2',   '3',
      '0',   '.',  0x0d,     0,     0,     0,     0,     0,
        0,     0,     0,     0,     0,     0,     0,     0,
};

static const UBYTE keytbl_sa_caps[] = {
       0, 0x1b,  '1',  '2',  '3',  '4',  '5',  '6',
     '7',  '8',  '9',  '0',  '-',  '=',    8, 0x09,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',
     'O',  'P',  '[',  ']', 0x0d,    0,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L',  ';',
    '\'',  '`',    0, '\\',  'Z',  'X',  'C',  'V',
     'B',  'N',  'M',  ',',  '.',  '/',    0,    0,
       0,  ' ',    0,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
       0,    0,  '-',    0,    0,    0,  '+',    0,
       0,    0,    0, 0x7f,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
       0,    0,    0,  '(',  ')',  '/',  '*',  '7',
     '8',  '9',  '4',  '5',  '6',  '1',  '2',  '3',
     '0',  '.', 0x0d,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
};

static const UBYTE keytbl_sa_altnorm[] = {
    0,
};

static const UBYTE keytbl_sa_altshft[] = {
    0,
};

static const UBYTE keytbl_sa_altcaps[] = {
    0,
};

static const struct keytbl keytbl_sa = {
    keytbl_sa_norm,
    keytbl_sa_shft,
    keytbl_sa_caps,
    keytbl_sa_altnorm,
    keytbl_sa_altshft,
    keytbl_sa_altcaps,
    NULL,
    0
};
