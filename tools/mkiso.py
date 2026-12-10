# mkiso.py - GemX's ISO: one image that is a CD and a disk (X24a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkiso.py [live [MACHINE]]
#       out\iso\gemx-VERSION-x86_64.iso: an ISO 9660 file system (ECMA-119) that is a GPT disk too, as
#       xorriso's hybrid images are -- burnt to a CD or DVD, or written whole to a USB stick:
#
#         - the ISO's system area (its first 32 KiB, unused by ISO 9660) holds the protective MBR and the GPT
#           (128 entries, 16 KiB); the backup GPT is in the image's last 33 sectors, inside the ISO's volume;
#         - (X24e, PCs without UEFI) BIOSBOOT.BIN, GemX's BIOS loader (boot/gemxbios.S, tools/biosboot.py), is
#           El Torito's x86 boot image (the catalog's default entry; EFI's is a section after it) and what the
#           MBR's boot code (boot/biosmbr.S, its first 440 bytes) reads on a stick: it starts KERNELCD.EFI or
#           KERNEL.EFI, read straight from EFI.IMG (their places in it: tools/fat.py's extent);
#         - EFI.IMG, the ESP's FAT (31 MB: El Torito's sector count is 16 bits), is a file of the ISO, El Torito's
#           EFI boot image (platform EFh, no emulation) and the GPT's EFI partition: gemxboot as
#           \EFI\BOOT\BOOTX64.EFI, KERNEL.EFI (a stick: the slot by its partition, PARTLABEL=GemX-Live) and
#           KERNELCD.EFI (a CD: the slot on /dev/sr0 at its place in the ISO, mapped by dm-linear) -- gemxboot
#           starts the one for where it was started from;
#         - INSTALL.IMG, the installed system's ESP (X24c: what the installer, init/sysinstall.c, writes into the
#           disk's EFI partition whole): gemxboot as the fallback path's and as each slot's A.EFI and B.EFI, the
#           slots' kernels KERNELA.EFI and KERNELB.EFI (each with its slot's dm-verity table: PARTLABEL=GemX-A,
#           GemX-B), the boot picture -- as tools/mkdisk.py base0's ESP; a file of the ISO and the GPT's
#           GemX-Install partition (Linux's type: the firmware starts nothing from it);
#         - LIVE.IMG, the live slot (ext4 and its dm-verity hash tree, tools/mkdisk.py slot_image), is a file of
#           the ISO and the GPT's GemX-Live partition (an installed GemX's slots are GemX-A and GemX-B: no clash);
#           the installer copies it into both;
#         - README.TXT; COPYING.TXT, the GPL's text (GemX's own code is GPL-2.0-or-later); LICENSES.TXT, every
#           part of the system and its terms (X24f: tools/licenses.py's INDEX.TXT, the slot's
#           /System/share/licenses/INDEX.TXT).
#
#       Each file starts on a 1 MiB boundary (the partitions' alignment); the ESP at 1 MiB, INSTALL.IMG at 33 MiB,
#       the slot after it.
#       ISO 9660 level 1 names, no Joliet or Rock Ridge (the files are for the firmware and the kernel).
#   (tools/release.py makes a release's: the release's system key, the sources beside it, the checksums.)
#   py -I tools\mkiso.py image ESP SLOT OUT
#       the image alone from an ESP image and a slot (tools and tests).
import datetime, os, shutil, struct, sys, uuid, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw  # noqa: E402

OUT = arch.OUT
MB = 1024 * 1024
BLOCK = 2048                                # the ISO's logical block
SECTOR = 512                                # the GPT's
ESP_MB = 31                                 # El Torito's sector count: 16 bits of 512-byte sectors (32 MB less one)
ESP_AT = 1 * MB
INSTALL_AT = ESP_AT + 32 * MB
ESP_TYPE = 'C12A7328-F81F-11D2-BA4B-00A0C93EC93B'
LINUX_FS_TYPE = '0FC63DAF-8483-4772-8E79-3D69D8477DE4'
LIVE = 'GemX-Live'
INSTALL = 'GemX-Install'


def slot_at(install=None):
    """where LIVE.IMG starts: after INSTALL.IMG (whole MiB), or at INSTALL_AT with none"""
    return INSTALL_AT + ((os.path.getsize(install) + MB - 1) // MB * MB if install else 0)


def die(msg):
    sys.exit('mkiso: ' + msg)


def both16(n):
    return struct.pack('<H', n) + struct.pack('>H', n)


def both32(n):
    return struct.pack('<I', n) + struct.pack('>I', n)


def a_chars(s, n):
    return s.upper().encode('ascii').ljust(n, b' ')[:n]


def dir_date(t):
    return struct.pack('<BBBBBBb', t.year - 1900, t.month, t.day, t.hour, t.minute, t.second, 0)


def vol_date(t):
    return (t.strftime('%Y%m%d%H%M%S') + '00').encode('ascii') + b'\0'


def dir_record(name, extent, size, flags, t):
    """an ISO 9660 directory record (ECMA-119 9.1): name bytes (b'\\0' '.', b'\\1' '..', or 'NAME.EXT;1')"""
    n = len(name)
    length = 33 + n + (1 - n % 2)               # padded to an even length
    r = struct.pack('<BB', length, 0) + both32(extent) + both32(size) + dir_date(t) + struct.pack('<BBB', flags, 0, 0)
    r += both16(1) + struct.pack('<B', n) + name
    return r.ljust(length, b'\0')


def gpt(f, total_sectors, parts, boot_code=b''):
    """the protective MBR and the GPT in the system area, the backup at the end; parts: (type, name, byte offset,
    byte size); boot_code: the MBR's first 440 bytes (X24e: boot/biosmbr.S)"""
    n_entries, entry_size, first_usable = 128, 128, 34
    last_usable = total_sectors - 34
    entries = b''
    for type_guid, name, at, size in parts:
        start, end = at // SECTOR, (at + size) // SECTOR - 1
        if start < first_usable or end > last_usable:
            die('%s outside the GPT\'s usable sectors' % name)
        entries += (uuid.UUID(type_guid).bytes_le + uuid.uuid4().bytes_le + struct.pack('<QQQ', start, end, 0) +
                    name.encode('utf-16-le').ljust(72, b'\0'))
    entries = entries.ljust(n_entries * entry_size, b'\0')
    ecrc = zlib.crc32(entries) & 0xffffffff
    disk_guid = uuid.uuid4().bytes_le

    def header(current, backup, entries_lba):
        h = struct.pack('<8sIIIIQQQQ16sQIII', b'EFI PART', 0x00010000, 92, 0, 0, current, backup,
                        first_usable, last_usable, disk_guid, entries_lba, n_entries, entry_size, ecrc)
        h = h[:16] + struct.pack('<I', zlib.crc32(h) & 0xffffffff) + h[20:]
        return h.ljust(SECTOR, b'\0')

    mbr = bytearray(SECTOR)                         # the protective MBR (a hybrid MBR is not needed: UEFI reads GPT)
    mbr[0:len(boot_code)] = boot_code               # (a BIOS runs it; its partition stays not active: UEFI's rule)
    mbr[446:462] = struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF, 1, min(total_sectors - 1, 0xFFFFFFFF))
    mbr[510:512] = b'\x55\xaa'
    f.seek(0)
    f.write(bytes(mbr) + header(1, total_sectors - 1, 2) + entries)
    f.seek((total_sectors - 33) * SECTOR)
    f.write(entries + header(total_sectors - 1, 1, total_sectors - 33))


def image(esp, slot, out, version='live', readme=None, install=None, texts=(), bios=None):
    """the hybrid image at out from the ESP's FAT image (ESP_MB at most), the live slot, (X24c) the installed
    system's ESP and (X24f) texts, (NAME.TXT, bytes) at the ISO's top beside README.TXT; (X24e) bios: the BIOS
    loader's kernels, {'cd': (byte offset in the ESP's image, size), 'disk': (...)}"""
    esp_size, slot_size = os.path.getsize(esp), os.path.getsize(slot)
    SLOT_AT = slot_at(install)
    if esp_size > ESP_MB * MB:
        die('the ESP is %d bytes, more than %d MB' % (esp_size, ESP_MB))
    if slot_size >= 1 << 32:
        die('the slot is 4 GB or more: one ISO 9660 extent holds less (a multi-extent file is not written)')
    t = datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0, tzinfo=None)
    readme = (readme or 'GemX %s for x86-64 PCs and Intel Macs.\r\nWrite this image whole to a USB stick, or burn it '
              'to a DVD, and start the computer from it (UEFI, or a PC\'s BIOS).\r\nGemX\'s own code is free software under the GNU GPL, '
              'version 2 or later (COPYING.TXT); every part of the system and its terms: LICENSES.TXT.  The source of '
              'every part is offered beside this image (gemx-%s-sources).\r\nhttps://github.com/panospodimatas/GemX\r\n'
              % (version, version)).encode('ascii')
    # the blocks: 16 the PVD, 17 El Torito's boot record, 18 the terminator, 19 and 20 the path tables (L, M),
    # 21 the root directory, 22 the boot catalog, 23 README.TXT, then the texts; EFI.IMG at ESP_AT, INSTALL.IMG at
    # INSTALL_AT, LIVE.IMG at SLOT_AT
    PVD, BOOT, TERM, LPATH, MPATH, ROOT, CAT, README = range(16, 24)
    placed, lba = [], README + 1
    if bios:                                    # X24e: the BIOS loader, El Torito's x86 image and the MBR's
        import biosboot
        texts = [('BIOSBOOT.BIN', biosboot.loader(*((ESP_AT + bios[k][0], bios[k][1]) for k in ('cd', 'disk'))))] + \
            list(texts)
    for name, data in texts:
        placed.append((name, lba, data))
        lba += (len(data) + BLOCK - 1) // BLOCK
    esp_lba, slot_lba = ESP_AT // BLOCK, SLOT_AT // BLOCK
    install_size = os.path.getsize(install) if install else 0
    if lba * BLOCK > ESP_AT or ESP_AT + esp_size > INSTALL_AT or INSTALL_AT + install_size > SLOT_AT:
        die('the layout does not fit')
    end = SLOT_AT + slot_size
    end = (end + MB - 1) // MB * MB + MB         # whole MiB, and a MiB more for the backup GPT
    total_blocks = end // BLOCK
    files = [(b'BOOT.CAT;1', CAT, BLOCK), (b'EFI.IMG;1', esp_lba, esp_size), (b'LIVE.IMG;1', slot_lba, slot_size),
             (b'README.TXT;1', README, len(readme))] + [(n.encode('ascii') + b';1', at, len(d)) for n, at, d in placed]
    if install:
        files.append((b'INSTALL.IMG;1', INSTALL_AT // BLOCK, install_size))
    root = dir_record(b'\0', ROOT, BLOCK, 2, t) + dir_record(b'\1', ROOT, BLOCK, 2, t)
    for name, lba, size in sorted(files):
        root += dir_record(name, lba, size, 0, t)
    if len(root) > BLOCK:
        die('the root directory is more than a block')
    path_l = struct.pack('<BBIH', 1, 0, ROOT, 1) + b'\0\0'
    path_m = struct.pack('>BBIH', 1, 0, ROOT, 1) + b'\0\0'
    pvd = (b'\x01CD001\x01\x00' + a_chars('', 32) + a_chars('GEMX', 32) + bytes(8) + both32(total_blocks) + bytes(32) +
           both16(1) + both16(1) + both16(BLOCK) + both32(len(path_l)) + struct.pack('<II', LPATH, 0) +
           struct.pack('>II', MPATH, 0) + dir_record(b'\0', ROOT, BLOCK, 2, t) + a_chars('GEMX', 128) +
           a_chars('GEMX', 128) + a_chars('GEMX MKISO', 128) + a_chars('GEMX', 128) + bytes(37 * 3) +
           vol_date(t) + vol_date(t) + b'0' * 16 + b'\0' + vol_date(t) + b'\x01\x00')
    pvd = pvd.ljust(BLOCK, b'\0')
    boot = (b'\x00CD001\x01' + b'EL TORITO SPECIFICATION'.ljust(32, b'\0') + bytes(32) +
            struct.pack('<I', CAT)).ljust(BLOCK, b'\0')
    term = b'\xffCD001\x01'.ljust(BLOCK, b'\0')
    # the boot catalog: a validation entry for EFI (platform EFh), the default entry: no emulation, EFI.IMG --
    # with the BIOS loader (X24e), as xorriso's: the validation entry and the default entry for x86 (platform 0,
    # BIOSBOOT.BIN, its four 512-byte sectors), then a last section for EFI with EFI.IMG
    sectors = (esp_size + SECTOR - 1) // SECTOR
    efi = struct.pack('<BBHBBHI', 0x88, 0, 0, 0, 0, min(sectors, 0xFFFF), esp_lba).ljust(32, b'\0')
    loader = [at for n, at, d in placed if n == 'BIOSBOOT.BIN']
    val = bytearray(struct.pack('<BBH24sHBB', 1, 0 if loader else 0xEF, 0, b'GemX'.ljust(24, b'\0'), 0, 0x55, 0xAA))
    val[28:30] = struct.pack('<H', (-sum(struct.unpack('<16H', bytes(val))) & 0xffff))
    if loader:
        x86 = struct.pack('<BBHBBHI', 0x88, 0, 0, 0, 0, 4, loader[0]).ljust(32, b'\0')
        section = struct.pack('<BBH28s', 0x91, 0xEF, 1, b'UEFI'.ljust(28, b'\0'))
        cat = (bytes(val) + x86 + section + efi).ljust(BLOCK, b'\0')
    else:
        cat = (bytes(val) + efi).ljust(BLOCK, b'\0')
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, 'wb') as f:
        f.truncate(end)
        for lba, data in ((PVD, pvd), (BOOT, boot), (TERM, term), (LPATH, path_l), (MPATH, path_m), (ROOT, root),
                          (CAT, cat), (README, readme)) + tuple((at, d) for n, at, d in placed):
            f.seek(lba * BLOCK)
            f.write(data)
        for at, src in ((ESP_AT, esp), (INSTALL_AT, install), (SLOT_AT, slot)):
            if not src:
                continue
            f.seek(at)
            with open(src, 'rb') as s:
                shutil.copyfileobj(s, f, MB)
        gpt(f, end // SECTOR, [(ESP_TYPE, 'EFI', ESP_AT, esp_size)] +
            ([(LINUX_FS_TYPE, INSTALL, INSTALL_AT, install_size)] if install else []) +
            [(LINUX_FS_TYPE, LIVE, SLOT_AT, slot_size)],
            boot_code=biosboot.mbr(loader[0] * (BLOCK // SECTOR)) if loader else b'')
    print('mkiso: %s: %d MB: %sEFI.IMG at %d MB (El Torito, EFI), %sLIVE.IMG at %d MB (%s)' % (
        os.path.basename(out), end // MB, 'BIOSBOOT.BIN (El Torito, BIOS; the MBR\'s), ' if loader else '', ESP_AT // MB,
        'INSTALL.IMG at %d MB (%s), ' % (INSTALL_AT // MB, INSTALL) if install else '', SLOT_AT // MB, LIVE))
    return out


def live_kernels(machine, v, slot_size, work, at=None):
    """the stick's kernel (the slot by its partition's name) and the CD's (dm-linear over /dev/sr0 at the slot's
    place, at, dm-verity over that): (KERNEL.EFI, KERNELCD.EFI)"""
    at = slot_at() if at is None else at
    import mkdisk, verity
    stick = mkdisk.slot_kernel(machine, v, 0, os.path.join(work, 'KERNEL.EFI'),
                               root=(verity.table('gemx-live', 'PARTLABEL=' + LIVE, v), 'PARTLABEL=' + LIVE, '/dev/dm-0'))
    linear = 'gemx-cd,,,ro,0 %d linear /dev/sr0 %d' % (slot_size // SECTOR, at // SECTOR)
    cd = mkdisk.slot_kernel(machine, v, 0, os.path.join(work, 'KERNELCD.EFI'),
                            root=(linear + ';' + verity.table('gemx-live', '/dev/dm-0', v), '/dev/sr0', '/dev/dm-1'))
    return stick, cd


def texts():
    """COPYING.TXT and LICENSES.TXT, CR LF (the slot's INDEX.TXT, which slot_image has just written)"""
    crlf = lambda b: b.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    return [('COPYING.TXT', crlf(open(os.path.join(REPO, 'doc', 'license.txt'), 'rb').read())),
            ('LICENSES.TXT', crlf(open(os.path.join(OUT, 'licenses', 'INDEX.TXT'), 'rb').read()))]


def mac_icon():
    """X24d: GemX's icon in a Mac's boot picker, .VolumeIcon.icns at an ESP's top (tools/macicon.py); none off x86"""
    if arch.ARCH != 'x86_64':
        return {}
    import macicon
    return {'.VolumeIcon.icns': macicon.build(os.path.join(arch.OBJ, 'macicon', 'VolumeIcon.icns'))}


def live(machine=arch.MACHINE, out=None, work=None):
    """out\\iso\\gemx-VERSION-ARCH.iso (or out): base0's userland as the live slot, its kernels, gemxboot"""
    import efiboot, fat, mkdisk, userland
    if not arch.A['efi_boot']:
        die('the ISO is for UEFI machines (x86-64; arm64 later)')
    work = work or os.path.join(OUT, 'disk', 'iso')
    if os.path.isdir(work):
        hostw.rmtree(work)
    os.makedirs(work)
    slot, v = mkdisk.slot_image(machine, work, mkdisk.SYSTEM_VERSION)
    # the installed system's ESP (X24c): base0's, each slot's kernel with its own verity table
    gx = efiboot.build()
    ka = mkdisk.slot_kernel(machine, v, 0, os.path.join(work, 'KERNELA.EFI'))
    kb = mkdisk.slot_kernel(machine, v, 1, os.path.join(work, 'KERNELB.EFI'))
    files = {'EFI/BOOT/' + arch.A['efi_boot']: gx, 'EFI/BOOT/KERNEL.EFI': ka, 'EFI/GEMX/A.EFI': gx,
             'EFI/GEMX/B.EFI': gx, 'EFI/GEMX/KERNELA.EFI': ka, 'EFI/GEMX/KERNELB.EFI': kb,
             'EFI/GEMX/BOOT.IMG': userland.boot_image()}
    mac = mac_icon()
    files.update(mac)
    install = os.path.join(work, 'install.img')
    fat.make(install, fat.size_mb(files), 'EFI', files)
    stick, cd = live_kernels(machine, v, os.path.getsize(slot), work, slot_at(install))
    files = {'EFI/BOOT/' + arch.A['efi_boot']: gx, 'EFI/BOOT/KERNEL.EFI': stick,
             'EFI/BOOT/KERNELCD.EFI': cd, 'EFI/GEMX/BOOT.IMG': userland.boot_image()}
    files.update(mac)
    esp = os.path.join(work, 'esp.img')
    fat.make(esp, ESP_MB, 'GEMX', files)
    out = out or os.path.join(OUT, 'iso', 'gemx-%s-%s.iso' % (mkdisk.SYSTEM_VERSION, arch.ARCH))
    bios = {'cd': fat.extent(esp, 'EFI/BOOT/KERNELCD.EFI'), 'disk': fat.extent(esp, 'EFI/BOOT/KERNEL.EFI')}
    return image(esp, slot, out, mkdisk.SYSTEM_VERSION, install=install, texts=texts(), bios=bios)


def main(argv):
    if argv[:1] == ['image'] and len(argv) == 4:
        image(argv[1], argv[2], argv[3])
    elif not argv or argv[0] == 'live':
        live(*argv[1:2])
    else:
        die('usage: mkiso.py [live [MACHINE]] | image ESP SLOT OUT')


if __name__ == '__main__':
    main(sys.argv[1:])
