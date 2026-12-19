# gem0d.py - gate gem0d (X5d): windows, menus, forms, objects, programs started -- the bare-metal edition's G5
# suite (the NetBSD edition's N6d gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0d.py [DISK] [PART ...]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet.  The
# G5 programs (tests/g5) are built for GemX and copied to the first person's ~/g5 (G5DIR).  Each
# part runs as the bare-metal edition's G5 gate ran it: GEM.PRG /X with the theme the checks measure
# (tests/g5/gem.theme) and the part's programs, over SSH on a pty, its lines streamed into
# out\gem0d\PART.log; tests/qemu/qmpdrive.py follows that log and types, moves and clicks over
# QMP when a program asks (tests/qemu/g5-input.txt, the bare-metal edition's script).  A part passes when
# GEM.PRG ends with 0 and every check of its prints "ok" (the bare-metal edition's counts).  The parts: c
# objects and resources, d forms and alerts, e windows and the screen manager (WINDOWS and WINB),
# f menus and graf_* with the Calculator (/ACC), s shel_write and CH_EXIT, w window dialogs and
# list boxes, x the editor object, g the scrap, the file selector and the shell's calls, y
# MagiC's file selector and the font selector, p a touchpad (a uinput one, PADHELP's, made as root by
# doas before GEM.PRG starts; the program's "G5P: do ..." lines written to it): the pointer, two-finger
# scrolling, a two-finger click.
import os, re, shutil, subprocess, sys, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0d')
T = '/home/gate/g5'
PARTS = {   # name: (GEM.PRG's arguments, the checks' prefix, how many, the script's prefix)
    'c': ('%s/objects' % T, 'G5C', 18, None),
    'd': ('%s/forms' % T, 'G5D', 10, 'G5D'),
    'e': ('%s/windows %s/winb' % (T, T), 'G5E', 26, 'G5E'),
    'f': ('/ACC %s/menus' % T, 'G5F', 21, 'G5F'),
    's': ('%s/spawn' % T, 'G5S', 4, None),
    'w': ('%s/wdlg' % T, 'G5W', 13, 'G5W'),
    'x': ('%s/edit' % T, 'G5E4', 7, 'G5E4'),
    'g': ('%s/shell' % T, 'G5G', 15, 'G5G'),
    'y': ('%s/fslx' % T, 'G5X', 10, 'G5X'),
    'p': ('%s/touchpad' % T, 'G5P', 6, None),
}
PROGS = ['objects', 'forms', 'windows', 'winb', 'menus', 'spawn', 'wdlg', 'edit', 'shell', 'fslx', 'child', 'touchpad',
         'padhelp']
PAD_FIFO = '/run/gemx-touchpad'

checks = []


def check(name, ok, detail=''):
    checks.append(ok)
    print('gem0d: %-60s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail else ''))
    sys.stdout.flush()


def script_for(prefix, name):
    """g5-input.txt's steps for this part alone: a step belongs to the part whose prompt it last waited for"""
    out, cur = [], None
    for line in open(os.path.join(HERE, 'g5-input.txt'), encoding='utf-8'):
        m = re.match(r'wait \^(G5[A-Z0-9]+):', line)
        if m:
            cur = m.group(1)
        if cur == prefix:
            out.append(line)
            if line.startswith('type 7x6'):         # the Calculator's sum: its window, shot
                out.append('wait ^CALC: = 42$\n')
                out.append('dump ' + os.path.join(OUT, 'calc.ppm').replace(os.sep, '/') + '\n')
    path = os.path.join(OUT, name + '-input.txt')
    open(path, 'w', encoding='utf-8').write(''.join(out))
    return path if out else None


def run_part(m, name):
    args, prefix, count, sprefix = PARTS[name]
    log = os.path.join(OUT, name + '.log')
    open(log, 'w').close()
    cmd = ('cd %s && GEMTRACE_INPUT=1 /System/GEM/libexec/GEM.PRG /X /THEME:%s/gem.theme %s; echo "GEM.PRG ended with $?"'
           % (T, T, args))
    p = subprocess.Popen([base0.SSH, '-tt', '-p', str(base0.PORT), '-i', os.path.join(base0.OUT, 'gate_key'),
                          '-o', 'IdentitiesOnly=yes', '-o', 'UserKnownHostsFile=' + os.path.join(base0.OUT, 'known_hosts'),
                          '-o', 'StrictHostKeyChecking=accept-new', '-o', 'BatchMode=yes', '-o', 'LogLevel=ERROR',
                          'gate@127.0.0.1', cmd], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)

    def pump():
        with open(log, 'ab') as f:
            for chunk in iter(lambda: p.stdout.read1(4096), b''):
                f.write(chunk)
                f.flush()

    t = threading.Thread(target=pump, daemon=True)
    t.start()
    if name == 'p':                         # the touchpad's gestures, as the program asks for them
        def pad():
            done = 0
            while p.poll() is None:
                text = open(log, encoding='utf-8', errors='replace').read().replace('\r', '')
                asks = re.findall(r'^G5P: do (.+)$', text, re.M)
                for a in asks[done:]:
                    r, o = base0.ssh('echo "%s" > %s' % (a, PAD_FIFO), timeout=30)
                    print('  touchpad: %s (%d%s)' % (a, r, ': ' + o if o else ''))
                done = len(asks)
                time.sleep(0.3)
        threading.Thread(target=pad, daemon=True).start()
    drive = None
    script = script_for(sprefix, name) if sprefix else None
    if script:
        drive = subprocess.Popen([sys.executable, '-I', os.path.join(HERE, 'qmpdrive.py'),
                                  'tcp:127.0.0.1:%d' % m.qmp_port, log, script, '600'])
    try:
        p.wait(timeout=600)
    except subprocess.TimeoutExpired:
        p.kill()
    t.join(5)
    if drive:
        try:
            drive.wait(10)
        except subprocess.TimeoutExpired:
            drive.kill()
    text = open(log, encoding='utf-8', errors='replace').read().replace('\r', '')
    oks = len(re.findall(r'^%s ok: ' % prefix, text, re.M))
    fails = re.findall(r'^%s FAIL: .*$' % prefix, text, re.M)
    ended = re.search(r'GEM.PRG ended with (\d+)', text)
    return oks, count, fails, ended.group(1) if ended else None, text


def main(argv):
    src = argv[0] if argv and argv[0].endswith('.img') else os.path.join(base0.OUT, 'disk.img')
    names = [a for a in argv if a in PARTS] or list(PARTS)
    if not os.path.exists(src):
        sys.exit('gem0d: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    flags = gemx.gem_flags() + ['-I' + os.path.join(REPO, 'tests', 'g5'), '-DG5DIR="%s"' % T]
    progs = {n: gemx.program([os.path.join(REPO, 'tests', 'g5', n + '.c')], os.path.join(OUT, n), libs, flags=flags)
             for n in PROGS}
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 9, gem=True)
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        base0.ssh('mkdir -p ~/g5')
        ok = all(gem0a.put(p, 'g5/' + n) for n, p in progs.items())
        ok &= gem0a.put(os.path.join(REPO, 'tests', 'g5', 'gem.theme'), 'g5/gem.theme')
        subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tools', 'g5mkrsc.py'), OUT], check=True)
        for rsc in ('TEST.RSC', 'TESTPC.RSC'):     # tools/g5mkrsc.py's: an Atari's and a PC's
            ok &= gem0a.put(os.path.join(OUT, rsc), 'g5/' + rsc)
        check('the G5 programs, their theme and resources copied to ~/g5', ok)
        r, o = base0.ssh('echo "$PATH"; ls -l /System/GEM/bin/emucon')
        print('  a session: ' + ' | '.join(o.splitlines()))
        for name in names:
            if name == 'p':                     # the touchpad made, root's (doas), before GEM.PRG starts
                import usr0
                r, o = usr0.doas('doas %s/padhelp' % T)
                time.sleep(2)                   # (INIT gives its device to the console's owner)
                r2, o2 = base0.ssh('ls -l /dev/input; grep -l "GemX gate touchpad" /sys/class/input/event*/device/name')
                check('a touchpad made (uinput, doas)', r == 0 and 'padhelp: ready' in o and r2 == 0,
                      (o + ' | ' + o2).strip()[-300:])
            oks, count, fails, ended, text = run_part(m, name)
            for l in fails:
                print('  ' + l)
            check('part %s (%s): %d of %d checks, GEM.PRG ended with %s' % (name, PARTS[name][1], oks, count, ended),
                  oks == count and not fails and ended == '0', text[-400:] if ended != '0' or oks != count else '')
        calc = os.path.join(OUT, 'calc.ppm')
        if os.path.exists(calc):
            print('  the Calculator: %s' % base0.png_from_ppm(calc, os.path.join(OUT, 'calc.png')))
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0d: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0d: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
