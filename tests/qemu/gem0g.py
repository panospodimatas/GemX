# gem0g.py - gate gem0g (X5g): the Console window, the person's shell on a terminal (the NetBSD edition's N6g
# gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0g.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, under GEM.PRG /X, Console.prg /T (/Applications/Console.axf) starts their
# shell, bash, as a login shell on a pseudo-terminal (openpty).  Typed over QMP:
#   - a command, its output drawn in the window (echo hi$((6*7)): hi42);
#   - the up arrow (ESC [ A): bash's history gives the command back;
#   - the terminal's size and TERM as bash sees them;
#   - xterm's character sets: ESC ( 0's line drawing, ESC ( B, SO and SI;
#   - the mouse's wheel in less: the Down key three times a notch;
# then File > New EmuCon Window from the Console's menu bar opens a second window with EmuCon,
# whose prompt is drawn; `exit` in each ends its program and closes its window, the last one GEM.PRG
# /X.  Then under the Desktop: the Console started from Applications' window and from the dock, five
# times, typed into (the command reaches bash), ended by exit or by its closer (the NetBSD edition's freeze of
# 2026-11-11).  Then Midnight Commander from Applications in a Console window: its panels, a double
# click entering a folder, F10.  A screenshot of the two windows is kept in out\gem0g.  (Root's prompt
# comes with an admin's shell.)
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0g')
GEM = '/System/GEM/libexec/GEM.PRG'
CONSOLE = '/Applications/Console.axf/Console.prg'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
EMUCON = '/System/GEM/bin/EmuCon'
BASH = '/System/bin/bash'
# the person's processes whose program ends so: their pids (no ps on the disks: /proc)
PIDS = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in *%s) echo ${p#/proc/};; esac; done'
KEYS = {' ': 'spc', '\r': 'ret', '.': 'dot', ',': 'comma', '-': 'minus', '=': 'equal', '/': 'slash',
        ';': 'semicolon', "'": 'apostrophe', '[': 'bracket_left', ']': 'bracket_right',
        '\\': 'backslash'}
SHIFTED = {':': 'semicolon', '_': 'minus', '+': 'equal', '?': 'slash', '|': 'backslash', '"': 'apostrophe',
           '!': '1', '@': '2', '#': '3', '$': '4', '%': '5', '^': '6', '&': '7', '*': '8', '(': '9', ')': '0',
           '<': 'comma', '>': 'dot', '{': 'bracket_left', '}': 'bracket_right'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0g: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def start(cmd, out):            # "cd /tmp;" not "cd /tmp &&" (gem0e.py says why)
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def wait_for(out, pattern, secs=60, count=1):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if len(re.findall(pattern, text, re.M)) >= count:
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)   # kept
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0g: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 13, gem=True)

    def dclick(x, y):
        m.pointer(x, y)
        time.sleep(0.2)                 # the move taken before the presses
        for _ in range(2):
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                time.sleep(0.03)

    def type_text(text):
        for ch in text:
            if ch.isalpha():
                keys = ['shift', ch.lower()] if ch.isupper() else [ch]
            elif ch.isdigit():
                keys = [ch]
            elif ch in KEYS:
                keys = [KEYS[ch]]
            else:
                keys = ['shift', SHIFTED[ch]]
            m.qmp('send-key', keys=[{'type': 'qcode', 'data': k} for k in keys], **{'hold-time': 40})
            time.sleep(0.12)

    def consoles():
        r, o = base0.ssh(PIDS % 'Console.prg', timeout=30)
        return len(o.split()) if r == 0 else -1

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)

        # bash's prompt, person@host:dir$ (/etc/profile's, a login shell's): the machine's own name
        r, host = base0.ssh('uname -n', timeout=30)
        host = host.strip().split('.')[0]
        r, login = base0.ssh('cd; bash -li -c \'printf "<%s>\\n" "${PS1@P}"\' 2>/dev/null', timeout=30)
        got = login.strip().split('\n')[-1]
        check("bash's prompt for a login shell: gate@%s:~$ (/etc/profile's)" % host,
              host and host != 'localhost' and got == '<gate@%s:~$ >' % host, got)

        out = '/tmp/con.out'
        start(('GEMTRACE_INPUT=1 ' if os.environ.get('GEM0G_TRACE') else '') + '%s /X %s +/T' % (GEM, CONSOLE), out)
        prompt = r'^CONSOLE: row \d+: gate@%s:\S*\$' % re.escape(host or 'gemx')
        text = wait_for(out, prompt)
        cells = re.search(r'^CONSOLE: cells at (\d+),(\d+), (\d+) by (\d+)', text, re.M)
        check("Console.prg: the person's shell, bash, its prompt drawn (gate@%s)" % host,
              re.search(prompt, text, re.M), text[-400:])
        time.sleep(1)
        m.pointer(int(cells.group(1)) + 100 if cells else 300, int(cells.group(2)) + 100 if cells else 200)
        type_text('echo hi$((6*7))\r')
        text = wait_for(out, r'^CONSOLE: row \d+: hi42$')
        check('a command typed, its output drawn (hi42)', re.search(r'^CONSOLE: row \d+: hi42$', text, re.M), text[-300:])
        m.keys('up')
        time.sleep(0.5)
        type_text('\r')
        text = wait_for(out, r'^CONSOLE: row \d+: hi42$', count=2)
        check("the up arrow: bash's history gave the command back",
              len(re.findall(r'^CONSOLE: row \d+: hi42$', text, re.M)) >= 2, text[-300:])
        type_text('echo $TERM $COLUMNS $LINES\r')
        size = '%s %s' % (cells.group(3), cells.group(4)) if cells else '80 24'
        text = wait_for(out, r'^CONSOLE: row \d+: xterm %s$' % size)
        check("TERM and the window's size as bash sees them (xterm %s)" % size,
              re.search(r'^CONSOLE: row \d+: xterm %s$' % size, text, re.M), text[-300:])
        # xterm's character sets (X28g): ESC ( 0 DEC's line drawing, ESC ( B ASCII again (a terminfo's sgr0, S-Lang's
        # on 32-bit ARM), SO/SI between G0 and G1 -- none of their letters drawn
        type_text("printf '\\033(0lqk\\033(B\\033[m=\\033)0\\016x\\017x\\033(B\\n'\r")
        text = wait_for(out, r'^CONSOLE: row \d+: \u250c\u2500\u2510=\u2502x$')
        check("xterm's character sets: DEC's lines, ASCII again, SO and SI (\u250c\u2500\u2510=\u2502x)",
              re.search(r'^CONSOLE: row \d+: \u250c\u2500\u2510=\u2502x$', text, re.M), text[-300:])

        # the mouse's wheel (WM_WHEEL, the console's window has no sliders): less on the alternate screen (1049), a notch
        # down -- three Down keys, xterm's alternateScroll -- its top line 1 then 4; q ends it
        def wheel(button):
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'button': button, 'down': down}}])
                time.sleep(0.2)
        type_text('seq 100 | less\r')
        text = wait_for(out, r'^CONSOLE: row 0: 1$')
        wheel('wheel-down')
        text = wait_for(out, r'^CONSOLE: row 0: 4$')
        check("the wheel in less (the alternate screen): a notch down, three lines (1 then 4 at the top)",
              re.search(r'^CONSOLE: row 0: 4$', text, re.M), text[-300:])
        type_text('q')

        # File > New EmuCon Window
        menu = dict((n, (int(x), int(y))) for n, x, y in re.findall(r'^CONSOLE: menu (\w+) at (\d+),(\d+)$', text, re.M))
        if 'file' in menu and 'emucon' in menu:
            m.pointer(*menu['file'])            # GEM's menus open under the mouse: no click on the title
            time.sleep(0.8)
            m.pointer(menu['file'][0], menu['emucon'][1])   # straight down the menu, then across
            time.sleep(0.3)
            m.pointer(*menu['emucon'])
            time.sleep(0.5)
            m.screendump(os.path.join(OUT, 'menu.ppm'))
            base0.png_from_ppm(os.path.join(OUT, 'menu.ppm'), os.path.join(OUT, 'menu.png'))
            m.pointer(*menu['emucon'], click='left')
        text = wait_for(out, r'^CONSOLE: row \d+: /\S*>')
        check("File > New EmuCon Window: a second window, EmuCon's prompt drawn",
              'CONSOLE: another window, ' + EMUCON in text and re.search(r'^CONSOLE: row \d+: /\S*>', text, re.M),
              text[-400:])
        time.sleep(1)
        m.screendump(os.path.join(OUT, 'console.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'console.ppm'), os.path.join(OUT, 'console.png'))
        type_text('exit\r')
        text = wait_for(out, r'^CONSOLE: ended, %s' % EMUCON)
        check('exit in EmuCon: its window closed', re.search(r'^CONSOLE: ended, %s' % EMUCON, text, re.M), text[-300:])
        time.sleep(1)
        type_text('exit\r')
        text = wait_for(out, r'^GEM: ended')
        check('exit in bash: its window closed, GEM.PRG /X ended',
              re.search(r'^CONSOLE: ended, %s, 0' % BASH, text, re.M) and re.search(r'^GEM: ended$', text, re.M),
              text[-400:])

        # the Console from the Desktop: from the Applications window and from the dock, typed into,
        # ended by exit and by its closer, again and again (the NetBSD edition's closer froze it once)
        desk = '/tmp/desk.out'
        start('%s /X %s +/T' % (GEM, DESKTOP), desk)
        text = wait_for(desk, r'^DESKTOP: \d+ icons, the dock', secs=90)
        time.sleep(2)
        icons = dict((n, (int(x), int(y))) for n, x, y in re.findall(r'^DESKTOP: icon (.+) at (\d+),(\d+)$', text, re.M))
        docks = re.findall(r'^DESKTOP: the dock at y (\d+):(.*)$', text, re.M)
        dock = (int(dict(re.findall(r'(\w+) (\d+)', docks[-1][1])).get('Console', 0)), int(docks[-1][0])) if docks else None
        con, items = None, []
        if 'Applications' in icons:
            dclick(*icons['Applications'])
            text = wait_for(desk, r'^DESKTOP: window \d+ opened: /Applications', secs=20)
            after = re.split(r'^DESKTOP: window \d+ opened: /Applications.*$', text, flags=re.M)[-1]
            items = re.findall(r'^DESKTOP: window \d+ item (.+) at (\d+),(\d+)$', after, re.M)
            con = next(((int(x), int(y)) for n, x, y in items if re.match('console', n, re.I)), None)
        check("the Desktop: Console.axf in Applications' window, the Console on the dock",
              con is not None and dock is not None and dock[0] > 0, text[-300:])
        closer = [None]

        def round_(k, how, where, end):
            if where is None:
                check('round %d: nowhere to start the Console' % k, False)
                return
            time.sleep(1.5)                     # the screen settled after the window before (a person's pace)
            if how == 'window':
                dclick(*where)
            else:
                m.pointer(*where)
                time.sleep(0.2)
                m.pointer(*where, click='left')
            up = False
            for _ in range(30):
                if consoles() == 1:
                    up = True
                    break
                time.sleep(0.5)
            if not closer[0]:
                w = re.findall(r'^CONSOLE: window at (\d+),(\d+)', wait_for(desk, r'^CONSOLE: window at', secs=10), re.M)
                closer[0] = (int(w[-1][0]) + 9, int(w[-1][1]) + 9) if w else None
            time.sleep(1.5)
            type_text('echo r%d > /tmp/r%d\r' % (k, k))
            got = False
            for _ in range(20):
                if base0.ssh('test -f /tmp/r%d && echo y' % k, timeout=20)[1].strip() == 'y':
                    got = True
                    break
                time.sleep(0.5)
            if end == 'closer' and closer[0]:
                m.pointer(*closer[0])
                time.sleep(0.2)
                m.pointer(*closer[0], click='left')
            else:
                type_text('exit\r')
            gone = False
            for _ in range(20):
                if consoles() == 0:
                    gone = True
                    break
                time.sleep(0.5)
            if not gone:
                for p in base0.ssh(PIDS % 'Console.prg', timeout=30)[1].split():
                    base0.ssh('cat /proc/%s/wchan; echo; kill -9 %s' % (p, p), timeout=20)
                time.sleep(2)
            check("the Console from %s: started, typed into, ended by %s (round %d)" % (
                "Applications' window" if how == 'window' else 'the dock', 'its closer' if end == 'closer' else 'exit', k),
                up and got and gone, 'started %s, the keys %s, ended %s' % (up, 'reached bash' if got else 'lost', gone))

        round_(1, 'dock', dock, 'exit')
        round_(2, 'window', con, 'closer')
        round_(3, 'window', con, 'exit')
        round_(4, 'window', con, 'closer')
        round_(5, 'dock', dock, 'closer')

        # Midnight Commander from Applications ("Midnight Commander.axf", kind = console): in a Console window,
        # its two panels drawn (UTF-8's lines), xterm's mouse reporting on, a double click entering a folder,
        # F10 ending it and the window closing (the NetBSD edition's gem0g, X6)
        mcx = next(((int(x), int(y)) for n, x, y in items if n == 'Midnight Commander.axf'), None)
        check("Applications: \"Midnight Commander.axf\"", mcx, ', '.join(n for n, x, y in items))

        def mc_text():
            t = wait_for(desk, r'^CONSOLE: window at', secs=5)
            return re.split(r'^CONSOLE: window at.*$', t, flags=re.M)[-1]
        if mcx:
            time.sleep(1.5)
            dclick(*mcx)
            up = any(consoles() == 1 or time.sleep(0.5) for _ in range(30))
            text = ''
            for _ in range(30):
                text = mc_text()
                if re.search(r'^CONSOLE: row \d+: .*Left.*File.*Command.*Options.*Right', text, re.M) and \
                        len(re.findall(r'┌', text)) >= 2:
                    break
                time.sleep(1)
            check("Midnight Commander from Applications: its menu bar and both panels drawn, UTF-8's lines",
                  up and re.search(r'Left.*File.*Command.*Options.*Right', text) and len(re.findall(r'┌', text)) >= 2
                  and 'Documents' in text, text[-500:])
            check("mc: xterm's mouse reporting on", re.search(r'^CONSOLE: mouse on', text, re.M), text[-300:])
            time.sleep(1)
            m.screendump(os.path.join(OUT, 'mc.ppm'))
            base0.png_from_ppm(os.path.join(OUT, 'mc.ppm'), os.path.join(OUT, 'mc.png'))
            cells = re.findall(r'^CONSOLE: cells at (\d+),(\d+), \d+ by \d+, each (\d+)x(\d+)',
                               wait_for(desk, 'x', secs=1), re.M)
            rows = dict((int(r), s) for r, s in re.findall(r'^CONSOLE: row (\d+): (.*)$', text, re.M))
            at = next(((r, s.index('Documents')) for r, s in sorted(rows.items()) if 'Documents' in s), None)
            entered = False
            if cells and at:
                cx, cy, cw, chh = (int(v) for v in cells[-1])
                # (twice at most: mc takes two clicks 250 ms apart at most as a double click, and an emulated
                # 32-bit ARM under TCG can be slower than that between them -- the first then selects, X18)
                for _ in range(2):
                    dclick(cx + (at[1] + 2) * cw + cw // 2, cy + at[0] * chh + chh // 2)
                    for _ in range(10):
                        if re.search(r'^CONSOLE: row \d+: .*(~/Documents|/home/gate/Documents)', mc_text(), re.M):
                            entered = True
                            break
                        time.sleep(1)
                    if entered:
                        break
            check('mc: a double click on Documents in the left panel entered it', entered, mc_text()[-400:])
            m.keys('f10')
            gone = False
            for k in range(20):
                if consoles() == 0:
                    gone = True
                    break
                if k == 6:
                    m.keys('ret')               # mc's "Do you really want to quit?", if it asks
                time.sleep(0.5)
            check('mc: F10 ended it, its window closed (kind = console)', gone, mc_text()[-300:])
        base0.ssh('for p in $(%s); do kill $p; done' % (PIDS % 'Desktop.prg'), timeout=30)
        wait_for(desk, r'^GEM: ended', secs=30)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0g: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0g: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
