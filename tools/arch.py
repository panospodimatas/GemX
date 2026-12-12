# arch.py - the target architecture every build tool works for (X13a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GEMX_ARCH in the environment chooses it: x86_64 (the default, the PC), aarch64 (QEMU's virt
# machine, then the Raspberry Pi 4) or arm (X18: the Raspberry Pi 1 B+, 2, 3 A+ and 3 B+, QEMU's raspi
# machines and virt).  The PC keeps the folders it always had (D:\claudelocal\gemx\obj,
# out); another architecture builds into obj-ARCH and out-ARCH beside them, so both can exist at once.
# The sysroot was always per architecture (sysroot\ARCH).  The host's tools (host\) are shared.  X27 (X19): i386,
# the 32-bit PCs -- i686 with SSE2 (D38), QEMU's PC under WHPX.
import os

GEMX = os.path.join('D:\\claudelocal', 'gemx')

_A = {
    'x86_64': dict(karch='x86_64', ksrc='x86', image='arch/x86/boot/bzImage', image_name='bzImage',
                   efi_boot='BOOTX64.EFI', console='ttyS0,115200', cmake='x86_64', meson='x86_64',
                   rust='x86_64-unknown-linux-musl', qemu='qemu-system-x86_64', objtool=True),
    'aarch64': dict(karch='arm64', ksrc='arm64', image='arch/arm64/boot/Image', image_name='Image',
                    efi_boot='BOOTAA64.EFI', console='ttyAMA0,115200', cmake='aarch64', meson='aarch64',
                    rust='aarch64-unknown-linux-musl', qemu='qemu-system-aarch64', objtool=False),
    # X18, the 32-bit Raspberry Pis (D35): one ARMv6 hard-float build (the Pi 1's ARM1176, VFPv2, no NEON)
    # that the Pi 2's and 3's Cortex-A7 and A53 run too; musl calls it armhf
    'arm': dict(karch='arm', ksrc='arm', image='arch/arm/boot/zImage', image_name='zImage',
                efi_boot=None, console='ttyAMA0,115200', cmake='arm', meson='arm',
                rust='arm-unknown-linux-musleabihf', qemu='qemu-system-arm', objtool=False,
                triple='armv6kz-linux-musleabihf', musl='armhf',
                # the boards' device trees (the Pi's firmware loads the one for its board; QEMU's raspi1ap
                # is an A+, its raspi3b a 3 B)
                dtbs=['broadcom/bcm2835-rpi-b-plus.dtb', 'broadcom/bcm2835-rpi-a-plus.dtb',
                      'broadcom/bcm2836-rpi-2-b.dtb', 'broadcom/bcm2837-rpi-2-b.dtb',
                      'broadcom/bcm2837-rpi-3-a-plus.dtb', 'broadcom/bcm2837-rpi-3-b-plus.dtb',
                      'broadcom/bcm2837-rpi-3-b.dtb']),
    # X19 (X27e), the 32-bit PCs (D38): one i686 build with SSE2 for the Pentium 4 and M, the Core Solo and Duo,
    # the Atoms and VIA's C7; the kernel's ARCH=i386 on the PC's own x86 tree; IA-32 UEFI and the BIOS
    'i386': dict(karch='i386', ksrc='x86', image='arch/x86/boot/bzImage', image_name='bzImage',
                 efi_boot='BOOTIA32.EFI', console='ttyS0,115200', cmake='i686', meson='x86',
                 rust='i686-unknown-linux-musl', qemu='qemu-system-x86_64', objtool=False,
                 triple='i686-linux-musl', musl='i386', cpu_flags='-msse2 -mfpmath=sse'),
    # X27h, RISC-V 64 (RVA20's rv64gc): QEMU's virt with edk2's RISC-V UEFI; X27g, RISC-V 32 (rv32gc; the base system
    # and GEM, the user's): QEMU's virt starting the kernel itself (OpenSBI; no UEFI for rv32).  Both built by GemX's
    # own LLVM (D52: tools/hostw.py's LLVM_TARGET)
    'riscv64': dict(karch='riscv', ksrc='riscv', image='arch/riscv/boot/Image', image_name='Image',
                    efi_boot='BOOTRISCV64.EFI', console='ttyS0,115200', cmake='riscv64', meson='riscv64',
                    rust='riscv64gc-unknown-linux-musl', qemu='qemu-system-riscv64', objtool=False),
    'riscv32': dict(karch='riscv', ksrc='riscv', image='arch/riscv/boot/Image', image_name='Image',
                    efi_boot=None, console='ttyS0,115200', cmake='riscv32', meson='riscv32',
                    rust='riscv32gc-unknown-linux-musl', qemu='qemu-system-riscv32', objtool=False,
                    triple='riscv32-linux-musl'),
}

ARCH = os.environ.get('GEMX_ARCH', 'x86_64')
if ARCH not in _A:
    raise SystemExit('arch: GEMX_ARCH=%s: x86_64, aarch64, arm, i386, riscv64 or riscv32' % ARCH)
A = _A[ARCH]
KARCH = A['karch']                          # the kernel's ARCH=
TRIPLE = A.get('triple', ARCH + '-linux-musl')                      # clang's --target
TRIPLE_FULL = TRIPLE.replace('-linux-', '-unknown-linux-', 1)      # the normalized one (compiler-rt's folder, clang's .cfg)
# GNU's name for configure's --host: old config.sub scripts know no armv6kz (X18: libxo's)
GNU_TRIPLE = 'arm-linux-musleabihf' if ARCH == 'arm' else TRIPLE
LOADER = 'ld-musl-%s.so.1' % A.get('musl', ARCH)                    # /System/lib's (D26)
WIDE = ARCH in ('x86_64', 'aarch64', 'riscv64')       # (a 64-bit machine: ELF64, the NIST curves' 128-bit arithmetic)
PC = ARCH in ('x86_64', 'i386')             # (a PC: the BIOS's loader, a Mac's boot picker icon, X27e)
CPU_FLAGS = A.get('cpu_flags', '')          # (every target compile's: i386's SSE2, D38)
SUFFIX = '' if ARCH == 'x86_64' else '-' + ARCH
OBJ = os.path.join(GEMX, 'obj' + SUFFIX)
OUT = os.path.join(GEMX, 'out' + SUFFIX)
SYSROOT = os.path.join(GEMX, 'sysroot', ARCH)
# -fstack-clash-protection where clang has it: not on 32-bit ARM (there the guard page and the canaries,
# plan section 9; X18)
STACK_CLASH = '' if ARCH == 'arm' else '-fstack-clash-protection'
# the machine's kernel fragment (x86_64: the PC's one kernel, arm64: every arm64 machine's, D8; arm: the Pi 1 to 3
# and QEMU's raspi and virt)
MACHINE = {'x86_64': 'pc', 'aarch64': 'arm64', 'arm': 'rpi', 'i386': 'pc32', 'riscv64': 'rv64', 'riscv32': 'rv32'}[ARCH]
