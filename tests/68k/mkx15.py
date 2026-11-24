"""mkx15.py OUTDIR -- X15c's Atari test material (D32): two programs, assembled by tools/asm68.py, and two floppies.
SPDX-License-Identifier: GPL-2.0-or-later

DRIVEA.TOS  run from drive A: (GEM68): Drvmap has A: and C:, Dgetdrv is A:, A:\\README.TXT opens;
            says "DRIVEA ok" or "DRIVEA bad n"
QUIT7.TOS   Hatari's (ATARIRUN.PRG --auto): the ST's background red (Setcolor), 150 Vsyncs (3 s), Pterm(7) --
            the program's end Hatari's (--auto-quit)
FILES.ST    a 720 KB FAT12 floppy (an ST's, 9 sectors a track, two sides) holding DRIVEA.TOS and README.TXT
BOOT.ST     the same floppy, its boot sector executable (its 256 words adding up to 1234h): the background red,
            then a loop -- a game's disk, as far as the Desktop and Hatari can tell
"""
import pathlib
import struct
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[2] / 'tools'))
from asm68 import Program  # noqa: E402


def gemdos_print(p, label):
    p.pea_pc(label)
    p.move_w_imm_push(9)
    p.trap(1)
    p.addq_l_sp(6)


def pterm(p, code):
    p.move_w_imm_push(code)
    p.move_w_imm_push(0x4C)
    p.trap(1)


def drivea():
    p = Program()
    p.move_w_imm_push(10)                   # Drvmap (BIOS 10): A: and C:
    p.trap(13)
    p.addq_l_sp(2)
    p.raw(0x0280, 0, 5)                     # andi.l #5,d0
    p.cmp_l_imm_d0(5)
    p.b('ne', 'bad1')
    p.move_w_imm_push(0x19)                 # Dgetdrv: A: (0), started from it
    p.trap(1)
    p.addq_l_sp(2)
    p.tst_w_d0()
    p.b('ne', 'bad2')
    p.move_w_imm_push(0)                    # Fopen("A:\README.TXT", 0)
    p.pea_pc('readme')
    p.move_w_imm_push(0x3D)
    p.trap(1)
    p.addq_l_sp(8)
    p.tst_l_d0()
    p.b('mi', 'bad3')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    for n in (1, 2, 3):
        p.label('bad%d' % n)
        gemdos_print(p, 'bad%dmsg' % n)
        pterm(p, 1)
    p.label('readme')
    p.asciz('A:\\README.TXT')
    p.label('ok')
    p.asciz(b'DRIVEA ok\r\n')
    for n in (1, 2, 3):
        p.label('bad%dmsg' % n)
        p.asciz(b'DRIVEA bad %d\r\n' % n)
    p.even()
    return p.tos()


def quit7():
    p = Program()
    p.move_w_imm_push(0x700)                # Setcolor(0, 700h): the background red
    p.move_w_imm_push(0)
    p.move_w_imm_push(7)
    p.trap(14)
    p.addq_l_sp(6)
    p.move_w_imm_dn(149, 7)
    p.label('wait')
    p.move_w_imm_push(37)                   # Vsync
    p.trap(14)
    p.addq_l_sp(2)
    p.dbra(7, 'wait')
    pterm(p, 7)
    p.even()
    return p.tos()


def floppy(files, boot=False):
    """a 720 KB FAT12 floppy as an ST formats one, files [(NAME.EXT or FOLDER/NAME.EXT, bytes)]: in its root, or in
    a folder of the root's (AUTO's)"""
    spc, res, nfat, nroot, total, spf, spt, heads = 2, 1, 2, 112, 1440, 3, 9, 2
    img = bytearray(total * 512)
    bs = bytearray(512)
    bs[0:2] = b'\x60\x1c'                   # bra.s to 1Eh
    bs[2:8] = b'GemX  '
    bs[8:11] = b'\x12\x34\x56'              # the serial number
    struct.pack_into('<HBHBHHBHHHH', bs, 11, 512, spc, res, nfat, nroot, total, 0xF9, spf, spt, heads, 0)
    if boot:                                # move.w #$700,$ffff8240.w; bra.s *
        bs[0x1E:0x26] = bytes.fromhex('31FC07008240 60FE'.replace(' ', ''))
        s = sum(struct.unpack('>255H', bs[:510])) & 0xFFFF
        struct.pack_into('>H', bs, 510, (0x1234 - s) & 0xFFFF)
    img[0:512] = bs
    fat = bytearray(spf * 512)
    fat[0:3] = b'\xF9\xFF\xFF'

    def fat_set(n, v):
        o = n * 3 // 2
        if n & 1:
            fat[o] = (fat[o] & 0x0F) | ((v << 4) & 0xF0)
            fat[o + 1] = (v >> 4) & 0xFF
        else:
            fat[o] = v & 0xFF
            fat[o + 1] = (fat[o + 1] & 0xF0) | ((v >> 8) & 0x0F)

    data0 = res + nfat * spf + nroot * 32 // 512
    nxt = [2]

    def entry(name, attr, clus, size):
        base, _, ext = name.partition('.')
        e = bytearray(32)
        e[0:11] = (base.ljust(8) + ext.ljust(3)).encode('ascii')
        e[11] = attr
        struct.pack_into('<HH', e, 22, 0x6000, (2026 - 1980) << 9 | 11 << 5 | 23)
        struct.pack_into('<HI', e, 26, clus, size)
        return e

    def put(data):                          # data into the next free clusters, its chain in the FAT: its first
        if not data:
            return 0
        clus = nxt[0]
        n = -(-len(data) // (spc * 512))
        assert data0 + (clus - 2 + n) * spc <= total, 'the floppy is full'
        for c in range(clus, clus + n):
            fat_set(c, c + 1 if c < clus + n - 1 else 0xFFF)
        off = (data0 + (clus - 2) * spc) * 512
        img[off:off + len(data)] = data
        nxt[0] = clus + n
        return clus

    root = bytearray(nroot * 32)
    k = 0
    dirs = {}                               # FOLDER/NAME.EXT: one folder deep (AUTO's)
    for name, data in files:
        if '/' in name:
            d, f = name.split('/')
            dirs.setdefault(d, []).append((f, data))
            continue
        root[k * 32:k * 32 + 32] = entry(name, 0x20, put(data), len(data))
        k += 1
    for d, inside in dirs.items():
        clus = nxt[0]
        size = spc * 512                    # one cluster: 32 entries at most
        assert len(inside) + 2 <= size // 32
        nxt[0] += 1
        fat_set(clus, 0xFFF)
        body = bytearray(size)
        body[0:32] = entry('.', 0x10, clus, 0)
        body[0:11] = b'.          '
        body[32:64] = entry('.', 0x10, 0, 0)
        body[32:43] = b'..         '
        for j, (f, data) in enumerate(inside):
            body[(j + 2) * 32:(j + 3) * 32] = entry(f, 0x20, put(data), len(data))
        off = (data0 + (clus - 2) * spc) * 512
        img[off:off + size] = body
        root[k * 32:k * 32 + 32] = entry(d, 0x10, clus, 0)
        k += 1
    for f in range(nfat):
        img[(res + f * spf) * 512:(res + (f + 1) * spf) * 512] = fat
    img[(res + nfat * spf) * 512:(res + nfat * spf) * 512 + len(root)] = root
    return bytes(img)


if __name__ == '__main__':
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    da = drivea()
    readme = b'An ST floppy in GemX\'s drive A: (X15c).\r\n'
    made = {'DRIVEA.TOS': da, 'QUIT7.TOS': quit7(),
            'FILES.ST': floppy([('DRIVEA.TOS', da), ('README.TXT', readme)]),
            'BOOT.ST': floppy([('README.TXT', readme)], boot=True)}
    for name, data in made.items():
        (out / name).write_bytes(data)
    print('mkx15: %s in %s' % (', '.join(made), out))
