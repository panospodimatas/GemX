# mkicons.py - GemX's icons from their text maps (TOS4's set, the system bundles' own)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkicons.py SRC OUT [NAME ...]
#
# Each icon's source is a text map, NAME.txt: 32 rows of 32 letters, one per pixel, each one of the VDI's
# sixteen pens (gem/lib/vdi/vdi.c's gem_pens) or see-through, so that a change to a picture shows in a diff:
#
#   W white   K black   R red   G green   B blue   C cyan   Y yellow   M magenta
#   l light grey   d dark grey   r g b c y m  the light red, green, blue, cyan, yellow, magenta
#   .  see-through
#
# Each is made a Windows .ICO, the Desktop's format (gem/desktop/icofile.h): a 32x32 image (and a 16x16 one
# when a map NAME16.txt is beside it), 4 bits a pixel
# with the sixteen pens as its palette and an AND mask for the see-through pixels.  SRC's maps (or the NAMEs
# given) into OUT; tools\userland.py calls make() for the Desktop's TOS4 set and the bundles' icons.
import os, struct, sys

# the pens in the VDI's order (index = pen), 0-1000 as gem_pens has them
PENS = 'WKRGBCYMldrgbcym'
GEM_PENS = [(1000, 1000, 1000), (0, 0, 0), (1000, 0, 0), (0, 1000, 0), (0, 0, 1000), (0, 1000, 1000), (1000, 1000, 0),
            (1000, 0, 1000), (752, 752, 752), (501, 501, 501), (1000, 501, 501), (501, 1000, 501), (501, 501, 1000),
            (501, 1000, 1000), (1000, 1000, 501), (1000, 501, 1000)]
SIZE = 32


def read_map(path, size=SIZE):
    """the map's rows: size of size letters; a wrong one named with its row and column"""
    rows = [l.rstrip('\r\n') for l in open(path, encoding='ascii')]
    while rows and not rows[-1]:
        rows.pop()
    if len(rows) != size:
        sys.exit('mkicons: %s: %d rows, not %d' % (path, len(rows), size))
    for y, r in enumerate(rows):
        if len(r) != size:
            sys.exit('mkicons: %s: row %d has %d letters, not %d' % (path, y + 1, len(r), size))
        for x, ch in enumerate(r):
            if ch != '.' and ch not in PENS:
                sys.exit('mkicons: %s: row %d, column %d: %r is no pen' % (path, y + 1, x + 1, ch))
    return rows


def bitmap(rows):
    """one image of the .ICO: a BITMAPINFOHEADER, the palette, the pixels (rows bottom first, two to a byte), the
    AND mask (1: see-through), each row a multiple of 4 bytes"""
    size = len(rows)
    stride = (size * 4 + 31) // 32 * 4
    mstride = (size + 31) // 32 * 4
    pal = b''.join(struct.pack('<BBBB', round(b * 255 / 1000), round(g * 255 / 1000), round(r * 255 / 1000), 0)
                   for r, g, b in GEM_PENS)
    px, mask = bytearray(), bytearray()
    for r in reversed(rows):
        line = bytearray()
        for x in range(0, size, 2):
            hi, lo = (PENS.index(c) if c != '.' else 0 for c in r[x:x + 2])
            line.append(hi << 4 | lo)
        px += line + bytes(stride - len(line))
        bits = 0
        for x, c in enumerate(r):
            if c == '.':
                bits |= 1 << (mstride * 8 - 1 - x)
        mask += bits.to_bytes(mstride, 'big')
    return struct.pack('<IiiHHIIiiII', 40, size, 2 * size, 1, 4, 0, len(px) + len(mask), 0, 0, 16, 0) + pal + px + mask


def ico(rows, small=None):
    """the .ICO file's bytes: its 32x32 image, and a 16x16 one when its map has one (NAME16.txt: the bee's)"""
    images = [rows] + ([small] if small else [])
    bmps = [bitmap(r) for r in images]
    out = struct.pack('<HHH', 0, 1, len(bmps))
    at = 6 + 16 * len(bmps)
    for r, b in zip(images, bmps):
        out += struct.pack('<BBBBHHII', len(r), len(r), 16, 0, 1, 4, len(b), at)
        at += len(b)
    return out + b''.join(bmps)


def make(src, out):
    """src's map as the .ICO out (with NAME16.txt beside it, its 16x16 image too), written only when it changes"""
    small = src[:-4] + '16.txt'
    data = ico(read_map(src), read_map(small, 16) if os.path.exists(small) else None)
    if not os.path.exists(out) or open(out, 'rb').read() != data:
        os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
        open(out, 'wb').write(data)
    return out


def main(argv):
    if len(argv) < 2:
        sys.exit('usage: mkicons.py SRC OUT [NAME ...]')
    src, out = argv[0], argv[1]
    names = argv[2:] or sorted(f[:-4] for f in os.listdir(src) if f.endswith('.txt') and not
                               (f[:-4].endswith('16') and os.path.exists(os.path.join(src, f[:-6] + '.txt'))))
    for n in names:
        make(os.path.join(src, n + '.txt'), os.path.join(out, n.upper() + '.ICO'))
    print('mkicons: %d icons into %s' % (len(names), out))


if __name__ == '__main__':
    main(sys.argv[1:])
