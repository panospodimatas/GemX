# gschemas.py - glib-compile-schemas for the build on Windows (the NetBSD edition's N7d; GemX X6: meson's, the cross file's)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gschemas.py [--targetdir DIR] SCHEMA.gschema.xml ...   (or a folder of them)
#
# GSettings reads gschemas.compiled, made by GLib's glib-compile-schemas -- a C program
# Windows has none of.  GTK 3's choosers need theirs (org.gtk.Settings.FileChooser ...), so
# The build makes the file here, reimplemented from GLib 2.88's gio/glib-compile-schemas.c,
# gio/strinfo.c and gvdb-builder.c (read, not copied), with tools\gvdb.py:
#   - a GVDB table whose item "" lists the schemas; each schema a table of its own: "" listing
#     its keys, each key's value, and .path, .extends, .list-of, .gettext-domain as strings;
#   - a key's value the tuple GSettings expects: its default, then ('l', (category, the default's
#     text)) when it is translated, ('e'|'f'|'c', strinfo) for an enum's, flags' or choices'
#     names, ('r', (min, max)) for a range;
#   - defaults in GVariant's text format, read by the key's type: booleans, numbers, strings,
#     arrays, tuples (enough for the schemas GemX ships; a type it cannot read is an error);
#   - strinfo as GLib packs it: each name a value word and its bytes between 0xff markers.
# Overrides (.gschema.override), <child> schemas and flags' combinations are not supported.
import os, re, struct, sys, xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gvdb


class Text:
    """GVariant's text format, read by type"""

    def __init__(self, s):
        self.s, self.i = s, 0

    def ws(self):
        while self.i < len(self.s) and self.s[self.i] in ' \t\r\n':
            self.i += 1

    def peek(self):
        self.ws()
        return self.s[self.i] if self.i < len(self.s) else ''

    def take(self, ch):
        if self.peek() != ch:
            raise ValueError('expected %r at %d in %r' % (ch, self.i, self.s))
        self.i += 1

    def value(self, t):
        self.ws()
        if self.s.startswith('@', self.i):                    # "@TYPE value": the key's type is used
            self.i = self.s.index(' ', self.i)
            self.ws()
        if t == 'b':
            for w, v in (('true', True), ('false', False)):
                if self.s.startswith(w, self.i):
                    self.i += len(w)
                    return v
            raise ValueError('no boolean in %r' % self.s)
        if t in 'ynqiuxth':
            m = re.compile(r'\s*(?:(?:u?int(?:16|32|64)|byte|handle)\s+)?(-?(?:0x[0-9a-fA-F]+|\d+))').match(self.s, self.i)
            self.i = m.end()
            return int(m.group(1), 0)
        if t == 'd':
            m = re.compile(r'\s*(?:double\s+)?(-?(?:\d+\.?\d*(?:[eE][-+]?\d+)?|\.\d+|inf|nan))').match(self.s, self.i)
            self.i = m.end()
            return float(m.group(1))
        if t in 'sog':
            q = self.peek()
            if q not in '\'"':
                raise ValueError('no string in %r' % self.s)
            self.i += 1
            out = ''
            while self.s[self.i] != q:
                c = self.s[self.i]
                if c == '\\':
                    n = self.s[self.i + 1]
                    if n == 'u':
                        out += chr(int(self.s[self.i + 2:self.i + 6], 16))
                        self.i += 6
                        continue
                    out += {'n': '\n', 't': '\t', 'r': '\r', '\\': '\\', "'": "'", '"': '"'}.get(n, n)
                    self.i += 2
                    continue
                out += c
                self.i += 1
            self.i += 1
            return out
        if t[0] == 'a':
            self.take('[')
            out = []
            while self.peek() != ']':
                out.append(self.value(t[1:]))
                if self.peek() == ',':
                    self.i += 1
            self.take(']')
            return out
        if t[0] == '(':
            self.take('(')
            out = []
            for m in gvdb.members(t):
                out.append(self.value(m))
                if self.peek() == ',':
                    self.i += 1
            self.take(')')
            return tuple(out)
        raise ValueError('gschemas: cannot read type %r' % t)


def strinfo(names):
    """[(name, value)] as GLib's strinfo builder appends them, as a list of 32-bit words"""
    out = b''
    for name, value in names:
        b = name.encode('utf-8')
        n = max(2, (len(b) + 6) >> 2)
        w = bytearray(4 * n)
        w[0] = 0xff
        w[-1] = 0xff
        w[1:1 + len(b) + 1] = b + b'\0'
        out += struct.pack('<I', value) + bytes(w)
    return list(struct.unpack('<%dI' % (len(out) // 4), out))


def compile_schemas(files):
    enums, schemas = {}, {}
    for f in files:
        root = ET.parse(f).getroot()
        domain = root.get('gettext-domain')
        for e in root:
            if e.tag in ('enum', 'flags'):
                vals = [(v.get('nick'), int(v.get('value'), 0)) for v in e.findall('value')]
                enums[e.get('id')] = (e.tag, vals)
            elif e.tag == 'schema':
                schemas[e.get('id')] = (e, e.get('gettext-domain') or domain)
    table = gvdb.Table()
    root = table.insert('')
    for sid, (e, domain) in schemas.items():
        item = table.insert(sid)
        item.set_parent(root)
        st = gvdb.Table()
        sroot = st.insert('')
        item.table = st
        l10n = False
        for k in e.findall('key'):
            if k.get('enum') or k.get('flags'):
                kind, vals = enums[k.get('enum') or k.get('flags')]
                t = 's' if kind == 'enum' else 'as'
                extra = [('(yau)', (ord('e' if kind == 'enum' else 'f'), strinfo(vals)))]
            else:
                t = k.get('type')
                extra = []
                ch = k.find('choices')
                if ch is not None:
                    extra.append(('(yau)', (ord('c'), strinfo([(c.get('value'), 0) for c in ch.findall('choice')]))))
            d = k.find('default')
            text = (d.text or '').strip()
            default = Text(text).value(t)
            parts = [(t, default)]
            if d.get('l10n'):
                l10n = True
                ctx = d.get('context')
                parts.append(('(y(ys))', (ord('l'), (ord(d.get('l10n')[0]), (ctx + '\x04' if ctx else '') + text))))
            parts += extra
            rg = k.find('range')
            if rg is not None:
                parts.append(('(y(%s%s))' % (t, t), (ord('r'), (Text(rg.get('min')).value(t), Text(rg.get('max')).value(t)))))
            tt = '(' + ''.join(pt for pt, _ in parts) + ')'
            ki = st.insert(k.get('name'))
            ki.set_parent(sroot)
            ki.value = (tt, tuple(pv for _, pv in parts))
        for attr, key in (('path', '.path'), ('extends', '.extends'), ('list-of', '.list-of')):
            if e.get(attr):
                st.insert(key).value = ('s', e.get(attr))
        if l10n and domain:
            st.insert('.gettext-domain').value = ('s', domain)
    return gvdb.table_bytes(table)


def main(argv):
    target, files, dry = '.', [], False
    i = 0
    while i < len(argv):
        if argv[i] == '--version':                  # (GemX: meson's checks) the GLib it stands for
            print('2.90.1')
            return
        if argv[i] in ('--strict', '--dry-run'):    # (X11b: GLib's gsettings.m4 checks each schema: compiled, not
            dry |= argv[i] == '--dry-run'           # written)
            i += 1
            continue
        if argv[i].startswith('--schema-file='):
            files.append(argv[i].split('=', 1)[1])
            i += 1
            continue
        if argv[i].startswith('--targetdir='):      # (GemX: meson's compile_schemas writes it so)
            target = argv[i].split('=', 1)[1]
            i += 1
            continue
        if argv[i] == '--targetdir':
            target = argv[i + 1]
            i += 2
            continue
        a = argv[i]
        if os.path.isdir(a):
            files += [os.path.join(a, f) for f in sorted(os.listdir(a)) if f.endswith('.gschema.xml')]
        else:
            files.append(a)
        i += 1
    data = compile_schemas(files)
    if dry:
        return
    os.makedirs(target, exist_ok=True)
    open(os.path.join(target, 'gschemas.compiled'), 'wb').write(data)


if __name__ == '__main__':
    main(sys.argv[1:])
