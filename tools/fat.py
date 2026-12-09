# fat.py - FAT16 images for the EFI system partition, written in Python (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\fat.py IMAGE SIZE_MB LABEL DEST=SOURCE...     e.g. EFI/BOOT/BOOTX64.EFI=bzImage
#
# 8.3 names are written as short entries alone, upper-case (the ESP's EFI\BOOT\BOOTX64.EFI ...); a longer
# name gets VFAT's long entries before a ~N short one (X18: the Pi's LICENCE.broadcom and device trees).
# 512-byte sectors, two FATs, 512 root entries; 2 KiB clusters up to 128 MB, twice that for each doubling
# above (FAT16 has at most 65524 clusters).  The result is what mkfs.vfat -F 16 makes; OVMF, the Mac
# mini's firmware and Linux read it.  size_mb(files) gives the size such an image needs.
import os, struct, sys, time

SECTOR = 512
ROOT_ENTRIES = 512


def size_mb(files, least=64):
    """the ESP's size for files ({dest: host path}): whole multiples of 64 MB, the least 64, with the files
    and a quarter more (an update writes a larger kernel in a slot's place; X16's arm64 kernel is 26 MB)"""
    need = sum(os.path.getsize(s) for s in files.values()) * 5 // 4 + 4 * 1024 * 1024
    mb = least
    while mb * 1024 * 1024 < need:
        mb += 64
    return mb


def _spc(size_mb):
    """sectors per cluster: 4 (2 KiB) up to 128 MB, doubled for each doubling above"""
    spc = 4
    while size_mb > 128 * spc // 4:
        spc *= 2
    return spc


BAD = ' "*+,/:;<=>?[\\]|.'


def _is_short(name):
    base, _, ext = name.upper().partition('.')
    return 1 <= len(base) <= 8 and len(ext) <= 3 and not any(c in base + ext for c in BAD) and name.isascii()


def _short(name):
    if not _is_short(name):
        sys.exit('fat: %r is not an 8.3 name' % name)
    base, _, ext = name.upper().partition('.')
    return base.ljust(8).encode('ascii') + ext.ljust(3).encode('ascii')


def _alias(name, taken):
    """a long name's ~N short name, unique among taken (Windows' way: six characters of the base, ~N, three of
    the last extension)"""
    base, dot, ext = name.upper().rpartition('.') if '.' in name else (name.upper(), '', '')
    clean = lambda s: ''.join(c if c.isascii() and c not in BAD else '_' for c in s if c not in ' .')
    base, ext = clean(base), clean(ext)[:3]
    for n in range(1, 1000000):
        tail = '~%d' % n
        s = (base[:8 - len(tail)] + tail).ljust(8).encode('ascii') + ext.ljust(3).encode('ascii')
        if s not in taken:
            taken.add(s)
            return s


def _long(name, short11):
    """VFAT's long entries for name, last first, each with the short name's checksum"""
    s = 0
    for b in short11:
        s = (((s & 1) << 7) + (s >> 1) + b) & 0xFF
    u = name.encode('utf-16-le')
    chars = [u[i:i + 2] for i in range(0, len(u), 2)]
    n = (len(chars) + 12) // 13
    chars += [b'\0\0'] if len(chars) % 13 else []
    chars += [b'\xff\xff'] * (n * 13 - len(chars))
    out = b''
    for i in range(n, 0, -1):
        c = chars[(i - 1) * 13:i * 13]
        out += (bytes([i | (0x40 if i == n else 0)]) + b''.join(c[0:5]) + bytes([0x0F, 0, s]) +
                b''.join(c[5:11]) + b'\0\0' + b''.join(c[11:13]))
    return out


def _named(name, attr, cluster, size, taken):
    """the directory entries for one name: a short entry, after long ones when the name is not 8.3"""
    if _is_short(name):
        s = _short(name)
        taken.add(s)
        return _entry(s, attr, cluster, size)
    s = _alias(name, taken)
    return _long(name, s) + _entry(s, attr, cluster, size)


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
    SPC = _spc(size_mb)
    CLUSTER = SECTOR * SPC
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
        if first + n > clusters + 2:
            sys.exit('fat: %s (%d MB) is full' % (image, size_mb))
        for c in range(first, first + n):
            fat[c] = c + 1
        fat[first + n - 1] = 0xFFFF
        next_free[0] += n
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
        taken = {_short(n) for n, _, _, _ in children('') if _is_short(n)}
        for name, attr, c, size in children(''):
            root += _named(name, attr, c, size, taken)
        if len(root) > ROOT_ENTRIES * 32:
            sys.exit('fat: too many entries in the root')
        f.seek((reserved + 2 * fat_secs) * SECTOR)
        f.write(root)
        for d, c in dir_cluster.items():
            parent = d.rsplit('/', 1)[0] if '/' in d else ''
            data = _entry(b'.          ', 0x10, c, 0) + _entry(b'..         ', 0x10, dir_cluster.get(parent, 0), 0)
            taken = {_short(n) for n, _, _, _ in children(d) if _is_short(n)}
            for name, attr, cc, size in children(d):
                data += _named(name, attr, cc, size, taken)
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


def extent(image, path):
    """(byte offset in image, size) of the file path (8.3 names, '/' between them) in a FAT16 image: its clusters
    must follow one another, as make() writes them (X24e: the BIOS loader reads a kernel straight from the ESP)"""
    with open(image, 'rb') as f:
        bs = f.read(SECTOR)
        sec, spc, reserved, nfats, nroot = struct.unpack_from('<HBHBH', bs, 11)
        fat_secs = struct.unpack_from('<H', bs, 22)[0]
        root_at = (reserved + nfats * fat_secs) * sec
        data_at = root_at + nroot * 32
        cluster = sec * spc
        f.seek(reserved * sec)
        fat = struct.unpack('<%dH' % (fat_secs * sec // 2), f.read(fat_secs * sec))
        at, n = root_at, nroot * 32               # the root, then each folder on the way
        parts = path.upper().split('/')
        for i, part in enumerate(parts):
            base, _, ext = part.partition('.')
            want = base.ljust(8).encode('ascii') + ext.ljust(3).encode('ascii')
            f.seek(at)
            d = f.read(n)
            c = None
            for o in range(0, len(d), 32):
                if d[o] == 0:
                    break
                if d[o:o + 11] == want and not d[o + 11] & 0x08:
                    c, size = struct.unpack_from('<HI', d, o + 26)
                    break
            if not c:
                sys.exit('fat: no %s in %s' % (path, image))
            at, n = data_at + (c - 2) * cluster, cluster
        k, chain = c, 1                           # contiguous: each cluster's next is the one after it
        while fat[k] < 0xFFF8:
            if fat[k] != k + 1:
                sys.exit('fat: %s in %s is not contiguous' % (path, image))
            k, chain = k + 1, chain + 1
        if chain * cluster < size:
            sys.exit('fat: %s in %s: its chain is short' % (path, image))
        return data_at + (c - 2) * cluster, size


if __name__ == '__main__':
    if len(sys.argv) < 5:
        sys.exit(__doc__ if False else 'usage: fat.py IMAGE SIZE_MB LABEL DEST=SOURCE...')
    image, size, label = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    files = dict(a.split('=', 1) for a in sys.argv[4:])
    make(image, size, label, files)
    print('fat: %s (%d MB)' % (image, size))
