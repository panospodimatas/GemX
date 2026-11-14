# verity.py - dm-verity hash trees, written in Python (D9; X1)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\verity.py IMAGE            append the tree to IMAGE, print the dm table values
#
# The format the kernel's drivers/md/dm-verity-target.c reads, version 1: 4 KiB data and hash
# blocks, sha256, the salt hashed before each block.  The tree goes right after the data (the
# hash device is the data device, hash_start = the number of data blocks), the top level first,
# level 0 (the hashes of the data blocks) last; every hash block is padded with zeros.  The
# root digest is sha256(salt + the top-level block).  No superblock: the kernel gets every value
# from its built-in command line (dm-mod.create=, see table()).
import hashlib, os, sys

BLOCK = 4096
DIGEST = 32
PER_BLOCK = BLOCK // DIGEST            # 128, a power of two as the kernel needs


def levels_for(data_blocks):
    """As verity_ctr: the smallest n with (data_blocks - 1) >> (7 * n) == 0."""
    n = 0
    bits = PER_BLOCK.bit_length() - 1
    while bits * n < 64 and (data_blocks - 1) >> (bits * n):
        n += 1
    return n


def make(image, salt=None):
    """Append the hash tree to IMAGE (whose size must be a multiple of 4 KiB); return a dict with
    data_blocks, hash_start, root (hex), salt (hex)."""
    size = os.path.getsize(image)
    if size % BLOCK:
        sys.exit('verity: %s is not a whole number of 4 KiB blocks' % image)
    data_blocks = size // BLOCK
    salt = salt if salt is not None else os.urandom(32)
    h0 = hashlib.sha256(salt)

    def H(block):
        h = h0.copy()
        h.update(block)
        return h.digest()

    # level 0: the data blocks' digests
    digests = []
    with open(image, 'rb') as f:
        for _ in range(data_blocks):
            digests.append(H(f.read(BLOCK)))
    levels = []
    n = levels_for(data_blocks)
    for _ in range(n):
        blocks = []
        for i in range(0, len(digests), PER_BLOCK):
            blocks.append(b''.join(digests[i:i + PER_BLOCK]).ljust(BLOCK, b'\0'))
        levels.append(blocks)
        digests = [H(b) for b in blocks]
    root = digests[0] if n else H(b'\0' * BLOCK)
    with open(image, 'ab') as f:
        for blocks in reversed(levels):          # the top level first
            for b in blocks:
                f.write(b)
    return {'data_blocks': data_blocks, 'hash_start': data_blocks, 'root': root.hex(), 'salt': salt.hex()}


def table(name, device, v, flags='ro'):
    """The dm-mod.create= value for the kernel's command line."""
    sectors = v['data_blocks'] * (BLOCK // 512)
    return ('%s,,,%s,0 %d verity 1 %s %s %d %d %d %d sha256 %s %s'
            % (name, flags, sectors, device, device, BLOCK, BLOCK, v['data_blocks'], v['hash_start'],
               v['root'], v['salt']))


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit('usage: verity.py IMAGE')
    v = make(sys.argv[1])
    print(v)
    print(table('gemx-a', 'PARTLABEL=Gem-X-A', v))
