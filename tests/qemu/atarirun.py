# atarirun.py - Atari programs tried by hand on GemX: a QEMU session on out\atari\disk.img (atarihdd.py's), kept
# between calls, its screen, keys and mouse
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\atarirun.py up                  boot the disk with a display (its own folder and SSH port)
#   py -I tests\qemu\atarirun.py run 'C:\SYSINFO.PRG' [ARGS]   GEM.PRG /X the program, in its folder (C:'s name, or
#                                                    a path under ~/Atari); GEM68TRACE=1 in the environment traces it
#   py -I tests\qemu\atarirun.py tos 'C:\SYSINFO.PRG'   a TOS program in the Console's window (/W), as the Desktop
#                                                    starts a .TOS: its text where it can be seen
#   py -I tests\qemu\atarirun.py desk                GEM.PRG /X the Desktop instead
#   py -I tests\qemu\atarirun.py shot NAME           the screen as out\atari\NAME.png
#   py -I tests\qemu\atarirun.py zoom NAME X Y W H [K]   that part of the screen K times bigger (4)
#   py -I tests\qemu\atarirun.py put LOCAL REMOTE [MODE]   a file of the build's into the session (a GEM68.PRG to try
#                                                    beside GEM.PRG; from Git Bash with MSYS_NO_PATHCONV=1)
#   py -I tests\qemu\atarirun.py keys K [K ...]      keys, each a QEMU key name or a combination ctrl-q; "text:abc" types
#   py -I tests\qemu\atarirun.py click X Y [right]   a click at X, Y (1024x768); dclick X Y a double click
#   py -I tests\qemu\atarirun.py log                 what GEM.PRG and the program said (/tmp/atarirun.out)
#   py -I tests\qemu\atarirun.py ssh CMD             a command as the gate person
#   py -I tests\qemu\atarirun.py stop                GEM.PRG and the program ended
#   py -I tests\qemu\atarirun.py down                GemX powered off
# The session's QMP port is kept in out\atari\session.json.
import json, os, re, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'atari')
DISK = os.path.join(OUT, 'disk.img')
SESSION = os.path.join(OUT, 'session.json')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
CONSOLE = '/Applications/Console.axf/Console.prg'
LOG = '/tmp/atarirun.out'
ATARI = '/home/gate/Atari'
base0.OUT, base0.PORT = OUT, base0.PORT + 5         # (atarihdd.py's: beside a gate)


def machine():
    """the running session's machine (its QMP port), without starting one"""
    s = json.load(open(SESSION))
    m = base0.Machine.__new__(base0.Machine)
    m.qmp_port, m.qmp_sock, m.qmp_file, m.log, m.p = s['qmp'], None, None, os.path.join(OUT, 'serial1.log'), None
    return m


def linux_path(name):
    """C:\\A\\B.PRG (or A/B.PRG) as its path under ~/Atari"""
    n = name.replace('\\', '/')
    if re.match(r'^[A-Za-z]:', n):
        n = n[2:]
    return ATARI + '/' + n.lstrip('/')


def stop():
    base0.ssh("for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in *GEM.PRG|*GEM68.PRG|*Desktop.prg) "
              "kill ${p#/proc/};; esac; done; sleep 1; for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in "
              "*GEM.PRG|*GEM68.PRG|*Desktop.prg) kill -9 ${p#/proc/};; esac; done; true", timeout=30)


def main(argv):
    if not argv:
        sys.exit(__doc__ if __doc__ else 'atarirun: up | run PROG | desk | shot NAME | keys .. | click X Y | log | stop | down')
    cmd, a = argv[0], argv[1:]
    if cmd == 'up':
        if not os.path.exists(DISK):
            sys.exit('atarirun: no %s (atarihdd.py)' % DISK)
        if os.path.exists(os.path.join(OUT, 'known_hosts')):
            os.remove(os.path.join(OUT, 'known_hosts'))
        m = base0.Machine(DISK, 1, gem=True)
        json.dump({'qmp': m.qmp_port, 'pid': m.p.pid}, open(SESSION, 'w'))
        ok = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        m.pointer(40, 40)                   # (the tablet's first event)
        print('atarirun: up' if ok else 'atarirun: GemX did not come up')
        return 0 if ok else 1
    if cmd in ('run', 'desk', 'tos'):
        stop()
        trace = ('GEM68TRACE=1 ' if os.environ.get('GEM68TRACE') else '')
        if cmd == 'desk':
            line = '%s /X %s' % (GEM, DESKTOP)
            where = ATARI
        elif cmd == 'tos':                  # a TOS program's text: in the Console's window, as the Desktop runs a .TOS
            prog = linux_path(a[0])
            where = os.path.dirname(prog)
            line = "%s /X %s +/W '+%s'%s" % (GEM, CONSOLE, prog, ''.join(" '+%s'" % x for x in a[1:]))
        else:
            prog = linux_path(a[0])
            where = os.path.dirname(prog)
            line = "%s /X '%s'%s" % (GEM, prog, ''.join(" '+%s'" % x for x in a[1:]))
        base0.ssh("cd '%s'; (%s%s > %s 2>&1) </dev/null >/dev/null 2>&1 &" % (where, trace, line, LOG), timeout=30)
        time.sleep(6)
        print(base0.ssh('cat %s' % LOG, timeout=30)[1][-2000:])
        return 0
    if cmd == 'shot':
        m = machine()
        p = os.path.join(OUT, a[0] + '.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, a[0] + '.png'))
        os.remove(p)
        print(os.path.join(OUT, a[0] + '.png'))
        return 0
    if cmd == 'zoom':                       # zoom NAME X Y W H [SCALE]: a part of the screen, enlarged
        m = machine()
        x0, y0, w, h = (int(v) for v in a[1:5])
        k = int(a[5]) if len(a) > 5 else 4
        p = os.path.join(OUT, a[0] + '.full.ppm')
        m.screendump(p)
        _, _, px = base0.ppm(p)
        rows = bytearray()
        for y in range(h * k):
            for x in range(w * k):
                rows += bytes(px(x0 + x // k, y0 + y // k))
        q = os.path.join(OUT, a[0] + '.ppm')
        with open(q, 'wb') as f:
            f.write(b'P6\n%d %d\n255\n' % (w * k, h * k) + bytes(rows))
        base0.png_from_ppm(q, os.path.join(OUT, a[0] + '.png'))
        os.remove(p), os.remove(q)
        print(os.path.join(OUT, a[0] + '.png'))
        return 0
    if cmd == 'keys':
        m = machine()
        for k in a:
            if k.startswith('text:'):
                plain = {' ': 'spc', '.': 'dot', '-': 'minus', '/': 'slash', '\\': 'backslash', ',': 'comma',
                         ';': 'semicolon', '=': 'equal', "'": 'apostrophe'}
                shifted = {':': 'semicolon', '_': 'minus', '"': 'apostrophe', '!': '1', '?': 'slash', '*': '8'}
                for c in k[5:]:
                    if c.isupper():
                        m.keys('shift', c.lower())
                    elif c in shifted:
                        m.keys('shift', shifted[c])
                    else:
                        m.keys(plain.get(c, c))
                    time.sleep(0.05)
            else:
                m.keys(*k.split('-'))
            time.sleep(0.2)
        return 0
    if cmd in ('click', 'dclick'):
        m = machine()
        x, y = int(a[0]), int(a[1])
        button = a[2] if len(a) > 2 else 'left'
        m.pointer(x, y)
        time.sleep(0.1)
        for _ in range(2 if cmd == 'dclick' else 1):
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': button}}])
                time.sleep(0.05)
        return 0
    if cmd == 'log':
        print(base0.ssh('cat %s' % LOG, timeout=30)[1][-4000:])
        return 0
    if cmd == 'ssh':
        print(base0.ssh(' '.join(a), timeout=120)[1])
        return 0
    if cmd == 'put':                        # put LOCAL REMOTE [MODE]: a file of the build's into the session (a library to try)
        import subprocess
        args = [base0.SSH, '-p', str(base0.PORT), '-i', os.path.join(OUT, 'gate_key'), '-o', 'IdentitiesOnly=yes',
                '-o', 'UserKnownHostsFile=' + os.path.join(OUT, 'known_hosts').replace(os.sep, '/'),
                '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR', 'gate@127.0.0.1',
                "mkdir -p \"$(dirname '%s')\" && cat > '%s' && chmod %s '%s'" % (a[1], a[1], a[2] if len(a) > 2 else '755', a[1])]
        r = subprocess.run(args, input=open(a[0], 'rb').read(), capture_output=True)
        print('put' if r.returncode == 0 else r.stderr.decode()[-400:])
        return r.returncode
    if cmd == 'stop':
        stop()
        return 0
    if cmd == 'down':
        base0.ssh('sync; poweroff', timeout=30)
        time.sleep(10)
        s = json.load(open(SESSION))
        os.system('taskkill /PID %d /F >NUL 2>&1' % s['pid'])
        os.remove(SESSION)
        return 0
    sys.exit('atarirun: %s?' % cmd)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
