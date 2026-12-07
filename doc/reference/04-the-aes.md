# The AES

The AES is GEM's application environment: applications, events, windows, menus, objects and forms, resources,
the file selector, the scrap and the shell. On GemX each AES call is a C function in libaes
(`/System/GEM/lib/libaes.so.0`, `<aes.h>`), which talks to GEM.PRG, the display server; gemlib's
multithread-safe `mt_` forms are in libgem (`<gem.h>`). GEM68's Atari programs reach the same functions through
`TRAP #2` with the AES's opcodes.

GemX has every AES call tos.hyp lists: TOS's, MagiC's, the WDialog library's, Geneva's, N.AES's, FreeGEM's, PC
GEM's and the rest. One is renamed: XaAES's `shutdown` is `xa_shutdown`, since POSIX's `shutdown` is the
socket call.

<!-- mkref: calls AES -->
