#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
mkkbd.py - the keyboards' layouts as files, /System/GEM/share/keymaps/XX.KBD (GemX X5c, the NetBSD edition's N6c; the bare-metal edition's
O7d tool)

GEM.PRG has the US layout built in (lib/tos/keyb_us.h); every other layout is a file it reads when a
program puts its country in force (_AKP, Ssystem S_SETCOOKIE; gem/server/keyb.c).  This writes those files
from EmuTOS's tables, gem/kbd/keyb_XX.h (the bare-metal edition's bios/keyb_XX.h), which stay their source.

A .KBD file, little-endian:

    0   "OTKB"
    4   1               the format's version
    5   ndead           the dead keys' tables, 0-7
    6   features        16 bits, struct keytbl's (DUAL_KEYBOARD)
    8   norm, shft, caps                        128 bytes each: a scan code's character
  392   altnorm, altshft, altcaps, dead[0..ndead-1]
                        each a 16-bit length, then its bytes: with DUAL_KEYBOARD the alt tables are 128 bytes
                        as above, else (scan code, character) pairs ended by a 0 (an alt table EmuTOS leaves
                        NULL, keyb_ro.h's, is the empty list: ikbd.c reads it with Alt); a dead key's table
                        is (character, accented character) pairs ended by a 0

Every character a table gives that is a dead key's (DEAD(n), 1-7) has its table: ikbd.c indexes dead[n]
with it.  GEM.PRG checks it all again as it reads the file.

    py tools/mkkbd.py OUTDIR            every layout but US, OUTDIR/XX.KBD
    py tools/mkkbd.py --list            the layouts' names
"""
import os
import re
import struct
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
BIOS = os.path.join(ROOT, 'gem', 'kbd')         # EmuTOS's tables (as in the NetBSD edition)
BUILT_IN = 'us'                     # built into GEM.PRG
MAGIC = b'OTKB'
VERSION = 1
DEADMIN, DEADMAX = 1, 7             # bios/ikbd.h
FEATURES = {'0': 0, 'DUAL_KEYBOARD': 0x0001}

ESCAPES = {'n': 10, 't': 9, 'r': 13, '0': 0, '\\': 92, "'": 39, '"': 34, 'a': 7, 'b': 8, 'f': 12, 'v': 11}


class KbdError(Exception):
    pass


def layouts():
    """the layouts there are tables for, but the built-in one"""
    return sorted(m.group(1) for m in (re.match(r'keyb_(\w+)\.h$', f) for f in os.listdir(BIOS))
                  if m and m.group(1) != BUILT_IN)


def char_value(lit):
    """a C character literal's value, its quotes taken off"""
    if lit.startswith('\\'):
        e = lit[1:]
        if e[0] == 'x':
            return int(e[1:], 16)
        if e[0] in '01234567' and len(e) > 1:
            return int(e, 8)
        if e in ESCAPES:
            return ESCAPES[e]
        raise KbdError('the escape %r' % lit)
    if len(lit) != 1 or ord(lit) > 0x7F:
        raise KbdError('the character %r (not one ASCII character)' % lit)
    return ord(lit)


def value(item):
    """one array item: a number, a character, DEAD(n)"""
    item = item.strip()
    m = re.fullmatch(r'DEAD\((\d)\)', item)
    if m:
        return int(m.group(1)) + DEADMIN
    m = re.fullmatch(r"'(\\.[0-9a-fA-F]*|.)'", item)
    if m:
        return char_value(m.group(1))
    if re.fullmatch(r'0[xX][0-9a-fA-F]+|\d+', item):
        return int(item, 0)
    raise KbdError('the item %r' % item)


def items(body):
    """an initialiser's items, split at the commas outside character literals"""
    out, cur, i = [], '', 0
    while i < len(body):
        ch = body[i]
        if ch == "'":
            j = i + 1
            while body[j] != "'":
                j += 2 if body[j] == '\\' else 1
            cur += body[i:j + 1]
            i = j + 1
            continue
        if ch == ',':
            out.append(cur)
            cur = ''
        else:
            cur += ch
        i += 1
    out.append(cur)
    return [s for s in (o.strip() for o in out) if s]


def strip_comments(text):
    out, i = [], 0
    while i < len(text):
        if text.startswith('/*', i):
            i = text.index('*/', i) + 2
        elif text.startswith('//', i):
            i = text.index('\n', i)
        elif text[i] == "'":            # a character literal: '/' and '*' inside it are characters
            j = i + 1
            while text[j] != "'":
                j += 2 if text[j] == '\\' else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return ''.join(out)


def source(name):
    """bios/keyb_NAME.h without its comments, a layout's it includes before it (keyb_fi.h takes keyb_se.h's)"""
    text = strip_comments(open(os.path.join(BIOS, 'keyb_%s.h' % name), encoding='latin-1').read())
    return re.sub(r'#include\s+"keyb_(\w+)\.h"', lambda m: source(m.group(1)), text)


def parse(name):
    """bios/keyb_NAME.h's struct keytbl: (the six tables, the dead keys' tables, features)"""
    text = source(name)
    arrays = {m.group(1): [value(v) for v in items(m.group(2))]
              for m in re.finditer(r'static\s+const\s+UBYTE\s+(\w+)\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;', text, re.S)}
    lists = {m.group(1): items(m.group(2))
             for m in re.finditer(r'static\s+const\s+UBYTE\s*\*\s*const\s+(\w+)\s*\[\s*\]\s*=\s*\{(.*?)\}\s*;',
                                  text, re.S)}
    m = re.search(r'static\s+const\s+struct\s+keytbl\s+keytbl_%s\s*=\s*\{(.*?)\}\s*;' % name, text, re.S)
    if not m:
        raise KbdError('keyb_%s.h: no struct keytbl keytbl_%s' % (name, name))
    f = items(m.group(1))
    if not 3 <= len(f) <= 8:
        raise KbdError('keyb_%s.h: keytbl_%s has %d members, not 3-8' % (name, name, len(f)))
    f += ['0'] * (8 - len(f))           # those left out are 0, as C has them
    try:
        tables = [arrays[t] if i < 3 or t not in ('NULL', '0') else [0] for i, t in enumerate(f[:6])]
        dead = [] if f[6] in ('NULL', '0') else [arrays[t] for t in lists[f[6]]]
    except KeyError as e:
        raise KbdError('keyb_%s.h: no table %s' % (name, e))
    feats = 0
    for flag in f[7].split('|'):
        if flag.strip() not in FEATURES:
            raise KbdError('keyb_%s.h: the feature %r' % (name, flag.strip()))
        feats |= FEATURES[flag.strip()]
    return tables, dead, feats


def pairs(t):
    """(a, b) pairs ended by a 0, up to that 0 -- what follows it ikbd.c never reads; None if there is none"""
    i = 0
    while i < len(t) and t[i]:
        i += 2
    return t[:i + 1] if i < len(t) else None


def encode(name):
    tables, dead, feats = parse(name)
    if len(dead) > DEADMAX - DEADMIN + 1:
        raise KbdError('keyb_%s.h: %d dead keys' % (name, len(dead)))
    dual = feats & FEATURES['DUAL_KEYBOARD']
    for i, t in enumerate(tables):
        if (i < 3 or dual) and len(t) != 128:
            raise KbdError('keyb_%s.h: table %d has %d entries, not 128' % (name, i, len(t)))
        if i >= 3 and not dual:
            tables[i] = pairs(t)
            if tables[i] is None:
                raise KbdError('keyb_%s.h: table %d is not pairs ended by 0' % (name, i))
    for i, t in enumerate(dead):
        dead[i] = pairs(t)
        if dead[i] is None:
            raise KbdError('keyb_%s.h: dead key %d is not pairs ended by 0' % (name, i))
    for t in tables + dead:
        if any(v > 0xFF for v in t):
            raise KbdError('keyb_%s.h: a value over 255' % name)
    for i, t in enumerate(tables):
        chars = t if i < 3 or dual else t[1::2]
        if any(DEADMIN + len(dead) <= v <= DEADMAX for v in chars):
            raise KbdError('keyb_%s.h: table %d gives a dead key with no table' % (name, i))
    out = MAGIC + struct.pack('<BBH', VERSION, len(dead), feats) + bytes(tables[0] + tables[1] + tables[2])
    for t in tables[3:] + dead:
        out += struct.pack('<H', len(t)) + bytes(t)
    return out


def main(argv):
    if argv[1:] == ['--list']:
        print(' '.join(layouts()))
        return 0
    if len(argv) != 2:
        print(__doc__.strip().splitlines()[-2], file=sys.stderr)
        return 2
    os.makedirs(argv[1], exist_ok=True)
    for name in layouts():
        with open(os.path.join(argv[1], name.upper() + '.KBD'), 'wb') as f:
            f.write(encode(name))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
