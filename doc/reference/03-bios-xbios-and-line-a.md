# BIOS, XBIOS and Line-A

The BIOS is TOS's device layer (characters in and out, drives, vectors), the XBIOS the machine's extras
(screen, sound, serial port, the Falcon's DSP and audio), and Line-A the ST's graphics primitives. On GemX the
BIOS and XBIOS are `bios()` and `xbios()` in libtos, called through `<osbind.h>`'s macros (the Falcon's through
`<falcon.h>` as well); Line-A is `<linea.h>`. Atari programs in GEM68 reach the same code through `TRAP #13`,
`TRAP #14` and the `$Axxx` opcodes.

## BIOS

<!-- mkref: calls BIOS -->

## XBIOS: the ST, STE and TT

<!-- mkref: calls XBIOS tos -->

## XBIOS: the Falcon

The Falcon's calls: its screen modes, its sound system and its DSP 56001. The DSP is emulated by Hatari's
DSP56001 core (`third_party/hatari-dsp`), `libdsp56k.so.0`, which libtos loads the first time a program asks
for it (`lib/tos/dsp.c`).

<!-- mkref: calls XBIOS falcon -->

## Line-A

GemX's names for the sixteen Line-A calls are MiNTLib's (`linea0` to `lineaf`); `<linea.h>` also gives Pure C's
names. A pointer is 64 bits on GemX, so `<linea.h>` says where a structure differs from the ST's.

<!-- mkref: calls LINEA -->

## Left out

BIOS calls of other systems and add-ons:

<!-- mkref: dropped BIOS -->

XBIOS calls of hardware no Atari had (graphics cards, PCI, accelerator boards) and of other systems:

<!-- mkref: dropped XBIOS -->
