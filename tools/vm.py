# vm.py - Gem-X's build VM: Chimera Linux under QEMU on Windows (D5, X0)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The build VM is Chimera Linux x86_64 (release 20261103, tools/pins.txt), installed from the
# pinned full root file system, with a second disk for the sources and the builds (/work).  It
# lives in D:\claudelocal\gemx\vm (GEMX_VM overrides it); nothing of it is in the
# repository.
#
#   py -I tools\vm.py create            the disks and the SSH key
#   py -I tools\vm.py setup             install from the live image (once), then boot the VM
#   py -I tools\vm.py start             QEMU in the background (WHPX, else TCG)
#   py -I tools\vm.py stop              power the VM off (SSH), else QEMU quits
#   py -I tools\vm.py status            running or not
#   py -I tools\vm.py ssh CMD...        a command in the VM, as root
#   py -I tools\vm.py put SRC DST       a local file to DST in the VM
#   py -I tools\vm.py get SRC DST       a file in the VM to local DST
#   py -I tools\vm.py send LINE         LINE and Enter on the serial console
#   py -I tools\vm.py wait REGEX [S]    until the serial log matches (S seconds, default 120)
#   py -I tools\vm.py log [N]           the serial log's last N lines (default 40)
#
# The machine: q35, 4 cores, 8 GiB, virtio disks (vda the system, vdb /work), virtio-net with
# SSH forwarded from 127.0.0.1:2250, the serial console on 127.0.0.1:4565 (logged to
# vm\serial.log), QMP on 127.0.0.1:4566.  It boots its own kernel directly (QEMU -kernel), copied
# out to vm\boot after installation: no boot loader, the console on the serial line from the
# first message.  The installation boots the live image's kernel the same way, with the ISO as
# its live medium and the root file system's tarball as a raw disk (vdc) it unpacks.
import json, os, re, shutil, socket, subprocess, sys, time

QEMU_DIR = r'C:\Program Files\qemu'
QEMU = os.path.join(QEMU_DIR, 'qemu-system-x86_64.exe')
QEMU_IMG = os.path.join(QEMU_DIR, 'qemu-img.exe')
LOCAL = os.path.join('D:\\claudelocal', 'gemx')
VM = os.environ.get('GEMX_VM') or os.path.join(LOCAL, 'vm')
DL = os.path.join(LOCAL, 'dl', 'chimera-20261103')
ISO = os.path.join(DL, 'chimera-linux-x86_64-LIVE-20261103-base.iso')
ROOTFS = os.path.join(DL, 'chimera-linux-x86_64-ROOTFS-20261103-full.tar.gz')
LIVE_APPEND = 'boot=live live-media=CHIMERA_LIVE dinit_skip_volumes init=/usr/bin/init loglevel=4'
SYSTEM = os.path.join(VM, 'system.qcow2')
WORK = os.path.join(VM, 'work.qcow2')
KEY = os.path.join(VM, 'id_ed25519')
BOOT = os.path.join(VM, 'boot')
SERIAL_LOG = os.path.join(VM, 'serial.log')
PIDFILE = os.path.join(VM, 'qemu.pid')
SSH_PORT, SERIAL_PORT, QMP_PORT = 2250, 4565, 4566
SYSTEM_SIZE, WORK_SIZE = '24G', '96G'
APPEND = 'root=LABEL=gemxvm rw console=ttyS0,115200 loglevel=4'
# what the builds need from Chimera's packages (apk names)
PACKAGES = ('base-devel base-kernel-devel clang lld llvm llvm-devel bison flex perl python elfutils-devel openssl-devel '
            'musl-devel-static libunwind-devel-static libatomic-chimera-devel-static linux-headers erofs-utils mtools dosfstools e2fsprogs util-linux-fdisk xz zstd rsync git')
# bc and cpio come with Chimera's base (chimerautils, libarchive-progs)


def die(msg):
    sys.stderr.write('vm: %s\n' % msg)
    sys.exit(1)


def running():
    try:
        pid = int(open(PIDFILE).read())
    except (OSError, ValueError):
        return None
    r = subprocess.run(['tasklist', '/FI', 'PID eq %d' % pid, '/NH'], capture_output=True, text=True)
    return pid if 'qemu-system' in r.stdout else None


def create():
    for f in (ISO, ROOTFS):
        if not os.path.exists(f):
            die('no %s (py -I tools\\fetch.py chimera-20261103)' % f)
    os.makedirs(VM, exist_ok=True)
    if os.path.exists(SYSTEM):
        die('%s exists; remove it to make it again' % SYSTEM)
    kh = os.path.join(VM, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    subprocess.run([QEMU_IMG, 'create', '-q', '-f', 'qcow2', SYSTEM, SYSTEM_SIZE], check=True)
    subprocess.run([QEMU_IMG, 'create', '-q', '-f', 'qcow2', WORK, WORK_SIZE], check=True)
    if not os.path.exists(KEY):
        subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-C', 'gemx-build-vm', '-f', KEY], check=True)
    print('vm: made %s (%s), %s (%s), %s' % (SYSTEM, SYSTEM_SIZE, WORK, WORK_SIZE, KEY))


def fwd(p):
    return p.replace(os.sep, '/')


def start(live=False):
    if running():
        die('already running')
    if live:
        kernel, initrd = os.path.join(VM, 'live', 'vmlinuz'), os.path.join(VM, 'live', 'initrd')
        append = LIVE_APPEND + ' console=ttyS0,115200'
    else:
        kernel, initrd = os.path.join(BOOT, 'vmlinuz'), os.path.join(BOOT, 'initrd')
        append = APPEND
    for f in (kernel, initrd):
        if not os.path.exists(f):
            die('no %s (%s)' % (f, 'extract live/vmlinuz and live/initrd from the ISO' if live else 'run setup'))
    args = [QEMU, '-name', 'gemx-build',
            '-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg', '-cpu', 'host',
            '-smp', '4', '-m', '8G',
            '-kernel', fwd(kernel), '-initrd', fwd(initrd), '-append', append,
            '-drive', 'file=%s,format=qcow2,if=virtio,cache=unsafe' % fwd(SYSTEM),
            '-drive', 'file=%s,format=qcow2,if=virtio,cache=unsafe' % fwd(WORK),
            '-netdev', 'user,id=n0,hostfwd=tcp:127.0.0.1:%d-:22' % SSH_PORT,
            '-device', 'virtio-net-pci,netdev=n0',
            '-device', 'virtio-rng-pci',
            '-chardev', 'socket,id=s0,host=127.0.0.1,port=%d,server=on,wait=off,logfile=%s'
            % (SERIAL_PORT, fwd(SERIAL_LOG)),
            '-serial', 'chardev:s0',
            '-qmp', 'tcp:127.0.0.1:%d,server=on,wait=off' % QMP_PORT,
            '-display', 'none', '-vga', 'none',
            '-no-reboot']      # WHPX cannot reset a VM: a reboot ends QEMU
    if live:
        args += ['-drive', 'file=%s,format=raw,if=virtio,readonly=on' % fwd(ROOTFS),
                 '-drive', 'file=%s,media=cdrom,if=ide' % fwd(ISO)]
    flags = subprocess.DETACHED_PROCESS | subprocess.CREATE_NEW_PROCESS_GROUP
    err = open(os.path.join(VM, 'qemu.err'), 'w')
    p = subprocess.Popen(args, creationflags=flags, stdin=subprocess.DEVNULL, stdout=err, stderr=err)
    open(PIDFILE, 'w').write(str(p.pid))
    time.sleep(2)
    if p.poll() is not None:
        die('QEMU ended at once: %s' % open(os.path.join(VM, 'qemu.err')).read().strip())
    print('vm: started%s (pid %d), ssh 127.0.0.1:%d, serial %d, qmp %d'
          % (' the live image' if live else '', p.pid, SSH_PORT, SERIAL_PORT, QMP_PORT))


def qmp(cmd, args=None):
    s = socket.create_connection(('127.0.0.1', QMP_PORT), 5)
    f = s.makefile('rw')
    json.loads(f.readline())
    f.write(json.dumps({'execute': 'qmp_capabilities'}) + '\n'); f.flush()
    f.readline()
    msg = {'execute': cmd}
    if args:
        msg['arguments'] = args
    f.write(json.dumps(msg) + '\n'); f.flush()
    while True:
        r = json.loads(f.readline())
        if 'return' in r or 'error' in r:
            s.close()
            if 'error' in r:
                die('QMP %s: %s' % (cmd, r['error']))
            return r['return']


def serial_send(line, cr=True):
    # a byte at a time: under WHPX the guest's serial input loses bytes sent in bursts
    s = socket.create_connection(('127.0.0.1', SERIAL_PORT), 5)
    for b in line.encode() + (b'\r' if cr else b''):
        s.sendall(bytes([b]))
        time.sleep(0.01)
    time.sleep(0.3)
    s.close()


def serial_cmd(line, tries=6):
    """type LINE at the live system's shell and press Enter only once the shell's echo shows it
    whole; otherwise erase it (Ctrl-U) and type it again.  The live system's serial input loses
    bytes under WHPX now and then, most often just after login (X0)."""
    squash = lambda t: re.sub(r'[\s\x00-\x1f]', '', t)
    want = squash(line)
    for _ in range(tries):
        pos = len(serial_text())
        serial_send(line, cr=False)
        end = time.time() + 5
        while time.time() < end:
            if want in squash(serial_text()[pos:]):
                serial_send('')
                return
            time.sleep(0.3)
        serial_send('\x15', cr=False)          # Ctrl-U: erase the line
        time.sleep(1)
    die('could not type %r on the serial line' % line[:40])


def serial_text():
    try:
        return open(SERIAL_LOG, 'rb').read().decode('utf-8', 'replace')
    except OSError:
        return ''


def wait_from(pos, regex, secs):
    """the first match of regex in the serial log after byte pos; returns (match, end pos)"""
    rx = re.compile(regex)
    end = time.time() + secs
    while time.time() < end:
        t = serial_text()
        m = rx.search(t, pos)
        if m:
            return m.group(0), m.end()
        if not running():
            die('QEMU ended while waiting for %r' % regex)
        time.sleep(1)
    die('no %r in the serial log after %d s' % (regex, secs))


# The live system's serial line loses characters on long lines (seen in X0), so only a few short
# commands go there: our key for root and the live system's SSH.  The installation itself runs
# over SSH as one script.  vdc is the root file system's tarball as a raw disk: bsdtar reads the
# gzip stream and stops at its end (QEMU pads the disk with zeros).
INSTALL = r'''
set -e
sfdisk -q /dev/vda <<EOF
label: gpt
,,L
EOF
sleep 1
mkfs.ext4 -q -F -L gemxvm /dev/vda1
mkfs.ext4 -q -F -L gemxwork /dev/vdb
mount /dev/vda1 /mnt
bsdtar -xpf /dev/vdc -C /mnt
echo "install: root file system unpacked"
mkdir -p /mnt/work
printf 'LABEL=gemxvm / ext4 rw,noatime 0 1\nLABEL=gemxwork /work ext4 rw,noatime 0 2\n' > /mnt/etc/fstab
echo gemx-build > /mnt/etc/hostname
mkdir -p -m 700 /mnt/root/.ssh
cp /root/.ssh/authorized_keys /mnt/root/.ssh/authorized_keys
chmod 600 /mnt/root/.ssh/authorized_keys
cp /etc/resolv.conf /mnt/etc/resolv.conf
chimera-chroot /mnt apk update -q
chimera-chroot /mnt apk add -q linux-lts openssh dhcpcd
for p in %(packages)s; do
    chimera-chroot /mnt apk add -q $p || echo "install: NO PACKAGE $p"
done
echo "install: packages added"
# services: dinit's files are in /usr/lib/dinit.d, enabled by a link in /etc/dinit.d/boot.d
for s in sshd dhcpcd; do
    ln -sf /usr/lib/dinit.d/$s /mnt/etc/dinit.d/boot.d/$s
done
# Chimera's sshd_config is /usr/share/ssh's, with drop-ins in /etc/ssh/sshd_config.d
printf 'PermitRootLogin prohibit-password\nPasswordAuthentication no\n' > /mnt/etc/ssh/sshd_config.d/10-gemx.conf
ls /mnt/boot
'''


def wait_ssh(secs):
    end = time.time() + secs
    while time.time() < end:
        if subprocess.run(ssh_args() + ['true'], capture_output=True).returncode == 0:
            return True
        time.sleep(2)
    return False


def setup():
    if running():
        die('stop the VM first')
    if os.path.exists(SERIAL_LOG):
        os.remove(SERIAL_LOG)
    kh = os.path.join(VM, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    for attempt in range(3):       # QEMU once ended part-way through the live boot (WHPX, X0)
        start(live=True)
        try:
            _, pos = wait_from(0, r'login: ', 600)
            break
        except SystemExit:
            if running() or attempt == 2:
                raise
            print('vm: QEMU ended during the live boot; starting it again')
            os.remove(SERIAL_LOG)
    serial_send('root')
    _, pos = wait_from(pos, r'[Pp]assword: ', 30)
    time.sleep(0.5)
    serial_send('chimera')
    _, pos = wait_from(pos, r'# ', 60)
    time.sleep(3)                                  # let the shell settle before typing
    key = open(KEY + '.pub').read().strip()
    serial_cmd('mkdir -p -m 700 /root/.ssh')
    serial_cmd("echo '%s' > /root/.ssh/authorized_keys" % key)
    pos = len(serial_text())
    serial_cmd('dinitctl start sshd; echo SSHD-$?')
    wait_from(pos, r'\nSSHD-0', 60)
    if not wait_ssh(60):
        die('the live system does not answer SSH; see vm\\serial.log')
    r = subprocess.run(ssh_args() + ['sh -s'], input=(INSTALL % {'packages': PACKAGES}).encode(),
                       capture_output=True)
    out = r.stdout.decode(errors='replace')
    sys.stdout.write(out + r.stderr.decode(errors='replace'))
    if r.returncode:
        die('the installation failed (status %d)' % r.returncode)
    kv = sorted(set(re.findall(r'vmlinuz-([0-9]\S*)', out)))
    if not kv:
        die('no vmlinuz-* in the installed /boot')
    kv = kv[-1]
    os.makedirs(BOOT, exist_ok=True)
    # Chimera's initramfs-tools names it initrd.img-VERSION
    for remote, local in (('/mnt/boot/vmlinuz-%s' % kv, 'vmlinuz'), ('/mnt/boot/initrd.img-%s' % kv, 'initrd')):
        dst = os.path.join(BOOT, local)
        if get(remote, dst) != 0:
            die('could not copy %s' % remote)
        print('vm: %s -> boot\\%s (%d bytes)' % (remote, local, os.path.getsize(dst)))
    open(os.path.join(BOOT, 'version'), 'w').write(kv + '\n')
    ssh('sync; umount /mnt; poweroff', capture_output=True)
    for _ in range(120):
        if not running():
            break
        time.sleep(1)
    else:
        qmp('quit')
    if os.path.exists(kh):                         # the live system's host key, not the VM's
        os.remove(kh)
    start()
    if not wait_ssh(180):
        die('SSH does not answer; see vm\\serial.log')
    ssh('uname -a; df -h / /work')
    print('vm: set up')


def wait(regex, secs=120.0):
    rx = re.compile(regex)
    end = time.time() + secs
    while time.time() < end:
        m = rx.search(serial_text())
        if m:
            print('vm: matched %r' % m.group(0))
            return
        time.sleep(1)
    die('no %r in the serial log after %d s' % (regex, secs))


def ssh_args():
    return ['ssh', '-i', KEY, '-p', str(SSH_PORT), '-o', 'StrictHostKeyChecking=no', '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(VM, 'known_hosts'), '-o', 'LogLevel=ERROR',
            '-o', 'ConnectTimeout=10', '-o', 'ServerAliveInterval=30', 'root@127.0.0.1']


def ssh(cmd, **kw):
    return subprocess.run(ssh_args() + [cmd], **kw).returncode


def put(src, dst):
    with open(src, 'rb') as f:
        return subprocess.run(ssh_args() + ["cat > '%s'" % dst], stdin=f).returncode


def get(src, dst):
    with open(dst + '.part', 'wb') as f:
        rc = subprocess.run(ssh_args() + ["cat '%s'" % src], stdout=f).returncode
    if rc == 0:
        os.replace(dst + '.part', dst)
    return rc


REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SKIP = {'.git', '__pycache__', 'doc'}


def push():
    """the repository's working tree (not .git, not doc) to /work/gemx in the VM, replacing
    what was there; files keep LF endings (tarfile reads them as stored on disk)"""
    import io, tarfile
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode='w') as tar:
        for top, dirs, files in os.walk(REPO):
            dirs[:] = [d for d in dirs if d not in SKIP]
            for f in files:
                full = os.path.join(top, f)
                rel = os.path.relpath(full, REPO).replace(os.sep, '/')
                data = open(full, 'rb').read()
                if not data.startswith(b'MZ'):
                    data = data.replace(b'\r\n', b'\n')     # a checkout may have CRLF; the VM wants LF
                info = tarfile.TarInfo(rel)
                info.size = len(data)
                info.mode = 0o755 if f.endswith(('.sh', '.py')) else 0o644
                info.mtime = int(os.path.getmtime(full))
                tar.addfile(info, io.BytesIO(data))
    r = subprocess.run(ssh_args() + ['rm -rf /work/gemx.new && mkdir -p /work/gemx.new && '
                                     'tar -xf - -C /work/gemx.new && rm -rf /work/gemx && mv /work/gemx.new /work/gemx'],
                       input=buf.getvalue())
    if r.returncode:
        die('push failed')


def run_script(script, *args):
    """push the repository, then run one of its scripts in the VM (output streamed)"""
    push()
    q = lambda s: "'" + s.replace("'", "'\\''") + "'"
    return ssh('cd /work/gemx && sh %s %s' % (q(script), ' '.join(q(a) for a in args)))


def stop():
    pid = running()
    if not pid:
        print('vm: not running')
        return
    if ssh('poweroff', capture_output=True) == 0:
        for _ in range(60):
            if not running():
                print('vm: powered off')
                return
            time.sleep(1)
    try:
        qmp('quit')
    except Exception:
        subprocess.run(['taskkill', '/PID', str(pid), '/F'], capture_output=True)
    print('vm: QEMU ended')


def main(argv):
    if not argv:
        die('usage: vm.py create|setup|start|stop|status|ssh|put|get|send|wait|log')
    cmd, rest = argv[0], argv[1:]
    if cmd == 'create':
        create()
    elif cmd == 'setup':
        setup()
    elif cmd == 'start':
        start()
    elif cmd == 'stop':
        stop()
    elif cmd == 'status':
        pid = running()
        print('vm: running (pid %d)' % pid if pid else 'vm: not running')
    elif cmd == 'ssh':
        sys.exit(ssh(' '.join(rest)))
    elif cmd == 'put':
        sys.exit(put(rest[0], rest[1]))
    elif cmd == 'get':
        sys.exit(get(rest[0], rest[1]))
    elif cmd == 'send':
        serial_send(' '.join(rest))
    elif cmd == 'wait':
        wait(rest[0], float(rest[1]) if len(rest) > 1 else 120.0)
    elif cmd == 'log':
        n = int(rest[0]) if rest else 40
        print('\n'.join(serial_text().replace('\r', '').splitlines()[-n:]))
    else:
        die('unknown command %s' % cmd)


if __name__ == '__main__':
    main(sys.argv[1:])
