# erofs.py - small uncompressed EROFS images, written in Python (D5, X0w)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\erofs.py IMAGE FOLDER [LABEL]
#
# For X0w's boot0 slot (X1 replaces EROFS by ext4 with case folding, D9).  4 KiB blocks, compact
# 32-byte inodes, every file and directory flat and block-aligned (EROFS_INODE_FLAT_PLAIN), no
# xattrs, no compression; everything owned by root, mtime = the build time.  The layout follows
# the kernel's fs/erofs/erofs_fs.h: superblock at 1024, inodes from block 1 (nid = offset / 32),
# then the data blocks.  Regular files, directories and symlinks only.
import os, stat, struct, sys, time, uuid

BLK = 4096
MAGIC = 0xE0F5E1E2
FT = {'reg': 1, 'dir': 2, 'lnk': 7}


class Node:
    def __init__(self, path, kind, mode):
        self.path, self.kind, self.mode = path, kind, mode
        self.children = []          # (name, Node) for directories
        self.data = b''
        self.nid = 0
        self.blk = 0
        self.ino = 0


def scan(top):
    root = Node(top, 'dir', 0o755)

    def walk(node):
        for name in sorted(os.listdir(node.path), key=lambda s: s.encode('utf-8')):
            p = os.path.join(node.path, name)
            if os.path.islink(p):
                child = Node(p, 'lnk', 0o777)
                child.data = os.readlink(p).replace('\\', '/').encode('utf-8')
            elif os.path.isdir(p):
                child = Node(p, 'dir', 0o755)
                walk(child)
            else:
                st = os.stat(p)
                # Windows has no exec bit: programs under */sbin, */bin and anything named init
                exe = os.path.basename(os.path.dirname(p)) in ('bin', 'sbin', 'libexec') or name == 'init'
                child = Node(p, 'reg', 0o755 if exe else 0o644)
                child.data = open(p, 'rb').read()
            node.children.append((name.encode('utf-8'), child))
    walk(root)
    return root


def all_nodes(root):
    out = [root]
    for _, c in root.children:
        out += all_nodes(c) if c.kind == 'dir' else [c]
    return out


def dir_blocks(node, parent):
    """The directory's data: blocks of dirents then names, all entries in name order."""
    entries = sorted([(b'.', node), (b'..', parent)] + node.children, key=lambda e: e[0])
    blocks, cur = [], []

    def size(es):
        return sum(12 + len(n) for n, _ in es)
    for e in entries:
        if cur and size(cur + [e]) > BLK:
            blocks.append(cur)
            cur = []
        cur.append(e)
    blocks.append(cur)
    data = b''
    for i, es in enumerate(blocks):
        names = b''
        dirents = b''
        off = 12 * len(es)
        for name, n in es:
            dirents += struct.pack('<QHBB', n.nid, off + len(names), FT[n.kind], 0)
            names += name
        blk = dirents + names
        if i < len(blocks) - 1:
            blk = blk.ljust(BLK, b'\0')
        data += blk
    return data


def make(image, top, label='Gem-X-A'):
    root = scan(top)
    nodes = all_nodes(root)
    parents = {id(root): root}
    for n in nodes:
        for _, c in n.children:
            parents[id(c)] = n
    # inodes from block 1, 32 bytes apart
    for i, n in enumerate(nodes):
        n.nid = i
        n.ino = i + 1
    inode_blocks = (len(nodes) * 32 + BLK - 1) // BLK
    nextblk = 1 + inode_blocks
    # directory sizes don't depend on block numbers, only nids: lay out the data
    for n in nodes:
        if n.kind == 'dir':
            n.data = dir_blocks(n, parents[id(n)])
        n.blk = nextblk if n.data else 0
        nextblk += (len(n.data) + BLK - 1) // BLK
    total = nextblk
    now = int(time.time())
    with open(image, 'wb') as f:
        f.truncate(total * BLK)
        sb = struct.pack('<IIIBBHQQIIII16s16sIHHHBBIQB3sIQQQQ',
                         MAGIC, 0, 0, 12, 0, root.nid, len(nodes), now, 0, total, 1, 0,
                         uuid.uuid4().bytes, label.encode('ascii')[:16].ljust(16, b'\0'), 0,
                         0, 0, 0, 0, 0, 0, 0, 0, b'\0\0\0', 0, 0, 0, 0, 0)
        f.seek(1024)
        f.write(sb)
        for n in nodes:
            ftype = {'reg': stat.S_IFREG, 'dir': stat.S_IFDIR, 'lnk': stat.S_IFLNK}[n.kind]
            nlink = 2 + sum(1 for _, c in n.children if c.kind == 'dir') if n.kind == 'dir' else 1
            ino = struct.pack('<HHHHIIIIHHI', 0, 0, ftype | n.mode, nlink, len(n.data), 0, n.blk,
                              n.ino, 0, 0, 0)
            f.seek(BLK + n.nid * 32)
            f.write(ino)
            if n.data:
                f.seek(n.blk * BLK)
                f.write(n.data)
    return total * BLK


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit('usage: erofs.py IMAGE FOLDER [LABEL]')
    size = make(sys.argv[1], sys.argv[2], *(sys.argv[3:4]))
    print('erofs: %s (%d KiB)' % (sys.argv[1], size // 1024))
