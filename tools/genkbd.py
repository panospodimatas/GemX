#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""
genkbd.py - GemX's own keyboard layouts as EmuTOS-style tables, gem/kbd/keyb_XX.h (2026-11-22, D75: every language
GemX speaks has its keyboard); tools/mkkbd.py makes them .KBD files as it does EmuTOS's

A layout is written here as its four rows of keys -- each a string of characters, the keys in the order of a PC's
rows on the ST's scan codes:
    row 1   ` 1 2 3 4 5 6 7 8 9 0 - =            (13: 29h, 02h-0Dh)
    row 2   q w e r t y u i o p [ ]              (12: 10h-1Bh)
    row 3   a s d f g h j k l ; ' \\              (12: 1Eh-28h, 2Bh)
    row 4   <> z x c v b n m , . /               (11: 60h the ISO key, 2Ch-35h)
plain and with Shift; AltGr's characters (the ST's Alternate) as {key's US character: character}; the characters
in DEAD the dead keys (their tables made from Unicode's composition: each letter the accent makes one of in the
layout's set).  A layout with another script is a dual one (DUAL_KEYBOARD: Control+Shift its other half, as GR's
and RU's): its US half, its own in the alternate tables.  The bytes are in the layout's PC code page (D75), the one
gem/server/keyb.c reads them in (keyb.c's set_of_layout); a character the page has not is no character.

    py -I tools/genkbd.py             gem/kbd/keyb_XX.h for every layout here
"""
import os
import re
import sys
import unicodedata

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mkkbd  # noqa: E402

ROWS = [[0x29] + list(range(0x02, 0x0E)), list(range(0x10, 0x1C)), list(range(0x1E, 0x29)) + [0x2B],
        [0x60] + list(range(0x2C, 0x36))]
US_KEYS = '`1234567890-=' + 'qwertyuiop[]' + "asdfghjkl;'\\" + '<zxcvbnm,./'
COMBINING = {'´': '\u0301', '`': '\u0300', '^': '\u0302', '¨': '\u0308', 'ˇ': '\u030C', '¸': '\u0327',
             '˘': '\u0306', '˝': '\u030B', '˛': '\u0328', '°': '\u030A', '~': '\u0303', '˙': '\u0307'}

L = {
    # ---- the dual layouts: US and the language's own script (Control+Shift) ----
    'UA': dict(page=1125, dual=True, name='Ukrainian (\u0419\u0426\u0423\u041a\u0415\u041d)',
               norm=('ґ1234567890-=', 'йцукенгшщзхї', "фівапролджє\\", '\\ячсмитьбю.'),
               shft=('Ґ!"№;%:?*()_+', 'ЙЦУКЕНГШЩЗХЇ', 'ФІВАПРОЛДЖЄ/', '|ЯЧСМИТЬБЮ,')),
    'BY': dict(page=1131, dual=True, name='Belarusian',
               norm=('ё1234567890-=', 'йцукенгшўзх\'', 'фывапролджэ\\', '\\ячсмітьбю.'),
               shft=('Ё!"#;%:?*()_+', 'ЙЦУКЕНГШЎЗХ\'', 'ФЫВАПРОЛДЖЭ/', '|ЯЧСМІТЬБЮ,')),    # (1131 has no №)
    'BG': dict(page=866, dual=True, name='Bulgarian (phonetic)',
               norm=('ч1234567890-=', 'явертъуиопшщ', 'асдфгхйкл;\'ю', '\\зьцжбнм,./'),
               shft=('Ч!@№$%^&*()_+', 'ЯВЕРТЪУИОПШЩ', 'АСДФГХЙКЛ:"Ю', '|ЗЬЦЖБНМ<>?')),   # (866 has no ѝ, €, §)
    'RS': dict(page=855, dual=True, name='Serbian (Cyrillic)',
               norm=('`1234567890\'+', 'љњертзуиопшђ', 'асдфгхјклчћж', '<ѕџцвбнм,.-'),
               shft=('~!"#$%&/()=?*', 'ЉЊЕРТЗУИОПШЂ', 'АСДФГХЈКЛЧЋЖ', '>ЅЏЦВБНМ;:_')),
    'MK': dict(page=855, dual=True, name='Macedonian',
               norm=('`1234567890\'+', 'љњертѕуиопшѓ', 'асдфгхјклчќж', '<зџцвбнм,./'),
               shft=('~!"#$%&/()=?*', 'ЉЊЕРТЅУИОПШЃ', 'АСДФГХЈКЛЧЌЖ', '>ЗЏЦВБНМ;:?')),
    'IL': dict(page=862, dual=True, name='Hebrew',
               norm=(';1234567890-=', '/\'קראטוןםפ][', 'שדגכעיחלךף,\\', '\\זסבהנמצתץ.'),
               shft=('~!@#$%^&*)(_+', 'QWERTYUIOP}{', 'ASDFGHJKL:"|', '|ZXCVBNM><?')),
    # ---- the Latin layouts ----
    'SK': dict(page=852, name='Slovak (QWERTZ)', dead='´ˇ',
               norm=(';+ľščťžýáíé=´', 'qwertzuiopúä', 'asdfghjklô§ň', '&yxcvbnm,.-'),
               shft=('°1234567890%ˇ', 'QWERTZUIOP/(', 'ASDFGHJKL"!)', '*YXCVBNM?:_'),
               alt={'q': '\\', 'w': '|', 'e': '€', 'f': '[', 'g': ']', 'x': '#', 'c': '&', 'v': '@', 'b': '{',
                    'n': '}', ',': '<', '.': '>', '/': '*', '3': '^'}),
    'HR': dict(page=852, name='Croatian, Slovenian, Bosnian (QWERTZ)', dead='¸¨ˇ',
               norm=('¸1234567890\'+', 'qwertzuiopšđ', 'asdfghjklčćž', '<yxcvbnm,.-'),
               shft=('¨!"#$%&/()=?*', 'QWERTZUIOPŠĐ', 'ASDFGHJKLČĆŽ', '>YXCVBNM;:_'),
               alt={'1': '~', '2': 'ˇ', '3': '^', '4': '˘', '5': '°', '6': '˛', '7': '`', '8': '˙', '9': '´',
                    '0': '˝', 'q': '\\', 'w': '|', 'e': '€', 'f': '[', 'g': ']', 'v': '@', 'b': '{', 'n': '}',
                    'm': '§', '[': '÷', ']': '×', "'": 'ß', '<': '|'}),
    'AL': dict(page=852, name='Albanian (QWERTZ)',
               norm=('\\1234567890-;', 'qwertzuiopç@', "asdfghjklë[]", '<yxcvbnm,./'),
               shft=('|!"#$%^&*()_:', "QWERTZUIOPÇ'", 'ASDFGHJKLË{}', '>YXCVBNM;:?'),
               alt={'1': '~', 'e': '€', 'q': '\\', 'w': '|', 'v': '@', '2': 'ˇ'}),
    'EE': dict(page=775, name='Estonian', dead='ˇ´`',
               norm=('ˇ1234567890+´', 'qwertyuiopüõ', "asdfghjklöä'", '<zxcvbnm,.-'),
               shft=('~!"#¤%&/()=?`', 'QWERTYUIOPÜÕ', 'ASDFGHJKLÖÄ*', '>ZXCVBNM;:_'),
               alt={'2': '@', '3': '£', '4': '$', '5': '€', '7': '{', '8': '[', '9': ']', '0': '}', '-': '\\',
                    's': 'š', 'z': 'ž', "'": '½', '<': '|'},
               altshft={'s': 'Š', 'z': 'Ž'}),
    'LV': dict(page=775, name='Latvian (QWERTY)',
               norm=('`1234567890-=', 'qwertyuiop[]', "asdfghjkl;'\\", '\\zxcvbnm,./'),
               shft=('~!@#$%^&*()_+', 'QWERTYUIOP{}', 'ASDFGHJKL:"|', '|ZXCVBNM<>?'),
               alt={'a': 'ā', 'c': 'č', 'e': 'ē', 'g': 'ģ', 'i': 'ī', 'k': 'ķ', 'l': 'ļ', 'n': 'ņ', 's': 'š',
                    'u': 'ū', 'z': 'ž', 'o': 'õ', '4': '€', "'": '“'},
               altshft={'a': 'Ā', 'c': 'Č', 'e': 'Ē', 'g': 'Ģ', 'i': 'Ī', 'k': 'Ķ', 'l': 'Ļ', 'n': 'Ņ', 's': 'Š',
                        'u': 'Ū', 'z': 'Ž', 'o': 'Õ', "'": '„'}),
    'LT': dict(page=775, name='Lithuanian',
               norm=('`ąčęėįšųū„“-ž', 'qwertyuiop[]', "asdfghjkl;'\\", '\\zxcvbnm,./'),
               shft=('~ĄČĘĖĮŠŲŪ()_Ž', 'QWERTYUIOP{}', 'ASDFGHJKL:"|', '|ZXCVBNM<>?'),
               alt={'1': '1', '2': '2', '3': '3', '4': '4', '5': '5', '6': '6', '7': '7', '8': '8', '9': '9',
                    '0': '0', '=': '=', 'e': '€'},
               altshft={'1': '!', '2': '@', '3': '#', '4': '$', '5': '%', '6': '^', '7': '&', '8': '*', '=': '+'}),
    'IS': dict(page=861, name='Icelandic', dead='´¨°',
               norm=('°1234567890ö-', "qwertyuiopð'", 'asdfghjklæ´+', '<zxcvbnm,.þ'),
               shft=('¨!"#$%&/()=Ö_', 'QWERTYUIOPÐ?', 'ASDFGHJKLÆ\'*', '>ZXCVBNM;:Þ'),
               alt={'2': '@', '7': '{', '8': '[', '9': ']', '0': '}', '-': '\\', 'q': '@', 'e': '€', '<': '|',
                    ']': '~', '\\': '`'}),     # (AltGr's keys named by the US layout's characters)
    'BE': dict(page=858, name='Belgian (AZERTY)', dead='^¨`´~',
               norm=('²&é"\'(§è!çà)-', 'azertyuiop^$', 'qsdfghjklmùµ', '<wxcvbn,;:='),
               shft=('³1234567890°_', 'AZERTYUIOP¨*', 'QSDFGHJKLM%£', '>WXCVBN?./+'),
               alt={'1': '|', '2': '@', '3': '#', '6': '^', '9': '{', '0': '}', 'e': '€', '[': '[', ']': ']',
                    "'": '´', '\\': '`', '<': '\\', '=': '~'}),
    'CF': dict(page=858, name='Canadian French', dead='^¸¨`',
               norm=('#1234567890-=', 'qwertyuiop^¸', 'asdfghjkl;`<', '«zxcvbnm,é.'),
               shft=('|!"/$%?&*()_+', 'QWERTYUIOP^¨', 'ASDFGHJKL:`>', '»ZXCVBNM\'É.'),
               alt={'`': '\\', '1': '±', '2': '@', '3': '£', '4': '¢', '5': '¤', '6': '¬', '7': '¦', '8': '²',
                    '9': '³', '0': '¼', '-': '½', '=': '¾', 'o': '§', 'p': '¶', '[': '[', ']': ']', ';': '~',
                    "'": '{', '\\': '}', '<': '°', 'm': 'µ', ',': '¯', '/': '´'}),
    'LA': dict(page=858, name='Latin American', dead='´¨`^',
               norm=('|1234567890\'¿', 'qwertyuiop´+', 'asdfghjklñ{}', '<zxcvbnm,.-'),
               shft=('°!"#$%&/()=?¡', 'QWERTYUIOP¨*', 'ASDFGHJKLÑ[]', '>ZXCVBNM;:_'),
               alt={'`': '¬', 'q': '@', '\\': '`', "'": '^', '-': '\\', ']': '~'}),
}


def page_table(n):
    """the PC code page's 80h-FFh as gem/lib/vdi/codepages.h has it (GemX's one copy)"""
    s = open(os.path.join(ROOT, 'gem', 'lib', 'vdi', 'codepages.h'), encoding='utf-8').read()
    m = re.search(r'cp%d_high\[128\] = \{(.*?)\};' % n, s, re.S)
    return [int(v, 16) for v in re.findall(r'0x([0-9A-Fa-f]{4})', m.group(1))]


def byte_of(ch, tab):
    u = ord(ch)
    if u < 0x80:
        return u
    return 0x80 + tab.index(u) if u in tab else 0


def build(code, d):
    tab = page_table(d['page'])
    us, _, _ = mkkbd.parse('us')
    dead_chars = list(d.get('dead', ''))
    rows_n, rows_s = ''.join(d['norm']), ''.join(d['shft'])
    assert len(rows_n) == len(rows_s) == 48, (code, len(rows_n), len(rows_s))
    scans = [s for row in ROWS for s in row]

    def char_byte(ch):
        if ch in dead_chars:
            return 'DEAD(%d)' % dead_chars.index(ch)
        b = byte_of(ch, tab)
        return b

    def half(base_n, base_s, base_c):
        n, s, c = list(base_n), list(base_s), list(base_c)
        for i, sc in enumerate(scans):
            n[sc] = char_byte(rows_n[i])
            s[sc] = char_byte(rows_s[i])
            up = rows_n[i].upper()
            c[sc] = char_byte(up if (rows_n[i].isalpha() and len(up) == 1 and rows_n[i] not in dead_chars)
                              else rows_n[i])
        return n, s, c
    if d.get('dual'):
        norm, shft, caps = us[0], us[1], us[2]
        alts = half(us[0], us[1], us[2])
    else:
        norm, shft, caps = half(us[0], us[1], us[2])
        an, ash = [], []
        for k, ch in d.get('alt', {}).items():
            if byte_of(ch, tab):
                an += [scans[US_KEYS.index(k)], byte_of(ch, tab)]
        for k, ch in d.get('altshft', {}).items():
            if byte_of(ch, tab):
                ash += [scans[US_KEYS.index(k)], byte_of(ch, tab)]
        ac = []
        for k, ch in d.get('alt', {}).items():      # Caps Lock: AltGr's letters capital
            cap = d.get('altshft', {}).get(k, ch) if ch.isalpha() else ch
            if byte_of(cap, tab):
                ac += [scans[US_KEYS.index(k)], byte_of(cap, tab)]
        alts = (an + [0], ash + [0], ac + [0])
    dead = []
    for k, acc in enumerate(dead_chars):
        pairs = []
        for base in 'aAbBcCdDeEgGhHiIjJkKlLnNoOrRsStTuUwWyYzZ':
            comp = unicodedata.normalize('NFC', base + COMBINING[acc])
            if len(comp) == 1 and byte_of(comp, tab):
                pairs += [ord(base), byte_of(comp, tab)]
        spacing = byte_of(acc, tab)
        pairs += [ord(' '), spacing or ord(acc) if ord(acc) < 0x80 else spacing, 'DEAD(%d)' % k,
                  spacing or ord(acc) if ord(acc) < 0x80 else spacing, 0]
        dead.append([p for p in pairs])
    return norm, shft, caps, alts, dead


def c_table(name, vals):
    out = 'static const UBYTE %s[] = {\n' % name
    for i in range(0, len(vals), 8):
        out += '    ' + ', '.join(v if isinstance(v, str) else '0x%02x' % v for v in vals[i:i + 8]) + ',\n'
    return out + '};\n\n'


def write(code, d):
    norm, shft, caps, alts, dead = build(code, d)
    lc = code.lower()
    out = ('/*\n * keyb_%s.h - %s keyboard layout (GemX, tools/genkbd.py: do not edit, change genkbd.py)\n'
           ' *\n * Its characters in code page %d (D75, 2026-11-22).\n *\n'
           ' * This file is distributed under the GPL, version 2 or at your\n'
           ' * option any later version.  See doc/license.txt for details.\n */\n\n') % (lc, d['name'], d['page'])
    out += c_table('keytbl_%s_norm' % lc, norm) + c_table('keytbl_%s_shft' % lc, shft) + \
        c_table('keytbl_%s_caps' % lc, caps)
    for nm, t in zip(('altnorm', 'altshft', 'altcaps'), alts):
        out += c_table('keytbl_%s_%s' % (lc, nm), t)
    for k, t in enumerate(dead):
        out += c_table('keytbl_%s_dead%d' % (lc, k), t)
    if dead:
        out += 'static const UBYTE * const keytbl_%s_dead[] = {\n' % lc + \
            ''.join('    keytbl_%s_dead%d,\n' % (lc, k) for k in range(len(dead))) + '};\n\n'
    out += ('static const struct keytbl keytbl_%s = {\n    keytbl_%s_norm,\n    keytbl_%s_shft,\n    keytbl_%s_caps,\n'
            '    keytbl_%s_altnorm,\n    keytbl_%s_altshft,\n    keytbl_%s_altcaps,\n    %s,\n    %s\n};\n') % (
        lc, lc, lc, lc, lc, lc, lc, 'keytbl_%s_dead' % lc if dead else 'NULL',
        'DUAL_KEYBOARD' if d.get('dual') else '0')
    p = os.path.join(ROOT, 'gem', 'kbd', 'keyb_%s.h' % lc)
    open(p, 'w', encoding='utf-8', newline='\n').write(out)
    mkkbd.encode(lc)                        # (mkkbd's checks)
    missing = [ch for ch in ''.join(d['norm']) + ''.join(d['shft'])
               if ch not in d.get('dead', '') and ord(ch) >= 0x80 and not byte_of(ch, page_table(d['page']))]
    print('genkbd: keyb_%s.h (%s, code page %d)%s' % (lc, d['name'], d['page'],
                                                     ', not in the page: ' + ''.join(missing) if missing else ''))


if __name__ == '__main__':
    for code in sorted(L):
        write(code, L[code])
