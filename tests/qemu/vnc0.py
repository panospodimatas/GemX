# vnc0.py - gate vnc0 (X9d): GEM's screen over VNC (VNCSRV.PRG), the viewer's input through GEM.PRG
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\vnc0.py [DISK]
#
# GemBSD's vnc0 on Linux.  A copy of the base0 disk boots with a display; as the gate person, over SSH,
# GEM.PRG /X starts VNCSRV.PRG (-n 1: one viewer) and tests/gem/fieldt.c's dialog.  A viewer of the gate's
# own (RFB 3.8, here in Python) reaches VNCSRV through an SSH tunnel to the machine's loopback, as a person's
# would (sshd lets local forwarding alone):
#   - the security type None, the screen's size (ServerInit), raw tiles in 32 bits a pixel: the picture the
#     viewer gets is QEMU's screen (sampled);
#   - KeyEvents v, n, c and X's Greek alpha (keysym 0x7e1): typed into the AES field -- the last its Unicode;
#   - tests/gem/remotet.c, not VNCSRV, asking GEM.PRG to take a key as a viewer's: refused;
#   - a PointerEvent on the dialog's OK, pressed and let go: form_do ends, FIELDT says "vncα", 4 characters.
import os, re, shutil, socket, struct, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gem0a  # noqa: E402
import gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'vnc0')
GEM = '/System/GEM/libexec/GEM.PRG'
VNCSRV = '/System/GEM/libexec/VNCSRV.PRG'
LOG = '/tmp/vnc0.out'

res = []


def check(ok, what, detail=''):
    ok = bool(ok)
    res.append(ok)
    print('vnc0: %-96s %s%s' % (what, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


def recvall(s, n):
    b = b''
    while len(b) < n:
        k = s.recv(n - len(b))
        if not k:
            raise ConnectionError('closed after %d of %d bytes' % (len(b), n))
        b += k
    return b


class Viewer:
    """an RFB 3.8 viewer: security None, 32 bits a pixel (B, G, R, 0), raw rectangles"""

    def __init__(self, port):
        self.s = socket.create_connection(('127.0.0.1', port), 10)
        self.s.settimeout(30)
        self.version = recvall(self.s, 12)
        self.s.sendall(b'RFB 003.008\n')
        n = recvall(self.s, 1)[0]
        self.types = list(recvall(self.s, n))
        self.s.sendall(b'\x01')
        self.result = struct.unpack('>I', recvall(self.s, 4))[0]
        self.s.sendall(b'\x01')                    # shared
        self.w, self.h = struct.unpack('>HH', recvall(self.s, 4))
        recvall(self.s, 16)
        self.name = recvall(self.s, struct.unpack('>I', recvall(self.s, 4))[0])
        # SetPixelFormat: 32 bits, depth 24, little-endian, true colour, 255 each, red 16, green 8, blue 0
        self.s.sendall(struct.pack('>B3xBBBBHHHBBB3x', 0, 32, 24, 0, 1, 255, 255, 255, 16, 8, 0))
        self.s.sendall(struct.pack('>BxHi', 2, 1, 0))                # SetEncodings: raw
        self.fb = bytearray(self.w * self.h * 4)

    def update(self, incremental=0):
        self.s.sendall(struct.pack('>BBHHHH', 3, incremental, 0, 0, self.w, self.h))
        while True:
            t = recvall(self.s, 1)[0]
            if t == 0:
                break
            if t == 2:                              # Bell
                continue
            raise ConnectionError('message %d' % t)
        recvall(self.s, 1)
        n = struct.unpack('>H', recvall(self.s, 2))[0]
        for _ in range(n):
            x, y, w, h, enc = struct.unpack('>HHHHi', recvall(self.s, 12))
            if enc != 0:
                raise ConnectionError('encoding %d' % enc)
            data = recvall(self.s, w * h * 4)
            for r in range(h):
                o = ((y + r) * self.w + x) * 4
                self.fb[o:o + w * 4] = data[r * w * 4:(r + 1) * w * 4]
        return n

    def pixel(self, x, y):
        o = (y * self.w + x) * 4
        return self.fb[o + 2], self.fb[o + 1], self.fb[o]

    def key(self, sym):
        for down in (1, 0):
            self.s.sendall(struct.pack('>BBxxI', 4, down, sym))
            time.sleep(0.15)

    def click(self, x, y):
        for b in (0, 1, 0):
            self.s.sendall(struct.pack('>BBHH', 5, b, x, y))
            time.sleep(0.3)


def free_port():
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        return s.getsockname()[1]


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('vnc0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    progs = {n: gemx.program([os.path.join(REPO, 'tests', 'gem', n + '.c')], os.path.join(OUT, n), libs,
                             flags=gemx.gem_flags()) for n in ('fieldt', 'remotet')}
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 90, gem=True)
    tunnel = None

    def log(pattern, secs=60):
        text = ''
        for _ in range(secs):
            text = base0.ssh('cat %s' % LOG, timeout=30)[1]
            if re.search(pattern, text, re.M):
                break
            time.sleep(1)
        open(os.path.join(OUT, 'vnc0.out.log'), 'w', encoding='utf-8').write(text)
        return text

    try:
        up = m.wait_for(r'^Gem-X INIT: ready$', 120) and base0.ssh_ready()
        check(up and all(gem0a.put(p, n) for n, p in progs.items()), 'INIT ready, SSH; fieldt and remotet copied')
        base0.ssh('cd /tmp; (%s /X %s +-n +1 ~/fieldt > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, VNCSRV, LOG),
                  timeout=30)
        log(r'^VNCSRV: the screen .*listening', 60)
        text = log(r'^FIELDT: ready', 60)
        check('VNCSRV: the screen 1024x768; listening on 127.0.0.1:5900' in text and 'FIELDT: ready' in text,
              'VNCSRV under GEM: GEM.PRG\'s screen mapped, listening on the loopback', text)
        lport = free_port()
        tunnel = subprocess.Popen([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                                   '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + kh,
                                   '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                                   '-N', '-L', '%d:127.0.0.1:5900' % lport, 'gate@127.0.0.1'],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        v = None
        for _ in range(20):
            try:
                v = Viewer(lport)
                break
            except (OSError, ConnectionError):
                time.sleep(1)
        check(v is not None and v.version == b'RFB 003.008\n' and v.types == [1] and v.result == 0 and
              (v.w, v.h) == (1024, 768), 'RFB 3.8 through the SSH tunnel: security None, the screen 1024x768',
              repr(v and (v.version, v.types, v.result, v.w, v.h)))
        time.sleep(2)
        n = v.update(0)
        ppm = os.path.join(OUT, 'screen.ppm')
        m.screendump(ppm)
        base0.png_from_ppm(ppm, os.path.join(OUT, 'screen.png'))
        w, h, px = base0.ppm(ppm)
        pts = [(x, y) for y in range(40, 760, 37) for x in range(5, 1020, 41)]
        same = sum(1 for x, y in pts if v.pixel(x, y) == px(x, y))
        check(n > 0 and same >= len(pts) - 3, 'the viewer\'s picture: QEMU\'s screen (%d of %d points the same, '
              '%d rectangles)' % (same, len(pts), n))
        for sym in (ord('v'), ord('n'), ord('c'), 0x7e1):
            v.key(sym)
        r, out = base0.ssh('~/remotet', timeout=30)
        check('REMOTET: refused' in out, 'another program asking GEM.PRG to take a viewer\'s key: refused', out)
        time.sleep(1)
        v.update(1)
        v.click(656, 411)                           # the dialog's OK (centred: 302,329 420x110; OK at 310,70)
        text = log(r'^FIELDT: \[', 20)
        check('FIELDT: [vncα] 4 characters' in text, 'the viewer\'s keys in the AES field, alpha its Unicode; its '
              'click on OK: form_do ended', text)
        v.s.close()
        text = log(r'^VNCSRV: 1 viewer; done', 20)
        check('VNCSRV: 1 viewer; done' in text, 'the viewer gone: VNCSRV ended (-n 1)', text)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        if tunnel:
            tunnel.kill()
        m.kill()
    print('vnc0: %d of %d checks passed' % (sum(res), len(res)))
    if not all(res):
        sys.exit(1)
    print('vnc0: PASSED (the screen in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
