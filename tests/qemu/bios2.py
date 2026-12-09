# bios2.py - gate bios2 (X24e): signed A/B updates on a PC without UEFI -- upd0's seven starts under SeaBIOS
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\bios2.py [DISK]
#
# upd0 (tests/qemu/upd0.py) with base0's disk under QEMU's SeaBIOS (q35, no OVMF): the disk's MBR code starts
# GemX's BIOS loader (tools/mkdisk.py puts both there, with no boot block: the loader starts slot A); at its first
# start the updater makes the boot block (GemX A first) where UEFI's boot entries would be, and from then on the
# block is BootOrder and BootNext: an update into B tried once (the loader takes the slot off the block before the
# kernel starts), confirmed (B first), rolled back (A first), a trial whose root cannot be read ending in slot A.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import upd0  # noqa: E402

base0.BIOS = True
upd0.GATE = 'bios2'
upd0.BIOS = True

if __name__ == '__main__':
    upd0.main(sys.argv[1:])
