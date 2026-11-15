/* GemBSD -- GEM.PRG's Compose key: two characters typed after it, one
 * made of them (N7j, D19's one keyboard path).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The usual sequences of X's Compose key, for the letters Western, Central
 * European and Nordic languages need and a few signs; either order of the
 * two works.  The keys typed are the layout's characters, so a sequence
 * works on every layout that has them.
 */
#ifndef GEM_COMPOSE_H
#define GEM_COMPOSE_H

static const struct compose { char a, b; const char *out; } compose_table[] = {
    /* acute */
    { '\'', 'a', "\xC3\xA1" }, { '\'', 'e', "\xC3\xA9" }, { '\'', 'i', "\xC3\xAD" }, { '\'', 'o', "\xC3\xB3" },
    { '\'', 'u', "\xC3\xBA" }, { '\'', 'y', "\xC3\xBD" }, { '\'', 'A', "\xC3\x81" }, { '\'', 'E', "\xC3\x89" },
    { '\'', 'I', "\xC3\x8D" }, { '\'', 'O', "\xC3\x93" }, { '\'', 'U', "\xC3\x9A" }, { '\'', 'Y', "\xC3\x9D" },
    { '\'', 'c', "\xC4\x87" }, { '\'', 'C', "\xC4\x86" }, { '\'', 'n', "\xC5\x84" }, { '\'', 'N', "\xC5\x83" },
    { '\'', 's', "\xC5\x9B" }, { '\'', 'S', "\xC5\x9A" }, { '\'', 'z', "\xC5\xBA" }, { '\'', 'Z', "\xC5\xB9" },
    /* grave */
    { '`', 'a', "\xC3\xA0" }, { '`', 'e', "\xC3\xA8" }, { '`', 'i', "\xC3\xAC" }, { '`', 'o', "\xC3\xB2" },
    { '`', 'u', "\xC3\xB9" }, { '`', 'A', "\xC3\x80" }, { '`', 'E', "\xC3\x88" }, { '`', 'I', "\xC3\x8C" },
    { '`', 'O', "\xC3\x92" }, { '`', 'U', "\xC3\x99" },
    /* circumflex */
    { '^', 'a', "\xC3\xA2" }, { '^', 'e', "\xC3\xAA" }, { '^', 'i', "\xC3\xAE" }, { '^', 'o', "\xC3\xB4" },
    { '^', 'u', "\xC3\xBB" }, { '^', 'A', "\xC3\x82" }, { '^', 'E', "\xC3\x8A" }, { '^', 'I', "\xC3\x8E" },
    { '^', 'O', "\xC3\x94" }, { '^', 'U', "\xC3\x9B" },
    { '^', '1', "\xC2\xB9" }, { '^', '2', "\xC2\xB2" }, { '^', '3', "\xC2\xB3" },
    /* diaeresis */
    { '"', 'a', "\xC3\xA4" }, { '"', 'e', "\xC3\xAB" }, { '"', 'i', "\xC3\xAF" }, { '"', 'o', "\xC3\xB6" },
    { '"', 'u', "\xC3\xBC" }, { '"', 'y', "\xC3\xBF" }, { '"', 'A', "\xC3\x84" }, { '"', 'E', "\xC3\x8B" },
    { '"', 'I', "\xC3\x8F" }, { '"', 'O', "\xC3\x96" }, { '"', 'U', "\xC3\x9C" },
    /* tilde */
    { '~', 'a', "\xC3\xA3" }, { '~', 'o', "\xC3\xB5" }, { '~', 'n', "\xC3\xB1" }, { '~', 'A', "\xC3\x83" },
    { '~', 'O', "\xC3\x95" }, { '~', 'N', "\xC3\x91" },
    /* cedilla, ogonek */
    { ',', 'c', "\xC3\xA7" }, { ',', 'C', "\xC3\x87" }, { ',', 's', "\xC5\x9F" }, { ',', 'S', "\xC5\x9E" },
    { ',', 't', "\xC8\x9B" }, { ',', 'T', "\xC8\x9A" },
    { ';', 'a', "\xC4\x85" }, { ';', 'A', "\xC4\x84" }, { ';', 'e', "\xC4\x99" }, { ';', 'E', "\xC4\x98" },
    /* caron (c: "c" then the letter, as X's) */
    { 'c', 'c', "\xC4\x8D" }, { 'c', 'C', "\xC4\x8C" }, { 'c', 's', "\xC5\xA1" }, { 'c', 'S', "\xC5\xA0" },
    { 'c', 'z', "\xC5\xBE" }, { 'c', 'Z', "\xC5\xBD" }, { 'c', 'r', "\xC5\x99" }, { 'c', 'R', "\xC5\x98" },
    { 'c', 'e', "\xC4\x9B" }, { 'c', 'E', "\xC4\x9A" }, { 'c', 'n', "\xC5\x88" }, { 'c', 'N', "\xC5\x87" },
    { 'c', 'd', "\xC4\x8F" }, { 'c', 'D', "\xC4\x8E" }, { 'c', 't', "\xC5\xA5" }, { 'c', 'T', "\xC5\xA4" },
    /* breve, double acute, dot, ring, stroke */
    { 'U', 'a', "\xC4\x83" }, { 'U', 'A', "\xC4\x82" }, { 'U', 'g', "\xC4\x9F" }, { 'U', 'G', "\xC4\x9E" },
    { '=', 'o', "\xC5\x91" }, { '=', 'O', "\xC5\x90" }, { '=', 'u', "\xC5\xB1" }, { '=', 'U', "\xC5\xB0" },
    { '.', 'z', "\xC5\xBC" }, { '.', 'Z', "\xC5\xBB" }, { '.', 'i', "\xC4\xB1" }, { '.', 'I', "\xC4\xB0" },
    { 'o', 'a', "\xC3\xA5" }, { 'o', 'A', "\xC3\x85" }, { 'o', 'u', "\xC5\xAF" }, { 'o', 'U', "\xC5\xAE" },
    { '/', 'o', "\xC3\xB8" }, { '/', 'O', "\xC3\x98" }, { '/', 'l', "\xC5\x82" }, { '/', 'L', "\xC5\x81" },
    { '/', 'd', "\xC4\x91" }, { '/', 'D', "\xC4\x90" },
    /* letters of their own */
    { 's', 's', "\xC3\x9F" }, { 'a', 'e', "\xC3\xA6" }, { 'A', 'E', "\xC3\x86" }, { 'o', 'e', "\xC5\x93" },
    { 'O', 'E', "\xC5\x92" }, { 't', 'h', "\xC3\xBE" }, { 'T', 'H', "\xC3\x9E" }, { 'd', '-', "\xC3\xB0" },
    { 'D', '-', "\xC3\x90" },
    /* signs */
    { '=', 'e', "\xE2\x82\xAC" }, { '=', 'E', "\xE2\x82\xAC" }, { '=', 'C', "\xE2\x82\xAC" },
    { 'L', '-', "\xC2\xA3" }, { 'Y', '=', "\xC2\xA5" }, { 'c', '/', "\xC2\xA2" }, { 'c', 'o', "\xC2\xA9" },
    { 'r', 'o', "\xC2\xAE" }, { 't', 'm', "\xE2\x84\xA2" }, { 'o', 'o', "\xC2\xB0" }, { '+', '-', "\xC2\xB1" },
    { 'x', 'x', "\xC3\x97" }, { ':', '-', "\xC3\xB7" }, { '1', '2', "\xC2\xBD" }, { '1', '4', "\xC2\xBC" },
    { '3', '4', "\xC2\xBE" }, { '<', '<', "\xC2\xAB" }, { '>', '>', "\xC2\xBB" }, { '?', '?', "\xC2\xBF" },
    { '!', '!', "\xC2\xA1" }, { '.', '.', "\xE2\x80\xA6" }, { '-', '-', "\xE2\x80\x93" },
    { 'p', '!', "\xC2\xB6" }, { 's', 'o', "\xC2\xA7" }, { '.', '-', "\xC2\xB7" },
};

#endif
