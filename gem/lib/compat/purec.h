/* GemX -- the Pure C profile's header, included ahead of every source by
 * -include compat/purec.h, with -I/System/GEM/include/compat/purec (tools/gemlibs.py
 * purec(); C9b6d, the bare-metal edition's, its D30).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What Pure C gave an Atari program: __PUREC__ and __TOS__, cdecl and
 * pascal defined away; <aes.h> and <vdi.h> with Pure C's int bindings
 * (compat/purec/, made by tools/gen-purec.py over the native short ones);
 * <tos.h>, <ext.h> and <linea.h>.  GemX's names and text are UTF-8: a
 * source in the ST's character set keeps its bytes as they are.
 */
#ifndef _COMPAT_PUREC_H
#define _COMPAT_PUREC_H

#define __PUREC__   0x0110
#define __TOS__     1
#define cdecl
#define pascal

#endif
