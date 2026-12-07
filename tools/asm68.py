"""asm68.py -- a small 68000 assembler in Python for G11's test programs.
SPDX-License-Identifier: GPL-2.0-or-later

Not a general assembler: G11's programs are written against this module's
Program class (tests/68k/mkprogs.py), one method an instruction of the few
they use, labels resolved in a second pass, and the result a TOS executable
(601Ah, its relocation table for every dc.l of a label and every
move.l/pea of one's absolute address).  The Windows build has no 68000
compiler; as asm86.py is G8's, this is G11's.
"""
import struct


class Program:
    def __init__(self):
        self.code = bytearray()
        self.labels = {}
        self.fixups = []        # (offset, kind, label): 'pc16' displacement, 'abs32' an address
        self.relocs = []        # offsets of longs that hold addresses

    # ---- emitting ----
    def w(self, *words):
        for v in words:
            self.code += struct.pack('>H', v & 0xFFFF)

    def l(self, v):
        self.code += struct.pack('>I', v & 0xFFFFFFFF)

    def label(self, name):
        self.labels[name] = len(self.code)

    def even(self):
        if len(self.code) & 1:
            self.code.append(0)

    def pc16(self, name):
        self.fixups.append((len(self.code), 'pc16', name))
        self.w(0)

    def abs32(self, name):
        self.fixups.append((len(self.code), 'abs32', name))
        self.relocs.append(len(self.code))
        self.l(0)

    # ---- data ----
    def dc_b(self, data):
        self.code += data if isinstance(data, (bytes, bytearray)) else bytes(data)

    def asciz(self, s):
        self.code += (s.encode('latin-1') if isinstance(s, str) else s) + b'\0'

    def dc_w(self, *v):
        self.w(*v)

    def dc_l(self, *v):
        for x in v:
            if isinstance(x, str):
                self.abs32(x)
            else:
                self.l(x)

    def ds_b(self, n):
        self.code += bytes(n)

    # ---- instructions ----
    def move_w_imm_push(self, v):           # move.w #v,-(sp)
        self.w(0x3F3C, v)

    def move_l_imm_push(self, v):           # move.l #v,-(sp), v a number or a label
        self.w(0x2F3C)
        self.abs32(v) if isinstance(v, str) else self.l(v)

    def pea_pc(self, name):                 # pea name(pc)
        self.w(0x487A)
        self.pc16(name)

    def lea_pc(self, name, an):             # lea name(pc),an
        self.w(0x41FA | an << 9)
        self.pc16(name)

    def trap(self, n):
        self.w(0x4E40 | n)

    def addq_l_sp(self, n):                 # addq.l #n,sp (1-8)
        self.w(0x508F | (n & 7) << 9)

    def lea_sp(self, n):                    # lea n(sp),sp
        self.w(0x4FEF, n)

    def move_w_d0_dn(self, n):              # move.w d0,dn
        self.w(0x3000 | n << 9)

    def move_l_d0_dn(self, n):              # move.l d0,dn
        self.w(0x2000 | n << 9)

    def move_w_dn_push(self, n):            # move.w dn,-(sp)
        self.w(0x3F00 | n)

    def move_l_dn_push(self, n):            # move.l dn,-(sp)
        self.w(0x2F00 | n)

    def move_l_imm_dn(self, v, n):          # move.l #v,dn
        self.w(0x203C | n << 9)
        self.abs32(v) if isinstance(v, str) else self.l(v)

    def move_w_imm_dn(self, v, n):          # move.w #v,dn
        self.w(0x303C | n << 9, v)

    def moveq(self, v, n):
        self.w(0x7000 | n << 9 | (v & 0xFF))

    def tst_l_d0(self):
        self.w(0x4A80)

    def tst_w_d0(self):
        self.w(0x4A40)

    def cmp_l_imm_d0(self, v):
        self.w(0x0C80)
        self.l(v)

    def cmp_w_imm_d0(self, v):
        self.w(0x0C40, v)

    def b(self, cc, name):                  # bcc.w name: cc 'ra' 'ne' 'eq' 'mi' 'pl' 'lt' 'ge' ...
        ops = {'ra': 0x6000, 'sr': 0x6100, 'hi': 0x6200, 'ls': 0x6300, 'cc': 0x6400, 'cs': 0x6500, 'ne': 0x6600,
               'eq': 0x6700, 'pl': 0x6A00, 'mi': 0x6B00, 'ge': 0x6C00, 'lt': 0x6D00, 'gt': 0x6E00, 'le': 0x6F00}
        self.w(ops[cc])
        self.pc16(name)

    def dbra(self, dn, name):
        self.w(0x51C8 | dn)
        self.pc16(name)

    def move_b_a0p_d1(self):                # move.b (a0)+,d1
        self.w(0x1218)

    def cmp_b_a1p_d1(self):                 # cmp.b (a1)+,d1
        self.w(0xB219)

    def move_w_dn_abs_l(self, n, name):     # move.w dn,name (absolute long)
        self.w(0x33C0 | n)
        self.abs32(name)

    def move_l_abs_d0(self, addr):          # move.l addr.w,d0 (a system variable)
        self.w(0x2038, addr)

    def jsr_pc(self, name):                 # jsr name(pc)
        self.w(0x4EBA)
        self.pc16(name)

    def rts(self):
        self.w(0x4E75)

    def move_w_imm_abs(self, v, name):      # move.w #v,name
        self.w(0x33FC, v)
        self.abs32(name)

    def move_l_imm_abs(self, v, name):      # move.l #v,name: v a number or a label
        self.w(0x23FC)
        self.abs32(v) if isinstance(v, str) else self.l(v)
        self.abs32(name)

    def move_w_abs_d0(self, name):          # move.w name,d0
        self.w(0x3039)
        self.abs32(name)

    def move_w_d0_abs(self, name):          # move.w d0,name
        self.w(0x33C0)
        self.abs32(name)

    def move_w_abs_abs(self, src, dst):     # move.w src,dst
        self.w(0x33F9)
        self.abs32(src)
        self.abs32(dst)

    def move_l_abs_abs(self, src, dst):     # move.l src,dst
        self.w(0x23F9)
        self.abs32(src)
        self.abs32(dst)

    def addi_w_d0(self, v):                 # addi.w #v,d0
        self.w(0x0640, v)

    def raw(self, *words):
        self.w(*words)

    # ---- the executable ----
    def tos(self):
        code = bytearray(self.code)
        for off, kind, name in self.fixups:
            base, _, plus = name.partition('+')
            if base not in self.labels:
                raise KeyError(f'asm68: no label {base}')
            target = self.labels[base] + (int(plus, 0) if plus else 0)
            if kind == 'pc16':
                d = target - off
                if not -32768 <= d < 32768:
                    raise ValueError(f'asm68: {name} too far')
                code[off:off + 2] = struct.pack('>h', d)
            else:
                code[off:off + 4] = struct.pack('>I', target)
        if len(code) & 1:
            code.append(0)
        head = struct.pack('>HIIIIIIH', 0x601A, len(code), 0, 0, 0, 0, 0, 0)
        relocs = sorted(self.relocs)
        rel = bytearray()
        if relocs:
            rel += struct.pack('>I', relocs[0])
            prev = relocs[0]
            for r in relocs[1:]:
                d = r - prev
                while d > 254:
                    rel.append(1)
                    d -= 254
                rel.append(d)
                prev = r
            rel.append(0)
        else:
            rel += struct.pack('>I', 0)
        return bytes(head) + bytes(code) + bytes(rel)
