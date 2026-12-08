# ext4cat.py - read files from an ext4 file system inside a disk image, on Windows (X18)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\ext4cat.py IMAGE OFFSET_MB PATH...      e.g. out-arm\base0\disk.img 325 log/sshd.log
#
# A gate disk's Data after a run, when the guest gave no shell: the superblock, group descriptors, inodes and
# extent trees, with the journal's committed transactions laid over the image first (a run stopped by QEMU leaves
# recent writes in the journal).  Read-only.  A folder is listed, a file printed; names match case-insensitively.
import struct, sys

img, off = open(sys.argv[1], 'rb'), int(sys.argv[2]) * 1024 * 1024
overlay = {}                                # the journal's committed blocks, laid over the image


def raw(pos, n):
    img.seek(off + pos)
    return img.read(n)


def rd(pos, n):
    if not overlay:
        return raw(pos, n)
    out = bytearray()
    while n > 0:
        b, o = divmod(pos, bs)
        chunk = overlay.get(b) or raw(b * bs, bs)
        take = min(n, bs - o)
        out += chunk[o:o + take]
        pos, n = pos + take, n - take
    return bytes(out)


sb = rd(1024, 1024)
assert struct.unpack_from('<H', sb, 56)[0] == 0xEF53, 'no ext4 here'
bs = 1024 << struct.unpack_from('<I', sb, 24)[0]
ipg = struct.unpack_from('<I', sb, 40)[0]
isz = struct.unpack_from('<H', sb, 88)[0]
incompat = struct.unpack_from('<I', sb, 96)[0]
desc = struct.unpack_from('<H', sb, 254)[0] if incompat & 0x80 else 32
gdt = (1 if bs > 1024 else 2) * bs


def inode(n):
    g, i = (n - 1) // ipg, (n - 1) % ipg
    d = rd(gdt + g * desc, desc)
    table = struct.unpack_from('<I', d, 8)[0] | ((struct.unpack_from('<I', d, 40)[0] << 32) if desc >= 64 else 0)
    return rd(table * bs + i * isz, isz)


def extents(node):
    magic, entries, _, depth = struct.unpack_from('<HHHH', node, 0)
    assert magic == 0xF30A
    out = []
    for k in range(entries):
        e = node[12 + 12 * k:24 + 12 * k]
        if depth == 0:
            lblk, ln, hi, lo = struct.unpack('<IHHI', e)
            out.append((lblk, ln & 0x7FFF, (hi << 32) | lo))
        else:
            _, lo, hi, _ = struct.unpack('<IIHH', e)
            out += extents(rd(((hi << 32) | lo) * bs, bs))
    return out


def data(ino):
    size = struct.unpack_from('<I', ino, 4)[0] | (struct.unpack_from('<I', ino, 108)[0] << 32)
    flags = struct.unpack_from('<I', ino, 32)[0]
    blk = ino[40:100]
    if flags & 0x10000000:                      # inline data
        return blk[:size]
    buf = bytearray()
    if flags & 0x80000:
        for lblk, ln, pblk in sorted(extents(blk)):
            buf[lblk * bs:] = b''
            buf += b'\0' * (lblk * bs - len(buf)) + rd(pblk * bs, ln * bs)
    else:
        for p in struct.unpack('<12I', blk[:48]):
            if p:
                buf += rd(p * bs, bs)
    return bytes(buf[:size])


def lookup(path):
    n = 2
    for part in [p for p in path.split('/') if p]:
        d, pos, found = data(inode(n)), 0, None
        while pos < len(d):
            ino, rec, nl, _ = struct.unpack_from('<IHBB', d, pos)
            if rec < 8:
                break
            if ino and d[pos + 8:pos + 8 + nl].decode('utf-8', 'replace').lower() == part.lower():
                found = ino
                break
            pos += rec
        if not found:
            return None
        n = found
    return n


def replay():
    """jbd2's committed transactions (the journal's inode 8) into overlay, in order -- what a mount's replay does"""
    j = data(inode(8))
    js = j[:1024]
    if len(js) < 12:
        return 0                            # no journal (a slot made read-only)
    magic, btype = struct.unpack_from('>II', js, 0)
    if magic != 0xC03B3998 or btype not in (3, 4):
        return 0
    jbs, maxlen, first, seq, start = struct.unpack_from('>IIIII', js, 12)
    if start == 0:
        return 0                            # clean: nothing to replay
    incompat = struct.unpack_from('>I', js, 40)[0]
    tag_bytes = 16 if incompat & 0x10 else (12 if incompat & 0x2 else 8)      # CSUM_V3; 64BIT
    blk = lambda n: j[n * jbs:(n + 1) * jbs]
    wrap = lambda n: first + (n - first) % (maxlen - first)
    pos, n, pending = start, 0, {}
    revoked = set()
    while True:
        b = blk(pos)
        m, t, s = struct.unpack_from('>III', b, 0)
        if m != 0xC03B3998 or s != seq:
            break
        if t == 1:                          # a descriptor: tags, each followed by its block
            o, last = 12, False
            while not last and o + tag_bytes <= jbs:
                if tag_bytes == 16:
                    lo, flags, hi = struct.unpack_from('>III', b, o)
                else:
                    lo, _, flags = struct.unpack_from('>IHH', b, o)
                    hi = struct.unpack_from('>I', b, o + 8)[0] if tag_bytes == 12 else 0
                target = (hi << 32) | lo
                pos = wrap(pos + 1)
                d = bytearray(blk(pos))
                if flags & 1:               # ESCAPE: the block's magic was zeroed
                    d[0:4] = struct.pack('>I', 0xC03B3998)
                pending[target] = bytes(d)
                last = bool(flags & 8)
                o += tag_bytes + (0 if flags & 2 else 16)                    # SAME_UUID: no UUID after it
        elif t == 2:                        # commit: the transaction counts
            overlay.update({k: v for k, v in pending.items() if k not in revoked})
            pending, seq, n = {}, seq + 1, n + 1
        elif t == 5:                        # revoke
            r = struct.unpack_from('>I', b, 12)[0]
            w = 8 if incompat & 0x2 else 4
            for o in range(16, r, w):
                revoked.add(struct.unpack_from('>Q' if w == 8 else '>I', b, o)[0])
        pos = wrap(pos + 1)
    return n


print('ext4cat: %d journal transactions replayed' % replay(), file=sys.stderr)     # stdout: the files alone
for p in sys.argv[3:]:
    n = lookup(p)
    if not n:
        print('ext4cat: no %s' % p)
        continue
    ino = inode(n)
    mode = struct.unpack_from('<H', ino, 0)[0]
    d = data(ino)
    if mode & 0xF000 == 0x4000:
        pos, names = 0, []
        while pos < len(d):
            i, rec, nl, _ = struct.unpack_from('<IHBB', d, pos)
            if rec < 8:
                break
            if i:
                names.append(d[pos + 8:pos + 8 + nl].decode('utf-8', 'replace'))
            pos += rec
        print('%s/: %s' % (p, ' '.join(sorted(names))))
    else:
        print('==== %s (%d bytes)' % (p, len(d)))
        sys.stdout.write(d.decode('utf-8', 'replace'))
