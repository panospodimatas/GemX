# mkdisk.py - Gem-X's disk images, written on the Windows host (D5; X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkdisk.py boot0 [MACHINE]
#       X0w's test disk: the ESP (FAT16, tools/fat.py) with MACHINE's kernel (default qemu, built
#       by tools\kernel.py) as EFI\BOOT\BOOTX64.EFI, and slot A (EROFS, tools/erofs.py) holding
#       /sbin/init = tests/boot/boot0init.c, static-PIE with musl from the sysroot
#       (tools\sysroot.py); written to D:\claudelocal\gemx\out\boot0\disk.img.  X1 replaces the
#       slot's EROFS by ext4 with case folding (D9, D27).
import os, shutil, struct, subprocess, sys, uuid, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import erofs, fat, hostw, sysroot  # noqa: E402

GEMX = hostw.GEMX
OUT = os.path.join(GEMX, 'out')
SECTOR = 512
MB = 1024 * 1024
ESP_TYPE = 'C12A7328-F81F-11D2-BA4B-00A0C93EC93B'
LINUX_FS_TYPE = '0FC63DAF-8483-4772-8E79-3D69D8477DE4'

# every Gem-X program gets these (plan section 9); _FORTIFY_SOURCE comes with fortify-headers (X2)
HARDEN = ['-O2', '-Wall', '-Werror', '-fstack-protector-strong', '-fstack-clash-protection',
          '-ftrivial-auto-var-init=zero']


def die(msg):
    sys.exit('mkdisk: ' + msg)


def static_pie(src, out):
    """A static-PIE musl program from one C file, linked by hand: no compiler-rt yet (X0w)."""
    lib = os.path.join(sysroot.SYSROOT, 'usr', 'lib')
    cc = os.path.join(hostw.LLVMW, 'clang.exe')
    base = ['--target=' + sysroot.TARGET, '--sysroot=' + sysroot.SYSROOT]
    obj = out + '.o'
    r = subprocess.run([cc] + base + HARDEN + ['-fPIE', '-c', src, '-o', obj])
    if r.returncode:
        die('compiling %s failed' % src)
    r = subprocess.run([cc] + base + ['-fuse-ld=lld', '-static-pie', '-nostdlib', '-Wl,-z,relro,-z,now', '-Wl,--no-dynamic-linker',
                                      os.path.join(lib, 'rcrt1.o'), os.path.join(lib, 'crti.o'), obj,
                                      os.path.join(lib, 'libc.a'), os.path.join(lib, 'crtn.o'), '-o', out])
    if r.returncode:
        die('linking %s failed' % out)


def write_gpt(disk, parts, total_size):
    """parts: (type GUID, name, image file); each starts on a 1 MiB boundary (from GemBSD)"""
    n_entries, entry_size = 128, 128
    first_usable, lba = 2048, 2048
    layout = []
    for type_guid, name, image, size in parts:
        size = max(size or 0, os.path.getsize(image))
        sectors = (size + SECTOR - 1) // SECTOR
        layout.append((type_guid, name, image, lba, lba + sectors - 1))
        lba = ((lba + sectors + 2047) // 2048) * 2048
    total_sectors = max(total_size // SECTOR, lba + 2048)
    last_usable = total_sectors - 34
    entries = b''
    for type_guid, name, image, start, end in layout:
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

    with open(disk, 'wb') as f:
        f.truncate(total_sectors * SECTOR)
        mbr = bytearray(SECTOR)                         # the protective MBR
        mbr[446:462] = struct.pack('<BBBBBBBBII', 0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF, 1,
                                   min(total_sectors - 1, 0xFFFFFFFF))
        mbr[510:512] = b'\x55\xaa'
        f.seek(0)
        f.write(mbr)
        f.write(header(1, total_sectors - 1, 2))
        f.write(entries)
        f.seek((total_sectors - 33) * SECTOR)
        f.write(entries)
        f.write(header(total_sectors - 1, 1, total_sectors - 33))
        for _, _, image, start, _ in layout:
            f.seek(start * SECTOR)
            with open(image, 'rb') as src:
                shutil.copyfileobj(src, f, MB)
    print('mkdisk: %s: %d MB: %s' % (os.path.basename(disk), total_sectors * SECTOR // MB,
                                     ', '.join('%s at %d MB' % (n, s * SECTOR // MB) for _, n, _, s, _ in layout)))


def boot0(machine='qemu'):
    kernel = os.path.join(OUT, 'kernel', machine, 'bzImage')
    if not os.path.exists(kernel):
        die('no kernel for %s (py -I tools\\kernel.py %s)' % (machine, machine))
    if not os.path.exists(os.path.join(sysroot.SYSROOT, 'usr', 'lib', 'libc.a')):
        die('no sysroot (py -I tools\\sysroot.py musl-static)')
    work = os.path.join(OUT, 'disk', 'boot0')
    if os.path.isdir(work):
        shutil.rmtree(work)
    root = os.path.join(work, 'root')
    for d in ('sbin', 'proc', 'sys', 'tmp', 'dev'):
        os.makedirs(os.path.join(root, d))
    static_pie(os.path.join(REPO, 'tests', 'boot', 'boot0init.c'), os.path.join(root, 'sbin', 'init'))
    slot = os.path.join(work, 'root.erofs')
    erofs.make(slot, root, 'Gem-X-A')
    esp = os.path.join(work, 'esp.img')
    fat.make(esp, 64, 'EFI', {'EFI/BOOT/BOOTX64.EFI': kernel})
    os.makedirs(os.path.join(OUT, 'boot0'), exist_ok=True)
    disk = os.path.join(OUT, 'boot0', 'disk.img')
    # the slot's partition is 64 MiB, room for X1's verity tree
    write_gpt(disk, [(ESP_TYPE, 'EFI', esp, 64 * MB), (LINUX_FS_TYPE, 'Gem-X-A', slot, 64 * MB)],
              (1 + 64 + 64 + 1) * MB)


def main(argv):
    if not argv or argv[0] != 'boot0':
        die('usage: mkdisk.py boot0 [MACHINE]')
    boot0(*argv[1:])


if __name__ == '__main__':
    main(sys.argv[1:])
