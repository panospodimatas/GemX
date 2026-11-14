# fat.py - FAT16 images for the EFI system partition, written in Python (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\fat.py IMAGE SIZE_MB LABEL DEST=SOURCE...     e.g. EFI/BOOT/BOOTX64.EFI=bzImage
#
# Short (8.3, upper-case) names only: the ESP holds EFI\BOOT\BOOTX64.EFI and EFI\GEMX\*.EFI.
# 512-byte sectors, 4 sectors (2 KiB) per cluster, two FATs, 512 root entries.  The result is
# what mkfs.vfat -F 16 makes; OVMF, the Mac mini's firmware and Linux read it.
import os, struct, sys, time

SECTOR = 512
SPC = 4                                      # sectors per cluster
CLUSTER = SECTOR * SPC
ROOT_ENTRIES = 512


def _short(name):
    base, _, ext = name.upper().partition('.')
    if not (1 <= len(base) <= 8 and len(ext) <= 3) or any(c in base + ext for c in ' "*+,/:;<=>?[\\]|.'):
        sys.exit('fat: %r is not an 8.3 name' % name)
    return base.ljust(8).encode('ascii') + ext.ljust(3).encode('ascii')


def _stamp():
    t = time.localtime()
    return (((t.tm_hour << 11) | (t.tm_min << 5) | (t.tm_sec // 2)),
            ((max(t.tm_year - 1980, 0) << 9) | (t.tm_mon << 5) | t.tm_mday))


def _entry(name11, attr, cluster, size):
    tm, dt = _stamp()
    return struct.pack('<11sBBBHHHHHHHI', name11, attr, 0, 0, tm, dt, dt, 0, tm, dt, cluster, size)


def make(image, size_mb, label, files):
    """files: {'EFI/BOOT/BOOTX64.EFI': host path, ...}"""
    total = size_mb * 1024 * 1024 // SECTOR
    reserved = 4
    root_secs = ROOT_ENTRIES * 32 // SECTOR
    # FAT size: enough 16-bit entries for every data cluster
    fat_secs = 1
    while True:
        data = total - reserved - 2 * fat_secs - root_secs
        clusters = data // SPC
        if (clusters + 2) * 2 <= fat_secs * SECTOR:
            break
        fat_secs += 1
    if not 4085 <= clusters < 65525:
        sys.exit('fat: %d MB gives %d clusters, not a FAT16 size' % (size_mb, clusters))

    # the tree: directories get clusters first, then files
    tree = {'': {}}
    for dest in files:
        parts = dest.split('/')
        for i in range(1, len(parts)):
            tree.setdefault('/'.join(parts[:i]), {})
    fat = [0xFFF8, 0xFFFF] + [0] * clusters
    next_free = [2]

    def alloc(nbytes):
        n = max(1, (nbytes + CLUSTER - 1) // CLUSTER)
        first = next_free[0]
        for c in range(first, first + n):
            fat[c] = c + 1
        fat[first + n - 1] = 0xFFFF
        next_free[0] += n
        if next_free[0] > clusters + 2:
            sys.exit('fat: %s is full' % image)
        return first

    dir_cluster = {}
    for d in sorted(k for k in tree if k):
        dir_cluster[d] = alloc(CLUSTER)
    file_cluster = {}
    for dest, src in sorted(files.items()):
        size = os.path.getsize(src)
        file_cluster[dest] = (alloc(size) if size else 0, size)

    def offset(cluster):
        return (reserved + 2 * fat_secs + root_secs + (cluster - 2) * SPC) * SECTOR

    with open(image, 'wb') as f:
        f.truncate(total * SECTOR)
        bs = bytearray(SECTOR)
        bs[0:3] = b'\xEB\x3C\x90'
        bs[3:11] = b'GEMX    '
        struct.pack_into('<HBHBHHBHHHII', bs, 11, SECTOR, SPC, reserved, 2, ROOT_ENTRIES,
                         total if total < 65536 else 0, 0xF8, fat_secs, 32, 64, 0,
                         total if total >= 65536 else 0)
        struct.pack_into('<BBBI11s8s', bs, 36, 0x80, 0, 0x29, int(time.time()) & 0xFFFFFFFF,
                         label.upper()[:11].ljust(11).encode('ascii'), b'FAT16   ')
        bs[510:512] = b'\x55\xAA'
        f.seek(0)
        f.write(bs)
        fatbytes = struct.pack('<%dH' % len(fat), *fat).ljust(fat_secs * SECTOR, b'\0')
        for i in range(2):
            f.seek((reserved + i * fat_secs) * SECTOR)
            f.write(fatbytes)

        # directory contents
        parent_of = lambda p: p.rsplit('/', 1)[0] if '/' in p else ''

        def children(d):
            out = []
            for k in sorted(tree):
                if k and parent_of(k) == d:
                    out.append((k.rsplit('/', 1)[-1], 0x10, dir_cluster[k], 0))
            for dest, (c, size) in sorted(file_cluster.items()):
                if parent_of(dest) == d:
                    out.append((dest.rsplit('/', 1)[-1], 0x20, c, size))
            return out

        root = _entry(label.upper()[:11].ljust(11).encode('ascii'), 0x08, 0, 0)
        for name, attr, c, size in children(''):
            root += _entry(_short(name), attr, c, size)
        f.seek((reserved + 2 * fat_secs) * SECTOR)
        f.write(root)
        for d, c in dir_cluster.items():
            parent = d.rsplit('/', 1)[0] if '/' in d else ''
            data = _entry(b'.          ', 0x10, c, 0) + _entry(b'..         ', 0x10, dir_cluster.get(parent, 0), 0)
            for name, attr, cc, size in children(d):
                data += _entry(_short(name), attr, cc, size)
            if len(data) > CLUSTER:
                sys.exit('fat: too many entries in ' + d)
            f.seek(offset(c))
            f.write(data)
        for dest, (c, size) in file_cluster.items():
            if size:
                f.seek(offset(c))
                with open(files[dest], 'rb') as src:
                    f.write(src.read())
    return image


if __name__ == '__main__':
    if len(sys.argv) < 5:
        sys.exit(__doc__ if False else 'usage: fat.py IMAGE SIZE_MB LABEL DEST=SOURCE...')
    image, size, label = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    files = dict(a.split('=', 1) for a in sys.argv[4:])
    make(image, size, label, files)
    print('fat: %s (%d MB)' % (image, size))
