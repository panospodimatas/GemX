"""GemX (from the bare-metal edition's tests/prt/pwg.py, C9f3) -- PWG raster read on the host: the print gates' pages (design.md D117).
SPDX-License-Identifier: GPL-2.0-or-later

    py tests\\prt\\pwg.py FILE.PWG [OUT-PREFIX]     each page as OUT-PREFIX-n.png

pages(data): [(header dict, width, height, bytes per pixel, rows)] -- PWG 5102.4: "RaS2", then
each page's 1796-byte header (CUPS's v2, big-endian) and its lines, each a repeat count and
runs (n-1 then a pixel n times, 257-n then n pixels).  png(path, w, h, bpp, rows) writes one
(zlib, no other library).
"""
import struct
import sys
import zlib


def header(h):
    u = lambda o: struct.unpack('>I', h[o:o + 4])[0]
    s = lambda o, n=64: h[o:o + n].split(b'\0')[0].decode('latin-1')
    return {'class': s(0), 'duplex': u(272), 'hdpi': u(276), 'vdpi': u(280), 'copies': u(340),
            'page_w_pt': u(352), 'page_h_pt': u(356), 'tumble': u(368), 'width': u(372), 'height': u(376),
            'bpc': u(384), 'bpp': u(388), 'bpl': u(392), 'colorspace': u(400), 'colors': u(420),
            'size_name': s(1732), 'intent': s(1668)}


def pages(data):
    if data[:4] != b'RaS2':
        raise ValueError('not PWG raster (no RaS2)')
    at, out = 4, []
    while at + 1796 <= len(data):
        hd = header(data[at:at + 1796])
        at += 1796
        w, ht, bpp = hd['width'], hd['height'], hd['bpp'] // 8
        rows = []
        while len(rows) < ht:
            rep = data[at] + 1
            at += 1
            line = bytearray()
            while len(line) < w * bpp:
                n = data[at]
                at += 1
                if n < 128:
                    line += data[at:at + bpp] * (n + 1)
                    at += bpp
                elif n == 128:
                    line += b'\xff' * (w * bpp - len(line))
                else:
                    k = 257 - n
                    line += data[at:at + k * bpp]
                    at += k * bpp
            rows.extend([bytes(line)] * rep)
        out.append((hd, w, ht, bpp, rows[:ht]))
    return out


def lines(data, at, w, h, bpp):
    """PWG's (and URF's) coded lines from at: (rows, the end)"""
    rows = []
    while len(rows) < h:
        rep = data[at] + 1
        at += 1
        line = bytearray()
        while len(line) < w * bpp:
            n = data[at]
            at += 1
            if n < 128:
                line += data[at:at + bpp] * (n + 1)
                at += bpp
            elif n == 128:
                line += b'\xff' * (w * bpp - len(line))
            else:
                k = 257 - n
                line += data[at:at + k * bpp]
                at += k * bpp
        rows.extend([bytes(line)] * rep)
    return rows[:h], at


def urf_pages(data):
    """Apple's URF: "UNIRAST\\0", the page count, each page's 32-byte header and its lines ->
    [(header dict, width, height, bytes per pixel, rows)]"""
    if data[:8] != b'UNIRAST\0':
        raise ValueError('not URF (no UNIRAST)')
    count = struct.unpack('>I', data[8:12])[0]
    at, out = 12, []
    for _ in range(count):
        h = data[at:at + 32]
        at += 32
        bpp = h[0] // 8
        w, ht, dpi = struct.unpack('>III', h[12:24])
        rows, at = lines(data, at, w, ht, bpp)
        out.append(({'bpp': h[0], 'colorspace': h[1], 'duplex': h[2], 'quality': h[3], 'hdpi': dpi}, w, ht, bpp, rows))
    return out


def unpackbits(b):
    out, i = bytearray(), 0
    while i < len(b):
        n = b[i]
        i += 1
        if n < 128:
            out += b[i:i + n + 1]
            i += n + 1
        elif n > 128:
            out += bytes([b[i]]) * (257 - n)
            i += 1
    return bytes(out)


def pcl_pages(data):
    """PCL 5 raster as PRINTD writes it: each page's rows -> [(info, width, height, bpp, rows)], one bit a pixel
    made 0 (ink) or 255, or 24-bit RGB (Configure Image Data)"""
    import re
    pages, at, rows, w, h, rgb, info = [], 0, [], 0, 0, False, {}
    while at < len(data):
        if data[at] == 0x0C:                        # a form feed: the page
            pages.append((info, w, len(rows), 3 if rgb else 1, rows))
            rows, info = [], {}
            at += 1
            continue
        if data[at] != 0x1B:
            at += 1
            continue
        m = re.match(rb'\x1b([&*])([a-z])(-?\d*)([A-Za-z])', data[at:at + 24])
        if not m:
            at += 2 if data[at + 1:at + 2] == b'E' else 1
            continue
        g, p, v, c = m.group(1), m.group(2), int(m.group(3) or 0), m.group(4)
        at += m.end()
        key = (g + p + c.upper()).decode() if isinstance(g, bytes) else ''
        if key == '*rS':
            w = v
        elif key == '*rT':
            h = v
        elif key == '*tR':
            info['dpi'] = v
        elif key == '&lA':
            info['size'] = v
        elif key == '&lX':
            info['copies'] = v
        elif key == '&lS':
            info['duplex'] = v
        elif key == '*vW':
            rgb = True
            at += v
        elif key == '*bY':
            blank = bytes([255]) * (w * (3 if rgb else 1))
            rows.extend([blank] * v)
        elif key == '*bW':
            raw = unpackbits(data[at:at + v])
            at += v
            if rgb:
                rows.append(raw[:w * 3].ljust(w * 3, b'\xff'))
            else:
                rows.append(bytes(0 if raw[x >> 3] & (0x80 >> (x & 7)) else 255 for x in range(w)) if raw else
                            bytes([255]) * w)
    return pages


def escp_pages(data):
    """ESC/P 2 raster as PRINTD writes it -> [(info, width, height, 3, rows)]: the planes' dots as RGB"""
    pages, at, w, info = [], 0, 0, {}
    canvas, y = {}, 0
    colour = {0: (0, 0, 0), 1: (255, 0, 255), 2: (0, 255, 255), 4: (255, 255, 0)}
    sel = 0

    def flush():
        hgt = max(canvas) + 1 if canvas else 0
        rows = []
        for yy in range(hgt):
            r = bytearray(b'\xff' * (w * 3))
            for x, c in canvas.get(yy, {}).items():
                r[x * 3:x * 3 + 3] = bytes(min(r[x * 3 + k], c[k]) for k in range(3))
            rows.append(bytes(r))
        pages.append((dict(info), w, hgt, 3, rows))

    while at < len(data):
        b = data[at]
        if b == 0x0C:
            flush()
            canvas, y = {}, 0
            at += 1
        elif b == 0x0D:
            at += 1
        elif b == 0x1B:
            c = data[at + 1:at + 2]
            if c == b'@':
                at += 2
            elif c == b'(':
                kind = data[at + 2:at + 3]
                n = struct.unpack('<H', data[at + 3:at + 5])[0]
                arg = data[at + 5:at + 5 + n]
                if kind == b'v':
                    y += struct.unpack('<h', arg[:2])[0]
                elif kind == b'U':
                    info['unit'] = arg[0]
                at += 5 + n
            elif c == b'r':
                sel = data[at + 2]
                at += 3
            elif c == b'U':
                at += 3
            elif c == b'.':
                comp, v, h, m, wl, wh = data[at + 2:at + 8]
                w = wl | wh << 8
                nbytes = (w + 7) // 8 * m
                at += 8
                out = bytearray()
                while len(out) < nbytes:
                    n = data[at]
                    at += 1
                    if n < 128:
                        out += data[at:at + n + 1]
                        at += n + 1
                    else:
                        out += bytes([data[at]]) * (257 - n)
                        at += 1
                row = canvas.setdefault(y, {})
                for x in range(w):
                    if out[x >> 3] & (0x80 >> (x & 7)):
                        prev = row.get(x, (255, 255, 255))
                        row[x] = tuple(min(prev[k], colour[sel][k]) for k in range(3))
            else:
                at += 2
        else:
            at += 1
    return pages


def pixel(page, x, y):
    _, w, h, bpp, rows = page
    return tuple(rows[y][x * bpp:(x + 1) * bpp])


def png(path, w, h, bpp, rows, scale=1):
    """rows (each w*bpp bytes) as a PNG, scale by scale pixels averaged into one (a thin line kept, grey)"""
    ct = 2 if bpp == 3 else 0
    raw = bytearray()
    ow, oh = w // scale if scale > 1 else w, h // scale if scale > 1 else h
    for oy in range(oh):
        raw.append(0)
        if scale == 1:
            raw += rows[oy]
            continue
        block = rows[oy * scale:(oy + 1) * scale]
        n = scale * len(block)
        for ox in range(ow):
            a = ox * scale * bpp
            for c in range(bpp):
                t = 0
                for r in block:
                    t += sum(r[a + c:a + scale * bpp:bpp])
                raw.append(t // n)

    def chunk(t, d):
        c = struct.pack('>I', len(d)) + t + d
        return c + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', ow, oh, 8, ct, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(bytes(raw), 6)) + chunk(b'IEND', b''))


if __name__ == '__main__':
    data = open(sys.argv[1], 'rb').read()
    prefix = sys.argv[2] if len(sys.argv) > 2 else sys.argv[1].rsplit('.', 1)[0]
    for n, p in enumerate(pages(data), 1):
        hd, w, h, bpp, rows = p
        png(f'{prefix}-{n}.png', w, h, bpp, rows)
        print(f'page {n}: {w}x{h} {hd["bpp"]} bpp {hd["hdpi"]} dpi {hd["size_name"]}')
