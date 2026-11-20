# iso.py - a small ISO 9660 image: one volume, its files in the root (X9b: the usb0 gate's disc)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   import iso; iso.make(path, 'GATECD', {'HELLO.TXT': b'...'})
#
# Level 1 names (8.3, upper case, ";1" added), no Joliet or Rock Ridge; what the NetBSD edition's usb0 made with
# NetBSD's makefs.  Layout: the system area (16 sectors), the primary volume descriptor, the set's end,
# the two path tables, the root directory (one sector), then each file's data.
import struct, time

SECTOR = 2048


def both16(v):
    return struct.pack('<H', v) + struct.pack('>H', v)


def both32(v):
    return struct.pack('<I', v) + struct.pack('>I', v)


def _date7(t):
    return bytes([t.tm_year - 1900, t.tm_mon, t.tm_mday, t.tm_hour, t.tm_min, t.tm_sec, 0])


def _date17(t):
    return time.strftime('%Y%m%d%H%M%S', t).encode() + b'00' + b'\0'


def _record(name, lba, size, flags, t):
    n = len(name)
    rec = (bytes([0, 0]) + both32(lba) + both32(size) + _date7(t) + bytes([flags, 0, 0]) + both16(1) +
           bytes([n]) + name)
    if len(rec) % 2:
        rec += b'\0'
    return bytes([len(rec)]) + rec[1:]


def _pad(s, n):
    return s.encode().ljust(n, b' ')[:n]


def make(path, label, files):
    t = time.gmtime(1794700800)     # a fixed time: the same files give the same image
    names = sorted(files)
    for n in names:
        stem, _, ext = n.partition('.')
        if n != n.upper() or not (1 <= len(stem) <= 8) or len(ext) > 3:
            raise ValueError('iso: %s is not an 8.3 name in upper case' % n)
    root_lba, data_lba = 20, 21
    extents, lba = {}, data_lba
    for n in names:
        extents[n] = lba
        lba += max(1, (len(files[n]) + SECTOR - 1) // SECTOR)
    total = lba
    root = _record(b'\0', root_lba, SECTOR, 2, t) + _record(b'\1', root_lba, SECTOR, 2, t)
    for n in names:
        root += _record((n + ';1').encode(), extents[n], len(files[n]), 0, t)
    if len(root) > SECTOR:
        raise ValueError('iso: too many files for one directory sector')
    root = root.ljust(SECTOR, b'\0')
    pt_l = bytes([1, 0]) + struct.pack('<I', root_lba) + struct.pack('<H', 1) + b'\0\0'
    pt_m = bytes([1, 0]) + struct.pack('>I', root_lba) + struct.pack('>H', 1) + b'\0\0'
    pvd = (bytes([1]) + b'CD001' + bytes([1, 0]) + _pad('LINUX', 32) + _pad(label.upper(), 32) + bytes(8) +
           both32(total) + bytes(32) + both16(1) + both16(1) + both16(SECTOR) + both32(len(pt_l)) +
           struct.pack('<I', 18) + bytes(4) + struct.pack('>I', 19) + bytes(4) +
           _record(b'\0', root_lba, SECTOR, 2, t) + _pad('', 128) + _pad('', 128) + _pad('GEMX', 128) +
           _pad('GEMX TOOLS ISO.PY', 128) + _pad('', 37 * 3) + _date17(t) * 2 + b'0' * 16 + b'\0' +
           _date17(t) + bytes([1, 0]))
    pvd = pvd.ljust(SECTOR, b'\0')
    end = (bytes([255]) + b'CD001' + bytes([1])).ljust(SECTOR, b'\0')
    with open(path, 'wb') as f:
        f.write(bytes(16 * SECTOR) + pvd + end + pt_l.ljust(SECTOR, b'\0') + pt_m.ljust(SECTOR, b'\0') + root)
        for n in names:
            f.write(files[n].ljust(max(1, (len(files[n]) + SECTOR - 1) // SECTOR) * SECTOR, b'\0'))
    return path
