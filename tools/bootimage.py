# bootimage.py - the boot screen (doc/images/gemx-boot.png) as /System/share/boot/boot.img, the
# form init/bootscreen.c shows without an image library
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\bootimage.py [PNG [OUT]]
#
# boot.img: "GXBOOT1\0", the width and the height (little-endian 32-bit), then one zlib stream of the
# pixels as XRGB8888 (little-endian words: the bytes B, G, R, 0), top row first -- what a DRM dumb
# buffer holds, so bootscreen only scales.  The PNG is decoded here with zlib alone: 8-bit RGB or
# RGBA, not interlaced (alpha blended onto black).
import os, struct, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
PNG = os.path.join(REPO, 'doc', 'images', 'gemx-boot.png')
MAGIC = b'GXBOOT1\0'


def decode_png(data):
    """(width, height, rows of RGB bytes) from an 8-bit RGB/RGBA PNG without interlacing."""
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('not a PNG')
    pos, idat, ihdr = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b'IHDR':
            ihdr = struct.unpack('>IIBBBBB', body)
        elif kind == b'IDAT':
            idat.append(body)
        elif kind == b'IEND':
            break
        pos += 12 + n
    w, h, depth, colour, _, _, interlace = ihdr
    if depth != 8 or colour not in (2, 6) or interlace:
        raise ValueError('wanted 8-bit RGB or RGBA, not interlaced (depth %d, colour %d, interlace %d)'
                         % (depth, colour, interlace))
    bpp = 3 if colour == 2 else 4
    raw = zlib.decompress(b''.join(idat))
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if f == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif f == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif f == 3:
            for i in range(stride):
                line[i] = (line[i] + ((line[i - bpp] if i >= bpp else 0) + prev[i]) // 2) & 255
        elif f == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b, c = prev[i], prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        elif f != 0:
            raise ValueError('PNG filter %d' % f)
        prev = line
        if bpp == 4:                        # onto black: the screen's colour round the image
            rgb = bytearray(w * 3)
            for x in range(w):
                al = line[4 * x + 3]
                rgb[3 * x:3 * x + 3] = bytes(line[4 * x + k] * al // 255 for k in range(3))
            rows.append(bytes(rgb))
        else:
            rows.append(bytes(line))
    return w, h, rows


def make(png=PNG, out=None):
    """boot.img's bytes (written to OUT when given)."""
    w, h, rows = decode_png(open(png, 'rb').read())
    px = bytearray(w * h * 4)
    o = 0
    for row in rows:
        for x in range(w):
            r, g, b = row[3 * x], row[3 * x + 1], row[3 * x + 2]
            px[o:o + 4] = bytes((b, g, r, 0))
            o += 4
    img = MAGIC + struct.pack('<II', w, h) + zlib.compress(bytes(px), 9)
    if out:
        os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
        open(out, 'wb').write(img)
    return img


if __name__ == '__main__':
    a = sys.argv[1:]
    img = make(a[0] if a else PNG, a[1] if len(a) > 1 else 'boot.img')
    print('bootimage: %d bytes' % len(img))
