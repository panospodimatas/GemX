# bios1.py - gate bios1 (X24e): GemX installed from its ISO on a PC without UEFI, and the installed GemX started
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\bios1.py [ISO]
#
# inst0's install and start under QEMU's SeaBIOS (q35, no OVMF): the live system from the CD (El Torito's x86
# image, GemX's BIOS loader), INSTALL.PRG unattended onto the empty disk -- sysinstall's update entries writes
# GemX's BIOS code (the MBR's code, the loader at sector 48) and the boot block (sector 40: GemX A first) where
# UEFI's boot entries would be -- then the disk alone: the MBR, the loader, the block, slot A's kernel found by
# name in the EFI partition's FAT16, INIT, Data, the login form.  The screen in OUT\login.png.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import inst0  # noqa: E402

inst0.GATE = 'bios1'
inst0.BIOS = True
inst0.OUT = os.path.join(os.path.dirname(inst0.OUT), 'bios1')

if __name__ == '__main__':
    inst0.main(sys.argv[1:])
