GemX -- the TOS4 theme's icons (2026-11-11)

GemX's own icon set, in the style of Atari's TOS 4 desktop: 32x32 pixel
art in the VDI's sixteen standard pens, no anti-aliasing, a one-pixel
black outline, white top-left and dark grey bottom-right edges like TOS 4's
3D objects, see-through outside the shape.  Drawn new for the NetBSD edition: no
picture of Atari's (or anyone's) was copied or traced.

The sources are the text maps in src/, one per icon: 32 rows of 32 letters,
one letter a pixel (W K R G B C Y M: white, black and the six colours;
l d: light and dark grey; r g b c y m: the light colours; '.': see-through).
tools/mkicons.py makes each an .ICO when the Desktop is built.

The names are the Desktop's: CARD CDROM DISK FILE FLOPPY FOLDER PROGRAM RAM
SYSTEM TERMINAL TRASH TRASHFUL as the other sets have them, and HOME (the
person's folder), APPS (the Applications volume), USB (a removable disk)
and PRINTER -- which a set without them replaces with DISK, CARD and FILE
-- and BEE, GemX's mark: a busy bee, in the spirit of GEM's busy-bee
pointer, drawn for the NetBSD edition and approved by the user (nothing of Atari's or EmuTOS's pixels), the dock's
Desktop and the About box's picture in every icon set (a set without one
takes TOS4's; its 16x16 image is BEE16.txt) -- and MENTOR, the Assistant's
owl (Athena's bird, for Mentor, X21; drawn new 2026-12-02), the dock's
picture right after the bee in every icon set (a set without one takes
TOS4's).  The system applications' own icons (the Console, Notepad,
Midnight Commander) are beside their sources, icon.txt (mc's in
recipes/mc), in the same style.

Copyright (C) 2026 the GemX project.  GPL-2.0-or-later, as GemX.
