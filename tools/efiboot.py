# efiboot.py - boot/gemxboot.c built as GemX's UEFI boot program (GEMXBOOT.EFI) for GEMX_ARCH
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\efiboot.py          (prints the program's path)
#
# llvm-mingw's clang for x86_64/aarch64-unknown-windows (UEFI's PE32+, its calling convention),
# freestanding; lld as the PE linker (ld.lld -flavor link), subsystem efi_application.  Its place on the
# ESP and its kernels' names: tools/mkdisk.py (base0), init/update.c.
import os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import arch, hostw  # noqa: E402

SRC = os.path.join(REPO, 'boot', 'gemxboot.c')
OUT = os.path.join(arch.OBJ, 'efiboot')
TARGET = {'x86_64': 'x86_64-unknown-windows', 'aarch64': 'aarch64-unknown-windows',
          'i386': 'i686-w64-windows-gnu'}[arch.ARCH]      # (IA-32's UEFI: cdecl, PE32; X27e)


def builtins():
    """IA-32: compiler-rt's helpers for the 64-bit divisions (__udivdi3) -- llvm-mingw's own, for i386 Windows"""
    if arch.ARCH != 'i386':
        return []
    import glob
    return ['-safeseh:no'] + glob.glob(os.path.join(os.path.dirname(hostw.LLVM_MINGW), 'lib', 'clang', '*', 'lib', 'windows',
                                  'libclang_rt.builtins-i386.a'))[:1]


def build():
    """GEMXBOOT.EFI for this architecture, rebuilt when its source is newer"""
    os.makedirs(OUT, exist_ok=True)
    obj, efi = os.path.join(OUT, 'gemxboot.o'), os.path.join(OUT, 'GEMXBOOT.EFI')
    if os.path.exists(efi) and os.path.getmtime(efi) >= os.path.getmtime(SRC):
        return efi
    cc = [hostw.CC, '--target=' + TARGET, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', '-ffreestanding',
          '-fshort-wchar', '-fno-stack-protector', '-fno-builtin', '-fno-strict-aliasing', '-c', SRC, '-o', obj]
    if arch.ARCH == 'x86_64':
        cc.insert(3, '-mno-red-zone')
    subprocess.run(cc, check=True)
    subprocess.run([os.path.join(hostw.LLVM_MINGW, 'ld.lld.exe'), '-flavor', 'link', '-subsystem:efi_application',
                    '-entry:efi_main', '-nodefaultlib', '-out:' + efi, obj] + builtins(), check=True)
    return efi


if __name__ == '__main__':
    print(build())
