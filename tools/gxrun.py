# gxrun.py - run a Gem-X program on a Gem-X machine in QEMU, over SSH (X2; plan section 10)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tools\gxrun.py start          boot a copy of the base0 disk (out\gxrun\run.img) in the
#                                       background, its SSH at 127.0.0.1:$GXRUN_PORT (2232)
#   py -I tools\gxrun.py PROGRAM [ARG...]
#                                       copy PROGRAM to the machine's /tmp, run it there with the
#                                       ARGs as the gate's first person; its output and exit code
#                                       are gxrun's
#   py -I tools\gxrun.py stop           power the machine off
#
# For the cross builds' test programs: meson's exe_wrapper and CMake's
# CMAKE_CROSSCOMPILING_EMULATOR name this script.  The key and known_hosts are base0's
# (out\base0); GXRUN_PORT picks another machine (the base0 gate uses 2231).
import os, shutil, subprocess, sys, time, uuid

HERE = os.path.dirname(os.path.abspath(__file__))
GEMX = os.path.join('D:\\claudelocal', 'gemx')
_OUT = 'out' if os.environ.get('GEMX_ARCH', 'x86_64') == 'x86_64' else 'out-' + os.environ['GEMX_ARCH']   # (X13b)
BASE0 = os.path.join(GEMX, _OUT, 'base0')
WORK = os.path.join(GEMX, _OUT, 'gxrun')
QEMU_DIR = r'C:\Program Files\qemu'
SSH = shutil.which('ssh') or r'C:\Program Files\Git\usr\bin\ssh.exe'


def port():
    return int(os.environ.get('GXRUN_PORT', '2232'))


def opts():
    return ['-i', os.path.join(BASE0, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(WORK, 'known_hosts_%d' % port()).replace(os.sep, '/'),
            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=10',
            '-o', 'LogLevel=ERROR']


def ssh(cmd, stdin=None, capture=True):
    return subprocess.run([SSH, '-p', str(port())] + opts() + ['gate@127.0.0.1', cmd], input=stdin,
                          capture_output=capture)


def start():
    os.makedirs(WORK, exist_ok=True)
    disk = os.path.join(WORK, 'run.img')
    shutil.copyfile(os.path.join(BASE0, 'disk.img'), disk)
    vars_ = os.path.join(WORK, 'efivars.fd')
    shutil.copy(os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd'), vars_)
    kh = os.path.join(WORK, 'known_hosts_%d' % port())
    if os.path.exists(kh):
        os.remove(kh)
    f = lambda p: p.replace(os.sep, '/')
    args = [os.path.join(QEMU_DIR, 'qemu-system-x86_64.exe'), '-name', 'gemx-gxrun', '-M', 'q35',
            '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg', '-cpu', 'host', '-smp', '4', '-m', '2G',
            '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(QEMU_DIR, 'share', 'edk2-x86_64-code.fd')),
            '-drive', 'if=pflash,format=raw,file=%s' % f(vars_), '-drive', 'file=%s,format=raw,if=virtio' % f(disk),
            '-netdev', 'user,id=n0,hostfwd=tcp:127.0.0.1:%d-:22' % port(), '-device', 'virtio-net-pci,netdev=n0',
            '-device', 'virtio-rng-pci', '-chardev', 'file,id=s0,path=%s' % f(os.path.join(WORK, 'serial.log')),
            '-serial', 'chardev:s0', '-display', 'none', '-vga', 'std', '-no-reboot']
    p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                         creationflags=getattr(subprocess, 'DETACHED_PROCESS', 0))
    end = time.time() + 180
    while time.time() < end:
        if p.poll() is not None:
            sys.exit('gxrun: QEMU ended (%s)' % os.path.join(WORK, 'serial.log'))
        if ssh('true').returncode == 0:
            print('gxrun: up at 127.0.0.1:%d' % port())
            return 0
        time.sleep(2)
    sys.exit('gxrun: no SSH after 180 s')


def stop():
    r = ssh('poweroff')
    print('gxrun: ' + (r.stdout or b'').decode().strip())
    return 0


def run(prog, args):
    """PROGRAM copied over stdin (no scp needed), made executable, run, removed."""
    remote = '/tmp/gxrun-%s' % uuid.uuid4().hex[:12]
    data = open(prog, 'rb').read()
    r = ssh('cat > %s && chmod 700 %s' % (remote, remote), stdin=data)
    if r.returncode:
        sys.stderr.write('gxrun: could not copy %s: %s\n' % (prog, r.stderr.decode(errors='replace')))
        return 125
    quoted = ' '.join("'%s'" % a.replace("'", "'\\''") for a in args)
    r = ssh('%s %s; s=$?; rm -f %s; exit $s' % (remote, quoted, remote), capture=False)
    return r.returncode


def main(argv):
    if not argv:
        sys.exit('usage: gxrun.py start | stop | PROGRAM [ARG...]')
    if argv[0] == 'start':
        return start()
    if argv[0] == 'stop':
        return stop()
    return run(argv[0], argv[1:])


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
