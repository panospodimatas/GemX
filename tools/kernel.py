# kernel.py - build a Gem-X kernel in the build VM (D1, X0)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\kernel.py MACHINE [CMDLINE]
#
# MACHINE names kernel\MACHINE.config (qemu, later macmini2014, pi4).  The VM must be running
# (py -I tools\vm.py start).  The pinned source goes to /work/dl once; tools/vm/kernel.sh does
# the rest there; the kernel image and its .config come back to
# claudelocal\gemx\out\kernel\MACHINE.  The command line is built into the kernel
# (CMDLINE_OVERRIDE); the default is the X0 test disk's.
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fetch, vm

DEFAULT_CMDLINE = 'root=PARTLABEL=Gem-X-A rootfstype=erofs ro rootwait console=ttyS0,115200 init=/sbin/init'


def main(argv):
    if not argv:
        vm.die('usage: kernel.py MACHINE [CMDLINE]')
    machine = argv[0]
    cmdline = argv[1] if len(argv) > 1 else DEFAULT_CMDLINE
    if not vm.running():
        vm.die('the build VM is not running (py -I tools\\vm.py start)')
    tarball = [fetch.path_of(f, u) for f, u, a, h in fetch.pins() if f == 'linux'][0]
    name = os.path.basename(tarball)
    if vm.ssh('test -f /work/dl/%s' % name) != 0:
        vm.ssh('mkdir -p /work/dl && rm -f /work/dl/linux-*.tar.xz')
        print('kernel: copying %s to the VM' % name)
        if vm.put(tarball, '/work/dl/%s' % name):
            vm.die('copy failed')
    if vm.run_script('tools/vm/kernel.sh', machine, cmdline):
        vm.die('the kernel build failed')
    out = os.path.join(vm.LOCAL, 'out', 'kernel', machine)
    os.makedirs(out, exist_ok=True)
    for remote, local in (('arch/x86/boot/bzImage', 'bzImage'), ('.config', 'config')):
        if vm.get('/work/out/kernel/%s/%s' % (machine, remote), os.path.join(out, local)):
            vm.die('could not copy %s' % remote)
    print('kernel: %s (%d bytes)' % (os.path.join(out, 'bzImage'), os.path.getsize(os.path.join(out, 'bzImage'))))


if __name__ == '__main__':
    main(sys.argv[1:])
