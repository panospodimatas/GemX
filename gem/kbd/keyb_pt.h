/*
 * keyb_pt.h - Portuguese keyboard layout definition
 *
 * Copyright (C) 2026 The EmuTOS development team
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

/*
 * The Portuguese board, which is a QWERTY with four dead keys and a
 * cedilla where other layouts put a colon.
 *
 *   right of P      + and *
 *   next to it      acute and grave, both dead
 *   right of L      c-cedilla
 *   next to it      the masculine and feminine ordinals
 *   right of that   tilde and circumflex, both dead
 *
 * Four dead keys is more than any other layout here uses, and they
 * are what Portuguese is mostly made of: a-tilde, o-tilde, the acutes
 * and the circumflexes are all typed this way.
 *
 * What the ST charset cannot give back is the capitals: it holds
 * A-grave, A-tilde, O-tilde, E-acute and C-cedilla, and not A-acute,
 * I-acute, O-acute, U-acute or the capital circumflexes.  Those
 * combinations are therefore left out of the dead tables rather than
 * mapped to something close, so a dead key followed by a capital
 * gives nothing instead of the wrong letter.  Spanish has lived with
 * the same hole since it was added; filling it means a Latin-1
 * charset, which is a larger change than one country.
 */

static const UBYTE keytbl_pt_norm[] = {
       0, 0x1b,  '1',  '2',  '3',  '4',  '5',  '6',
     '7',  '8',  '9',  '0', '\'', 0xae,    8, 0x09,
     'q',  'w',  'e',  'r',  't',  'y',  'u',  'i',
     'o',  'p',  '+',  DEAD(0) /* acute */, 0x0d,    0,  'a',  's',
     'd',  'f',  'g',  'h',  'j',  'k',  'l', 0x87,
    0xa7,  DEAD(2) /* tilde */,    0, '\\',  'z',  'x',  'c',  'v',
     'b',  'n',  'm',  ',',  '.',  '-',    0,    0,
       0,  ' ',    0,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
       0,    0,  '-',    0,    0,    0,  '+',    0,
       0,    0,    0, 0x7f,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
     '<',    0,    0,  '(',  ')',  '/',  '*',  '7',
     '8',  '9',  '4',  '5',  '6',  '1',  '2',  '3',
     '0',  '.', 0x0d,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
};

static const UBYTE keytbl_pt_shft[] = {
       0, 0x1b,  '!', '\"',  '#',  '$',  '%',  '&',
     '/',  '(',  ')',  '=',  '?', 0xaf,    8, 0x09,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',
     'O',  'P',  '*',  DEAD(1) /* grave */, 0x0d,    0,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L', 0x80,
    0xa6,  DEAD(3) /* circumflex */,    0,  '|',  'Z',  'X',  'C',  'V',
     'B',  'N',  'M',  ';',  ':',  '_',    0,    0,
       0,  ' ',    0,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,  '7',
     '8',    0,  '-',  '4',    0,  '6',  '+',    0,
     '2',    0,  '0', 0x7f,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
     '>',    0,    0,  '(',  ')',  '/',  '*',  '7',
     '8',  '9',  '4',  '5',  '6',  '1',  '2',  '3',
     '0',  '.', 0x0d,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
};

static const UBYTE keytbl_pt_caps[] = {
       0, 0x1b,  '1',  '2',  '3',  '4',  '5',  '6',
     '7',  '8',  '9',  '0', '\'', 0xae,    8, 0x09,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',
     'O',  'P',  '+',  DEAD(0) /* acute */, 0x0d,    0,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L', 0x80,
    0xa7,  DEAD(2) /* tilde */,    0, '\\',  'Z',  'X',  'C',  'V',
     'B',  'N',  'M',  ',',  '.',  '-',    0,    0,
       0,  ' ',    0,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
       0,    0,  '-',    0,    0,    0,  '+',    0,
       0,    0,    0, 0x7f,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
     '<',    0,    0,  '(',  ')',  '/',  '*',  '7',
     '8',  '9',  '4',  '5',  '6',  '1',  '2',  '3',
     '0',  '.', 0x0d,    0,    0,    0,    0,    0,
       0,    0,    0,    0,    0,    0,    0,    0,
};

static const UBYTE keytbl_pt_altnorm[] = {
    0x03, '@',
    0x04, 0xf1,         /* the section sign, AltGr-3 as on the board */
    0x05, 0x9c,         /* pound */
    0x07, '{',
    0x08, '[',
    0x09, ']',
    0x0a, '}',
    0,
};

static const UBYTE keytbl_pt_altshft[] = {
    0,
};

static const UBYTE keytbl_pt_altcaps[] = {
    0x03, '@',
    0x04, 0xf1,
    0x05, 0x9c,
    0x07, '{',
    0x08, '[',
    0x09, ']',
    0x0a, '}',
    0,
};

/*
 * The dead keys.  Each pair is the letter typed after the accent and
 * the letter that comes out; ' ' gives the accent on its own, and
 * pressing the dead key twice does the same.
 */
static const UBYTE keytbl_pt_dead0[] = {          /* acute */
    'a', 0xa0, 'e', 0x82, 'i', 0xa1, 'o', 0xa2, 'u', 0xa3,
    'E', 0x90,
    ' ', 0xb2, DEAD(0), 0xb2, 0
};

static const UBYTE keytbl_pt_dead1[] = {          /* grave */
    'a', 0x85, 'e', 0x8a, 'i', 0x8d, 'o', 0x95, 'u', 0x97,
    'A', 0xb6,
    ' ', '`', DEAD(1), '`', 0
};

static const UBYTE keytbl_pt_dead2[] = {          /* tilde */
    'a', 0xb0, 'o', 0xb1, 'n', 0xa4,
    'A', 0xb7, 'O', 0xb8, 'N', 0xa5,
    ' ', '~', DEAD(2), '~', 0
};

static const UBYTE keytbl_pt_dead3[] = {          /* circumflex */
    'a', 0x83, 'e', 0x88, 'i', 0x8c, 'o', 0x93, 'u', 0x96,
    ' ', '^', DEAD(3), '^', 0
};

static const UBYTE * const keytbl_pt_dead[] = {
    keytbl_pt_dead0,
    keytbl_pt_dead1,
    keytbl_pt_dead2,
    keytbl_pt_dead3,
};

static const struct keytbl keytbl_pt = {
    keytbl_pt_norm,
    keytbl_pt_shft,
    keytbl_pt_caps,
    keytbl_pt_altnorm,
    keytbl_pt_altshft,
    keytbl_pt_altcaps,
    keytbl_pt_dead,
    0
};
