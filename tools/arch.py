# arch.py - the target architecture every build tool works for (X13a)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# GEMX_ARCH in the environment chooses it: x86_64 (the default, the PC) or aarch64 (QEMU's virt
# machine, then the Raspberry Pi 4).  The PC keeps the folders it always had (D:\claudelocal\gemx\obj,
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
}

ARCH = os.environ.get('GEMX_ARCH', 'x86_64')
if ARCH not in _A:
    raise SystemExit('arch: GEMX_ARCH=%s: x86_64 or aarch64' % ARCH)
A = _A[ARCH]
KARCH = A['karch']                          # the kernel's ARCH=
TRIPLE = ARCH + '-linux-musl'               # clang's --target
TRIPLE_FULL = ARCH + '-unknown-linux-musl'  # the normalized one (compiler-rt's folder, clang's .cfg)
LOADER = 'ld-musl-%s.so.1' % ARCH           # /System/lib's (D26)
SUFFIX = '' if ARCH == 'x86_64' else '-' + ARCH
OBJ = os.path.join(GEMX, 'obj' + SUFFIX)
OUT = os.path.join(GEMX, 'out' + SUFFIX)
SYSROOT = os.path.join(GEMX, 'sysroot', ARCH)
MACHINE = 'pc' if ARCH == 'x86_64' else 'virt'     # the kernel's machine fragment (D8: the PC's one kernel)
