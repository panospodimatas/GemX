# mkdisk.py - Gem-X's disk images, made in the build VM (X0)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\mkdisk.py boot0 [MACHINE]
#       X0's test disk: the ESP with MACHINE's kernel (default qemu, built by tools\kernel.py)
#       and slot A with the boot0 test program; written to claudelocal\gemx\out\boot0\disk.img
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vm


def boot0(machine='qemu'):
    if not vm.running():
        vm.die('the build VM is not running (py -I tools\\vm.py start)')
    kernel = '/work/out/kernel/%s/arch/x86/boot/bzImage' % machine
    if vm.ssh('test -f %s' % kernel):
        vm.die('no kernel for %s (py -I tools\\kernel.py %s)' % (machine, machine))
    remote = '/work/out/boot0/disk.img'
    if vm.run_script('tools/vm/mkdisk-boot0.sh', kernel, remote):
        vm.die('mkdisk boot0 failed')
    out = os.path.join(vm.LOCAL, 'out', 'boot0')
    os.makedirs(out, exist_ok=True)
    dst = os.path.join(out, 'disk.img')
    if vm.get(remote, dst):
        vm.die('could not copy the disk')
    print('mkdisk: %s (%d bytes)' % (dst, os.path.getsize(dst)))


def main(argv):
    if not argv or argv[0] != 'boot0':
        vm.die('usage: mkdisk.py boot0 [MACHINE]')
    boot0(*argv[1:])


if __name__ == '__main__':
    main(sys.argv[1:])
