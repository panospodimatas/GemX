# bios0.py - gate bios0 (X24e): GemX's ISO starts on a PC without UEFI, as a CD and as a USB stick
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\bios0.py [ISO]
#
# The image first: the MBR's boot code (boot/biosmbr.S) reads BIOSBOOT.BIN, El Torito's default entry is x86's
# with BIOSBOOT.BIN and a last section EFI's with EFI.IMG, and the loader's table (boot/gemxbios.S) points at the
# two kernels in EFI.IMG (Linux's "HdrS" there).  Then iso0's live boots under QEMU's SeaBIOS (q35, no OVMF):
#   cd    El Torito's x86 image, the loader's CD entry: KERNELCD.EFI, the live slot on /dev/sr0;
#   stick the MBR, the loader's disk entry: KERNEL.EFI, the slot by PARTLABEL=GemX-Live;
# each with iso0's checks (the kernel for where it started, ext4 on dm-verity, INIT, the live person, GEM) and
# simpledrm on the VESA mode the loader chose.  The screens in OUT\desktop-bios-HOW.png.
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import iso0  # noqa: E402

iso0.GATE = 'bios0'
iso0.OUT = os.path.join(os.path.dirname(iso0.OUT), 'bios0')
check = iso0.check


def image(iso):
    root = iso0.iso_root(iso)
    loader_lba = root.get('BIOSBOOT.BIN', (0, 0))[0]
    with open(iso, 'rb') as f:
        mbr = f.read(512)
        f.seek(22 * 2048)                          # mkiso's boot catalog
        cat = f.read(128)
        f.seek(loader_lba * 2048)
        ldr = f.read(2048)
        cd_off, cd_size, disk_off, disk_size = struct.unpack_from('<IIII', ldr, 16)
        heads = []
        for at in (cd_off, disk_off):
            f.seek(at)
            heads.append(f.read(1024))
    count, sector = struct.unpack_from('<H', mbr, 10)[0], struct.unpack_from('<Q', mbr, 16)[0]
    check('the MBR\'s boot code reads BIOSBOOT.BIN', mbr[2:8] == b'GXMBR1' and loader_lba and
          sector == loader_lba * 4 and count == 8 and mbr[446 + 4] == 0xEE and mbr[510:] == b'\x55\xaa',
          'sector %d, %d sectors; BIOSBOOT.BIN at block %d' % (sector, count, loader_lba))
    x86_lba = struct.unpack_from('<I', cat, 32 + 8)[0]
    efi_lba = struct.unpack_from('<I', cat, 96 + 8)[0]
    check('El Torito: x86 BIOSBOOT.BIN, then a section for EFI.IMG',
          cat[1] == 0 and cat[32] == 0x88 and x86_lba == loader_lba and cat[64] == 0x91 and cat[65] == 0xEF and
          cat[96] == 0x88 and efi_lba == root.get('EFI.IMG', (0, 0))[0],
          'x86 at %d, EFI at %d' % (x86_lba, efi_lba))
    check('the loader\'s kernels: KERNELCD.EFI and KERNEL.EFI in EFI.IMG',
          ldr[8:16] == b'GXBIOS1\0' and all(h[0x202:0x206] == b'HdrS' for h in heads) and cd_size and disk_size,
          'CD %d (%d bytes), stick %d (%d bytes)' % (cd_off, cd_size, disk_off, disk_size))


def main(argv):
    import mkdisk
    iso = argv[0] if argv else os.path.join(iso0.GEMX_OUT, 'iso', 'gemx-%s-x86_64.iso' % mkdisk.SYSTEM_VERSION)
    if not os.path.exists(iso):
        sys.exit('bios0: no %s (py -I tools\\mkiso.py)' % iso)
    os.makedirs(iso0.OUT, exist_ok=True)
    image(iso)
    iso0.live_boots(iso, bios=True)
    n, bad = len(iso0.checks), iso0.checks.count(False)
    print('bios0: %d of %d checks passed' % (n - bad, n))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
