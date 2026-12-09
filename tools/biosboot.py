# biosboot.py - GemX's BIOS boot code (X24e): boot/biosmbr.S and boot/gemxbios.S, built and filled in
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\biosboot.py          (prints the two programs' paths)
#
# llvm-mingw's clang for i386 ELF (.code16, the integrated assembler), lld's ELF linker to a flat binary: the MBR
# linked at 0x0600 (it moves itself there), the loader at 0x7C00.  mbr() and loader() give their bytes with their
# tables written: where the loader is (the MBR's DAP), where each kernel is (the loader's).  Their places in GemX's
# ISO: tools/mkiso.py.
import os, struct, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw  # noqa: E402

OUT = os.path.join(arch.OBJ, 'biosboot')
MBR_CODE = 440                              # the MBR's code: before the disk signature and the partition table
LOADER = 2048                               # one CD sector; four of a disk's
MBR_MARK, LOADER_MARK = b'GXMBR1', b'GXBIOS1\0'


def _build(name, at):
    src = os.path.join(REPO, 'boot', name + '.S')
    obj, out = os.path.join(OUT, name + '.o'), os.path.join(OUT, name + '.bin')
    if os.path.exists(out) and os.path.getmtime(out) >= os.path.getmtime(src):
        return out
    os.makedirs(OUT, exist_ok=True)
    subprocess.run([hostw.CC, '--target=i386-unknown-none-elf', '-c', src, '-o', obj], check=True)
    subprocess.run([os.path.join(hostw.LLVM_MINGW, 'ld.lld.exe'), '-flavor', 'gnu', '-m', 'elf_i386',
                    '--image-base=0', '-Ttext=0x%x' % at, '--oformat', 'binary', '-e', '_start', '-o', out, obj],
                   check=True)
    return out


def build():
    """(biosmbr.bin, gemxbios.bin), rebuilt when their sources are newer; their sizes and entries checked"""
    mbr, ldr = _build('biosmbr', 0x600), _build('gemxbios', 0x7c00)
    m, b = open(mbr, 'rb').read(), open(ldr, 'rb').read()
    if len(m) > MBR_CODE or m.find(MBR_MARK) != 2:
        sys.exit('biosboot: %s: %d bytes (%d at most), its mark at 2' % (mbr, len(m), MBR_CODE))
    if len(b) > LOADER or b[0] != 0xEB or b[3] != 0xEB or b[8:16] != LOADER_MARK:
        sys.exit('biosboot: %s: %d bytes (%d at most), two short jumps, its mark at 8' % (ldr, len(b), LOADER))
    return mbr, ldr


def mbr(loader_sector):
    """the MBR's code (440 bytes) reading the loader from this 512-byte sector"""
    m = bytearray(open(build()[0], 'rb').read().ljust(MBR_CODE, b'\0'))
    struct.pack_into('<HHHHQ', m, 8, 16, LOADER // 512, 0x7c00, 0, loader_sector)
    return bytes(m)


def loader(cd=(0, 0), disk=(0, 0)):
    """the loader (2048 bytes) with each kernel's (byte offset in the medium, size)"""
    b = bytearray(open(build()[1], 'rb').read().ljust(LOADER, b'\0'))
    for at, size in (cd, disk):
        if at + size >= 1 << 32:
            sys.exit('biosboot: a kernel beyond 4 GiB')
    struct.pack_into('<IIII', b, 16, cd[0], cd[1], disk[0], disk[1])
    return bytes(b)


if __name__ == '__main__':
    print('\n'.join(build()))
