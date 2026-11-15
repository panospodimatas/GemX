#!/usr/bin/env python3
# OpenTOS -- G5c's test resources: a .RSC in the ST's byte order and in a
# PC's, the same objects (G5c).
# SPDX-License-Identifier: GPL-2.0-or-later
#
# mkrsc.py DIR: TEST.RSC (big-endian, an Atari's) and TESTPC.RSC (little-
# endian, a PC GEM's).  Tree 0, a dialog: 0 a cyan G_BOX framed 2 inward;
# 1 a G_STRING; 2 the OK G_BUTTON (selectable, default, exit); 3 an
# editable G_FTEXT, "Name: ________", capitals; 4 a G_BOXCHAR 'X'; 5 a
# 16x16 checker G_IMAGE; 6 a hidden G_IBOX with 7, a G_BOX, in it; 8 a
# G_ICON; 9 a 3D G_BUTTON; 10 a G_STRING at 2 characters and 3 pixels.
# Tree 1: one G_BOX.  Free strings: an alert, and "Gruesse" with its umlaut
# and sharp s in the machine's own set; a free image (8x8).
# tests/g5/objects.c knows them all.
import struct, sys


def build(be):
    o = '>' if be else '<'
    strings = bytearray()
    def s_add(text):
        off = len(strings)
        strings.extend((text if isinstance(text, bytes) else text.encode()) + b'\0')
        return off
    images = bytearray()
    def img_add(words):
        off = len(images)
        for w in words:
            images.extend(struct.pack(o + 'H', w))
        return off

    checker = [(0xAAAA if r % 2 == 0 else 0x5555) for r in range(16)]
    icon_mask = [0xFFFF] * 16
    icon_data = [(0x8000 >> r) | (0x0001 << r) for r in range(16)]
    small = [0xFF00, 0x8100, 0x8100, 0x8100, 0x8100, 0x8100, 0x8100, 0xFF00]

    st_hello = s_add('Hello, GEM')
    st_ok = s_add('OK')
    st_text = s_add('\0' * 8)
    st_tmpl = s_add('Name: ________')
    st_valid = s_add('AAAAAAAA')
    st_icon = s_add('IC')
    st_3d = s_add('3D')
    st_at = s_add('at')
    st_alert = s_add('[1][An alert][OK]')
    # "Grüße" in the file's machine's own character set, as old resources
    # have it: an Atari's (ü 81h, ß 9Eh) or a PC's code page 437 (ü 81h, ß E1h)
    st_old = s_add(b'Gr\x81\x9ee' if be else b'Gr\x81\xe1e')

    im_checker = img_add(checker)
    im_mask = img_add(icon_mask)
    im_data = img_add(icon_data)
    im_small = img_add(small)

    # layout: header 36, strings, images, then the structures
    hdr = 36
    o_str = hdr
    o_img = o_str + len(strings) + (len(strings) & 1)
    o_ted = o_img + len(images)
    nted = 1
    o_ib = o_ted + 28 * nted
    nib = 1
    o_bb = o_ib + 34 * nib
    nbb = 2
    o_obj = o_bb + 14 * nbb
    objs = []

    def obj(nxt, head, tail, typ, flags, state, spec, x, y, w, h):
        objs.append((nxt, head, tail, typ, flags, state, spec, x, y, w, h))

    S = lambda off: o_str + off
    # tree 0
    obj(-1, 1, 10, 20, 0, 0, (2 << 16) | 0x1175, 0, 0, 40, 12)          # 0 G_BOX, cyan, frame 2
    obj(2, -1, -1, 28, 0, 0, S(st_hello), 2, 1, 10, 1)                 # 1 G_STRING
    obj(3, -1, -1, 26, 0x0007, 0, S(st_ok), 30, 9, 8, 1)               # 2 G_BUTTON
    obj(4, -1, -1, 29, 0x0008, 0, o_ted, 2, 3, 14, 1)                  # 3 G_FTEXT
    obj(5, -1, -1, 27, 0, 0, (ord('X') << 24) | (1 << 16) | 0x11F0, 2, 5, 2, 1)  # 4 G_BOXCHAR
    obj(6, -1, -1, 23, 0, 0, o_bb, 10, 5, 2, 1)                        # 5 G_IMAGE
    obj(8, 7, 7, 25, 0x0080, 0, 0, 20, 5, 4, 2)                        # 6 G_IBOX, hidden
    obj(6, -1, -1, 20, 0, 0, 0x1172, 1, 0, 2, 1)                       # 7 G_BOX in 6
    obj(9, -1, -1, 31, 0, 0, o_ib, 26, 4, 4, 3)                        # 8 G_ICON
    obj(10, -1, -1, 26, 0x0201, 0, S(st_3d), 2, 9, 6, 1)               # 9 G_BUTTON, 3D
    obj(0, -1, -1, 28, 0x0020, 0, S(st_at), 2 | (3 << 8), 7, 2, 1)     # 10 G_STRING, LASTOB
    # tree 1
    obj(-1, -1, -1, 20, 0x0020, 0, 0x1171, 0, 0, 10, 2)                # 11 G_BOX

    nobs = len(objs)
    o_tr = o_obj + 24 * nobs
    o_frstr = o_tr + 4 * 2
    o_frimg = o_frstr + 4 * 2
    size = o_frimg + 4 * 1

    out = bytearray(size)
    struct.pack_into(o + '18H', out, 0, 0, o_obj, o_ted, o_ib, o_bb, o_frstr, o_str, o_img, o_frimg, o_tr,
                     nobs, 2, nted, nib, nbb, 2, 1, size)
    out[o_str:o_str + len(strings)] = strings
    out[o_img:o_img + len(images)] = images
    struct.pack_into(o + '3I8h', out, o_ted, S(st_text), S(st_tmpl), S(st_valid), 3, 0, 0, 0x1180, 0, 0, 9, 15)
    struct.pack_into(o + '3I11h', out, o_ib, o_img + im_mask, o_img + im_data, S(st_icon),
                     (1 << 12) | (0 << 8) | ord('A'), 0, 0, 8, 0, 16, 16, 0, 16, 32, 8)
    struct.pack_into(o + 'I5h', out, o_bb, o_img + im_checker, 2, 16, 0, 0, 1)
    struct.pack_into(o + 'I5h', out, o_bb + 14, o_img + im_small, 1, 8, 0, 0, 1)
    for i, (nxt, head, tail, typ, flags, state, spec, x, y, w, h) in enumerate(objs):
        struct.pack_into(o + '3h3HI4H', out, o_obj + 24 * i, nxt, head, tail, typ, flags, state, spec,
                         x & 0xFFFF, y, w, h)
    struct.pack_into(o + '2I', out, o_tr, o_obj, o_obj + 24 * 11)
    struct.pack_into(o + '2I', out, o_frstr, S(st_alert), S(st_old))
    struct.pack_into(o + 'I', out, o_frimg, o_bb + 14)
    return bytes(out)


d = sys.argv[1]
open(d + '/TEST.RSC', 'wb').write(build(True))
open(d + '/TESTPC.RSC', 'wb').write(build(False))
