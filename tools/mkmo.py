#!/usr/bin/env python3
"""
mkmo.py - a .po catalogue as GNU gettext's .mo, for musl's gettext (the NetBSD edition's, N8d;
the bare-metal edition's, C9b4c)

    py -I tools/mkmo.py IN.po OUT.mo

msgid/msgstr pairs, each one or more quoted strings (C escapes: \\n \\t
\\" \\\\); the header (msgid "") kept, empty translations left out, the
originals sorted as gettext's binary search wants them.  Little-endian,
no hash table (libintl searches the sorted table).

This file is distributed under the GPL, version 2 or at your option any
later version.  See doc/license.txt for details.
"""
import struct
import sys


def unquote(s):
    s = s.strip()
    assert s.startswith('"') and s.endswith('"'), s
    s = s[1:-1]
    out, i = [], 0
    while i < len(s):
        c = s[i]
        if c == '\\' and i + 1 < len(s):
            n = s[i + 1]
            out.append({'n': '\n', 't': '\t', '"': '"', '\\': '\\'}.get(n, n))
            i += 2
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def parse(path):
    """C9b5c: a plural's msgid_plural and msgstr[N] too, as msgfmt writes
    them -- the original "one NUL other", the forms NUL between.
    The NetBSD edition (N8d), for GTK's and GLib's catalogues: a msgctxt is the key's
    "context EOT original", as msgfmt writes it; a fuzzy entry (#, fuzzy)
    is left out, as msgfmt leaves it, the header excepted."""
    pairs, key, cur, val = {}, None, None, {}
    fuzzy = pending_fuzzy = False

    def keep():
        if key is None or (fuzzy and val.get('msgid')):
            return
        ctx = val['ctxt'] + '\x04' if 'ctxt' in val else ''
        if 'plural' in val:
            forms = [val['msgstr[%d]' % k] for k in range(10) if 'msgstr[%d]' % k in val]
            if forms and all(forms):
                pairs[ctx + val['msgid'] + '\0' + val['plural']] = '\0'.join(forms)
        elif val.get('msgstr'):
            pairs[ctx + val['msgid']] = val['msgstr']

    for line in open(path, encoding='utf-8'):
        line = line.rstrip('\n')
        if line.startswith('#,') and 'fuzzy' in line:
            pending_fuzzy = True
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        if line.startswith('msgctxt '):
            keep()
            val, cur, key = {'ctxt': unquote(line[8:])}, 'ctxt', None
            fuzzy, pending_fuzzy = pending_fuzzy, False
        elif line.startswith('msgid '):
            if cur != 'ctxt':
                keep()
                val = {}
                fuzzy, pending_fuzzy = pending_fuzzy, False
            val['msgid'], cur, key = unquote(line[6:]), 'msgid', 1
        elif line.startswith('msgid_plural '):
            val['plural'], cur = unquote(line[13:]), 'plural'
        elif line.startswith('msgstr['):
            cur = line[:line.index(']') + 1]
            val[cur] = unquote(line[len(cur):])
        elif line.startswith('msgstr '):
            val['msgstr'], cur = unquote(line[7:]), 'msgstr'
        elif line.startswith('"'):
            val[cur] += unquote(line)
    keep()
    return pairs


def pack(pairs):
    """the .mo's bytes (tools/msg2po.py's too)"""
    keys = sorted(pairs, key=lambda k: k.encode('utf-8'))
    ids = [k.encode('utf-8') for k in keys]
    strs = [pairs[k].encode('utf-8') for k in keys]
    n = len(keys)
    otab, ttab = 28, 28 + n * 8
    data = 28 + n * 16
    blob, oents, tents = b'', [], []
    for s in ids:
        oents.append((len(s), data + len(blob)))
        blob += s + b'\0'
    for s in strs:
        tents.append((len(s), data + len(blob)))
        blob += s + b'\0'
    head = struct.pack('<7I', 0x950412DE, 0, n, otab, ttab, 0, 0)
    body = b''.join(struct.pack('<2I', *e) for e in oents) + b''.join(struct.pack('<2I', *e) for e in tents)
    return head + body + blob


def write(pairs, path):
    with open(path, 'wb') as f:
        f.write(pack(pairs))


if __name__ == '__main__':
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(2)
    write(parse(sys.argv[1]), sys.argv[2])
