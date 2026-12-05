# ax0.py - gate ax0 (X22a, D49): AESXCL on GemX -- AES-X's components over GemX's own AES, VDI and GEM.PRG
# (tools/aesxcl.py), by AES-X's own demos and checks
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\ax0.py [DISK] [-only NAME,...]
#
# A copy of the base0 disk (libaesxcl.so.0 in /System/GEM/lib: the gemx-aesxcl component) boots with a display.
# AESXCL's demos (out\gemx\aesxcl\demos, tools/aesxcl.py demos), lang/ and Unit1.dfm beside them, and the GEM
# resources of AES-X's spike/testdata/rsc (at tools/aesxcl.py's commit) go to the gate person's ~/axdemos.
# Each case of ax0cases.py (AES-X's spike/test.ps1, its Invoke-Case calls) runs its demo under
# GEM.PRG /X with AXTRACE=1, and its script is played as test.ps1's AESW_INJECT plays it on Windows:
#   wait:MS; key:SSAA[,MODS] (a PC scan code and its character; MODS 4 Control, 8 Alt, 1|2 Shift); type:TEXT;
#   clickw:X,Y, rclickw, downw, movew, upw (the pointer at the top window's work area's X,Y: the last
#   "AESXCL: form ... work X,Y ..." line of a form still open); shot:/wshot: (a screenshot); close (the top
#   window's closer, at its frame's top left).
# Then every expected line must be in the program's output (a line itself, or ~TEXT: a line holding TEXT), none
# of the absent ones, and the program must have ended ("GEM: ended").  Also: AESXCL's trace -- a form's line
# and its controls' lines, a menu bar's -- and a screenshot of each case in out\ax0.
import io, os, re, shutil, subprocess, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import pim0  # noqa: E402
import aesxcl  # noqa: E402
from ax0cases import CASES, COMMIT  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'ax0')
DEMOS = os.path.join(aesxcl.OUT, 'demos')
GEM = '/System/GEM/libexec/GEM.PRG'
T = '/home/gate/axdemos'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('ax0: %-100s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-900:]) if detail and not ok else ''))
    sys.stdout.flush()


# PC scan codes (test.ps1's key:SSAA) as QEMU's qcodes
SCAN = {0x01: 'esc', 0x0E: 'backspace', 0x0F: 'tab', 0x1C: 'ret', 0x39: 'spc', 0x3B: 'f1', 0x3C: 'f2', 0x3D: 'f3',
        0x3E: 'f4', 0x47: 'home', 0x48: 'up', 0x49: 'pgup', 0x4B: 'left', 0x4D: 'right', 0x4F: 'end', 0x50: 'down',
        0x51: 'pgdn', 0x52: 'insert', 0x53: 'delete'}
for i, c in enumerate('1234567890'):
    SCAN[0x02 + i] = c
for code, row in ((0x10, 'qwertyuiop'), (0x1E, 'asdfghjkl'), (0x2C, 'zxcvbnm')):
    for i, c in enumerate(row):
        SCAN[code + i] = c
SHIFTED = {'!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6', '&': '7', '*': '8', '(': '9', ')': '0',
           '_': 'minus', '+': 'equal', ':': 'semicolon', '"': 'apostrophe', '<': 'comma', '>': 'dot', '?': 'slash'}
PLAIN = {' ': 'spc', '-': 'minus', '=': 'equal', ';': 'semicolon', "'": 'apostrophe', ',': 'comma', '.': 'dot',
         '/': 'slash', '\\': 'backslash'}


def type_text(m, text):
    for ch in text:
        if ch.isalpha() and ch.isascii():
            m.keys('shift', ch.lower()) if ch.isupper() else m.keys(ch)
        elif ch.isdigit():
            m.keys(ch)
        elif ch in PLAIN:
            m.keys(PLAIN[ch])
        elif ch in SHIFTED:
            m.keys('shift', SHIFTED[ch])


def press(m, arg):
    code, _, mods = arg.partition(',')
    k = SCAN.get(int(code, 16) >> 8)
    if not k:
        return False
    mods = int(mods) if mods else 0
    m.keys(*([x for b, x in ((4, 'ctrl'), (8, 'alt'), (3, 'shift')) if mods & b] + [k]))
    return True


def log_text(log):
    r, text = base0.ssh('cat %s 2>/dev/null' % log, timeout=30)
    return text.replace('\r', '')


FORM = re.compile(r'^AESXCL: form (\S+) "(?:[^"\\]|\\.)*" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$',
                  re.M)


def top_form(text):
    """the top window: the last form line of a form not closed since -- (frame x, y, w, h), (work x, y)"""
    open_ = {}
    order = []
    for line in text.split('\n'):
        m = FORM.match(line)
        if m:
            name = m.group(1)
            open_[name] = tuple(int(v) for v in m.groups()[1:])
            if name in order:
                order.remove(name)
            order.append(name)
            continue
        m = re.match(r'^AESXCL: form (\S+) closed$', line)
        if m and m.group(1) in open_:
            del open_[m.group(1)]
            order.remove(m.group(1))
    if not order:
        return None
    v = open_[order[-1]]
    return v[0:4], v[4:6]


def wait_log(log, pattern, secs):
    text = ''
    for _ in range(int(secs * 2)):
        text = log_text(log)
        if re.search(pattern, text, re.M):
            return text
        time.sleep(0.5)
    return text


def shot(m, name):
    p = os.path.join(OUT, name + '.ppm')
    m.screendump(p)
    base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
    os.remove(p)


def gem_running():
    r, out = base0.ssh('for p in /proc/[0-9]*; do grep -qa "libexec/GEM[.]PRG" $p/cmdline 2>/dev/null && '
                       'echo ${p#/proc/}; done', timeout=30)
    return out.split()


def kill_gem():
    for pid in gem_running():
        base0.ssh('kill -9 %s 2>/dev/null' % pid, timeout=30)
    time.sleep(2)


def btn(m, down, button='left'):
    m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': button}}])
    time.sleep(0.15)


def play(m, case, log, unknown):
    """the case's script, step by step, as AESW_INJECT plays it on Windows"""
    n = 0
    for step in [s for s in case['script'].split(';') if s]:
        op, _, arg = step.partition(':')
        if op == 'wait':
            time.sleep(int(arg) / 1000.0 * 1.5 * base0.SLOW)
        elif op == 'key':
            if not press(m, arg):
                unknown.append(step)
        elif op == 'type':
            type_text(m, arg)
        elif op in ('clickw', 'rclickw', 'downw', 'movew', 'upw'):
            t = top_form(log_text(log))
            if not t:
                unknown.append(step + ' (no form open)')
                continue
            x, y = (int(v) for v in arg.split(','))
            x, y = t[1][0] + x, t[1][1] + y
            if op in ('clickw', 'rclickw'):
                m.pointer(x, y)
                time.sleep(0.3)
                button = 'left' if op == 'clickw' else 'right'
                btn(m, True, button)
                time.sleep(0.15)
                btn(m, False, button)
            else:
                m.pointer(x, y)
                if op == 'downw':
                    btn(m, True)
                elif op == 'upw':
                    btn(m, False)
        elif op in ('shot', 'wshot'):
            n += 1
            shot(m, '%s-%d' % (case['name'], n))
        elif op == 'close':
            t = top_form(log_text(log))
            if not t:
                unknown.append('close (no form open)')
                continue
            fx, fy = t[0][0], t[0][1]
            m.pointer(fx + 9, fy + 9, click='left')         # the closer: the title's first box (wframe.h, WF_BOX)
        else:
            unknown.append(step)
        time.sleep(0.15)


def run_case(m, case):
    name = case['name']
    log = '/tmp/ax0-%s.out' % name
    # (GEM.PRG /X takes a program's arguments as +ARG: gem/server/gem.c)
    args = ' '.join("'+%s'" % a.replace("'", "'\\''") for a in case['arg'])
    base0.ssh('rm -f %s; (cd %s && AXTRACE=1 %s /X ./%s %s) </dev/null >%s 2>&1 &' % (log, T, GEM, case['exe'], args, log),
              timeout=30)
    if case['script']:
        wait_log(log, r'^AESXCL: form \S+ ".*" at ', 40)
        time.sleep(1)
    unknown = []
    play(m, case, log, unknown)
    text = wait_log(log, r'^GEM: ended', 30)
    ended = re.search(r'^GEM: ended', text, re.M)
    if not ended:
        shot(m, name + '-stuck')
        kill_gem()
    else:
        shot(m, name)       # (the desktop after it: nothing left over)
    lines = text.split('\n')
    missing = [e for e in case['expect']
               if not any(l == e or (e.startswith('~') and e[1:] in l) for l in lines)]
    present = [a for a in case['absent'] if any(a in l for l in lines)]
    detail = ''
    if missing:
        detail += 'missing: ' + ' | '.join(missing) + '; '
    if present:
        detail += 'must not appear: ' + ' | '.join(present) + '; '
    if unknown:
        detail += 'steps not played: ' + ' | '.join(unknown) + '; '
    if not ended:
        detail += 'did not end; '
    io.open(os.path.join(OUT, name + '.out'), 'w', encoding='utf-8').write(text)
    check('%s (%s%s): %d expected lines' % (name, case['exe'], (' ' + ' '.join(case['arg'])) if case['arg'] else '',
                                           len(case['expect'])),
          ended and not missing and not present and not unknown, detail + 'output: ' + text[-400:])
    return text


def testdata():
    """AES-X's spike/testdata/rsc at the pinned commit: the GEM resources rsc.c reads"""
    d = os.path.join(OUT, 'testdata')
    if os.path.isdir(d):
        shutil.rmtree(d)
    os.makedirs(d)
    tar = os.path.join(OUT, 'rsc.tar')
    r = subprocess.run(['git', '-C', aesxcl.AX_REPO, 'archive', '--format=tar', '-o', tar, COMMIT, 'spike/testdata/rsc'],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('ax0: git archive of %s: %s' % (aesxcl.AX_REPO, r.stderr.strip()))
    with tarfile.open(tar) as t:
        t.extractall(d, filter='data')
    os.remove(tar)
    return os.path.join(d, 'spike', 'testdata', 'rsc')


def main(argv):
    only = None
    if '-only' in argv:
        i = argv.index('-only')
        only = argv[i + 1].split(',')
        argv = argv[:i] + argv[i + 2:]
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('ax0: no %s (tools\\mkdisk.py base0)' % src)
    if not os.path.exists(os.path.join(DEMOS, 'FORM1.PRG')):
        sys.exit('ax0: no %s (py -I tools\\aesxcl.py demos)' % DEMOS)
    if aesxcl.COMMIT != COMMIT:
        sys.exit('ax0: ax0cases.py is test.ps1 of %s, tools/aesxcl.py pins %s: take its cases again' % (COMMIT[:12],
                                                                                                      aesxcl.COMMIT[:12]))
    os.makedirs(OUT, exist_ok=True)
    rsc = testdata()
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 127, gem=True)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('ls -l /System/GEM/lib/libaesxcl.so.0 /System/GEM/lib/libaes.so.0', timeout=30)
        check('libaesxcl.so.0 beside libaes.so.0 in /System/GEM/lib', 'libaesxcl.so.0' in out and r == 0, out)
        ok = True
        for root, dirs, files in os.walk(DEMOS):
            sub = os.path.relpath(root, DEMOS).replace(os.sep, '/')
            for f in files:
                dst = T + ('' if sub == '.' else '/' + sub) + '/' + f
                base0.ssh('mkdir -p %s' % os.path.dirname(dst), timeout=30)
                ok = pim0.put(open(os.path.join(root, f), 'rb').read(), dst, '755' if f.endswith('.PRG') else '644') and ok
        base0.ssh('mkdir -p %s/rsc' % T, timeout=30)
        for f in os.listdir(rsc):
            ok = pim0.put(open(os.path.join(rsc, f), 'rb').read(), '%s/rsc/%s' % (T, f)) and ok
        check('the demos, lang/, Unit1.dfm and the resources in ~/axdemos', ok)
        r, out = base0.ssh('cd %s && ld=$(ls /System/lib/ld-musl-*.so.1) && for p in *.PRG; do '
                           'echo "$p $($ld --list ./$p 2>&1 | grep -c "not found")"; done' % T, timeout=60)
        check('every demo finds its libraries', r == 0 and not re.search(r' [1-9]', out), out)

        first = None
        for case in CASES:
            if only and case['name'] not in only:
                continue
            text = run_case(m, case)
            if first is None and re.search(r'^AESXCL: control ', text, re.M):
                first = text
        if first is not None:
            check("AESXCL's trace: a form's line, then its controls' lines (AXTRACE=1)",
                  FORM.search(first) and re.search(r'^AESXCL: control \S+\.\S+ T\w+ ', first, re.M), first[-500:])
    finally:
        m.kill()
    n = len(checks)
    bad = checks.count(False)
    print('ax0: %d of %d checks passed' % (n - bad, n))
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
