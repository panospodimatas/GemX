# mac1.py - gate mac1 (X24d): signed A/B updates on a Mac's firmware -- upd0's seven starts as a Mac mini
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\mac1.py [DISK]
#
# upd0 (tests/qemu/upd0.py) with base0's disk on OVMF, the machine saying it is a Mac mini (Late 2014) through its
# SMBIOS (Apple Inc., Macmini7,1), as the Mac's own firmware says it.  A Mac's firmware starts the disk's removable
# path (EFI/BOOT/BOOTX64.EFI) whatever BootOrder and BootNext say, so there the updater keeps GemX's boot block
# instead (init/update.c, X24d), and GemX's boot program (boot/gemxboot.c) reads it: an update tried once (the slot
# once taken off the block before its kernel starts), confirmed (B first), rolled back (A first), a trial whose root
# cannot be read ending in slot A.  OVMF itself starts whatever it starts -- here, with no GemX boot entries, the
# disk's removable path, as the Mac does.  And System Info names the Mac (sysinfo -s): Apple Mac mini (Late 2014),
# Macmini7,1.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import upd0  # noqa: E402

base0.SMBIOS = ['-smbios', 'type=1,manufacturer=Apple Inc.,product=Macmini7,,1,family=Mac mini']
upd0.GATE = 'mac1'
upd0.MAC = True

if __name__ == '__main__':
    upd0.main(sys.argv[1:])
