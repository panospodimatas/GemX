# time0.py - gate time0 (X28g): network time -- chronyd started by INIT from network.inf's time, a step allowed at
# the start, and the time kept on Data for a machine without a clock of its own (a Raspberry Pi)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\time0.py [DISK]
#
# DISK (default the base0 disk) copied; every start with the machine's clock in 2001 (QEMU's -rtc base), as a Pi's
# without one, or a PC's with a flat battery.  A small NTP server here on the host, which the machine reaches at
# 10.0.2.2 (QEMU's user network), answers with this computer's time a day ahead: a clock that shows it came from
# chrony and from nowhere else (not the Internet's pool, not Data).
#   1. no time in network.inf: INIT starts chronyd from pool.ntp.org's pool, as _chrony; the time setting
#      written through admind (time = 10.0.2.2:PORT, the gate's server)
#   2. started again: INIT's time line (Data's saved time, or the clock's); chronyd from the gate's server, which it
#      asks; the clock stepped to the server's time; then time = off written
#   3. started again: no network time, chronyd not running; the clock set from Data's time, saved at 2's shutdown
#      (the server's, a day ahead), not the clock's 2001
import calendar, os, re, shutil, socket, struct, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import mkdisk  # noqa: E402

PW = mkdisk.GATE_PASSWORD
AHEAD = 86400                   # the gate's server: this computer's time a day ahead
NTP_PORT = base0.PORT + 10000   # (each lane its own: base0.PORT is the lane's)
RTC = ['-rtc', 'base=2001-01-01T00:00:00']
EPOCH = 2208988800              # NTP's era starts in 1900

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('time0: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-600:]) if detail and not ok else ''))
    sys.stdout.flush()


class NTPServer:
    """SNTP's server side (RFC 4330): each client request answered with this computer's time AHEAD seconds on,
    stratum 2; the requests counted"""

    def __init__(self, port):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(('127.0.0.1', port))
        self.sock.settimeout(0.5)
        self.asked = 0
        self.stop = threading.Event()
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    @staticmethod
    def stamp(t):
        return struct.pack('>II', int(t) + EPOCH, int((t % 1) * 2 ** 32) & 0xffffffff)

    def serve(self):
        while not self.stop.is_set():
            try:
                data, addr = self.sock.recvfrom(1024)
            except (socket.timeout, OSError):
                continue
            if len(data) < 48 or data[0] & 7 != 3:          # a client's (mode 3) only
                continue
            now = time.time() + AHEAD
            head = struct.pack('>BBbb', (data[0] & 0x38) | 4, 2, data[2], -20)    # LI 0, the client's version, mode 4
            head += struct.pack('>II', 1 << 4, 1 << 4) + b'GATE'                  # root delay and dispersion ~0.25 ms
            reply = head + self.stamp(now - 16) + data[40:48] + self.stamp(now) + self.stamp(time.time() + AHEAD)
            self.sock.sendto(reply, addr)
            self.asked += 1

    def close(self):
        self.stop.set()
        self.thread.join(2)
        self.sock.close()


def put_file(local, remote):
    import subprocess
    with open(local, 'rb') as f:
        r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                            '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                            'gate@127.0.0.1', 'cat > %s' % remote], stdin=f, capture_output=True)
    return r.returncode == 0


def admin(action, data=''):
    """one request to admind as the gate person (the Desktop's way): (exit code, answer)"""
    body = PW + '\n' + data
    r, out = base0.ssh("printf '%%s' '%s' | ~/admintest gate %s; echo \"rc=$?\"" % (body.replace("'", "'\\''"), action),
                       timeout=90)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def network_inf(time_value):
    """the machine's network.inf with its time line TIME_VALUE (none: taken out)"""
    r, out = base0.ssh('cat /etc/network.inf')
    lines = [l for l in out.splitlines() if not re.match(r'\s*time\s*=', l)]
    if time_value:
        lines.append('time = %s' % time_value)
    return '\n'.join(lines) + '\n'


def clock():
    """the machine's time, seconds since 1970 (or 0)"""
    r, out = base0.ssh('date +%s')
    return int(out.strip()) if r == 0 and out.strip().isdigit() else 0


def server_line(name):
    """INIT status's "NAME on PID STARTS" line, or ''"""
    r, out = base0.ssh("/System/libexec/init status | grep '^%s '" % name)
    return out.strip()


def running(line):
    m = re.match(r'^\S+ on (\d+) \d+$', line)
    return bool(m) and int(m.group(1)) > 0


def init_lines(m):
    return '\n'.join(re.findall(r'^GemX INIT: (time: .*)$', m.text(), re.M))


def utc_s(s):
    return time.strftime('%Y-%m-%d %H:%M:%S UTC', time.gmtime(s))


def boot(disk, n):
    m = base0.Machine(disk, 70 + n, vga='none', extra=RTC,
                      kernel=os.path.join(base0.OUT, 'KERNELA.IMG') if base0.DIRECT else None)
    up = m.wait_for(r'^GemX INIT: ready', 180) and base0.ssh_ready()
    return m, up


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('time0: no %s (py -I tools\\mkdisk.py base0)' % src)
    out = os.path.join(os.path.dirname(base0.OUT), 'time0')
    os.makedirs(out, exist_ok=True)
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(out, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'time.img')
    shutil.copyfile(src, disk)
    if not base0.DIRECT:
        shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    ntp = NTPServer(NTP_PORT)
    m = None
    try:
        # ---- 1. chronyd from the pool; the gate's server chosen ----
        m, up = boot(disk, 1)
        check('1: INIT ready, SSH (the clock in 2001)', up, m.text()[-300:])
        t = init_lines(m)
        line = server_line('chronyd')
        check('1: no time in network.inf: INIT starts chronyd from pool.ntp.org, running (as _chrony: -u)',
              'time: chronyd, from pool.ntp.org' in t and running(line), t + ' | ' + line)
        ok = put_file(admintest, 'admintest') and base0.ssh('chmod 755 ~/admintest')[0] == 0
        c, o = admin('WRITE NETWORK.INF', network_inf('10.0.2.2:%d' % NTP_PORT))
        check('1: network.inf\'s time = 10.0.2.2:%d written through admind' % NTP_PORT, ok and c == 0, o)
        base0.ssh('poweroff')
        check('1: powered off', m.ended(90))
        m.kill()

        # ---- 2. chrony steps the clock to the server's ----
        asked0 = ntp.asked
        m, up = boot(disk, 2)
        check('2: INIT ready, SSH', up, m.text()[-300:])
        t = init_lines(m)
        check('2: INIT\'s time from Data or the clock, then chronyd from 10.0.2.2:%d' % NTP_PORT,
              re.search(r'^time: .* (from Data|the clock\'s)', t, re.M) and
              'time: chronyd, from 10.0.2.2:%d' % NTP_PORT in t, t)
        end, diff = time.time() + 90 * base0.SLOW, None
        while time.time() < end:
            c = clock()
            diff = c - (time.time() + AHEAD) if c else None
            if diff is not None and abs(diff) < 10:
                break
            time.sleep(3)
        check('2: chronyd asked the gate\'s server (%d requests)' % (ntp.asked - asked0), ntp.asked > asked0)
        check('2: the clock stepped to the server\'s time, a day ahead (%s s off)' % diff,
              diff is not None and abs(diff) < 10, init_lines(m))
        c, o = admin('WRITE NETWORK.INF', network_inf('off'))
        check('2: network.inf\'s time = off written', c == 0, o)
        # (INIT saves the time late in its shutdown: between the poweroff and the machine's end, the server's day ahead)
        saved_lo = time.time() + AHEAD
        base0.ssh('poweroff')
        check('2: powered off (the time saved on Data)', m.ended(90))
        saved_hi = time.time() + AHEAD
        m.kill()

        # ---- 3. no network time: the clock from Data ----
        asked2 = ntp.asked
        m, up = boot(disk, 3)
        check('3: INIT ready, SSH', up, m.text()[-300:])
        t = init_lines(m)
        mt = re.search(r'^time: (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d) UTC from Data \(the clock said (2001-\S+)', t, re.M)
        when = calendar.timegm(time.strptime(mt.group(1), '%Y-%m-%d %H:%M:%S')) if mt else 0
        check('3: INIT: the clock set from Data\'s time (the day ahead), not the clock\'s 2001',
              mt and saved_lo - 15 <= when <= saved_hi + 2,
              '%s (expected %s to %s)' % (t, utc_s(saved_lo - 15), utc_s(saved_hi + 2)))
        line = server_line('chronyd')
        check('3: time = off: no network time, chronyd not running',
              'time: no network time (network.inf: time = off)' in t and not running(line), t + ' | ' + line)
        c = clock()
        check('3: the clock past Data\'s time, never back in 2001 (%s)' % (c and time.strftime('%Y-%m-%d', time.gmtime(c))),
              c >= when > 0 and ntp.asked == asked2)
        base0.ssh('poweroff')
        m.ended(90)
    finally:
        if m:
            m.kill()
        ntp.close()
    passed = sum(checks)
    print('time0: %s (%d of %d checks)' % ('PASSED' if passed == len(checks) else 'FAILED', passed, len(checks)))
    return 0 if passed == len(checks) else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
