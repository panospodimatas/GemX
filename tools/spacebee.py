# spacebee.py - GemX's mascot, the space bee of the boot screen (doc/images/gemx-boot.png), as an icon: the
# Desktop's RESOURCE/SPACEBEE.ICO, the dock's first place and the About box's picture (the user's 2026-12-11)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\spacebee.py [PNG [OUT.ICO]]
#
# The bee is cut out of the picture, the black of space around it made transparent (the dark pixels reached from
# the cut's edges; then the shapes apart from the bee: the stars), made square and scaled down (each pixel the
# area-weighted average of the ones it covers, alpha premultiplied) -- as AESBuilder's tools\mkicon.py makes its
# icon from the same picture.  The .ICO holds 64x64 and 32x32 images in a BMP's form, 32 bits a pixel with an AND
# mask: what gem/desktop/icofile.h reads (it passes PNG images over).
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bootimage  # noqa: E402

CROP = (628, 372, 422, 290)     # the bee in gemx-boot.png (1536x1024): x, y, width, height (the trail's end out)
DARK = 24                       # a pixel this dark (its brightest channel) is space, when reached from the edges
NEAR = 6                        # a shape this near (pixels) the bee's biggest, or one kept, is the bee's; the rest stars
SIZES = (64, 32)


def cut(rows, crop):
    """the bee: a square of (r, g, b, a), space transparent (rows: RGB bytes, bootimage.decode_png's)"""
    x0, y0, cw, ch = crop
    px = [list(rows[y0 + j][3 * (x0 + i):3 * (x0 + i) + 3]) + [255] for j in range(ch) for i in range(cw)]
    space = [False] * (cw * ch)
    todo = [k for k in range(cw * ch) if k % cw in (0, cw - 1) or k // cw in (0, ch - 1)]
    while todo:                                 # the dark reached from the edges
        k = todo.pop()
        if space[k] or max(px[k][:3]) > DARK:
            continue
        space[k] = True
        x, y = k % cw, k // cw
        todo += [k - 1] * (x > 0) + [k + 1] * (x < cw - 1) + [k - cw] * (y > 0) + [k + cw] * (y < ch - 1)
    shape, size = [-1] * (cw * ch), {}          # the rest's shapes (its dark outlines part the bee in several)
    for s in range(cw * ch):
        if space[s] or shape[s] >= 0:
            continue
        todo, n = [s], 0
        shape[s] = s
        while todo:
            k = todo.pop()
            n += 1
            x, y = k % cw, k // cw
            for m in [k - 1] * (x > 0) + [k + 1] * (x < cw - 1) + [k - cw] * (y > 0) + [k + cw] * (y < ch - 1):
                if not space[m] and shape[m] < 0:
                    shape[m] = s
                    todo.append(m)
        size[s] = n
    keep = {max(size, key=size.get)}            # the biggest, then each shape near one kept (stars stay apart)
    grown = True
    while grown:
        grown = False
        near = set()
        for k in range(cw * ch):
            if shape[k] in keep:
                x, y = k % cw, k // cw
                for v in range(max(0, y - NEAR), min(ch, y + NEAR + 1)):
                    for u in range(max(0, x - NEAR), min(cw, x + NEAR + 1)):
                        m = shape[v * cw + u]
                        if m >= 0 and m not in keep:
                            near.add(m)
        if near:
            keep |= near
            grown = True
    side = max(cw, ch)
    out = [(0, 0, 0, 0)] * (side * side)
    dx, dy = (side - cw) // 2, (side - ch) // 2
    for k in range(cw * ch):
        if shape[k] in keep:
            out[(dy + k // cw) * side + dx + k % cw] = tuple(px[k])
    return side, out


def scale(side, px, n):
    """area-weighted average, alpha premultiplied: side x side -> n x n"""
    def weights(i):
        a, b = i * side / n, (i + 1) * side / n
        return [(s, min(b, s + 1) - max(a, s)) for s in range(int(a), min(side, int(b) + 1)) if min(b, s + 1) > max(a, s)]
    pre = [(r * a, g * a, b * a, a) for r, g, b, a in px]
    rowsum = []                                 # horizontally first
    cols = [weights(i) for i in range(n)]
    for y in range(side):
        line = pre[y * side:(y + 1) * side]
        rowsum.append([tuple(sum(line[s][c] * w for s, w in ws) for c in range(4)) for ws in cols])
    out = []
    area = (side / n) ** 2
    for j in range(n):
        ws = weights(j)
        for i in range(n):
            v = [sum(rowsum[s][i][c] * w for s, w in ws) for c in range(4)]
            a = v[3] / area
            out.append((0, 0, 0, 0) if a < 1 else tuple(min(255, round(v[c] / v[3])) for c in range(3)) + (min(255, round(a)),))
    return out


def bmp(n, px):
    """one image in a BMP's form: the header (twice the height: the AND mask's too), BGRA rows bottom first, the mask
    (1: see-through) in rows of a multiple of 4 bytes"""
    hdr = struct.pack('<IiiHHIIiiII', 40, n, 2 * n, 1, 32, 0, 0, 0, 0, 0, 0)
    rows = b''.join(bytes(c for r, g, b, a in px[y * n:(y + 1) * n] for c in (b, g, r, a)) for y in reversed(range(n)))
    stride = (n + 31) // 32 * 4
    mask = b''
    for y in reversed(range(n)):
        line = bytearray(stride)
        for x in range(n):
            if px[y * n + x][3] == 0:
                line[x // 8] |= 0x80 >> (x % 8)
        mask += bytes(line)
    return hdr + rows + mask


def make(png, out):
    """out (SPACEBEE.ICO) from png, made again only when png is newer"""
    if os.path.exists(out) and os.path.getmtime(out) >= os.path.getmtime(png) and \
            os.path.getmtime(out) >= os.path.getmtime(os.path.abspath(__file__)):
        return out
    w, h, rows = bootimage.decode_png(open(png, 'rb').read())
    side, bee = cut(rows, CROP)
    images = [(n, bmp(n, scale(side, bee, n))) for n in SIZES]
    pos, dirs, body = 6 + 16 * len(images), b'', b''
    for n, b in images:
        dirs += struct.pack('<BBBBHHII', n % 256, n % 256, 0, 0, 1, 32, len(b), pos)
        pos += len(b)
        body += b
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    open(out, 'wb').write(struct.pack('<HHH', 0, 1, len(images)) + dirs + body)
    return out


if __name__ == '__main__':
    png = sys.argv[1] if len(sys.argv) > 1 else bootimage.PNG
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.getcwd(), 'SPACEBEE.ICO')
    print('spacebee: %s' % make(png, out))
