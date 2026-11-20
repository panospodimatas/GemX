/*
 * mint/cookie.h - the cookie jar, as MiNTLib's <mint/cookie.h> gives it (the bare-metal edition's C9b6c; GemX's gemlibs)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Getcookie (libtos's bios.c) reads the jar as Ssystem(S_GETCOOKIE) does: _AKP and _IDT the session's, the
 * rest fixed.  A cookie's name is its four characters as a number ('_AKP' 0x5F414B50).
 */
#ifndef _MINT_COOKIE_H
#define _MINT_COOKIE_H

#define C_FOUND         0
#define C_NOTFOUND      (-1)

#define C__CPU          0x5F435055L     /* '_CPU' */
#define C__FPU          0x5F465055L     /* '_FPU' */
#define C__MCH          0x5F4D4348L     /* '_MCH' */
#define C__SND          0x5F534E44L     /* '_SND' */
#define C__AKP          0x5F414B50L     /* '_AKP' */
#define C__IDT          0x5F494454L     /* '_IDT' */
#define C__FLK          0x5F464C4BL     /* '_FLK' */

struct cookie {
    long id;
    long value;
};

/* C_FOUND and, if p_value is not NULL, the value there; or C_NOTFOUND. */
int Getcookie(long cookie, long *p_value);

#endif
