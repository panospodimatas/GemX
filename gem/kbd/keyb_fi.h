/*
 * keyb_fi.h - Finnish keyboard layout definition
 *
 * Copyright (C) 2005-2026 The EmuTOS development team
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

/*
 * The Finnish layout is the Swedish one.  Not nearly, and not by
 * convenience: they are the same board.  The letters sit in the same
 * places, oe and ae to the right of L and aa to the right of P, and
 * the four alt combinations this driver models -- the brackets and
 * the two accents -- are the same as well.  Finland and Sweden have
 * been one keyboard since the machines that came with them, which is
 * why keyb_se.h has said "Swedish/Finnish" on its first line all
 * along.
 *
 * So this names the layout rather than copying it.  A hundred lines
 * of duplicated table would say the two are separate things, and the
 * next person to correct a key in one of them would leave the other
 * wrong.  If a real difference ever turns up -- something in the
 * multilingual arrangement, most likely -- this is where it goes, and
 * the tables it takes over from are next door.
 */

#include "keyb_se.h"

static const struct keytbl keytbl_fi = {
    keytbl_se_norm,
    keytbl_se_shft,
    keytbl_se_caps,
    keytbl_se_altnorm,
    keytbl_se_altshft,
    keytbl_se_altcaps,
    NULL,
    0
};
