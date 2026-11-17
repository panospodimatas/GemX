"""m68kmake.py OUTDIR M68K_IN.C -- Musashi's code generator, in Python (G11).
SPDX-License-Identifier: MIT (as Musashi's m68kmake.c, which this follows
line for line: Copyright Karl Stenerud; FPU and MMU by R. Belmont)

Musashi's opcode handlers and their table are made from m68k_in.c by
m68kmake.c, a program run on the build's host.  The Windows build has no
compiler for the host, so this is that program: the same sections, the same
substitutions, the same table order, m68kops.h and m68kops.c the same.
"""
import re
import functools
import pathlib
import sys

SEP = 'X' * 79
ID = 'M68KMAKE'
NUM_CPUS = 5
UNSPEC = '.'

EA_NONE, EA_AI, EA_PI, EA_PI7, EA_PD, EA_PD7, EA_DI, EA_IX, EA_AW, EA_AL, EA_PCDI, EA_PCIX, EA_I = range(13)
EA_INFO = [('', '', 0x00, 0x00), ('ai', 'AY_AI', 0x38, 0x10), ('pi', 'AY_PI', 0x38, 0x18),
           ('pi7', 'A7_PI', 0x3f, 0x1f), ('pd', 'AY_PD', 0x38, 0x20), ('pd7', 'A7_PD', 0x3f, 0x27),
           ('di', 'AY_DI', 0x38, 0x28), ('ix', 'AY_IX', 0x38, 0x30), ('aw', 'AW', 0x3f, 0x38),
           ('al', 'AL', 0x3f, 0x39), ('pcdi', 'PCDI', 0x3f, 0x3a), ('pcix', 'PCIX', 0x3f, 0x3b),
           ('i', 'I', 0x3f, 0x3c)]
CC = [('t', 'T'), ('f', 'F'), ('hi', 'HI'), ('ls', 'LS'), ('cc', 'CC'), ('cs', 'CS'), ('ne', 'NE'), ('eq', 'EQ'),
      ('vc', 'VC'), ('vs', 'VS'), ('pl', 'PL'), ('mi', 'MI'), ('ge', 'GE'), ('lt', 'LT'), ('gt', 'GT'), ('le', 'LE')]


def size_select(size):
    return {8: 1, 16: 1, 32: 2}.get(size, 0)


EA_CYCLES = [
    [(0, 0, 0)] * 5,
    [(0, 4, 8), (0, 4, 8), (0, 4, 4), (0, 4, 4), (0, 4, 4)],
    [(0, 4, 8), (0, 4, 8), (0, 4, 4), (0, 4, 4), (0, 4, 4)],
    [(0, 4, 8), (0, 4, 8), (0, 4, 4), (0, 4, 4), (0, 4, 4)],
    [(0, 6, 10), (0, 6, 10), (0, 5, 5), (0, 5, 5), (0, 5, 5)],
    [(0, 6, 10), (0, 6, 10), (0, 5, 5), (0, 5, 5), (0, 5, 5)],
    [(0, 8, 12), (0, 8, 12), (0, 5, 5), (0, 5, 5), (0, 5, 5)],
    [(0, 10, 14), (0, 10, 14), (0, 7, 7), (0, 7, 7), (0, 7, 7)],
    [(0, 8, 12), (0, 8, 12), (0, 4, 4), (0, 4, 4), (0, 4, 4)],
    [(0, 12, 16), (0, 12, 16), (0, 4, 4), (0, 4, 4), (0, 4, 4)],
    [(0, 8, 12), (0, 8, 12), (0, 5, 5), (0, 5, 5), (0, 5, 5)],
    [(0, 10, 14), (0, 10, 14), (0, 7, 7), (0, 7, 7), (0, 7, 7)],
    [(0, 4, 8), (0, 4, 8), (0, 2, 4), (0, 2, 4), (0, 2, 4)],
]
JMP = [0, 4, 0, 0, 0, 0, 6, 10, 6, 8, 6, 10, 0]
JSR = [0, 4, 0, 0, 0, 0, 6, 10, 6, 8, 6, 10, 0]
LEA = [0, 4, 0, 0, 0, 0, 8, 12, 8, 12, 8, 12, 0]
PEA = [0, 6, 0, 0, 0, 0, 10, 14, 10, 14, 10, 14, 0]
MOVEM = [0, 0, 0, 0, 0, 0, 4, 6, 4, 8, 0, 0, 0]
MOVES = [(0, 0, 0), (0, 4, 6), (0, 4, 6), (0, 4, 6), (0, 6, 12), (0, 6, 12), (0, 12, 16), (0, 16, 20),
         (0, 12, 16), (0, 16, 20), (0, 0, 0), (0, 0, 0), (0, 0, 0)]
CLR = [(0, 0, 0), (0, 4, 6), (0, 4, 6), (0, 4, 6), (0, 6, 8), (0, 6, 8), (0, 8, 10), (0, 10, 14), (0, 8, 10),
       (0, 10, 14), (0, 0, 0), (0, 0, 0), (0, 0, 0)]


class Fail(Exception):
    pass


class Op:
    def __init__(self):
        self.name = ''
        self.size = 0
        self.spec_proc = ''
        self.spec_ea = ''
        self.bits = 0
        self.op_mask = 0
        self.op_match = 0
        self.ea_allowed = ''
        self.cpu_mode = ''
        self.cpus = ''
        self.cycles = [0] * NUM_CPUS

    def copy(self):
        o = Op()
        o.__dict__.update({k: (list(v) if isinstance(v, list) else v) for k, v in self.__dict__.items()})
        return o


class Gen:
    def __init__(self, lines):
        self.lines = lines
        self.pos = 0
        self.table = []
        self.out_table = []
        self.nfunc = 0
        self.nprim = 0

    def getline(self):
        """fgetline: a line without its line ends (and a leading CR), at most 199 characters"""
        if self.pos >= len(self.lines):
            raise Fail('premature end of file')
        s = self.lines[self.pos]
        self.pos += 1
        if s.startswith('\r'):
            s = s[1:]
        return s.rstrip('\r\n')

    def read_insert(self):
        s = ''
        while not s:
            s = self.getline()
        out = [s]
        first_blank = None
        while True:
            s = self.getline()
            if s == SEP:
                break
            if not s:
                if first_blank is None:
                    first_blank = len(out)
            else:
                first_blank = None
            out.append(s)
        if first_blank is not None:
            out = out[:first_blank]
        return ''.join(x + '\n' for x in out)

    def populate_table(self):
        while self.getline() != ID + '_TABLE_START':
            pass
        while True:
            s = self.getline()
            if not s:
                continue
            if s == SEP:
                break
            f = s.split()
            o = Op()
            o.name, o.size, o.spec_proc, o.spec_ea, bitpattern, o.ea_allowed = f[0], int(f[1]), f[2], f[3], f[4], f[5]
            o.cpu_mode = ''.join(f[6:6 + NUM_CPUS])
            cpus, cycles = '', []
            for i, c in enumerate(f[6 + NUM_CPUS:6 + 2 * NUM_CPUS]):
                if c == UNSPEC:
                    cpus += UNSPEC
                    cycles.append(0)
                else:
                    cpus += chr(ord('0') + i)
                    cycles.append(int(c))
            o.cpus, o.cycles = cpus, cycles
            for i in range(16):
                o.op_mask |= (bitpattern[i] != '.') << (15 - i)
                o.op_match |= (bitpattern[i] == '1') << (15 - i)
            self.table.append(o)

    def find(self, name, size, spec_proc, spec_ea):
        for o in self.table:
            if o.name == name and o.size == size and o.spec_proc == spec_proc and o.spec_ea == spec_ea:
                return o
        return None

    @staticmethod
    def oper_cycles(op, ea, cpu):
        size = size_select(op.size)
        if op.cpus[cpu] == '.':
            return 0
        if cpu < 2:
            if cpu == 1:
                if op.name == 'moves':
                    return op.cycles[cpu] + MOVES[ea][size]
                if op.name == 'clr':
                    return op.cycles[cpu] + CLR[ea][size]
            if cpu == 0 and ea == EA_I and ((op.name == 'add' and op.spec_proc == 'er') or op.name == 'adda' or
                                            (op.name == 'and' and op.spec_proc == 'er') or
                                            (op.name == 'or' and op.spec_proc == 'er') or
                                            (op.name == 'sub' and op.spec_proc == 'er') or op.name == 'suba'):
                return op.cycles[cpu] + EA_CYCLES[ea][cpu][size] + 2
            for n, t in (('jmp', JMP), ('jsr', JSR), ('lea', LEA), ('pea', PEA), ('movem', MOVEM)):
                if op.name == n:
                    return op.cycles[cpu] + t[ea]
        return op.cycles[cpu] + EA_CYCLES[ea][cpu][size]

    @staticmethod
    def base_name(op):
        s = f'm68k_op_{op.name}'
        if op.size > 0:
            s += f'_{op.size}'
        if op.spec_proc != UNSPEC:
            s += f'_{op.spec_proc}'
        if op.spec_ea != UNSPEC:
            s += f'_{op.spec_ea}'
        return s

    def write_body(self, out, body, replace):
        for line in body:
            o = line
            if ID in o:
                found = False
                for a, b in replace:
                    i = o.find(a)
                    if i >= 0:
                        found = True
                        o = o[:i] + b + o[i + len(a):]
                if not found:
                    raise Fail(f'unknown {ID} directive [{o}]')
            out.append(o + '\n')
        out.append('\n\n')

    def handler(self, out, body, replace, info, ea):
        op = info.copy()
        op.cycles = [self.oper_cycles(op, ea, i) for i in range(NUM_CPUS)]
        if op.spec_ea == UNSPEC and ea != EA_NONE:
            op.spec_ea = EA_INFO[ea][0]
        op.op_mask |= EA_INFO[ea][2]
        op.op_match |= EA_INFO[ea][3]
        name = self.base_name(op)
        t = op.copy()
        t.name = name
        t.bits = bin(t.op_mask & 0xffff).count('1')
        self.out_table.append(t)
        out.append(f'static void {name}(void)\n')
        if ea != EA_NONE:
            add = EA_INFO[ea][1]
            for k, w in (('EA', 8), ('EA', 16), ('EA', 32), ('OPER', 8), ('OPER', 16), ('OPER', 32)):
                replace.append((f'{ID}_GET_{k}_AY_{w}', f'{k}_{add}_{w}()'))
        self.write_body(out, body, replace)
        self.nfunc += 1

    def ea_variants(self, out, body, replace, op):
        old = len(replace)
        if op.ea_allowed == '..........':
            self.handler(out, body, replace, op, EA_NONE)
            return
        a = op.ea_allowed

        def go(mode):
            self.handler(out, body, replace, op, mode)
        if a[0] == 'A':
            go(EA_AI)
        del replace[old:]
        if a[1] == '+':
            go(EA_PI)
            del replace[old:]
            if op.size == 8:
                go(EA_PI7)
        del replace[old:]
        if a[2] == '-':
            go(EA_PD)
            del replace[old:]
            if op.size == 8:
                go(EA_PD7)
        del replace[old:]
        for idx, ch, mode in ((3, 'D', EA_DI), (4, 'X', EA_IX), (5, 'W', EA_AW), (6, 'L', EA_AL),
                              (7, 'd', EA_PCDI), (8, 'x', EA_PCIX), (9, 'I', EA_I)):
            if a[idx] == ch:
                go(mode)
            del replace[old:]

    def cc_variants(self, out, body, replace, op_in, offset):
        old = len(replace)
        op = op_in.copy()
        op.op_mask |= 0x0f00
        for i in range(2, 16):
            replace.append((f'{ID}_CC', f'COND_{CC[i][1]}()'))
            replace.append((f'{ID}_NOT_CC', f'COND_NOT_{CC[i][1]}()'))
            op.name = op.name[:offset] + CC[i][0]
            op.op_match = (op.op_match & 0xf0ff) | (i << 8)
            self.ea_variants(out, body, replace, op)
            del replace[old:]

    def handlers(self, out):
        while True:
            func = ''
            while (ID + '_OP') not in func:
                if func == SEP:
                    return
                func = self.getline()
            body = []
            while True:
                s = self.getline()
                body.append(s)
                if s.startswith('}'):
                    break
            self.nprim += 1
            p = func[func.index(ID + '_OP') + len(ID + '_OP') + 1:]
            name, rest = p.split(',', 1)
            size_s, rest = rest.split(',', 1)
            spec_proc, rest = rest.split(',', 1)
            spec_ea = rest.split(')', 1)[0]
            info = self.find(name, int(size_s.strip() or 0), spec_proc.strip(), spec_ea.strip())
            if not info:
                raise Fail(f'no table entry for {func}')
            replace = []
            if info.name in ('bcc', 'scc'):
                self.cc_variants(out, body, replace, info, 1)
            elif info.name == 'dbcc':
                self.cc_variants(out, body, replace, info, 2)
            elif info.name == 'trapcc':
                self.cc_variants(out, body, replace, info, 4)
            else:
                self.ea_variants(out, body, replace, info)


def compare(a, b):
    if a.bits != b.bits:
        return a.bits - b.bits
    if a.op_mask != b.op_mask:
        return a.op_mask - b.op_mask
    return a.op_match - b.op_match


def main(outdir, infile):
    text = pathlib.Path(infile).read_text(encoding='latin-1')
    # Musashi's FPU is the 68040's: the table lists its line-F coprocessor opcodes for the 040 alone.  A
    # Falcon030 has the 68881: the same opcodes for the 030 as well (their handlers test for it)
    def fpu030(m):
        f = m.group(0).split()
        f[9] = 'U'                          # the 030's addressing-mode column
        f[14] = '0'                         # its cycles
        return ' '.join(f)
    text = re.sub(r'^040fpu[01] .*$', fpu030, text, flags=re.M)
    g = Gen(text.replace('\r\n', '\n').split('\n'))
    proto, table = [], []
    ins = {}
    while g.getline() != SEP:
        pass
    while True:
        sec = g.getline()
        if sec == ID + '_PROTOTYPE_HEADER':
            proto.append(g.read_insert() + '\n\n')
        elif sec in (ID + '_TABLE_HEADER', ID + '_OPCODE_HANDLER_HEADER', ID + '_PROTOTYPE_FOOTER',
                     ID + '_TABLE_FOOTER', ID + '_OPCODE_HANDLER_FOOTER'):
            ins[sec] = g.read_insert()
        elif sec == ID + '_TABLE_BODY':
            g.populate_table()
        elif sec == ID + '_OPCODE_HANDLER_BODY':
            table.append(ins[ID + '_OPCODE_HANDLER_HEADER'] + '\n\n')
            g.handlers(table)
            table.append(ins[ID + '_OPCODE_HANDLER_FOOTER'] + '\n\n')
        elif sec == ID + '_END':
            table.append(ins[ID + '_TABLE_HEADER'] + '\n\n')
            for o in sorted(g.out_table, key=functools.cmp_to_key(compare)):
                cyc = ', '.join(f'{c:3d}' for c in o.cycles)
                table.append(f'\t{{{o.name:<28s}, 0x{o.op_mask:04x}, 0x{o.op_match:04x}, {{{cyc}}}}},\n')
            table.append(ins[ID + '_TABLE_FOOTER'] + '\n\n')
            proto.append(ins[ID + '_PROTOTYPE_FOOTER'] + '\n\n')
            break
        else:
            raise Fail(f'unknown section identifier: {sec}')
    d = pathlib.Path(outdir)
    d.mkdir(parents=True, exist_ok=True)
    (d / 'm68kops.h').write_text(''.join(proto), encoding='latin-1', newline='\n')
    (d / 'm68kops.c').write_text(''.join(table), encoding='latin-1', newline='\n')
    print(f'm68kmake.py: {g.nfunc} opcode handlers from {g.nprim} primitives')


if __name__ == '__main__':
    try:
        main(sys.argv[1], sys.argv[2])
    except Fail as e:
        sys.exit(f'm68kmake.py: {e}')
