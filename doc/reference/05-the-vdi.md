# The VDI

The VDI is GEM's graphics: workstations, lines, fills, text, raster copies, input and fonts. On GemX each VDI
call is a C function in libvdi (`/System/GEM/lib/libvdi.so.0`, `<vdi.h>`), which draws with cairo into the
window's or screen's surface; `<gem.h>` declares them too. GEM68's Atari programs reach the same functions
through `TRAP #2` with the VDI's opcodes.

GemX has TOS's and GEM/3's calls, GDOS's, SpeedoGDOS's and NVDI's (the fonts, colours and off-screen bitmaps
programs of the nineties expect).

<!-- mkref: calls VDI -->

## Left out

The escapes of devices GemX has no driver for (tablets, plotters, film recorders, a graphics card's own driver):

<!-- mkref: dropped VDI -->
