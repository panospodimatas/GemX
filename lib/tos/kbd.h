/*	tos_kbd.h - the keyboard's tables, EmuTOS's (bios/ikbd.h)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	A layout is struct keytbl: for each ST scan code (0..127) the
 *	character unshifted, shifted and with Caps Lock; the Alt tables
 *	(scan code, character) pairs ended by a 0, or 128 entries with
 *	DUAL_KEYBOARD; the dead keys' tables.  The US layout is built in
 *	(tos_keyb_us.h, EmuTOS's bios/keyb_us.h); the others are files,
 *	the bare-metal edition's .KBD format (N4b).
 */
#ifndef _TOS_TOS_KBD_H_
#define _TOS_TOS_KBD_H_

typedef uint8_t		UBYTE;
typedef int16_t		WORD;

#define	DEADMIN		1		/* characters DEADMIN..DEADMAX are dead keys */
#define	DEADMAX		7
#define	DUAL_KEYBOARD	0x0001		/* the alt tables are 128 entries */

struct keytbl {
	const UBYTE	*norm;
	const UBYTE	*shft;
	const UBYTE	*caps;
	const UBYTE	*altnorm;
	const UBYTE	*altshft;
	const UBYTE	*altcaps;
	const UBYTE * const *dead;
	WORD		features;
};

extern const struct keytbl *tos_keytbl;	/* the layout in force */

#endif /* _TOS_TOS_KBD_H_ */
