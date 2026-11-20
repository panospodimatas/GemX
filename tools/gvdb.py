# gvdb.py - GLib's GVDB tables and GVariant serialisation, for the build tools (the NetBSD edition's N7)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Shared by tools\gresources.py (glib-compile-resources) and tools\gschemas.py
# (glib-compile-schemas).  Reimplemented from GLib 2.88's gvdb-builder.c and the GVariant
# serialisation format (read, not copied):
#
#   Table          a hash table of items, as gvdb_hash_table_new makes one
#     .insert(key) -> Item; item.value = (type, python value) or .table = Table; item.parent
#   table_bytes(table)  the file: header, buckets by the djb hash (no Bloom filter), the items,
#                  each key's own part (after its parent's), values aligned to 8 (a variant),
#                  child lists aligned to 4, nested tables after
#   serialise(type, value)  GVariant's normal form of a value of that type: fixed-size basic
#                  types, strings, arrays, tuples, variants; framing offsets as the format says
import struct


def djb(key):
    h = 5381
    for b in key.encode('utf-8'):
        h = (h * 33 + (b - 256 if b >= 128 else b)) & 0xFFFFFFFF
    return h


class Item:
    def __init__(self, key):
        self.key, self.hash, self.parent, self.children = key, djb(key), None, []
        self.value, self.raw, self.table, self.index = None, None, None, 0

    def set_parent(self, parent):
        self.parent = parent
        parent.children.append(self)
        parent.children.sort(key=lambda c: c.key.encode('utf-8'))


class Table:
    def __init__(self):
        self.items = {}

    def insert(self, key):
        it = Item(key)
        self.items[key] = it
        return it

    def get(self, key):
        return self.items.get(key)


# ---- GVariant -------------------------------------------------------------------------------

FIXED = {'b': (1, 1), 'y': (1, 1), 'n': (2, 2), 'q': (2, 2), 'i': (4, 4), 'u': (4, 4), 'h': (4, 4),
         'x': (8, 8), 't': (8, 8), 'd': (8, 8)}


def split(t):
    """the first complete type in t, and the rest"""
    if t[0] in 'am':
        first, rest = split(t[1:])
        return t[0] + first, rest
    if t[0] in '({':
        close = ')' if t[0] == '(' else '}'
        i, members = 1, ''
        while t[i] != close:
            m, _ = split(t[i:])
            i += len(m)
        return t[:i + 1], t[i + 1:]
    return t[0], t[1:]


def members(t):
    """a tuple's or dict entry's member types"""
    out, s = [], t[1:-1]
    while s:
        m, s = split(s)
        out.append(m)
    return out


def info(t):
    """(alignment, fixed size or None)"""
    if t in FIXED:
        return FIXED[t]
    if t in 'sog':
        return 1, None
    if t == 'v':
        return 8, None
    if t[0] == 'a':
        return info(t[1:])[0], None
    if t[0] == 'm':
        return info(t[1:])[0], None
    if t[0] in '({':
        ms = members(t)
        if not ms:
            return 1, 1
        al = max(info(m)[0] for m in ms)
        size = 0
        for m in ms:
            a, f = info(m)
            if f is None:
                return al, None
            size += (-size) & (a - 1)
            size += f
        size += (-size) & (al - 1)
        return al, size
    raise ValueError('gvdb: no type %r' % t)


def offset_size(body, n):
    for k in (1, 2, 4, 8):
        if body + n * k < (1 << (8 * k)):
            return k
    return 8


def put_offsets(body, offs):
    k = offset_size(len(body), len(offs))
    return body + b''.join(o.to_bytes(k, 'little') for o in offs)


def serialise(t, v):
    if t in FIXED:
        fmt = {'b': '<B', 'y': '<B', 'n': '<h', 'q': '<H', 'i': '<i', 'u': '<I', 'h': '<i', 'x': '<q', 't': '<Q',
               'd': '<d'}[t]
        return struct.pack(fmt, int(bool(v)) if t == 'b' else v)
    if t in 'sog':
        return v.encode('utf-8') + b'\0'
    if t == 'v':
        vt, vv = v
        return serialise(vt, vv) + b'\0' + vt.encode()
    if t[0] == 'a':
        et = t[1:]
        al, fixed = info(et)
        out = bytearray()
        if fixed is not None:
            for e in v:
                out += serialise(et, e)
            return bytes(out)
        ends = []
        for e in v:
            out += b'\0' * ((-len(out)) & (al - 1))
            out += serialise(et, e)
            ends.append(len(out))
        return put_offsets(bytes(out), ends) if v else b''
    if t[0] in '({':
        ms = members(t)
        if not ms:
            return b'\0'
        al, fixed = info(t)
        out, ends = bytearray(), []
        for k, (m, e) in enumerate(zip(ms, v)):
            a, f = info(m)
            out += b'\0' * ((-len(out)) & (a - 1))
            out += serialise(m, e)
            if f is None and k < len(ms) - 1:
                ends.append(len(out))
        if fixed is not None:
            out += b'\0' * ((-len(out)) & (al - 1))
            return bytes(out)
        return put_offsets(bytes(out), list(reversed(ends)))
    raise ValueError('gvdb: cannot serialise %r' % t)


# ---- the file --------------------------------------------------------------------------------

def table_bytes(table):
    out = bytearray(24)
    off = [24]
    chunks = []

    def alloc(align, size):
        off[0] += (-off[0]) & (align - 1)
        start = off[0]
        off[0] += size
        return start, off[0]

    def add_hash(tab):
        order = list(tab.items.values())
        n = len(order)
        buckets = [[] for _ in range(n)]
        for it in order:                            # gvdb's own table: the newest first in a bucket
            buckets[it.hash % n].insert(0, it)
        idx = 0
        for b in buckets:
            for it in b:
                it.index = idx
                idx += 1
        hstart, hend = alloc(4, 8 + 4 * n + 24 * n)
        head = struct.pack('<II', 5 << 27 | 0, n)
        words, entries, idx = [], [], 0
        for b in buckets:
            words.append(idx)
            for it in b:
                base = it.key[len(it.parent.key):] if it.parent else it.key
                kb = base.encode('utf-8')
                kstart = off[0]
                chunks.append((kstart, kb))
                off[0] += len(kb)
                vs = ve = 0
                typ = b'\0'
                if it.value is not None or it.raw is not None:
                    data = it.raw if it.raw is not None else serialise('v', it.value)
                    vs, ve = alloc(8, len(data))
                    chunks.append((vs, data))
                    typ = b'v'
                elif it.children:
                    vs, ve = alloc(4, 4 * len(it.children))
                    chunks.append((vs, b''.join(struct.pack('<I', c.index) for c in it.children)))
                    typ = b'L'
                elif it.table is not None:
                    vs, ve = add_hash(it.table)
                    typ = b'H'
                parent = it.parent.index if it.parent else 0xFFFFFFFF
                entries.append(struct.pack('<IIIHccII', it.hash, parent, kstart, len(kb), typ, b'\0', vs, ve))
                idx += 1
        chunks.append((hstart, head + b''.join(struct.pack('<I', w) for w in words) + b''.join(entries)))
        return hstart, hend

    root = add_hash(table)
    for start, data in sorted(chunks, key=lambda c: c[0]):
        if len(out) < start:
            out += b'\0' * (start - len(out))
        out[start:start + len(data)] = data
    out[0:24] = struct.pack('<IIIIII', 1918981703, 1953390953, 0, 0, root[0], root[1])
    return bytes(out)
