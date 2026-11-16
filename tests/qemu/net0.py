# net0.py - gate net0 (X9a): the network as network.inf says -- DHCP, a fixed address, Wi-Fi, SSH off
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\net0.py [DISK]
#
# GemBSD's net0 on Linux.  A copy of the base0 disk (network.inf: address = dhcp, ssh = on) boots under
# QEMU three times; the gate person (an admin) changes the settings through admind, as the Desktop's
# Settings do (admintest):
#   1. by DHCP: eth0 has QEMU's 10.0.2.15 from dhcpcd.  Then network.inf -- the name "gatebox", the fixed
#      address 10.0.2.15/24, the router 10.0.2.2, the name server 10.0.2.3, the Wi-Fi network GATENET with
#      its password, SSH on -- and modules.inf naming mac80211_hwsim (QEMU has no radio: the kernel's
#      simulated ones, two, wlan0 and wlan1, each other's air)
#   2. INIT names the machine, puts the address on eth0 with the default route and resolv.conf, runs
#      dhcpcd only on the radios, wpa_supplicant on wlan0 and wlan1 with a configuration root's alone; SSH
#      at the fixed address; an HTTPS request answered (the name server, the router).  As an admin (the
#      control socket wheel's), wpa_cli makes wlan1 an access point for GATENET (WPA2-PSK, CCMP) and wlan0
#      -- INIT's configuration -- joins it: wpa_state COMPLETED, the 4-way handshake done.  Then
#      network.inf with ssh = off
#   3. SSH off: no sshd started, nothing answers on its port.
import os, re, shutil, socket, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import gemx  # noqa: E402
import mkdisk  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'net0')
PW = mkdisk.GATE_PASSWORD
SSID, KEY = 'GATENET', 'gate-wifi-key-9'
INF = ('; the network, chosen in the Desktop\'s Settings: INIT reads it at the start (X9a)\n'
       'name = gatebox\naddress = 10.0.2.15/24\nrouter = 10.0.2.2\ndns = 10.0.2.3\n'
       'wifi = %s\nwifi_key = %s\nssh = %%s\n' % (SSID, KEY))
WPA = '/System/bin/wpa_cli -p /run/wpa_supplicant'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('net0: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def put(local, remote):
    with open(local, 'rb') as f:
        r = subprocess.run([base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                            '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                            '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                            'gate@127.0.0.1', 'cat > %s && chmod 755 %s' % (remote, remote)], stdin=f, capture_output=True)
    return r.returncode == 0


def admin(action, data=''):
    """one request to admind as the gate person (the Desktop's way): (exit code, answer)"""
    body = PW + '\n' + data
    r, out = base0.ssh("printf '%%s' '%s' | ~/admintest gate %s; echo \"rc=$?\"" % (body.replace("'", "'\\''"), action),
                       timeout=90)
    code = int(out.strip().rsplit('rc=', 1)[1]) if 'rc=' in out else -1
    return code, out


def banner(port):
    """what a TCP connection to 127.0.0.1:port (QEMU's forward) says first; b'' when nothing does"""
    try:
        with socket.create_connection(('127.0.0.1', port), timeout=5) as s:
            s.settimeout(8)
            try:
                return s.recv(64)
            except OSError:
                return b''
    except OSError:
        return b''


def init_lines(m):
    return '\n'.join(re.findall(r'^Gem-X INIT: .*$', m.text(), re.M))


def procs(name):
    # INIT's status, anyone's to ask: "NAME on PID STARTS" (/proc hides another's processes: hidepid)
    return "/System/libexec/init status | grep '^%s '" % name


def running(out):
    """procs()'s line: the server on, with a process"""
    m = re.search(r'^\S+ on (\d+) \d+$', out, re.M)
    return bool(m) and int(m.group(1)) > 0


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('net0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    ai = os.path.join(gemx.GEM, 'desktop', 'appinst')
    admintest = gemx.program([os.path.join(REPO, 'tests', 'gem', 'admintest.c'), os.path.join(ai, 'adminreq.c')],
                             os.path.join(OUT, 'admintest'), ['-ltos'], flags=gemx.gem_flags() + ['-I' + ai])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(os.path.join(base0.QEMU_DIR, 'share', 'edk2-i386-vars.fd'), os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = None
    try:
        # ---- 1. DHCP; the settings changed ----
        m = base0.Machine(disk, 61)
        up = m.wait_for(r'^Gem-X INIT: ready$', 180) and base0.ssh_ready()
        r, out = base0.ssh('grep -B1 "32 host LOCAL" /proc/net/fib_trie; ' + procs('dhcpcd'), timeout=30)
        check('1: no address in network.inf: eth0 10.0.2.15 by DHCP (dhcpcd)',
              up and '10.0.2.15' in out and running(out), out)
        ok = put(admintest, 'admintest')
        c1, o1 = admin('WRITE NETWORK.INF', INF % 'on')
        c2, o2 = admin('WRITE MODULES.INF', '; net0: QEMU\'s simulated radios\nmodules = mac80211_hwsim\n')
        check('1: network.inf (gatebox, 10.0.2.15/24, Wi-Fi %s) and modules.inf written through admind' % SSID,
              ok and c1 == 0 and c2 == 0, o1 + o2)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 2. the fixed address, Wi-Fi ----
        m = base0.Machine(disk, 62)
        up = m.wait_for(r'^Gem-X INIT: ready$', 180) and base0.ssh_ready()
        t = init_lines(m)
        check("2: INIT: the name, the hwsim radios, the fixed address, Wi-Fi %s on wlan0 and wlan1" % SSID,
              up and 'name gatebox; lo up' in t and re.search(r'^Gem-X INIT: module mac80211_hwsim$', t, re.M) and
              'address 10.0.2.15/24 on eth0, router 10.0.2.2' in t and
              'Wi-Fi %s on wlan0 and wlan1' % SSID in t, t[-900:])
        r, out = base0.ssh('cat /proc/sys/kernel/hostname; grep -B1 "32 host LOCAL" /proc/net/fib_trie; '
                           'grep "^eth0\t00000000\t0202000A" /proc/net/route; cat /etc/resolv.conf; ' + procs('dhcpcd'),
                           timeout=30)
        check('2: gatebox; eth0 10.0.2.15, the default route by 10.0.2.2, resolv.conf; dhcpcd on the radios alone',
              out.startswith('gatebox') and '10.0.2.15' in out and 'eth0\t00000000\t0202000A' in out and
              'nameserver 10.0.2.3' in out and running(out) and
              'DHCP on the radios alone: not on eth0' in init_lines(m), out)
        r, out = base0.ssh('curl -sS -o /dev/null -w "%{http_code}" https://curl.se/', timeout=90)
        check('2: an HTTPS request answered through the router and the name server (%s)' % out.strip(),
              out.strip() in ('200', '301', '302'), out)
        r, out = base0.ssh('ls -l /run/wpa_supplicant.conf; ls -ld /run/wpa_supplicant; cat /run/wpa_supplicant.conf; '
                           + procs('wpa_supplicant'), timeout=30)
        check("2: wpa_supplicant running; its configuration root's alone (unreadable to the person); its "
              "control folder wheel's",
              re.search(r'^-rw-------\s+1\s+root\s+root\s.*/run/wpa_supplicant\.conf', out, re.M) and 'Permission denied' in out
              and re.search(r'^drwxr[w-]x---\s+\d+\s+root\s+wheel', out, re.M) and running(out), out)
        # wlan1 an access point for GATENET (wpa_supplicant's AP mode), wlan0 joins it with INIT's configuration
        ap = ['remove_network all', 'add_network', 'set_network 0 ssid \'"%s"\'' % SSID, 'set_network 0 mode 2',
              'set_network 0 frequency 2412', 'set_network 0 key_mgmt WPA-PSK', 'set_network 0 proto RSN',
              'set_network 0 pairwise CCMP', 'set_network 0 group CCMP', 'set_network 0 psk \'"%s"\'' % KEY,
              'enable_network 0']
        r, out = base0.ssh('; '.join('%s -i wlan1 %s' % (WPA, a) for a in ap), timeout=60)
        check('2: wpa_cli as an admin: wlan1 an access point for %s (WPA2-PSK, CCMP)' % SSID,
              out.count('OK') >= 9 and 'FAIL' not in out, out)
        state = ''
        for _ in range(30):
            r, state = base0.ssh('%s -i wlan0 status' % WPA, timeout=30)
            if 'wpa_state=COMPLETED' in state:
                break
            time.sleep(2)
        check('2: wlan0 joined %s: wpa_state COMPLETED, WPA2-PSK, CCMP' % SSID,
              'wpa_state=COMPLETED' in state and 'ssid=%s' % SSID in state and 'key_mgmt=WPA2-PSK' in state and
              'pairwise_cipher=CCMP' in state, state)
        c, o = admin('WRITE NETWORK.INF', INF % 'off')
        check('2: network.inf: SSH turned off', c == 0, o)
        base0.ssh('poweroff')
        m.ended(90)
        m.kill()

        # ---- 3. SSH off ----
        m = base0.Machine(disk, 63)
        up = m.wait_for(r'^Gem-X INIT: ready$', 180)
        time.sleep(3)
        b = banner(base0.PORT)
        t = init_lines(m)
        check('3: SSH off: INIT says so, nothing answers on its port (%r)' % b[:20],
              up and re.search(r'; SSH off; ', t) and not b, t[-600:])
        m.kill()
    finally:
        if m:
            m.kill()
    print('net0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('net0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
