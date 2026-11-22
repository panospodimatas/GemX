"""mkprogs.py OUTDIR -- G11's Atari test programs, assembled by tools/asm68.py.
SPDX-License-Identifier: GPL-2.0-or-later

HELLO.TOS   Cconws: text with VT52's reverse video and an Atari character
            (9Eh, the ST's sharp s); Pterm(3)
FILES.TOS   Fcreate, Fwrite, Fclose, Fopen, Fread, compared, Fdelete; Fsfirst
            on its own folder; says "FILES ok" or "FILES bad n"
SYS.TOS     Getrez, Super and the 200 Hz counter at 4BAh moving, Malloc(-1),
            Malloc and Mfree, the cookie jar's _MCH, a Supexec'd routine waiting for
            the counter to move 8 ticks; says "SYS ok" or "SYS bad n"
FALCON.TOS  a Falcon030: the cookie jar (_CPU 30, _MCH, _VDO, _FPU), ramtop and
            phystop, Mxalloc in ST-RAM and in Fast RAM, a 68020 instruction
            (EXTB.L), the 68881 and the Falcon's video calls (FMOVE.L, FMUL.X); says "FALCON ok" or
            "FALCON bad n"
DIR.TOS     Fsfirst/Fsnext over C:'s root, a name a line (GemX: its old view, 8.3)
SPEED.TOS   9 million instructions of a loop; its exit code the 200 Hz ticks they
            took (up to 255): how fast Musashi is against a Falcon's ~5 MIPS
MINT68.TOS  tos.hyp coverage through GEM68's traps: Pgetpid; Fpipe, Fwrite, Fread; Tgettimeofday;
            Psignal's handler of the program's, called after Pkill; the Falcon's DSP: Dsp_ExecProg of a
            program answering each word + 1, Dsp_DoBlock both ways; Line-A: $A000, $A001 a pixel,
            $A002 it read back; says "MINT68 ok" or "MINT68 bad n"
ESCAPE.TOS  C: and nothing more: through C:/OUTSIDE (the gate's link to ~/Documents) no
            file read or made, no program run; ../../ stays on C:; C:/TEMP written;
            says "ESCAPE ok" or "ESCAPE bad n"
NVDI.PRG    NVDI 5's font calls as Atari's binding reads them (see nvdi()); says "NVDI ok" or
            "NVDI bad <letter>"
GDOS.PRG    C:'s ASSIGN.SYS's fonts as GDOS gives them, and the printer's workstation (see gdos()); says
            "GDOS ok" or "GDOS bad <letter>"
GEMWIN.PRG  appl_init; form_alert; graf_handle, v_opnvwk; a window, its work
            area filled white, "Atari on GemX" by v_gtext; evnt_keybd;
            closed, appl_exit
"""
import pathlib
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


def hello():
    p = Program()
    gemdos_print(p, 'msg')
    pterm(p, 3)
    p.label('msg')
    p.asciz(b'HELLO from an ST program: \x1bpreverse\x1bq stra\x9ee\r\n')
    return p.tos()


def files():
    p = Program()
    # Fcreate(name, 0) -> d3
    p.move_w_imm_push(0)
    p.pea_pc('name')
    p.move_w_imm_push(0x3C)
    p.trap(1)
    p.addq_l_sp(8)
    p.moveq(1, 7)
    p.tst_l_d0()
    p.b('mi', 'bad')
    p.move_w_d0_dn(3)
    # Fwrite(h, 12, data)
    p.pea_pc('data')
    p.move_l_imm_push(12)
    p.move_w_dn_push(3)
    p.move_w_imm_push(0x40)
    p.trap(1)
    p.lea_sp(12)
    p.moveq(2, 7)
    p.cmp_l_imm_d0(12)
    p.b('ne', 'bad')
    # Fclose(h)
    p.move_w_dn_push(3)
    p.move_w_imm_push(0x3E)
    p.trap(1)
    p.addq_l_sp(4)
    # Fopen(name, 0) -> d3
    p.move_w_imm_push(0)
    p.pea_pc('name')
    p.move_w_imm_push(0x3D)
    p.trap(1)
    p.addq_l_sp(8)
    p.moveq(3, 7)
    p.tst_l_d0()
    p.b('mi', 'bad')
    p.move_w_d0_dn(3)
    # Fread(h, 100, back) -> 12
    p.pea_pc('back')
    p.move_l_imm_push(100)
    p.move_w_dn_push(3)
    p.move_w_imm_push(0x3F)
    p.trap(1)
    p.lea_sp(12)
    p.moveq(4, 7)
    p.cmp_l_imm_d0(12)
    p.b('ne', 'bad')
    p.move_w_dn_push(3)
    p.move_w_imm_push(0x3E)
    p.trap(1)
    p.addq_l_sp(4)
    # compare
    p.lea_pc('data', 0)
    p.lea_pc('back', 1)
    p.moveq(11, 2)
    p.label('cmp')
    p.move_b_a0p_d1()
    p.moveq(5, 7)
    p.cmp_b_a1p_d1()
    p.b('ne', 'bad')
    p.dbra(2, 'cmp')
    # Fsfirst("C:\TEMP\*.TXT", 0): found
    p.move_w_imm_push(0)
    p.pea_pc('pattern')
    p.move_w_imm_push(0x4E)
    p.trap(1)
    p.addq_l_sp(8)
    p.moveq(6, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    # Fdelete(name)
    p.pea_pc('name')
    p.move_w_imm_push(0x41)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(7, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('bad')                          # d7 the step that failed
    p.raw(0x0607, ord('0'))                 # addi.b #'0',d7
    p.raw(0x13C7)                           # move.b d7,digit
    p.abs32('digit')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.label('name')
    p.asciz('C:\\TEMP\\G11FILE.TXT')
    p.label('pattern')
    p.asciz('C:\\TEMP\\G11*.TXT')
    p.label('data')
    p.asciz(b'ATARI FILES\n')
    p.label('ok')
    p.asciz('FILES ok\r\n')
    p.label('badmsg')
    p.asciz(b'FILES bad ')
    p.code[-1:] = b''                       # the digit goes where the NUL was
    p.label('digit')
    p.asciz(b'?\r\n')
    p.even()
    p.label('back')
    p.ds_b(128)
    return p.tos()


def sys_tos():
    p = Program()
    # Getrez -> 2
    p.move_w_imm_push(4)
    p.trap(14)
    p.addq_l_sp(2)
    p.moveq(1, 7)
    p.cmp_w_imm_d0(2)
    p.b('ne', 'bad')
    # Super(0): supervisor mode, its old stack kept in d6
    p.move_l_imm_push(0)
    p.move_w_imm_push(0x20)
    p.trap(1)
    p.addq_l_sp(6)
    p.move_l_d0_dn(6)
    # _hz_200 read, a Vsync, read again: it moved
    p.move_l_abs_d0(0x4BA)
    p.move_l_d0_dn(5)
    p.move_w_imm_push(37)
    p.trap(14)
    p.addq_l_sp(2)
    p.move_w_imm_push(37)
    p.trap(14)
    p.addq_l_sp(2)
    p.move_l_abs_d0(0x4BA)
    p.moveq(2, 7)
    p.raw(0xB085)                           # cmp.l d5,d0
    p.b('ls', 'bad')
    # the cookie jar: _p_cookies (5A0h) -> its first, "_CPU"
    p.raw(0x2078, 0x05A0)                   # movea.l $5a0.w,a0
    p.moveq(3, 7)
    p.raw(0x0C90)                           # cmpi.l #'_CPU',(a0)
    p.l(0x5F435055)
    p.b('ne', 'bad')
    # Super(old stack): user mode again
    p.move_l_dn_push(6)
    p.move_w_imm_push(0x20)
    p.trap(1)
    p.addq_l_sp(6)
    # Malloc(-1) > 64 KiB
    p.move_l_imm_push(0xFFFFFFFF)
    p.move_w_imm_push(0x48)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(4, 7)
    p.cmp_l_imm_d0(0x10000)
    p.b('ls', 'bad')
    # Malloc(1000), Mfree
    p.move_l_imm_push(1000)
    p.move_w_imm_push(0x48)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(5, 7)
    p.tst_l_d0()
    p.b('eq', 'bad')
    p.move_l_dn_push(0)
    p.move_w_imm_push(0x49)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(6, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    # Supexec(waiter): a routine waiting in supervisor mode for _hz_200 to move 8 ticks -- the clocks go on while it
    # runs (GEMBENCH times its tests so: its times added up from test to test, 2026-11-22); it answers 1
    p.pea_pc('waiter')
    p.move_w_imm_push(38)
    p.trap(14)
    p.addq_l_sp(6)
    p.moveq(7, 7)
    p.cmp_l_imm_d0(1)
    p.b('ne', 'bad')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('waiter')
    p.raw(0x2038, 0x04BA)                   # move.l $4ba.w,d0
    p.raw(0x5080)                           # addq.l #8,d0
    p.raw(0xB0B8, 0x04BA)                   # .wait: cmp.l $4ba.w,d0
    p.raw(0x62FA)                           # bhi.s .wait
    p.raw(0x7001)                           # moveq #1,d0
    p.raw(0x4E75)                           # rts
    p.label('bad')
    p.raw(0x0607, ord('0'))
    p.raw(0x13C7)
    p.abs32('digit')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.label('ok')
    p.asciz('SYS ok\r\n')
    p.label('badmsg')
    p.dc_b(b'SYS bad ')
    p.label('digit')
    p.asciz(b'?\r\n')
    p.even()
    return p.tos()


def falcon():
    p = Program()
    step = [0]

    def chk(cc='ne'):                       # the next step, d7 for 'bad'; branch if the test failed
        step[0] += 1
        p.moveq(step[0], 7)

    def fail_if(cc):
        p.b(cc, 'bad')

    def mxalloc(size, mode):                # Mxalloc(size, mode) -> d0
        p.move_w_imm_push(mode)
        p.move_l_imm_push(size)
        p.move_w_imm_push(0x44)
        p.trap(1)
        p.addq_l_sp(8)

    # the cookie jar: _CPU 30, _MCH 3.0, _VDO 3.0, _FPU a 68881
    p.raw(0x2078, 0x05A0)                   # movea.l $5a0.w,a0
    chk()
    p.raw(0x0C90)                           # cmpi.l #'_CPU',(a0)
    p.l(0x5F435055)
    fail_if('ne')
    chk()
    p.raw(0x0CA8)                           # cmpi.l #30,4(a0)
    p.l(30)
    p.w(4)
    fail_if('ne')
    chk()
    p.raw(0x0CA8)                           # cmpi.l #$30000,12(a0): _MCH
    p.l(0x00030000)
    p.w(12)
    fail_if('ne')
    chk()
    p.raw(0x0CA8)                           # cmpi.l #$30000,20(a0): _VDO
    p.l(0x00030000)
    p.w(20)
    fail_if('ne')
    chk()
    p.raw(0x0CA8)                           # cmpi.l #$40000,52(a0): _FPU
    p.l(0x00040000)
    p.w(52)
    fail_if('ne')
    chk()
    p.raw(0x0CA8)                           # cmpi.l #$17,28(a0): _SND -- the YM2149, DMA 8 and 16 bit, the matrix
    p.l(0x17)
    p.w(28)
    fail_if('ne')
    # the memory: phystop 14 MiB, ramtop the end of 16 MiB of Fast RAM, valid
    chk()
    p.raw(0x0CB8)                           # cmpi.l #$e00000,$42e.w
    p.l(0x00E00000)
    p.w(0x042E)
    fail_if('ne')
    chk()
    p.raw(0x0CB8)                           # cmpi.l #$2000000,$5a4.w
    p.l(0x02000000)
    p.w(0x05A4)
    fail_if('ne')
    chk()
    p.raw(0x0CB8)                           # cmpi.l #$1357bd13,$5a8.w
    p.l(0x1357BD13)
    p.w(0x05A8)
    fail_if('ne')
    # Mxalloc: ST-RAM below 14 MiB, Fast RAM from 16 MiB, the largest Fast block a few MiB
    chk()
    mxalloc(1000, 0)
    p.cmp_l_imm_d0(0x00E00000)
    fail_if('cc')
    p.tst_l_d0()
    fail_if('eq')
    chk()
    mxalloc(1000, 1)
    p.cmp_l_imm_d0(0x01000000)
    fail_if('ls')
    chk()
    mxalloc(0xFFFFFFFF, 1)
    p.cmp_l_imm_d0(0x00800000)
    fail_if('ls')
    # the DMA sound: Locksnd -> 1, Setmode(1) -> 0, Unlocksnd -> 0
    chk()
    p.move_w_imm_push(0x80)
    p.trap(14)
    p.addq_l_sp(2)
    p.cmp_l_imm_d0(1)
    fail_if('ne')
    chk()
    p.move_w_imm_push(1)
    p.move_w_imm_push(0x84)
    p.trap(14)
    p.addq_l_sp(4)
    p.tst_l_d0()
    fail_if('ne')
    chk()
    p.move_w_imm_push(0x81)
    p.trap(14)
    p.addq_l_sp(2)
    p.tst_l_d0()
    fail_if('ne')
    # the 68020's EXTB.L: $80 -> $FFFFFF80
    chk()
    p.move_l_imm_dn(0x80, 0)
    p.raw(0x49C0)                           # extb.l d0
    p.raw(0x0C80)                           # cmpi.l #-128,d0
    p.l(0xFFFFFF80)
    fail_if('ne')
    # the 68881: 5 * 5 = 25
    chk()
    p.moveq(5, 0)
    p.raw(0xF200, 0x4000)                   # fmove.l d0,fp0
    p.raw(0xF200, 0x0023)                   # fmul.x fp0,fp0
    p.raw(0xF201, 0x6000)                   # fmove.l fp0,d1
    p.raw(0x0C81)                           # cmpi.l #25,d1
    p.l(25)
    fail_if('ne')
    # the Falcon's video, kept by GEM68: VsetMode(-1) the VGA 16-colour word, mon_type a VGA monitor, VgetSize its bytes
    chk()
    p.move_w_imm_push(0xFFFF)
    p.move_w_imm_push(0x58)
    p.trap(14)
    p.addq_l_sp(4)
    p.cmp_l_imm_d0(0x1A)
    fail_if('ne')
    chk()
    p.move_w_imm_push(0x59)
    p.trap(14)
    p.addq_l_sp(2)
    p.cmp_l_imm_d0(2)
    fail_if('ne')
    chk()
    p.move_w_imm_push(0x1A)
    p.move_w_imm_push(0x5B)
    p.trap(14)
    p.addq_l_sp(4)
    p.cmp_l_imm_d0(153600)
    fail_if('ne')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('bad')
    p.raw(0x0607, ord('0'))
    p.raw(0x13C7)
    p.abs32('digit')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.label('ok')
    p.asciz('FALCON ok\r\n')
    p.label('badmsg')
    p.dc_b(b'FALCON bad ')
    p.label('digit')
    p.asciz(b'?\r\n')
    p.even()
    return p.tos()


def dir_tos():
    """DIR.TOS (GemX X12): Fsfirst/Fsnext over C:'s root, each name the DTA gives on a line -- C:'s old view,
    upper case 8.3"""
    p = Program()
    p.move_w_imm_push(0x2F)                 # Fgetdta -> a3
    p.trap(1)
    p.addq_l_sp(2)
    p.raw(0x2640)                           # movea.l d0,a3
    p.move_w_imm_push(0x10)                 # Fsfirst("C:\*.*", folders too)
    p.pea_pc('pattern')
    p.move_w_imm_push(0x4E)
    p.trap(1)
    p.addq_l_sp(8)
    p.label('next')
    p.tst_l_d0()
    p.b('ne', 'end')
    p.raw(0x486B, 30)                       # pea 30(a3): the name
    p.move_w_imm_push(9)
    p.trap(1)
    p.addq_l_sp(6)
    gemdos_print(p, 'crlf')
    p.move_w_imm_push(0x4F)                 # Fsnext
    p.trap(1)
    p.addq_l_sp(2)
    p.b('ra', 'next')
    p.label('end')
    pterm(p, 0)
    p.label('pattern')
    p.asciz('C:\\*.*')
    p.label('crlf')
    p.asciz(b'\r\n')
    return p.tos()


def speed():
    p = Program()
    p.move_l_abs_d0(0x4BA)                  # the 200 Hz counter
    p.move_l_d0_dn(5)
    p.move_l_imm_dn(3000000, 0)
    p.label('loop')
    p.raw(0x5281)                           # addq.l #1,d1
    p.raw(0x5380)                           # subq.l #1,d0
    p.b('ne', 'loop')                       # 3 instructions an iteration
    p.move_l_abs_d0(0x4BA)
    p.raw(0x9085)                           # sub.l d5,d0
    p.cmp_l_imm_d0(255)
    p.b('ls', 'code')                       # at most 255: the exit code is a byte
    p.move_l_imm_dn(255, 0)
    p.label('code')
    p.move_w_dn_push(0)                     # Pterm(ticks)
    p.move_w_imm_push(0x4C)
    p.trap(1)
    return p.tos()


def gemwin():
    p = Program()

    def aes(op, nin, nout, nai):
        for k, v in enumerate((op, nin, nout, nai, 0)):
            p.move_w_imm_abs(v, f'control+{2 * k}')
        p.move_l_imm_dn('aespb', 1)
        p.move_w_imm_dn(200, 0)
        p.trap(2)

    def vdi(op, npts, nint, sub=0):
        for k, v in ((0, op), (1, npts), (3, nint), (5, sub)):
            p.move_w_imm_abs(v, f'contrl+{2 * k}')
        p.move_l_imm_dn('vdipb', 1)
        p.move_w_imm_dn(0x73, 0)
        p.trap(2)

    aes(10, 0, 1, 0)                        # appl_init
    p.move_w_imm_abs(1, 'intin')            # form_alert(1, alert)
    p.move_l_imm_abs('alert', 'addrin')
    aes(52, 1, 1, 1)
    aes(77, 0, 5, 0)                        # graf_handle -> the VDI's handle
    p.move_w_abs_abs('intout', 'contrl+12')
    for k in range(10):                     # v_opnvwk(1 ... 1, 2)
        p.move_w_imm_abs(1, f'vintin+{2 * k}')
    p.move_w_imm_abs(2, 'vintin+20')
    vdi(100, 0, 11)
    for k, v in enumerate((0x0B, 120, 120, 340, 160)):     # wind_create(NAME|CLOSER|MOVER, ...)
        p.move_w_imm_abs(v, f'intin+{2 * k}')
    aes(100, 5, 1, 0)
    p.move_w_abs_abs('intout', 'whandle')
    p.move_w_abs_abs('whandle', 'intin')    # wind_set(h, WF_NAME, the title's address)
    p.move_w_imm_abs(2, 'intin+2')
    p.move_l_abs_abs('titleptr', 'intin+4')
    aes(105, 6, 1, 0)
    p.move_w_abs_abs('whandle', 'intin')    # wind_open(h, 120, 120, 340, 160)
    for k, v in enumerate((120, 120, 340, 160)):
        p.move_w_imm_abs(v, f'intin+{2 * (k + 1)}')
    aes(101, 5, 1, 0)
    p.move_w_abs_abs('whandle', 'intin')    # wind_get(h, WF_WORKXYWH)
    p.move_w_imm_abs(4, 'intin+2')
    aes(104, 2, 5, 0)
    p.move_w_imm_abs(1, 'vintin')           # vsf_interior(1), vsf_color(0): white
    vdi(23, 0, 1)
    p.move_w_imm_abs(0, 'vintin')
    vdi(25, 0, 1)
    p.move_w_abs_abs('intout+2', 'ptsin')   # vr_recfl(x, y, x + 200, y + 60)
    p.move_w_abs_abs('intout+4', 'ptsin+2')
    p.move_w_abs_d0('intout+2')
    p.addi_w_d0(200)
    p.move_w_d0_abs('ptsin+4')
    p.move_w_abs_d0('intout+4')
    p.addi_w_d0(60)
    p.move_w_d0_abs('ptsin+6')
    vdi(114, 2, 0)
    p.move_w_abs_d0('intout+2')             # v_gtext(x + 8, y + 24, "Atari on GemX")
    p.addi_w_d0(8)
    p.move_w_d0_abs('ptsin')
    p.move_w_abs_d0('intout+4')
    p.addi_w_d0(24)
    p.move_w_d0_abs('ptsin+2')
    text = 'Atari on GemX'
    for k, ch in enumerate(text):
        p.move_w_imm_abs(ord(ch), f'vintin+{2 * k}')
    vdi(8, 1, len(text))
    aes(20, 0, 1, 0)                        # evnt_keybd
    p.move_w_abs_abs('whandle', 'intin')
    aes(102, 1, 1, 0)                       # wind_close
    p.move_w_abs_abs('whandle', 'intin')
    aes(103, 1, 1, 0)                       # wind_delete
    vdi(101, 0, 0)                          # v_clsvwk
    aes(19, 0, 1, 0)                        # appl_exit
    pterm(p, 0)
    p.even()
    p.label('aespb')
    p.dc_l('control', 'global', 'intin', 'intout', 'addrin', 'addrout')
    p.label('vdipb')
    p.dc_l('contrl', 'vintin', 'ptsin', 'vintout', 'ptsout')
    p.label('titleptr')
    p.dc_l('title')
    p.label('control')
    p.ds_b(10)
    p.label('global')
    p.ds_b(32)
    p.label('intin')
    p.ds_b(32)
    p.label('intout')
    p.ds_b(32)
    p.label('addrin')
    p.ds_b(16)
    p.label('addrout')
    p.ds_b(16)
    p.label('contrl')
    p.ds_b(32)
    p.label('vintin')
    p.ds_b(256)
    p.label('ptsin')
    p.ds_b(64)
    p.label('vintout')
    p.ds_b(256)
    p.label('ptsout')
    p.ds_b(64)
    p.label('whandle')
    p.dc_w(0)
    p.label('alert')
    p.asciz('[1][An Atari ST program|on GemX][ OK ]')
    p.label('title')
    p.asciz(' GEMWIN ')
    p.even()
    return p.tos()


def tone68():
    """TONE68.TOS (C9f1): the Falcon's DMA sound, then the YM2149 -- a second of a 1001 Hz square wave,
    16-bit stereo at 50066 Hz (Setmode, Soundcmd's prescale, Setbuffer, Buffoper repeating), then a
    second of 440 Hz on the YM's channel A by a Dosound list; tests/sdk/snd68.c listens"""
    p = Program()

    def xbios(fn, *args):                   # args: ('w', v) or ('pc', label), pushed last first
        for kind, v in reversed(args):
            if kind == 'w':
                p.move_w_imm_push(v)
            else:
                p.pea_pc(v)
        p.move_w_imm_push(fn)
        p.trap(14)
        p.addq_l_sp(2 + sum(2 if k == 'w' else 4 for k, _ in args))

    def wait(n, lab):                       # n Vsyncs, a fiftieth of a second each
        p.move_w_imm_dn(n - 1, 3)
        p.label(lab)
        xbios(37)
        p.dbra(3, lab)

    xbios(0x80)                             # Locksnd
    xbios(0x84, ('w', 1))                   # Setmode(1): stereo, 16 bits
    xbios(0x82, ('w', 6), ('w', 3))         # Soundcmd(SETPRESCALE, 3): 50066 Hz
    xbios(0x83, ('w', 0), ('pc', 'buf'), ('pc', 'bufend'))     # Setbuffer(play, buf, bufend)
    xbios(0x88, ('w', 3))                   # Buffoper(play | repeat)
    wait(50, 'w1')
    xbios(0x88, ('w', 0))                   # Buffoper(0): stopped
    xbios(0x81)                             # Unlocksnd
    xbios(32, ('pc', 'ym'))                 # Dosound(ym)
    wait(65, 'w2')
    gemdos_print(p, 'msg')
    pterm(p, 0)
    p.label('msg')
    p.asciz(b'TONE68 done\r\n')
    # the YM: channel A's period 284 (2 MHz / 16 / 284 = 440 Hz), only its tone on, loudest; a second; off
    p.label('ym')
    p.dc_b(bytes((0, 0x1C, 1, 0x01, 7, 0xFE, 8, 0x0F, 0x82, 50, 8, 0x00, 0xFF, 0x00)))
    p.even()
    # 0.1 s of the square wave: 100 periods of 50 frames, 25 high and 25 low, left and right alike
    p.label('buf')
    hi, lo = 8000, (-8000) & 0xFFFF
    p.dc_w(*([hi, hi] * 25 + [lo, lo] * 25) * 100)
    p.label('bufend')
    return p.tos()


def mint68():
    p = Program()
    # 1: Pgetpid > 0, kept in d6
    p.move_w_imm_push(0x10B)
    p.trap(1)
    p.addq_l_sp(2)
    p.moveq(1, 7)
    p.tst_l_d0()
    p.b('le', 'bad')
    p.move_l_d0_dn(6)
    # 2: Fpipe(fds); Fwrite(fds[1], 4, wbuf); Fread(fds[0], 4, rbuf); the same four bytes
    p.move_l_imm_push('fds')
    p.move_w_imm_push(0x100)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(2, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    p.move_l_imm_push('wbuf')
    p.move_l_imm_push(4)
    p.raw(0x3F39)                           # move.w fds+2,-(sp)
    p.abs32('fds+2')
    p.move_w_imm_push(0x40)
    p.trap(1)
    p.lea_sp(12)
    p.cmp_l_imm_d0(4)
    p.b('ne', 'bad')
    p.move_l_imm_push('rbuf')
    p.move_l_imm_push(4)
    p.raw(0x3F39)                           # move.w fds,-(sp)
    p.abs32('fds')
    p.move_w_imm_push(0x3F)
    p.trap(1)
    p.lea_sp(12)
    p.moveq(3, 7)
    p.raw(0x2039)                           # move.l rbuf,d0
    p.abs32('rbuf')
    p.cmp_l_imm_d0(0x47454D58)              # 'GEMX'
    p.b('ne', 'bad')
    # 4: Tgettimeofday(tv, 0): after 2023
    p.move_l_imm_push(0)
    p.move_l_imm_push('tv')
    p.move_w_imm_push(0x155)
    p.trap(1)
    p.lea_sp(10)
    p.moveq(4, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    p.raw(0x2039)                           # move.l tv,d0
    p.abs32('tv')
    p.cmp_l_imm_d0(1700000000)
    p.b('ls', 'bad')
    # 5: Psignal(29, handler); Pkill(self, 29); the handler sets flag
    p.move_l_imm_push('handler')
    p.move_w_imm_push(29)
    p.move_w_imm_push(0x112)
    p.trap(1)
    p.addq_l_sp(8)
    p.move_w_imm_push(29)
    p.move_w_dn_push(6)
    p.move_w_imm_push(0x111)
    p.trap(1)
    p.addq_l_sp(6)
    p.move_l_imm_dn(2000000, 1)
    p.label('wait')
    p.raw(0x4A79)                           # tst.w flag
    p.abs32('flag')
    p.b('ne', 'caught')
    p.raw(0x5381)                           # subq.l #1,d1
    p.b('ne', 'wait')
    p.moveq(5, 7)
    p.b('ra', 'bad')
    p.label('caught')
    # 6: Dsp_ExecProg(dspbin, 13, 1); Dsp_DoBlock(dspin, 1, 0, 0); Dsp_DoBlock(0, 0, dspout, 1): $123457
    p.move_w_imm_push(1)
    p.move_l_imm_push(13)
    p.move_l_imm_push('dspbin')
    p.move_w_imm_push(109)
    p.trap(14)
    p.lea_sp(12)
    p.moveq(6, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    for args in ((0, 0, 1, 'dspin'), (1, 'dspout', 0, 0)):
        for a in args:
            p.move_l_imm_push(a)
        p.move_w_imm_push(96)
        p.trap(14)
        p.lea_sp(18)
    p.moveq(7, 7)
    p.raw(0x1039)                           # move.b dspout+2,d0
    p.abs32('dspout+2')
    p.raw(0x0C00, 0x0057)                   # cmp.b #$57,d0
    p.b('ne', 'bad')
    # 8: Line-A: $A000; INTIN[0] 1, PTSIN 100, 100; $A001; $A002 reads colour 1
    p.raw(0xA000)
    p.raw(0x2448)                           # movea.l a0,a2
    p.raw(0x226A, 0x0008)                   # movea.l 8(a2),a1: INTIN
    p.raw(0x32BC, 0x0001)                   # move.w #1,(a1)
    p.raw(0x226A, 0x000C)                   # movea.l 12(a2),a1: PTSIN
    p.raw(0x32FC, 0x0064)                   # move.w #100,(a1)+
    p.raw(0x32BC, 0x0064)                   # move.w #100,(a1)
    p.raw(0xA001)
    p.raw(0xA002)
    p.moveq(8, 7)
    p.cmp_w_imm_d0(1)
    p.b('ne', 'bad')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('handler')                      # the signal's handler: flag set
    p.move_w_imm_abs(1, 'flag')
    p.rts()
    p.label('bad')
    p.raw(0x0607, ord('0'))
    p.raw(0x13C7)
    p.abs32('digit')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.label('ok')
    p.asciz('MINT68 ok\r\n')
    p.label('badmsg')
    p.dc_b(b'MINT68 bad ')
    p.label('digit')
    p.asciz(b'?\r\n')
    p.even()
    p.label('fds')
    p.dc_w(0, 0)
    p.label('wbuf')
    p.dc_b(b'GEMX')
    p.label('rbuf')
    p.dc_l(0)
    p.label('tv')
    p.dc_l(0, 0)
    p.label('flag')
    p.dc_w(0)
    # the DSP's echo program, Dsp_LodToBinary's form: P:, $40, ten words, then its words, three bytes each
    words = (0, 0x40, 10, 0x44F400, 0x000001, 0x0AA980, 0x000042, 0x084E2B, 0x200040, 0x0AA981, 0x000046,
             0x08CE2B, 0x0C0042)
    p.label('dspbin')
    p.dc_b(b''.join(w.to_bytes(3, 'big') for w in words))
    p.label('dspin')
    p.dc_b(bytes((0x12, 0x34, 0x56)))
    p.label('dspout')
    p.dc_b(bytes(3))
    p.even()
    return p.tos()


def escape():
    r"""ESCAPE.TOS: C: is a drive and nothing more -- through C:\OUTSIDE (a link the gate makes to ~/Documents) a
    file is neither read (1) nor made (2), nor a program run (5: not HELLO's 3); "..\..\" stays on C: (3); C:\TEMP is
    written and its file deleted (4)"""
    p = Program()

    def fopen(label, mode):
        p.move_w_imm_push(mode)
        p.pea_pc(label)
        p.move_w_imm_push(0x3D)
        p.trap(1)
        p.addq_l_sp(8)

    def fcreate(label):
        p.move_w_imm_push(0)
        p.pea_pc(label)
        p.move_w_imm_push(0x3C)
        p.trap(1)
        p.addq_l_sp(8)

    def fclose_d0():
        p.move_w_d0_dn(3)
        p.move_w_dn_push(3)
        p.move_w_imm_push(0x3E)
        p.trap(1)
        p.addq_l_sp(4)

    fopen('secret', 0)                      # 1: read through the link: refused
    p.moveq(1, 7)
    p.tst_l_d0()
    p.b('pl', 'bad')
    fcreate('made')                         # 2: made through the link: refused
    p.moveq(2, 7)
    p.tst_l_d0()
    p.b('pl', 'bad')
    fopen('climb', 0)                       # 3: ..\..\SECRET.TXT is C:\SECRET.TXT, not there
    p.moveq(3, 7)
    p.tst_l_d0()
    p.b('pl', 'bad')
    fcreate('inside')                       # 4: C:\TEMP: written, deleted
    p.moveq(4, 7)
    p.tst_l_d0()
    p.b('mi', 'bad')
    fclose_d0()
    p.pea_pc('inside')
    p.move_w_imm_push(0x41)
    p.trap(1)
    p.addq_l_sp(6)
    p.moveq(4, 7)
    p.tst_l_d0()
    p.b('ne', 'bad')
    p.move_l_imm_push(0)                    # 5: Pexec(0, C:\OUTSIDE\HELLO.TOS): not run (HELLO's 3 not its answer)
    p.pea_pc('tail')
    p.pea_pc('prog')
    p.move_w_imm_push(0)
    p.move_w_imm_push(0x4B)
    p.trap(1)
    p.lea_sp(16)
    p.moveq(5, 7)
    p.cmp_l_imm_d0(3)
    p.b('eq', 'bad')
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('bad')                          # d7 the step that failed
    p.raw(0x0607, ord('0'))                 # addi.b #'0',d7
    p.raw(0x13C7)                           # move.b d7,digit
    p.abs32('digit')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.label('secret')
    p.asciz('C:\\OUTSIDE\\SECRET.TXT')
    p.label('made')
    p.asciz('C:\\OUTSIDE\\MADE.TXT')
    p.label('climb')
    p.asciz('..\\..\\..\\SECRET.TXT')
    p.label('inside')
    p.asciz('C:\\TEMP\\INSIDE.TXT')
    p.label('prog')
    p.asciz('C:\\OUTSIDE\\HELLO.TOS')
    p.label('tail')
    p.dc_b(bytes(2))
    p.label('ok')
    p.asciz('ESCAPE ok\r\n')
    p.label('badmsg')
    p.asciz(b'ESCAPE bad ')
    p.code[-1:] = b''                       # the digit goes where the NUL was
    p.label('digit')
    p.asciz(b'?\r\n')
    p.even()
    return p.tos()


def gdos():
    r"""GDOS.PRG: under C:\ASSIGN.SYS (the gate's: PATH C:\GDOS\, GATE.FNT, a font of id 77) vst_load_fonts gives
    its one font, vqt_name(2) is it (77), vqt_fontinfo's last character 255 at most; v_opnwk(21), the printer, opens
    -- the PDF file's when none is set up -- its pixel its own (not the screen's 372 um, which a program reckons its
    dots per inch from); says "GDOS ok" or "GDOS bad <step's letter>"
    """
    p = Program()
    step = [0]

    def chk():
        step[0] += 1
        p.moveq(step[0], 7)

    def aes(op, nin, nout, nai):
        for k, v in enumerate((op, nin, nout, nai, 0)):
            p.move_w_imm_abs(v, f'control+{2 * k}')
        p.move_l_imm_dn('aespb', 1)
        p.move_w_imm_dn(200, 0)
        p.trap(2)

    def vdi(op, npts, nint, sub=0):
        for k, v in ((0, op), (1, npts), (3, nint), (5, sub)):
            p.move_w_imm_abs(v, f'contrl+{2 * k}')
        p.move_l_imm_dn('vdipb', 1)
        p.move_w_imm_dn(0x73, 0)
        p.trap(2)

    aes(10, 0, 1, 0)                        # appl_init
    aes(77, 0, 5, 0)                        # graf_handle -> the VDI's handle
    p.move_w_abs_abs('intout', 'contrl+12')
    for k in range(10):                     # v_opnvwk(1 ... 1, 2)
        p.move_w_imm_abs(1, f'vintin+{2 * k}')
    p.move_w_imm_abs(2, 'vintin+20')
    vdi(100, 0, 11)
    p.move_w_abs_abs('contrl+12', 'screen')
    chk()                                   # vst_load_fonts(0): ASSIGN.SYS's one font
    p.move_w_imm_abs(0, 'vintin')
    vdi(119, 0, 1)
    p.move_w_abs_d0('vintout')
    p.cmp_w_imm_d0(1)
    p.b('ne', 'bad')
    chk()                                   # vqt_name(2): its id, 77
    p.move_w_imm_abs(2, 'vintin')
    vdi(130, 0, 1)
    p.move_w_abs_d0('vintout')
    p.cmp_w_imm_d0(77)
    p.b('ne', 'bad')
    chk()                                   # vst_font(77), vqt_fontinfo: its own last character, 255 at most
    p.move_w_imm_abs(77, 'vintin')
    vdi(21, 0, 1)
    vdi(131, 0, 0)
    p.move_w_abs_d0('vintout+2')
    p.cmp_w_imm_d0(255)
    p.b('hi', 'bad')
    chk()                                   # v_opnwk(21): the printer's workstation
    p.move_w_imm_abs(21, 'vintin')
    vdi(1, 0, 11)
    p.move_w_abs_d0('contrl+12')
    p.tst_w_d0()
    p.b('le', 'bad')
    chk()                                   # its pixel's micrometres its own: not 372
    p.move_w_abs_d0('vintout+6')
    p.cmp_w_imm_d0(372)
    p.b('eq', 'bad')
    chk()
    p.tst_w_d0()
    p.b('le', 'bad')
    vdi(2, 0, 0)                            # v_clswk: nothing printed, nothing made
    p.move_w_abs_abs('screen', 'contrl+12')
    vdi(101, 0, 0)                          # v_clsvwk
    aes(19, 0, 1, 0)                        # appl_exit
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('bad')
    p.raw(0x0607, ord('@'))                 # addi.b #'@',d7: step 1 A, 2 B ...
    p.raw(0x13C7)                           # move.b d7,letter
    p.abs32('letter')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.even()
    p.label('aespb')
    p.dc_l('control', 'global', 'intin', 'intout', 'addrin', 'addrout')
    p.label('vdipb')
    p.dc_l('contrl', 'vintin', 'ptsin', 'vintout', 'ptsout')
    for name, size in (('control', 10), ('global', 32), ('intin', 32), ('intout', 32), ('addrin', 16),
                       ('addrout', 16), ('contrl', 32), ('vintin', 256), ('ptsin', 64), ('vintout', 256),
                       ('ptsout', 64), ('screen', 2)):
        p.label(name)
        p.ds_b(size)
    p.label('ok')
    p.asciz('GDOS ok\r\n')
    p.label('badmsg')
    p.asciz(b'GDOS bad ')
    p.code[-1:] = b''                       # the letter goes where the NUL was
    p.label('letter')
    p.asciz(b'?\r\n')
    p.even()
    return p.tos()


def gate_fnt():
    """GATE.FNT: a GDOS bitmap font, a PC's (Intel words) -- id 77, 10 points, "GateFont", characters 32-90, each a
    box 8 pixels wide in a form 10 rows high (the gem68 gate's C:\\GDOS\\, for GDOS.PRG)"""
    import struct
    first, last, h = 32, 90, 10
    n = last - first + 1
    form_w = (n + 1) // 2 * 2               # bytes a row: 8 pixels a character, even
    off_at = 88
    dat_at = off_at + 2 * (n + 1)
    hdr = struct.pack('<HH32sHHHHHHHHHHHHHHHH', 77, 10, b'GateFont'.ljust(32, b'\0'), first, last, 8, 7, 4, 2, 2,
                      8, 8, 0, 0, 1, 1, 0x5555, 0x5555, 0)
    hdr += struct.pack('<IIIHHI', 0, off_at, dat_at, form_w, h, 0)
    assert len(hdr) == 88, len(hdr)
    offs = struct.pack('<%dH' % (n + 1), *[8 * i for i in range(n + 1)])
    form = bytes([0xFF if r in (0, h - 1) else 0x81 for r in range(h) for _ in range(form_w)])
    return hdr + offs + form


def nvdi():
    r"""NVDI.PRG: NVDI 5's font calls as Atari's binding reads them (gemlib's n_*.c), what Papyrus lays its text out
    with: the NVDI cookie (5.00 or later); vst_name "Arial" a font of its own (Liberation Sans by the alias);
    vst_arbpt32's size a fix31 in intout[0..1]; vqt_advance32's advance a fix31 in ptsout[4..5], its whole pixels
    vqt_advance's ptsout[0]; v_getbitmap_info's width and height in intout[0..1], the y offset (up) in intout[8..9],
    the bitmap (H's top row set) in the 68000's memory at intout[10..11]; says "NVDI ok" or "NVDI bad <step's letter>"
    """
    p = Program()
    step = [0]

    def chk():                              # the next step, d7 for 'bad'
        step[0] += 1
        p.moveq(step[0], 7)

    def aes(op, nin, nout, nai):
        for k, v in enumerate((op, nin, nout, nai, 0)):
            p.move_w_imm_abs(v, f'control+{2 * k}')
        p.move_l_imm_dn('aespb', 1)
        p.move_w_imm_dn(200, 0)
        p.trap(2)

    def vdi(op, npts, nint, sub=0):
        for k, v in ((0, op), (1, npts), (3, nint), (5, sub)):
            p.move_w_imm_abs(v, f'contrl+{2 * k}')
        p.move_l_imm_dn('vdipb', 1)
        p.move_w_imm_dn(0x73, 0)
        p.trap(2)

    def positive(name):                     # the word at name above 0, else bad
        p.move_w_abs_d0(name)
        p.tst_w_d0()
        p.b('le', 'bad')

    chk()                                   # the cookie jar: NVDI
    p.raw(0x2078, 0x05A0)                   # movea.l $5a0.w,a0
    p.label('jar')
    p.raw(0x0C90)                           # cmpi.l #'NVDI',(a0)
    p.l(0x4E564449)
    p.b('eq', 'found')
    p.raw(0x4A90)                           # tst.l (a0): the jar's end
    p.b('eq', 'bad')
    p.raw(0x5088)                           # addq.l #8,a0
    p.b('ra', 'jar')
    p.label('found')
    chk()
    p.raw(0x2068, 4)                        # movea.l 4(a0),a0: NVDI_STRUC
    p.raw(0x0C50, 0x0500)                   # cmpi.w #$500,(a0): its version
    p.b('lt', 'bad')
    aes(10, 0, 1, 0)                        # appl_init
    aes(77, 0, 5, 0)                        # graf_handle -> the VDI's handle
    p.move_w_abs_abs('intout', 'contrl+12')
    for k in range(10):                     # v_opnvwk(1 ... 1, 2)
        p.move_w_imm_abs(1, f'vintin+{2 * k}')
    p.move_w_imm_abs(2, 'vintin+20')
    vdi(100, 0, 11)
    p.move_w_imm_abs(0, 'vintin')           # vst_load_fonts(0)
    vdi(119, 0, 1)
    chk()                                   # vst_name(0, "Arial") -> a font's id, not the system font's (1)
    p.move_w_imm_abs(0, 'vintin')
    for k, ch in enumerate('Arial'):
        p.move_w_imm_abs(ord(ch), f'vintin+{2 * (k + 1)}')
    vdi(230, 0, 6)
    p.move_w_abs_d0('vintout')
    p.cmp_w_imm_d0(1)
    p.b('le', 'bad')
    p.move_w_abs_abs('vintout', 'vintin')   # vst_font(it)
    vdi(21, 0, 1)
    chk()                                   # vst_arbpt32(12.0): two words back, 12 the whole points
    p.move_l_imm_abs(0x000C0000, 'vintin')
    vdi(246, 0, 2)
    p.move_w_abs_d0('contrl+8')
    p.cmp_w_imm_d0(2)
    p.b('lt', 'bad')
    chk()
    p.move_w_abs_d0('vintout')
    p.cmp_w_imm_d0(12)
    p.b('ne', 'bad')
    chk()                                   # vqt_advance32('H'): ptsout[4..5], its whole pixels ptsout[0]
    p.move_w_imm_abs(ord('H'), 'vintin')
    vdi(247, 0, 1)
    positive('ptsout+8')
    chk()
    p.move_w_abs_d0('ptsout')
    p.raw(0xB079)                           # cmp.w ptsout+8,d0
    p.abs32('ptsout+8')
    p.b('ne', 'bad')
    chk()                                   # v_getbitmap_info('H'): width, height, y offset up, the bitmap
    p.move_w_imm_abs(ord('H'), 'vintin')
    vdi(239, 0, 1)
    positive('vintout')
    chk()
    positive('vintout+2')
    chk()
    positive('vintout+16')
    chk()
    p.raw(0x2039)                           # move.l vintout+20,d0
    p.abs32('vintout+20')
    p.b('eq', 'bad')
    chk()
    p.raw(0x2040)                           # movea.l d0,a0
    p.raw(0x4A50)                           # tst.w (a0): H's top row, its two stems
    p.b('eq', 'bad')
    chk()                                   # vqt_fontinfo: its last character the Atari's 255 at most, not -1
    vdi(131, 0, 0)
    p.move_w_abs_d0('vintout+2')
    p.cmp_w_imm_d0(255)
    p.b('hi', 'bad')
    vdi(101, 0, 0)                          # v_clsvwk
    aes(19, 0, 1, 0)                        # appl_exit
    gemdos_print(p, 'ok')
    pterm(p, 0)
    p.label('bad')
    p.raw(0x0607, ord('@'))                 # addi.b #'@',d7: step 1 A, 2 B ...
    p.raw(0x13C7)                           # move.b d7,letter
    p.abs32('letter')
    gemdos_print(p, 'badmsg')
    pterm(p, 1)
    p.even()
    p.label('aespb')
    p.dc_l('control', 'global', 'intin', 'intout', 'addrin', 'addrout')
    p.label('vdipb')
    p.dc_l('contrl', 'vintin', 'ptsin', 'vintout', 'ptsout')
    for name, size in (('control', 10), ('global', 32), ('intin', 32), ('intout', 32), ('addrin', 16),
                       ('addrout', 16), ('contrl', 32), ('vintin', 256), ('ptsin', 64), ('vintout', 256),
                       ('ptsout', 64)):
        p.label(name)
        p.ds_b(size)
    p.label('ok')
    p.asciz('NVDI ok\r\n')
    p.label('badmsg')
    p.asciz(b'NVDI bad ')
    p.code[-1:] = b''                       # the letter goes where the NUL was
    p.label('letter')
    p.asciz(b'?\r\n')
    p.even()
    return p.tos()


if __name__ == '__main__':
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    progs = (('HELLO.TOS', hello), ('FILES.TOS', files), ('SYS.TOS', sys_tos), ('FALCON.TOS', falcon),
             ('SPEED.TOS', speed), ('GEMWIN.PRG', gemwin), ('TONE68.TOS', tone68), ('DIR.TOS', dir_tos),
             ('MINT68.TOS', mint68), ('ESCAPE.TOS', escape), ('NVDI.PRG', nvdi), ('GDOS.PRG', gdos))
    for name, make in progs:
        (out / name).write_bytes(make())
    print(f'mkprogs: {len(progs)} programs in {out}')
