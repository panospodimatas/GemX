/*
 * NAppGUI's osgui on GEM: a key's character.
 * The bare-metal edition's, MIT (as NAppGUI's).
 *
 * File: oskeychar.c
 *
 * GEM's key word is the scan code over a byte, and that byte is a position in the charset of the keyboard's
 * country.  What NAppGUI's views take as text is UTF-8, so the key becomes the Unicode character it stands for.
 * GemX: GEM.PRG knows it (the layout's or Compose's character, as libaes's ot_key_char gives it for the key
 * evnt_multi last answered), where the bare-metal edition read the _AKP cookie and the kernel's tables.  The answer is in EvKey's
 * ch, the bare-metal edition's field (draw2d/guictx.hxx).
 */

#include "osgui_gemx.inl"
#include <aes.h>

uint32_t _osgui_key_char(const int16_t key, const int16_t kstate)
{
    long u;
    if (kstate & (4 | 8))
        return 0;           /* Control's and Alternate's keys are commands */
    u = ot_key_char(key);
    if (u < 32 || u == 127)
        return 0;
    return (uint32_t)u;
}
