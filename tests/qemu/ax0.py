# ax0.py - gate ax0 (X22a, D49): AESXCL on GemX -- AES-X's components over GemX's own AES, VDI and GEM.PRG
# (tools/aesxcl.py), by AES-X's own demos and checks
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\ax0.py [DISK] [-only NAME,...]
#   AX0_LIBS=1: the build's own libaesxcl.so.0 and libaxcode.so.0 (tools/aesxcl.py's lib, its OUT: a build apart's,
#   AESXCL_BUILD) in ~/axdemos/lib, the demos run with them (LD_LIBRARY_PATH) instead of the disk's
#
# A copy of the base0 disk (libaesxcl.so.0 in /System/GEM/lib: the gemx-aesxcl component) boots with a display.
# AESXCL's demos (out\gemx\aesxcl\demos, tools/aesxcl.py demos), lang/ and Unit1.dfm beside them, and the GEM
# resources of AES-X's spike/testdata/rsc (at tools/aesxcl.py's commit) go to the gate person's ~/axdemos.
# Each case of ax0cases.py (AES-X's spike/test.ps1, its Invoke-Case calls) runs its demo under
# GEM.PRG /X with AXTRACE=1, and its script is played as test.ps1's AESW_INJECT plays it on Windows:
#   wait:MS; key:SSAA[,MODS] (a PC scan code and its character; MODS 4 Control, 8 Alt, 1|2 Shift); type:TEXT;
#   clickw:X,Y, rclickw, downw, movew, upw (the pointer at the top window's work area's X,Y: the last
#   "AESXCL: form ... work X,Y ..." line of a form still open); shot:/wshot: (a screenshot); close (the top
#   window's closer, at its frame's top left); grow:DW,DH (its sizer, at the frame's bottom right, dragged);
#   menu:N (the title, then the item, by AXTRACE's "menu item N ... at ..., title ... at ..." line; a submenu's,
#   its ", via ... at ..." item rested on between);
#   pick:N (the popup's item, once its "popup item N ... at" line comes); dlg:N (the alert's button with
#   Windows's id N's word -- 1 OK, 2 Cancel, 6 Yes, 7 No -- by GEMTRACE=1's "AES: alert button" line; or, an
#   "AESXCL: dialog" line first -- GemX's colour, font, file dialogs -- Return for 1 and 6, Escape for 2 and 7);
#   file:NAME (after the next step opens the file selector: Escape, the name, Return);
#   &STEP (at the same moment as the step before it: the program stopped, SIGSTOP, while both are played).
# Then every expected line must be in the program's output (a line itself, or ~TEXT: a line holding TEXT), none
# of the absent ones, and the program must have ended ("GEM: ended").  Also: AESXCL's trace -- a form's line
# and its controls' lines, a menu bar's -- and a screenshot of each case in out\ax0; and print-gemx's page as the VDI
# queued it for a printer (out\ax0\print-gemx-page.png).
import io, os, re, shutil, subprocess, sys, tarfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402
import pim0  # noqa: E402
import aesxcl  # noqa: E402
import pwg  # noqa: E402
from ax0cases import CASES, COMMIT  # noqa: E402

# where GemX's window differs from the other systems' (AES-X's Linux, web and Atari tests run ax0cases.py too): a form's
# status bar is in the window's frame, under its sliders (WF_STATUSBAR), so the code editor above it has both, and its
# vertical one is 18 pixels further right
for _c in CASES:
    if _c['name'] == 'code-wbar':
        assert 'clickw:648,300' in _c['script']
        _c['script'] = _c['script'].replace('clickw:648,300', 'clickw:667,300')
        _c['absent'] = [a for a in _c['absent'] if a != "takes the window's horizontal slider"]
        _c['expect'] = ["~takes the window's horizontal slider"] + _c['expect']

OUT = os.path.join(os.path.dirname(base0.OUT), 'ax0')
DEMOS = os.path.join(aesxcl.OUT, 'demos')
GEM = '/System/GEM/libexec/GEM.PRG'
T = '/home/gate/axdemos'
LIBS = os.path.join(aesxcl.OUT, 'lib')
PRINTERS = b'''default = Office

[Office]
uri = ipp://10.0.2.2:9/ipp/print
pdl = pwg
dpi = 300
color = 1
duplex = 1
media = iso_a4_210x297mm
media_default = iso_a4_210x297mm
'''
CODE_C = b'int x;\nint main(void) { return x; }\n'     # (code-edit's file: test.ps1's t-code.c)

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


MENU = re.compile(r'^AESXCL: menu item (\d+) "(?:[^"\\]|\\.)*" at (-?\d+),(-?\d+) (\d+)x(\d+), '
                  r'title "(?:[^"\\]|\\.)*" at (-?\d+),(-?\d+) (\d+)x(\d+)'
                  r'(?:, via "(?:[^"\\]|\\.)*" at (-?\d+),(-?\d+) (\d+)x(\d+))?$', re.M)     # (via: a submenu's item)
POPUP = r'^AESXCL: popup item %s "(?:[^"\\]|\\.)*" at (-?\d+),(-?\d+) (\d+)x(\d+)$'
ALERT = r'^AES: alert button \d+ "%s" at (-?\d+),(-?\d+) (\d+)x(\d+)$'
DIALOG = r'^AESXCL: dialog \S+ (\w+)$'      # GemX's colour, font, file dialogs: its AES's forms, not alerts
DLG = {'1': 'OK', '2': 'Cancel', '6': 'Yes', '7': 'No'}       # Windows's button ids, as test.ps1's dlg:N
BAR = re.compile(r'^AESXCL: menu bar "((?:[^"\\]|\\.)*)"((?: "(?:[^"\\]|\\.)*")*)$', re.M)
TITLE = re.compile(r'^AESXCL: menu item \d+ "(?:[^"\\]|\\.)*" at -?\d+,-?\d+ \d+x\d+, '
                   r'title "((?:[^"\\]|\\.)*)" at (-?\d+),-?\d+ (\d+)x\d+', re.M)


def bar_order(text):
    """GEM's bar (GemX's D83): the program's menu first -- its name, About, Quit; or the main menu's first item when
    that is the program's own ("menu program own": a GEM resource's Desk, NetSurf's "NetSurf") -- then the main menu's
    titles, each a menu of its own to the right of it (AESXCL's ax_menu.c: File not taken for the program's).
    None: no main menu; else (ok, detail)"""
    bars = BAR.findall(text)
    if not bars:
        return None
    prog, rest = bars[-1]
    mains = re.findall(r'"((?:[^"\\]|\\.)*)"', rest)
    titles = {}
    for name, x, w in TITLE.findall(text):
        titles[name] = (int(x), int(w))
    own = re.findall(r'^AESXCL: menu program own "((?:[^"\\]|\\.)*)"$', text, re.M)
    if own:                                 # the main menu's first item the program's: a resource's Desk, NetSurf's
        p = titles.get(own[-1])
        mains = [n for n in mains if n != own[-1]]
        if p is None:
            return (not [n for n in mains if n in titles and titles[n][0] < 8],
                    'the program\'s own %s (no items); titles %s' % (own[-1], titles))
    else:
        p = next((titles[n] for n in titles if n.lower() == prog.lower()), None)
    if p is None:
        return False, 'no item of the program\'s menu "%s" (titles %s)' % (prog, sorted(titles))
    # (to its right, in order: the server renames the first title to the program's name and writes the titles'
    # places back, not that title's width -- a GEM resource's "Desk" wider than "Rsc")
    xs = [titles[n][0] for n in mains if n in titles]
    wrong = [n for n in mains if n in titles and titles[n][0] <= p[0]] + (['order'] if xs != sorted(xs) else [])
    seen = [n for n in mains if n in titles]
    return (not wrong,          # (a title with no items has no line to place it: lang's View)
            'program %s at %s; main %s, placed %s; titles %s' % (prog, p, mains, seen, titles))


def click_box(m, x, y, w, h, button='left'):
    m.pointer(x + w // 2, y + h // 2)
    time.sleep(0.3)
    btn(m, True, button)
    time.sleep(0.15)
    btn(m, False, button)


def pending_pattern(p):
    return POPUP % p['arg'] if p['op'] == 'pick' else ALERT % re.escape(DLG.get(p['arg'], '?'))


def arm(log, op, arg):
    """pick:N, dlg:N and file:NAME wait for what they answer: a popup's, an alert's lines new since now, or the
    step after (the one that opens the file selector)"""
    p = {'op': op, 'arg': arg, 'after': 0}
    if op != 'file':
        text = log_text(log)
        p['seen'] = len(re.findall(pending_pattern(p), text, re.M | re.I))
        p['dialogs'] = len(re.findall(DIALOG, text, re.M))
    return p


def resolve(m, log, pending, secs):
    """answer the pending steps whose box is up (secs: how long to look for each)"""
    for p in list(pending):
        if p['op'] == 'file':
            if p['after'] < 1:
                continue
            time.sleep(2 * base0.SLOW)                       # the selector open, in its name field (FS_SEL)
            m.keys('esc')
            time.sleep(0.2)
            type_text(m, p['arg'])
            time.sleep(0.2)
            m.keys('ret')
            pending.remove(p)
            continue
        pat = pending_pattern(p)
        for _ in range(max(1, int(secs * 2))):
            text = log_text(log)
            hits = re.findall(pat, text, re.M | re.I)
            if len(hits) > p['seen']:
                click_box(m, *(int(v) for v in hits[-1]))
                pending.remove(p)
                break
            if p['op'] == 'dlg' and len(re.findall(DIALOG, text, re.M)) > p['dialogs']:
                time.sleep(2 * base0.SLOW)                   # (the dialog up: its default button OK)
                m.keys('ret' if p['arg'] in ('1', '6') else 'esc')
                pending.remove(p)
                break
            if secs:
                time.sleep(0.5)


def play(m, case, log, unknown):
    """the case's script, step by step, as AESW_INJECT plays it on Windows"""
    n = 0
    pending = []
    steps = [s for s in case['script'].split(';') if s]
    pid = ''
    for i, step in enumerate(steps):
        together = i + 1 < len(steps) and steps[i + 1].startswith('&')
        if together and not pid:
            time.sleep(1 * base0.SLOW)                      # (its drawing done: stopped in it, it holds the screen)
            pid = ' '.join(base0.ssh("pgrep -f '^\\./%s'" % case['exe'], timeout=30)[1].split())
            if not pid:
                unknown.append(step + ' (no process to stop)')
            else:
                base0.ssh('kill -STOP ' + pid, timeout=30)
        elif pid and not step.startswith('&'):
            base0.ssh('kill -CONT ' + pid, timeout=30)
            pid = ''
            time.sleep(1 * base0.SLOW)
        step = step.lstrip('&')
        op, _, arg = step.partition(':')
        if op in ('pick', 'dlg', 'file'):
            pending.append(arm(log, op, arg))
            resolve(m, log, pending, 0)
            continue
        if op == 'menu':
            hits = [h for h in MENU.findall(log_text(log)) if h[0] == arg]
            if not hits:
                unknown.append(step + ' (no menu item line)')
                continue
            v = [int(x) for x in hits[-1][1:9]]
            click_box(m, *v[4:8])                           # the title: its menu drops
            time.sleep(0.6)
            if hits[-1][9]:                                 # a submenu's item: its item rested on, the submenu opens
                via = [int(x) for x in hits[-1][9:13]]
                m.pointer(via[0] + via[2] // 2, via[1] + via[3] // 2)
                time.sleep(0.6)
            click_box(m, *v[0:4])                           # the item
        elif op == 'grow':
            t = top_form(log_text(log))
            if not t:
                unknown.append(step + ' (no form open)')
                continue
            fx, fy, fw, fh = t[0]
            dw, dh = (int(v) for v in arg.split(','))
            x, y = fx + fw - 4, fy + fh - 4                  # the sizer, at the frame's bottom right
            m.pointer(x, y)
            time.sleep(0.3)
            btn(m, True)
            for k in range(1, 6):
                m.pointer(x + dw * k // 5, y + dh * k // 5)
                time.sleep(0.1)
            btn(m, False)
        elif op == 'wait':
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
        for p in pending:
            p['after'] += 1
        if pending:
            resolve(m, log, pending, 3)
    if pid:
        base0.ssh('kill -CONT ' + pid, timeout=30)
    if pending:
        resolve(m, log, pending, 10)
    unknown.extend('%s:%s (nothing to answer)' % (p['op'], p['arg']) for p in pending)


def libs_env():
    return 'LD_LIBRARY_PATH=%s/lib ' % T if os.environ.get('AX0_LIBS') else ''


def run_case(m, case):
    name = case['name']
    log = '/tmp/ax0-%s.out' % name
    # (GEM.PRG /X takes a program's arguments as +ARG: gem/server/gem.c)
    args = ' '.join("'+%s'" % a.replace("'", "'\\''") for a in case['arg'])
    env = libs_env() + 'AXTRACE=1' + (' GEMTRACE=1' if 'dlg:' in case['script'] else '')    # (the alert's buttons: dlg:N)
    base0.ssh('rm -f %s; (cd %s && %s %s /X ./%s %s) </dev/null >%s 2>&1 &' % (log, T, env, GEM, case['exe'], args, log),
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


def names_files():
    """cfdemo.rsc's binary names files as test.ps1 makes them (ORCS's readers' layouts): .HRD, .DEF, .DFN"""
    names = [(0, -1, 2, 'MENUTREE'), (1, -1, 3, 'ABOUT'), (2, -1, 3, 'OBJDIAL'), (2, 4, 0, 'RADIO1'),
             (2, 5, 0, 'RADIO2'), (2, 7, 0, 'CHECKBUT'), (2, 8, 0, 'EXITBUT'), (2, 14, 0, 'EDIT1')]
    out = {}
    b = bytearray((0, 1, 0, 1, 0, 1, 0, 0))
    for tree, ob, kind, name in names:
        k = 5 if ob >= 0 else 1 if kind == 2 else 0
        b += bytes((k, 0, 0, tree, 0, max(ob, 0))) + name.encode('ascii') + b'\0'
    out['hrd'] = bytes(b + bytes((6, 0, 0, 0, 0, 0, 0)))
    for fmt in ('def', 'dfn'):
        b = bytearray()
        for tree, ob, kind, name in names:
            t = ob < 0
            if fmt == 'def':
                r = (0, len(names), 0, 0, 0 if t else tree, tree if t else ob, 0 if t else 1, kind if t else 0)
            else:
                r = (len(names), 0, tree if t else ob, 0 if t else tree, kind if t else 0, 0 if t else 1)
            b += bytes(r) + name.encode('ascii')[:8].ljust(8, b'\0')
        out[fmt] = bytes(b)
    return out


def printer(m):
    """print-gemx's printer, Office (PWG raster), the machine's default; the queue's FIFO held open, as a running PRINTD
    has it: the VDI starts none, the job stays"""
    ok = pim0.put(PRINTERS, '/var/db/gem/printers/PRINTERS.INF')
    r, out = base0.ssh('cd /var/spool/gem && rm -f J*; [ -p PRINTD.FIFO ] || mkfifo -m 600 PRINTD.FIFO; '
                       '(exec 3<>PRINTD.FIFO; echo $$ >/tmp/ax0-fifo; exec sleep 600) </dev/null >/dev/null 2>&1 & sleep 1; '
                       'ls -l /var/spool/gem', timeout=30)
    check("print-gemx: a printer, Office, set and its queue held", ok and r == 0 and 'PRINTD.FIFO' in out, out)


def printed(m):
    """print-gemx's job as the VDI queued it: Office's, across, two copies, both sides; its page A4 at 300 dpi, "Office"
    at its top left -- on the raster, a quarter turned to the left, at the bottom left -- and nothing else"""
    r, job = base0.ssh('cat /var/spool/gem/J*.JOB', timeout=30)
    want = ('printer = Office', 'title = A job', 'format = pwg', 'pages = 1', 'copies = 2', 'sides = two-sided-long-edge',
            'color = 1', 'media = iso_a4_210x297mm', 'dpi = 300', 'orientation = landscape')
    lines = job.replace('\r', '').split('\n')
    check("print-gemx: the job in the VDI's queue: Office, A4 across, two copies, both sides",
          not [w for w in want if w not in lines], 'missing %s; %s' % ([w for w in want if w not in lines], job))
    r, b64 = base0.ssh('base64 /var/spool/gem/J*.PWG', timeout=60)
    detail = ''
    try:
        import base64
        ps = pwg.pages(base64.b64decode(b64))
        hd, w, h, bpp, rows = ps[0]
        pwg.png(os.path.join(OUT, 'print-gemx-page.png'), w, h, bpp, rows)
        ink = [(x, y) for y, row in enumerate(rows) if row.count(255) != len(row)
               for x in range(w) if sum(row[x * bpp:x * bpp + bpp]) < 128 * bpp]
        box = (min(x for x, _ in ink), min(y for _, y in ink), max(x for x, _ in ink), max(y for _, y in ink))
        detail = '%d pages, %dx%d, ink %s, %d pixels' % (len(ps), w, h, box, len(ink))
        ok = len(ps) == 1 and (w, h, hd['hdpi']) == (2480, 3508, 300) and 70 <= box[0] < box[2] < 180 and \
            3150 < box[1] < box[3] <= 3440 and len(ink) > 300
    except Exception as e:                          # noqa: BLE001
        ok, detail = False, repr(e) + ' ' + detail + ' ' + b64[:200]
    check('print-gemx: its page, A4 at 300 dpi, "Office" at its top left and nothing else', ok, detail)
    base0.ssh('kill $(cat /tmp/ax0-fifo); rm -f /var/spool/gem/J* /var/db/gem/printers/PRINTERS.INF', timeout=30)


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
        cfdemo = open(os.path.join(rsc, 'cfdemo.rsc'), 'rb').read()
        for fmt, data in names_files().items():
            base0.ssh('mkdir -p %s/rscnames/%s' % (T, fmt), timeout=30)
            ok = pim0.put(cfdemo, '%s/rscnames/%s/names.rsc' % (T, fmt)) and ok
            ok = pim0.put(data, '%s/rscnames/%s/names.%s' % (T, fmt, fmt)) and ok
        ok = pim0.put(b'[ax0]\nfile=win.ini\n', '%s/win.ini' % T) and ok     # (dates-dialogs's file:win.ini)
        ok = pim0.put(CODE_C, '%s/t-code.c' % T) and ok
        if os.environ.get('AX0_LIBS'):
            base0.ssh('mkdir -p %s/lib' % T, timeout=30)
            for f in ('libaesxcl.so.0', 'libaxcode.so.0'):
                if os.path.exists(os.path.join(LIBS, f)):
                    ok = pim0.put(open(os.path.join(LIBS, f), 'rb').read(), '%s/lib/%s' % (T, f), '755') and ok
        check('the demos, lang/, Unit1.dfm, the resources, the names files, win.ini and t-code.c in ~/axdemos%s' %
              (', the build\'s libraries in ~/axdemos/lib' if os.environ.get('AX0_LIBS') else ''), ok)
        r, out = base0.ssh('cd %s && ld=$(ls /System/lib/ld-musl-*.so.1) && for p in *.PRG; do '
                           'echo "$p $(%s$ld --list ./$p 2>&1 | grep -c "not found")"; done' % (T, libs_env()), timeout=60)
        check('every demo finds its libraries', r == 0 and not re.search(r' [1-9]', out), out)

        first = None
        for case in CASES:
            if only and case['name'] not in only:
                continue
            if case['name'] == 'print-gemx':
                printer(m)
            text = run_case(m, case)
            if case['name'] == 'print-gemx':
                printed(m)
            if case['name'] == 'code-edit':          # (test.ps1's code-saved: the file as TCodeEdit saved it)
                r, out = base0.ssh('head -n 1 %s/t-code.c' % T, timeout=30)
                check('code-saved: t-code.c saved by TCodeEdit, its first line "int x;// hi"',
                      r == 0 and out.strip() == 'int x;// hi', out)
            if first is None and re.search(r'^AESXCL: control ', text, re.M):
                first = text
            order = bar_order(text)
            if order is not None:
                check("%s: the bar the program's menu first, then the main menu's (%s)" % (case['name'],
                      ', '.join(re.findall(r'"((?:[^"\\]|\\.)*)"', BAR.findall(text)[-1][1]))), order[0], order[1])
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
