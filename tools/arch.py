# arch.py - the target architecture every build tool works for (X13a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GEMX_ARCH in the environment chooses it: x86_64 (the default, the PC), aarch64 (QEMU's virt
# machine, then the Raspberry Pi 4) or arm (X18: the Raspberry Pi 1 B+, 2, 3 A+ and 3 B+, QEMU's raspi
# machines and virt).  The PC keeps the folders it always had (D:\claudelocal\gemx\obj,
# out); another architecture builds into obj-ARCH and out-ARCH beside them, so both can exist at once.
# The sysroot was always per architecture (sysroot\ARCH).  The host's tools (host\) are shared.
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
}

ARCH = os.environ.get('GEMX_ARCH', 'x86_64')
if ARCH not in _A:
    raise SystemExit('arch: GEMX_ARCH=%s: x86_64, aarch64 or arm' % ARCH)
A = _A[ARCH]
KARCH = A['karch']                          # the kernel's ARCH=
TRIPLE = A.get('triple', ARCH + '-linux-musl')                      # clang's --target
TRIPLE_FULL = TRIPLE.replace('-linux-', '-unknown-linux-', 1)      # the normalized one (compiler-rt's folder, clang's .cfg)
# GNU's name for configure's --host: old config.sub scripts know no armv6kz (X18: libxo's)
GNU_TRIPLE = 'arm-linux-musleabihf' if ARCH == 'arm' else TRIPLE
LOADER = 'ld-musl-%s.so.1' % A.get('musl', ARCH)                    # /System/lib's (D26)
SUFFIX = '' if ARCH == 'x86_64' else '-' + ARCH
OBJ = os.path.join(GEMX, 'obj' + SUFFIX)
OUT = os.path.join(GEMX, 'out' + SUFFIX)
SYSROOT = os.path.join(GEMX, 'sysroot', ARCH)
# -fstack-clash-protection where clang has it: not on 32-bit ARM (there the guard page and the canaries,
# plan section 9; X18)
STACK_CLASH = '' if ARCH == 'arm' else '-fstack-clash-protection'
# the machine's kernel fragment (x86_64: the PC's one kernel, arm64: every arm64 machine's, D8; arm: the Pi 1 to 3
# and QEMU's raspi and virt)
MACHINE = {'x86_64': 'pc', 'aarch64': 'arm64', 'arm': 'rpi'}[ARCH]
