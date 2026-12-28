# base0.py - gate base0 (X2): INIT as process 1, the listed userland, accounts, SSH keys only
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\base0.py [DISK]
#
# Boots a copy of D:\claudelocal\gemx\out\base0\disk.img (tools\mkdisk.py base0) twice under
# QEMU (WHPX, q35, OVMF, virtio, user networking with the guest's port 22 at 127.0.0.1:2231).
# Boot 1: INIT's steps on the console (the modules by their aliases, Data, the overlays, swap
# through dm-crypt, the first person, dhcpcd, sshd, "ready"); then over SSH as the first person
# (gate, an admin, out\base0\gate_key): keys only, the home and its folders, names folding in
# the home but not in ~/Developer/Exact, swap and the network, the listed programs running, the
# read-only slot, INIT's status; "poweroff" through INIT's socket.  Boot 2: the same host key,
# the account and its files kept, Data clean, the first person not made again; "reboot".
import json, os, re, shutil, socket, struct, subprocess, sys, time, zlib

QEMU_DIR = r'C:\Program Files\qemu'
ARCH = os.environ.get('GEMX_ARCH', 'x86_64')     # (X13b: aarch64 on QEMU's virt machine, under TCG)
# (X27e: the 32-bit PC on QEMU's x86-64 build -- its i386 one has no WHPX and no -cpu host; IA-32 OVMF starts the
# same either way)
QEMU = os.path.join(QEMU_DIR, 'qemu-system-%s.exe' % ('x86_64' if ARCH == 'i386' else ARCH))
PC = ARCH in ('x86_64', 'i386')             # (X27e: the 32-bit PC as the PC -- q35, WHPX, OVMF's IA-32 build)
# GEMX_CPU=Penryn (x86_64 only): QEMU's TCG emulating that CPU model instead of WHPX -- an instruction the model
# lacks (SSE4.2, POPCNT, AVX ...) faults instead of running on the host's CPU; its own folder and port
CPU = os.environ.get('GEMX_CPU') if ARCH == 'x86_64' else None
SLOW = 6 if not PC else 4 if CPU else 1     # (TCG: the waits that much longer)
# GEMX_MEM=512M (x86_64 only): every machine of the gates with that much memory, whatever the gate asks for -- the
# smallest machine GemX is meant for; its own folder and port, as GEMX_CPU's
MEM = os.environ.get('GEMX_MEM') if ARCH == 'x86_64' and not CPU else None
BIOS = False                # (X24e, bios2.py: QEMU's SeaBIOS, no OVMF -- the disk's own BIOS code starts it)
SMBIOS = []                 # (X24d, mac1.py: what the machine says it is, -smbios: a Mac mini's)
VARS = os.path.join(QEMU_DIR, 'share', 'edk2-i386-vars.fd' if PC else 'edk2-riscv-vars.fd' if ARCH == 'riscv64' else
                    'edk2-arm-vars.fd')  # (the firmware's variables, copied per run)
# the machines QEMU starts the kernel of itself, beside the disk (KERNELA.IMG): 32-bit ARM's, RISC-V's (X27g/h:
# RISC-V 64 by edk2-riscv with GEMX_RV64_UEFI=1, boot0.py says why not yet)
DIRECT = ARCH in ('arm', 'riscv32') or (ARCH == 'riscv64' and not os.environ.get('GEMX_RV64_UEFI'))
# X23: GEMX_LANE=1: a gate run beside another (tools\gates.py --run --lanes 2) -- its own out-lane1 folder (X27: any
# architecture's, out-ARCH-lane1),
# the disks hard-linked into it, and its own ports (+100)
LANE = int(os.environ.get('GEMX_LANE') or 0) if not CPU and not MEM else 0
OUT = os.path.join('D:\\claudelocal', 'gemx', ('out-cpu' if CPU else 'out-mem' if MEM else 'out-lane%d' % LANE if LANE else 'out')
                   if ARCH == 'x86_64' else 'out-' + ARCH + ('-lane%d' % LANE if LANE else ''), 'base0')
PORT = {'x86_64': 2239 if CPU else 2238 if MEM else 2231, 'aarch64': 2241, 'i386': 2261, 'riscv64': 2271,
        'riscv32': 2281}.get(ARCH, 2251) + 100 * LANE  # (beside an x86 gate: their own ports)
PORT += int(os.environ.get('GEMX_PORTS') or 0)  # (GEMX_PORTS=1000: other ports, when another program has these)
# X18: 32-bit ARM on QEMU's virt (a Cortex-A7, virtio on MMIO) or a Pi (raspi2b: the SD card, USB's network);
# QEMU runs no Pi firmware, so slot A's kernel (beside the disk) and the board's device tree are given to it
BOARD = os.environ.get('BASE0_BOARD', 'virt') if ARCH == 'arm' else None
PI_DTB = {'raspi1ap': 'bcm2835-rpi-a-plus.dtb', 'raspi2b': 'bcm2836-rpi-2-b.dtb'}
DISK = 'mmcblk0p' if BOARD and BOARD != 'virt' else 'vda'     # (partition N: DISK + N)
NET_MODULE = 'cdc_ether' if BOARD and BOARD != 'virt' else 'virtio_net'   # (QEMU's usb-net on a Pi)
SSH = shutil.which('ssh') or r'C:\Program Files\Git\usr\bin\ssh.exe'

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('base0: %-46s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


class Machine:
    """a QEMU machine from a disk; gem: a display (GPU, virtio-gpu), a virtio keyboard and tablet and QEMU's monitor
    (QMP) for the GEM gates' screendumps, keys and pointer (the NetBSD edition's tests/qemu/machine.py)"""

    def __init__(self, disk, n, gem=False, wav=None, fwd=(), vga='std', extra=(), gpu='virtio-gpu-pci', mem='1G',
                 kernel=None):
        # kernel (32-bit ARM): slot A's kernel when it is not beside the disk -- a gate's copy of another disk, as
        # dev0's in run.img (each disk's kernel holds its own verity root hash)
        mem = MEM or mem
        self.log = os.path.join(OUT, 'serial%d.log' % n)
        if os.path.exists(self.log):
            os.remove(self.log)
        f = lambda p: p.replace(os.sep, '/')
        if PC:
            machine = (['-M', 'q35', '-accel', 'tcg,thread=multi', '-cpu', CPU] if CPU else
                       ['-M', 'q35', '-accel', 'whpx,kernel-irqchip=off', '-accel', 'tcg', '-cpu', 'host'])
        elif ARCH == 'riscv64':             # (X27h: QEMU's edk2-riscv on OpenSBI, as arm64's UEFI)
            machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-bios', 'default']
        else:
            machine = ['-M', 'virt', '-accel', 'tcg,thread=multi', '-cpu', 'max,pauth-impdef=on']
        net = '-netdev', 'user,id=n0,hostfwd=tcp:127.0.0.1:%d-:22' % PORT + ''.join(',hostfwd=tcp:127.0.0.1:%d-:%d' % f for f in fwd)
        if DIRECT:                          # (X27g: RISC-V's virt too -- OpenSBI, the kernel given)
            kdir = os.path.dirname(os.path.abspath(disk))
            args = [QEMU, '-name', 'gemx-base0', '-kernel', f(kernel or os.path.join(kdir, 'KERNELA.IMG'))]
            if ARCH.startswith('riscv'):
                # (virtio-gpu and virtio-input are virtio 1.0 devices: MMIO's transport modern, as 32-bit ARM's virt)
                args += ['-M', 'virt', '-bios', 'default', '-accel', 'tcg,thread=multi', '-smp', '4', '-m', mem,
                         '-global', 'virtio-mmio.force-legacy=false',
                         '-drive', 'file=%s,format=raw,if=none,id=d0' % f(disk), '-device', 'virtio-blk-device,drive=d0',
                         *net, '-device', 'virtio-net-device,netdev=n0', '-device', 'virtio-rng-device']
            elif BOARD == 'virt':
                # (virtio-gpu and virtio-input are virtio 1.0 devices: QEMU's MMIO transport legacy by default;
                # highmem off: PCI's configuration space below 4 GB, where a 32-bit kernel reaches it -- snd0's HD Audio)
                args += ['-M', 'virt,highmem=off', '-accel', 'tcg,thread=multi', '-cpu', 'cortex-a7', '-smp', '4', '-m', mem,
                         '-global', 'virtio-mmio.force-legacy=false',
                         '-drive', 'file=%s,format=raw,if=none,id=d0' % f(disk), '-device', 'virtio-blk-device,drive=d0',
                         *net, '-device', 'virtio-net-device,netdev=n0', '-device', 'virtio-rng-device']
            else:
                args += ['-M', BOARD, '-accel', 'tcg,thread=multi', '-dtb', f(os.path.join(os.path.dirname(OUT), 'kernel', 'rpi', 'dtbs', PI_DTB[BOARD])),
                         '-drive', 'file=%s,format=raw,if=sd' % f(disk), *net, '-device', 'usb-net,netdev=n0']
            args += ['-chardev', 'file,id=s0,path=%s' % f(self.log), '-serial', 'chardev:s0', '-display', 'none', '-no-reboot']
        else:
            firmware = [] if BIOS else [
                '-drive', 'if=pflash,format=raw,readonly=on,file=%s' % f(os.path.join(QEMU_DIR, 'share', 'edk2-%s-code.fd' % {'riscv64': 'riscv'}.get(ARCH, ARCH))),
                '-drive', 'if=pflash,format=raw,file=%s' % f(os.path.join(OUT, 'efivars.fd'))]
            args = [QEMU, '-name', 'gemx-base0'] + machine + SMBIOS + ['-smp', '4', '-m', mem] + firmware + [
                '-drive', 'file=%s,format=raw,if=virtio' % f(disk),
                '-netdev', 'user,id=n0,hostfwd=tcp:127.0.0.1:%d-:22' % PORT + ''.join(',hostfwd=tcp:127.0.0.1:%d-:%d' % f for f in fwd), '-device', 'virtio-net-pci,netdev=n0',
                '-device', 'virtio-rng-pci',
                '-chardev', 'file,id=s0,path=%s' % f(self.log), '-serial', 'chardev:s0',
                '-display', 'none', '-no-reboot']
        self.qmp_sock = self.qmp_file = None
        if gem:
            with socket.socket() as s:
                s.bind(('127.0.0.1', 0))
                self.qmp_port = s.getsockname()[1]
            if DIRECT:
                args += ['-device', 'virtio-gpu-device,xres=1024,yres=768', '-device', 'virtio-keyboard-device',
                         '-device', 'virtio-mouse-device', '-device', 'virtio-tablet-device']
            else:
                args += (['-vga', 'none'] if PC else []) + ['-device', gpu + ',xres=1024,yres=768', '-device', 'virtio-keyboard-pci',
                         '-device', 'virtio-mouse-pci', '-device', 'virtio-tablet-pci']
            args += ['-qmp', 'tcp:127.0.0.1:%d,server=on,wait=off' % self.qmp_port]
        else:
            args += ['-vga', vga] if PC else []     # upd0: 'none', a machine with no display (virt: none)
        if wav:                                 # X5j: HD Audio, its output written to a WAV file
            args += ['-audiodev', 'wav,id=snd0,path=%s' % f(wav), '-device', 'intel-hda',
                     '-device', 'hda-output,audiodev=snd0']
        args += list(extra)                     # X9b: usb0's USB controller and CD drive
        self.p = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.t0 = time.time()

    # ---- QEMU's monitor (QMP): the screen, keys, the pointer ----

    def qmp(self, cmd, **args):
        if self.qmp_sock is None:
            self.qmp_sock = socket.create_connection(('127.0.0.1', self.qmp_port), 10)
            self.qmp_file = self.qmp_sock.makefile('rw', encoding='utf-8', newline='\n')
            json.loads(self.qmp_file.readline())        # the greeting
            self._qmp_send('qmp_capabilities', {})
        return self._qmp_send(cmd, args)

    def _qmp_send(self, cmd, args):
        self.qmp_file.write(json.dumps({'execute': cmd, 'arguments': args}) + '\n')
        self.qmp_file.flush()
        while True:
            r = json.loads(self.qmp_file.readline())
            if 'return' in r:
                return r['return']
            if 'error' in r:
                raise RuntimeError('qmp %s: %s' % (cmd, r['error']))

    def keys(self, *combo, hold=0.1):
        """a key or a chord pressed and let go, by QEMU's qcodes ('a', 'shift', 'up', 'f1' ...)"""
        ev = lambda k, down: {'type': 'key', 'data': {'down': down, 'key': {'type': 'qcode', 'data': k}}}
        self.qmp('input-send-event', events=[ev(k, True) for k in combo])
        time.sleep(hold)
        self.qmp('input-send-event', events=[ev(k, False) for k in reversed(combo)])
        time.sleep(0.2)

    def pointer(self, x, y, screen=(1024, 768), click=None):
        """the tablet's pointer to the screen's (x, y); click: 'left' or 'right' pressed and let go there.  Rounded up:
        GEM.PRG scales the tablet's value back down (mouse.c), so (x, y) itself, not a pixel short"""
        self.qmp('input-send-event', events=[{'type': 'abs', 'data': {'axis': 'x', 'value': -(-x * 32767 // (screen[0] - 1))}},
                                             {'type': 'abs', 'data': {'axis': 'y', 'value': -(-y * 32767 // (screen[1] - 1))}}])
        time.sleep(0.2)
        if click:
            for down in (True, False):
                self.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': click}}])
                time.sleep(0.15)

    def screendump(self, path):
        """the screen as a PPM file; (width, height, px(x, y) -> (r, g, b))"""
        if os.path.exists(path):
            os.remove(path)
        self.qmp('screendump', filename=path.replace(os.sep, '/'))
        for _ in range(50):
            if os.path.exists(path) and os.path.getsize(path) > 0:
                break
            time.sleep(0.1)
        return ppm(path)

    def text(self):
        return open(self.log, 'rb').read().decode('utf-8', 'replace').replace('\r', '') if os.path.exists(self.log) else ''

    def wait_for(self, pattern, secs):
        end = time.time() + secs * SLOW          # (every wait SLOW times longer on TCG)
        while time.time() < end:
            if re.search(pattern, self.text(), re.M):
                return True
            if self.p.poll() is not None:
                return bool(re.search(pattern, self.text(), re.M))
            time.sleep(0.5)
        return False

    def ended(self, secs):
        try:
            self.p.wait(secs * SLOW)
            return True
        except subprocess.TimeoutExpired:
            return False

    def kill(self):
        if self.qmp_sock:
            self.qmp_sock.close()
            self.qmp_sock = None
        if self.p.poll() is None:
            self.p.kill()
            self.p.wait()


def ppm(path):
    """a binary PPM (P6): width, height and px(x, y) -> (r, g, b)"""
    data = open(path, 'rb').read()
    fields, pos = [], 0
    while len(fields) < 4:
        while data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b'#':
            pos = data.index(b'\n', pos) + 1
            continue
        end = pos
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[pos:end])
        pos = end
    w, h = int(fields[1]), int(fields[2])
    pix = data[pos + 1:]
    return w, h, (lambda x, y: tuple(pix[(y * w + x) * 3:(y * w + x) * 3 + 3]))


def png_from_ppm(src, dst):
    """the PPM as a PNG (for people to look at)"""
    data = open(src, 'rb').read()
    w, h, px = ppm(src)
    start = len(data) - w * h * 3
    raw = b''.join(b'\0' + data[start + y * w * 3:start + (y + 1) * w * 3] for y in range(h))
    chunk = lambda kind, body: struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body) & 0xffffffff)
    open(dst, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) +
                          chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
    return dst


def ssh_args(cmd, user='gate', extra=()):
    """the command line that runs CMD over SSH with the gate's key; the host key checked against
    out\\base0\\known_hosts (made at the first connection)."""
    return [SSH, '-p', str(PORT), '-i', os.path.join(OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(OUT, 'known_hosts').replace(os.sep, '/'),
            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=%d' % (10 * SLOW),
            '-o', 'LogLevel=ERROR'] + list(extra) + ['%s@127.0.0.1' % user, cmd]


def ssh(cmd, user='gate', extra=(), timeout=60):
    """(exit code, output) of CMD run over SSH (ssh_args)."""
    args = ssh_args(cmd, user, extra)
    try:
        r = subprocess.run(args, capture_output=True, text=True, timeout=timeout * SLOW)
    except subprocess.TimeoutExpired:
        return -1, 'timeout'
    return r.returncode, (r.stdout + r.stderr).replace('\r', '').strip()


def app_prg(name):
    """an application's program: /Applications/NAME.axf/NAME.prg, or -- with AXAPPS naming a folder of bundles built
    since the disk (tools/axapps.py's out\axapps) -- that bundle copied to /tmp/axapps first, so a gate tries a new
    build of it without a new disk (X22)"""
    d = os.environ.get('AXAPPS')
    if not d or not os.path.isdir(os.path.join(d, name + '.axf')):
        return '/Applications/%s.axf/%s.prg' % (name, name)
    import io, tarfile
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode='w') as t:
        t.add(os.path.join(d, name + '.axf'), arcname=name + '.axf')
    args = [SSH, '-p', str(PORT), '-i', os.path.join(OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
            '-o', 'UserKnownHostsFile=' + os.path.join(OUT, 'known_hosts').replace(os.sep, '/'),
            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1',
            'mkdir -p /tmp/axapps && rm -rf /tmp/axapps/%s.axf && bsdtar xf - -C /tmp/axapps && chmod 755 /tmp/axapps/%s.axf/%s.prg'
            % (name, name, name)]
    r = subprocess.run(args, input=buf.getvalue(), capture_output=True)
    if r.returncode:
        print(r.stderr.decode(errors='replace')[-500:])
        sys.exit('base0: %s.axf not copied to /tmp/axapps' % name)
    return '/tmp/axapps/%s.axf/%s.prg' % (name, name)


def ssh_ready(secs=60):
    end = time.time() + secs * SLOW
    while time.time() < end:
        if ssh('true', timeout=15)[0] == 0:
            return True
        time.sleep(1)
    return False


def console_checks(t):
    said = lambda pat: re.search(pat, t, re.M)
    check('process 1 is INIT, started', bool(said(r'^GemX INIT: start$')))
    check('modules loaded by their aliases', bool(said(r'^GemX INIT: module %s$' % NET_MODULE)) and
          bool(said(r'^GemX INIT: modules: \d+ loaded')), (said(r'^GemX INIT: modules: .*$') or [''])[0])
    check('modules signed (no taint)', not said(r'module verification failed|tainting kernel'))
    check('Data checked and on /var', bool(said(r'^GemX INIT: Data: e2fsck -p /dev/%s5: [01]$' % DISK)) and
          bool(said(r'^GemX INIT: Data: /dev/%s5 on /var$' % DISK)))
    check('overlays, /home, /tmp, /Media', bool(said(r'^GemX INIT: overlays /Applications, /System/Settings')))
    m = said(r'^GemX INIT: swap: (/dev/dm-\d+) through dm-crypt on /dev/%s4, (\d+) MB$' % DISK)
    check('swap through dm-crypt', bool(m), m.group(0)[12:] if m else '')
    check('dhcpcd; SSH on (network.inf on Data); GEM off (GEM.OFF)', bool(said(r'^GemX INIT: dhcpcd; SSH on; GEM off \(GEM\.OFF\)$')))
    check('INIT ready, no step failed', bool(said(r'^GemX INIT: ready$')),
          (said(r'^GemX INIT: ready.*$') or [''])[0])


def boot1(disk):
    m = Machine(disk, 1)
    try:
        ok = m.wait_for(r'^GemX INIT: ready', 120)
        check('boot 1: INIT ready', ok, '%.1f s' % (time.time() - m.t0))
        t = m.text()
        console_checks(t)
        check('the first person made (gate, an admin)', bool(re.search(r'^GemX INIT: first person: gate, an admin$', t, re.M)))
        up = ssh_ready()
        check('SSH: the key logs in', up)
        if not up:
            return m
        r, o = ssh('id')
        check('gate is uid 1000, in wheel', r == 0 and o.startswith('uid=1000(gate) gid=1000(gate)') and '10(wheel)' in o, o)
        r, o = ssh('true', extra=['-o', 'PubkeyAuthentication=no', '-o', 'PreferredAuthentications=password,keyboard-interactive'])
        check('SSH: no passwords', r != 0 and 'publickey' in o, o.splitlines()[-1] if o else '')
        r, o = ssh('true', user='root')
        check('SSH: no root', r != 0, o.splitlines()[-1] if o else '')
        r, o = ssh('echo $SHELL; stat -f "%Lp %Su" ~; ls ~; ls -d ~/.config')
        check('home 0700 with its folders, bash', o.split('\n') == ['/System/bin/bash', '700 gate', 'Atari',
              'Desktop', 'Developer', 'Documents', 'Downloads', 'Fonts', 'Music', 'Pictures', 'Videos', '/home/gate/.config'], o)
        r, o = ssh('echo hi > ~/Hello.txt && cat ~/HELLO.TXT && ls ~ | grep -i hello')
        check('names fold in the home, case kept', o == 'hi\nHello.txt', o)
        r, o = ssh('cd ~/Developer/Exact && touch a A && ls | tr "\\n" " "; echo; lsattr -d ~ ~/Developer/Exact')
        lines = o.split('\n')
        check('~/Developer/Exact keeps exact names', len(lines) == 3 and lines[0].split() == ['A', 'a'] and
              'F' in lines[1].split()[0] and 'F' not in lines[2].split()[0], o)
        r, o = ssh('cat /proc/swaps | tail -1; d=$(basename $(tail -1 /proc/swaps | cut -d" " -f1)); '
                   'cat /sys/block/$d/dm/name; ls /sys/block/$d/slaves')
        check('swap on the dm-crypt device', len(o.split('\n')) == 3 and o.split('\n')[1:] == ['swap', DISK + '4'], o)
        r, o = ssh('uname -n; grep -c "10.0.2.15" /proc/net/fib_trie; grep nameserver /etc/resolv.conf')
        check('name from network.inf, address by DHCP', o.split('\n')[:2] == ['gemx-base0', '2'] and '10.0.2.3' in o, o)
        r, o = ssh('bash --version | head -1; ssh -V 2>&1; openssl version; dhcpcd --version | head -1; '
                   'e2fsck -V 2>&1 | head -1; sh -c "echo \\$((6*7))"; awk "BEGIN{print 6*7}"; '
                   'printf "b\\na\\n" | sort | head -1; echo abc | sed s/b/x/; '
                   'echo gem | xz | xz -d; echo gem | bzip2 | bzip2 -d; echo gem | gzip | gzip -d; '
                   'find /System/bin -name ls')
        want = [r'GNU bash, version 5\.3', r'OpenSSH_10\.6p2', r'OpenSSL 3\.6\.5', r'dhcpcd 10\.5\.2', r'e2fsck 1\.47\.4',
                '^42$', '^42$', '^a$', '^axc$', '^gem$', '^gem$', '^gem$', '^/System/bin/ls$']
        lines = o.split('\n')
        bad = [w for i, w in enumerate(want) if i >= len(lines) or not re.search(w, lines[i])]
        check('the listed programs run', r == 0 and not bad, ('missing ' + ', '.join(bad)) if bad else '%d programs' % 13)
        # X28g: the command-line tools of Chimera's full install, each once, as a person (ping without setuid: INIT's
        # ping_group_range; their own processes alone: /proc's hidepid); a line each.  top on a terminal (script's)
        # with TERM=xterm, GEM's console's: the terminfo database (ncurses')
        tools = [('sleep 9 & ps -o comm= -p $!', r'^sleep$'), ('free | head -1', r'total'),
                 ('sleep 9 & pgrep -u gate -x sleep | wc -l', r'^\s*[1-9]$'),
                 ('uptime', r'load average'), ('watch -v', r'procps-ng 4\.0\.7'), ('top -b -n 1 | head -1', r'^top - '),
                 ('TERM=xterm script -q /dev/null top -n 1 < /dev/null | grep -c "load average"', r'^1$'),
                 ('ls /System/share/terminfo/l/linux /System/share/terminfo/x/xterm-256color | wc -l', r'^\s*2$'),
                 ('pkill -0 -x nosuchprogram; echo pkill=$?', r'^pkill=1$'), ('tar --version', r'^bsdtar '),
                 ('less --version | head -1', r'^less 710'), ('echo x | zless', r'^x$'),
                 ('file -b /System/bin/ls 2>&1', r'^ELF '), ('nano --version | head -1', r'nano, version 9\.3'),
                 ('ping -c 1 -W 5 127.0.0.1 | grep -c "1 received"', r'^1$'),
                 ('ip -4 route | grep -c "^default via"', r'^1$'), ('ss -tln | grep -c ":22 "', r'^[1-9]'),
                 ('tracepath -V', r'iputils'), ('traceroute --version', r'traceroute .*2\.1\.6'),
                 ('iw --version', r'iw version 6\.17'), ('ethtool --version', r'ethtool version 7\.1'),
                 ('dmesg --version', r'util-linux 2\.42\.4'), ('lsblk -dn -o NAME | grep -cx %s' % DISK.rstrip('p'), r'^1$'),
                 ('lscpu | grep -c "^Architecture:"', r'^1$'), ('fdisk --version', r'util-linux 2\.42\.4'),
                 ('fstrim --version', r'util-linux 2\.42\.4'), ('lspci -mm | wc -l', r'^\s*[1-9]'),
                 ('lsusb -V', r'usbutils\) 019'),
                 ('printf ".TH T 1\\n.SH NAME\\nhello\\n" | mandoc -Tascii | grep -c hello', r'^1$'),
                 ('echo "6*7" | bc', r'^42$'), ('echo "6 7 * p" | dc', r'^42$'), ('command -v doas', r'^/System/bin/doas$')]
        r, o = ssh('; '.join('(%s) 2>&1 | head -1' % c for c, _ in tools), timeout=90)
        lines = o.split('\n')
        bad = [c for i, (c, w) in enumerate(tools) if i >= len(lines) or not re.search(w, lines[i])]
        check('X28g\'s tools run (%d)' % len(tools), not bad,
              '; '.join('%s -> %s' % (c, lines[tools.index((c, w))] if tools.index((c, w)) < len(lines) else '')
                        for c, w in tools if c in bad)[:600])
        r, o = ssh('stat -f "%Lp %Su" / /System /System/bin /System/bin/ls /System/Settings/passwd /System/Settings/shadow '
                   '/home /var /var/db | tr "\\n" ","')
        check('modes and owners (not Windows\' 0777)', o == '755 root,755 root,755 root,755 root,644 root,600 root,'
              '755 root,755 root,755 root,', o)
        r, o = ssh('touch /System/x 2>&1; echo x >> /etc/passwd 2>&1; ls /System/Modules | tr "\\n" " "')
        check('slot read-only; /etc root\'s alone', 'Read-only file system' in o and 'Permission denied' in o, o)
        r, o = ssh('/System/libexec/init status; /System/libexec/account list')
        check('INIT status: no problems, servers up', re.search(r'^problems 0$', o, re.M) is not None and
              re.search(r'^dhcpcd on [1-9]\d* 1$', o, re.M) is not None and re.search(r'^sshd on [1-9]\d* 1$', o, re.M) is not None,
              ' / '.join(o.split('\n')))
        check('account list: gate, admin', re.search(r'^gate 1000 admin /home/gate gate$', o, re.M) is not None)
        r, o = ssh('poweroff')
        check('poweroff through INIT\'s socket', 'ok' in o, o)
        ended = m.ended(60)
        t = m.text()
        check('QEMU ended; Data unmounted', ended and re.search(r'^GemX INIT: power off$', t, re.M) is not None and
              re.search(r'^GemX INIT: Data unmounted$', t, re.M) is not None)
    finally:
        m.kill()
    return m


def gxrun_probe():
    """tests/boot/gxprobe.c built for GemX, run on this machine through tools/gxrun.py."""
    repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    sys.path.insert(0, os.path.join(repo, 'tools'))
    import pkg
    env = pkg.tool_env()
    cc = env['CC'].split()
    exe = os.path.join(OUT, 'gxprobe')
    r = subprocess.run([shutil.which(cc[0], path=env['PATH'])] + cc[1:] + env['CFLAGS'].split() + ['-fPIE', '-pie'] +
                       env['LDFLAGS'].split() + [os.path.join(repo, 'tests', 'boot', 'gxprobe.c'), '-o', exe], env=env)
    if r.returncode:
        return -1, 'gxprobe.c did not build'
    e = dict(os.environ, GXRUN_PORT=str(PORT))
    stale = os.path.join('D:\\claudelocal', 'gemx', 'out' if ARCH == 'x86_64' else 'out-' + ARCH, 'gxrun',
                         'known_hosts_%d' % PORT)       # a new Data, a new host key (gxrun.py's WORK, every lane)
    if os.path.exists(stale):
        os.remove(stale)
    r = subprocess.run([sys.executable, '-I', os.path.join(repo, 'tools', 'gxrun.py'), exe, 'a', 'b c'],
                       capture_output=True, text=True, env=e, timeout=60)
    return r.returncode, (r.stdout + r.stderr).replace('\r', '').strip()


def boot2(disk):
    m = Machine(disk, 2)
    try:
        ok = m.wait_for(r'^GemX INIT: ready', 120)
        t = m.text()
        check('boot 2: INIT ready, no step failed', ok and re.search(r'^GemX INIT: ready$', t, re.M) is not None,
              '%.1f s' % (time.time() - m.t0))
        check('Data clean (e2fsck -p: 0)', re.search(r'^GemX INIT: Data: e2fsck -p /dev/%s5: 0$' % DISK, t, re.M) is not None)
        check('the first person not made again', 'first person' not in t)
        up = ssh_ready()
        r, o = ssh('cat ~/hello.txt; id -un') if up else (1, '')
        check('same host key; the account and its file kept', up and o == 'hi\ngate', o)
        r, o = gxrun_probe()
        check('gxrun.py runs a program there', r == 3 and o == 'gxprobe on Linux gemx-base0: [a] [b c]', '%d: %s' % (r, o))
        r, o = ssh('reboot')
        ended = m.ended(60)
        check('reboot through INIT\'s socket', 'ok' in o and ended and
              re.search(r'^GemX INIT: restart$', m.text(), re.M) is not None, o)
        t = m.text()
    finally:
        m.kill()
    return t


def main(argv):
    src = argv[0] if argv else os.path.join(OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('base0: no %s (py -I tools\\mkdisk.py base0)' % src)
    disk = os.path.join(OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(VARS, os.path.join(OUT, 'efivars.fd'))
    kh = os.path.join(OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m1 = boot1(disk)
    t1 = m1.text()
    t2 = boot2(disk)
    check('no kernel warnings or oopses', not re.search(r'WARNING:|Oops|BUG:|Call Trace', t1 + t2))
    print('base0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        print('--- serial log tail (boot 1) ---')
        print('\n'.join(t1.splitlines()[-40:]))
        sys.exit(1)
    print('base0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
