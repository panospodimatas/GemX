# GemX's own calls

What GemX's headers declare beyond tos.hyp's lists: the AES's and VDI's calls for things an Atari never had (the
system's theme and language changing under a running program, Unicode keys, the PC's own keys, a full-screen
program), libtos's for the system around it, the conio library, and the helpers each header keeps for its own
use. The "What" column is the header's own comment, where it has one; read the header for the whole of it.

## The AES: `<aes.h>`

<!-- mkref: extensions gem/lib/aes/aes.h -->

## The VDI: `<vdi.h>`

<!-- mkref: extensions gem/lib/vdi/vdi.h -->

## gemlib: `<gem.h>`

gemlib's header declares the AES and the VDI again for programs written for gemlib, with its `mt_` forms and its
own helpers (rectangles, object trees, the `GRECT` forms of the window calls).

<!-- mkref: extensions gem/lib/gemlib/gem.h -->

## GEMDOS, BIOS and XBIOS: `<osbind.h>`

<!-- mkref: extensions lib/tos/include/osbind.h -->

## MiNT: `<mintbind.h>`

<!-- mkref: extensions lib/tos/include/mintbind.h -->

## The system: `<gemxsys.h>`

<!-- mkref: extensions lib/tos/include/gemxsys.h -->

## The console: `<conio.h>`

<!-- mkref: extensions lib/tos/include/conio.h -->

## Sound: `<sound.h>` and `<xbsound.h>`

<!-- mkref: extensions lib/tos/include/sound.h -->

<!-- mkref: extensions lib/tos/include/xbsound.h -->

## The Falcon: `<falcon.h>`

<!-- mkref: extensions lib/tos/include/falcon.h -->

## Line-A: `<linea.h>`

<!-- mkref: extensions lib/tos/include/linea.h -->
