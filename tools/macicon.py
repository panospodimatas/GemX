# macicon.py - GemX's icon in a Mac's boot picker (X24d): .VolumeIcon.icns, the bee of the boot screen
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\macicon.py [OUT.icns [PREVIEW.png]]
#
# A Mac's firmware shows each volume it can start with the icon in its top folder's .VolumeIcon.icns (the boot
# picker, the Option key at power-on).  The icon is the busy bee of doc/images/gemx-boot.png (tools/bootimage.py's
# picture), cut out square and scaled to 128x128 (the box's average, each pixel): in the forms the firmware of every
# Intel Mac reads -- "it32" (128x128 RGB, each channel packed as icns packs it) with "t8mk" (its mask: opaque) --
# and "ic07" (the same as PNG) for newer ones.  ICNS: "icns", its length; then each part's type, length and data.
# Put on the ESP: tools/mkiso.py (EFI.IMG), tools/mkdisk.py, and the updater from /System/share/boot (init/update.c).
import os, struct, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import bootimage  # noqa: E402

SIZE = 128
CROP = (598, 364, 456, 300)     # the bee in gemx-boot.png (1536x1024): x, y, width, height -- black above and below


def _pixels():
    w, h, rows = bootimage.decode_png(open(bootimage.PNG, 'rb').read())
    x0, y0, cw, ch = CROP
    side = max(cw, ch)
    y0 -= (side - ch) // 2                  # (the square around it: rows outside the picture's crop black)
    out = []
    for j in range(SIZE):
        for i in range(SIZE):
            # the average of the source pixels this one covers
            ax, bx = x0 + i * side // SIZE, x0 + (i + 1) * side // SIZE
            ay, by = y0 + j * side // SIZE, y0 + (j + 1) * side // SIZE
            if ay < CROP[1] or by > CROP[1] + ch:
                out.append((0, 0, 0))
                continue
            r = g = b = n = 0
            for y in range(ay, by):
                row = rows[y]
                for x in range(ax, bx):
                    r += row[3 * x]
                    g += row[3 * x + 1]
                    b += row[3 * x + 2]
                    n += 1
            out.append((r // n, g // n, b // n))
    return out


def _packbits(data):
    """icns's packing of a channel: 0..127 then n+1 bytes as they are; 128..255 then a byte n-125 times"""
    out, i = bytearray(), 0
    while i < len(data):
        run = 1
        while i + run < len(data) and run < 130 and data[i + run] == data[i]:
            run += 1
        if run >= 3:
            out += bytes((run + 125, data[i]))
            i += run
            continue
        j = i
        while j < len(data) and j - i < 128:
            if j + 2 < len(data) and data[j] == data[j + 1] == data[j + 2]:
                break
            j += 1
        out.append(j - i - 1)
        out += data[i:j]
        i = j
    return bytes(out)


def _png(px):
    raw = b''.join(b'\0' + bytes(c for p in px[j * SIZE:(j + 1) * SIZE] for c in p) for j in range(SIZE))
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', SIZE, SIZE, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def icns(px=None):
    """the .icns file's bytes"""
    px = px or _pixels()
    it32 = b'\0\0\0\0' + b''.join(_packbits(bytes(p[c] for p in px)) for c in range(3))
    parts = [(b'it32', it32), (b't8mk', b'\xff' * (SIZE * SIZE)), (b'ic07', _png(px))]
    body = b''.join(t + struct.pack('>I', 8 + len(d)) + d for t, d in parts)
    return b'icns' + struct.pack('>I', 8 + len(body)) + body


def build(out):
    """OUT made (when the picture is newer, or it is not there); its path"""
    if not os.path.exists(out) or os.path.getmtime(out) < max(os.path.getmtime(bootimage.PNG), os.path.getmtime(__file__)):
        os.makedirs(os.path.dirname(out) or '.', exist_ok=True)
        open(out, 'wb').write(icns())
    return out


if __name__ == '__main__':
    px = _pixels()
    out = sys.argv[1] if len(sys.argv) > 1 else 'VolumeIcon.icns'
    open(out, 'wb').write(icns(px))
    if len(sys.argv) > 2:
        open(sys.argv[2], 'wb').write(_png(px))
    print('macicon: %s, %d bytes' % (out, os.path.getsize(out)))
