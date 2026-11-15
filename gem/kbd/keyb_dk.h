/*
 * keyb_dk.h - Danish keyboard layout definition
 *
 * Copyright (C) 2016-2026 The EmuTOS development team
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

/*
 * Danish and Norwegian keyboards are the same board with two keys
 * exchanged: to the right of L, a Dane has ae then oe, a Norwegian
 * oe then ae.  Everything else here -- the aa key, the dead-key
 * positions, the alt combinations, the extra key beside the left
 * shift -- is identical, so this is keyb_no.h with scancodes 0x27
 * and 0x28 swapped in the three tables that carry them.
 */

static const UBYTE keytbl_dk_norm[] = {
       0, 0x1b,  '1',  '2',  '3',  '4',  '5',  '6',
     '7',  '8',  '9',  '0',  '+', 0x82,    8, 0x09,
     'q',  'w',  'e',  'r',  't',  'y',  'u',  'i',
     'o',  'p', 0x86, 0x81, 0x0d,    0,  'a',  's',
     'd',  'f',  'g',  'h',  'j',  'k',  'l', 0x91,
    0xb3, '\'',    0, '\\',  'z',  'x',  'c',  'v',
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

static const UBYTE keytbl_dk_shft[] = {
       0, 0x1b,  '!', '\"',  '#',  '$',  '%',  '&',
     '/',  '(',  ')',  '=',  '?', 0x90,    8, 0x09,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',
     'O',  'P', 0x8f, 0x9a, 0x0d,    0,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L', 0x92,
    0xb2,  '*',    0,  '|',  'Z',  'X',  'C',  'V',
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

static const UBYTE keytbl_dk_caps[] = {
       0, 0x1b,  '1',  '2',  '3',  '4',  '5',  '6',
     '7',  '8',  '9',  '0',  '+', 0x90,    8, 0x09,
     'Q',  'W',  'E',  'R',  'T',  'Y',  'U',  'I',
     'O',  'P', 0x8f, 0x9a, 0x0d,    0,  'A',  'S',
     'D',  'F',  'G',  'H',  'J',  'K',  'L', 0x92,
    0xb2, '\'',    0,  '|',  'Z',  'X',  'C',  'V',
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

static const UBYTE keytbl_dk_altnorm[] = {
    0x1a, '[',
    0x1b, ']',
    0x28, '`',
    0x2b, '^',
    0,
};

static const UBYTE keytbl_dk_altshft[] = {
    0x1a, '{',
    0x1b, '}',
    0x28, '~',
    0x2b, '@',
    0,
};

static const UBYTE keytbl_dk_altcaps[] = {
    0x1a, '[',
    0x1b, ']',
    0x28, '`',
    0x2b, '^',
    0,
};

static const struct keytbl keytbl_dk = {
    keytbl_dk_norm,
    keytbl_dk_shft,
    keytbl_dk_caps,
    keytbl_dk_altnorm,
    keytbl_dk_altshft,
    keytbl_dk_altcaps,
    NULL,
    0
};
