# app14.py - gate app14 (X22): Notepad on AESXCL -- Scintilla in an AESXCL paint box (nap0's Notepad part, which
# was the old toolkit's)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\app14.py [DISK]
#
# A copy of the base0 disk boots with a display.  As the gate person, over SSH and at the keyboard, Notepad under
# GEM.PRG /X (base0.app_prg: with AXAPPS, tools/axapps.py's build since the disk), AXTRACE and GEMTRACE_MENU set:
#   - a file named on its command line opened; its menus in GEM's bar under its name;
#   - Ctrl+End and words typed: the text drawn in its paint box (the screenshot's dark pixels there); Ctrl+S saved
#     them (read over SSH);
#   - the mouse: a click at the end of the first line, words typed, Ctrl+S: they are there;
#   - the keys in their order when it is busy (stopped, SIGSTOP, while they come): letters, Ctrl+S, a letter more; letters
#     and File > Save by the mouse; letters and the window's closer (it asks: the letters are changes); letters, a click
#     elsewhere, a letter; and not busy, a letter, then Ctrl+S, right after a click (within the double click's time);
#   - the caret where it was after that question's Cancel, and after Ctrl+Tab with one document;
#   - Ctrl+Q ends it;
#   - its encodings (D33, as Notepad++): a file remembered as CP737 and one in ~/Atari in the Atari ST's set opened
#     in them; Encoding > Convert to > UTF-8 and Ctrl+S (the file read back); Ctrl+Tab, Encoding > Show as > PC 437,
#     remembered (GEM.PRG's GEMTRACE_MENU: the titles' and the rows' places).
#   - the window's own sliders (AESXCL's ax_form_scrollbar, Scintilla's view on them; no TScrollBars of its own): a
#     long file; the window's down arrow a line, its track a page, its slider dragged to the foot (the last lines),
#     its right arrow across the long first line; the status bar the window's last rows, under its sliders, the sizer
#     at its end (WF_STATUSBAR).
# Screenshots in out\app14.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import base0  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'app14')
GEM = '/System/GEM/libexec/GEM.PRG'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('app14: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat /tmp/%s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, log + '.log'), 'w', encoding='utf-8').write(text)
    return text


def bar_titles(text):
    """the titles of the last menu bar AESXCL showed ("AESXCL: menu bar "Notepad" "File" ...")"""
    bars = re.findall(r'^AESXCL: menu bar (.*)$', text, re.M)
    return re.findall(r'"((?:[^"\\]|\\.)*)"', bars[-1]) if bars else []


FORM = re.compile(r'^AESXCL: form NotepadForm ".*" at (-?\d+),(-?\d+) (\d+)x(\d+), work (-?\d+),(-?\d+) (\d+)x(\d+)$', re.M)
STATUS = re.compile(r'^AESXCL: control NotepadForm\.StatusBar \S+ ".*" at (-?\d+),(-?\d+) (\d+)x(\d+)$', re.M)
BOX, STEP = 19, 18                          # (gem/lib/aes/wframe.h's WF_BOX, WF_STEP)


def frame(cur, foot=0):
    """a window's parts (wframe.h's wf_layout; with a status bar FOOT rows high under the sliders wf_layout_status) for
    Notepad's kind -- its title, closer, fuller, sizer and both sliders with their arrows: {'up', 'down', 'vtrack',
    'left', 'right', 'htrack'} as (x, y, w, h)"""
    x0, y0, w, h = cur
    x1, y1 = x0 + w - 1, y0 + h - 1
    vx, hy = x1 - STEP, y1 - foot - STEP
    t, bottom = y0 + STEP, hy
    p = {'up': (vx, t, BOX, BOX), 'down': (vx, bottom - STEP, BOX, BOX)}
    t, bottom = t + STEP, bottom - STEP
    p['vtrack'] = (vx, t, BOX, bottom - t + 1)
    l, right = x0, x1 if foot else x1 - STEP  # (the sizer beside the bar, or beside the slider)
    p['left'], p['right'] = (l, hy, BOX, BOX), (right - STEP, hy, BOX, BOX)
    l, right = l + STEP, right - STEP
    p['htrack'] = (l, hy, right - l + 1, BOX)
    return p


def mid(r):
    return r[0] + r[2] // 2, r[1] + r[3] // 2


EDITOR = re.compile(r'^AESXCL: control NotepadForm\.Editor \S+ ".*" at (-?\d+),(-?\d+) (\d+)x(\d+)$', re.M)


def editor(text):
    """where the editor's paint box is on the screen (x, y, w, h), as AESXCL last laid it out; None"""
    found = EDITOR.findall(text)
    return [int(n) for n in found[-1]] if found else None


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('app14: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 140, gem=True)

    def shot(name):
        p = os.path.join(OUT, name + '.ppm')
        img = m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, name + '.png'))
        return img

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.2)
        m.pointer(x, y, click='left')

    def start(prg, log, args=''):
        base0.ssh('cd /tmp; (AXTRACE=1 GEMTRACE_MENU=1 %s /X %s%s > /tmp/%s 2>&1) </dev/null '
                  '>/dev/null 2>&1 &' % (GEM, prg, args, log), timeout=30)

    def places(line):
        """a GEMTRACE_MENU line's words and places: {"File": (x, y), ...} (AESXCL's rows end with a space;
        a row's key, after a tab, is left out)"""
        return {w.split('\t')[0].strip(): (int(x), int(y)) for w, x, y in re.findall(r'"([^"]*)" (\d+),(\d+);', line)}

    def menu_path(log, title, *rows):
        """GEM's menu: onto the title, down to each row (a submenu's opened from its item: across, then down),
        the last clicked; False if a place is not in the log"""
        at = len(wait_log(log, r'^GEM: the bar\'s titles:', 20))
        text = wait_log(log, r'^GEM: the bar\'s titles:', 5)
        t = places(re.findall(r'^GEM: the bar\'s titles:.*$', text, re.M)[-1]).get(title)
        if not t:
            return False
        m.pointer(*t)
        x, y = t
        for lv, row in enumerate(rows):
            text = wait_log(log, r'^GEM: drop-down %d at ' % lv, 10, at)
            boxes = re.findall(r'^GEM: drop-down %d at (\d+),(\d+) .*$' % lv, text[at:], re.M)
            lines = re.findall(r'^GEM: drop-down %d at .*$' % lv, text[at:], re.M)
            p = places(lines[-1]).get(row) if lines else None
            if not p:
                return False
            if lv:
                m.pointer(int(boxes[-1][0]) + 12, y)    # across into the submenu, on the row its item was
                time.sleep(0.3)
            m.pointer(x if not lv else int(boxes[-1][0]) + 12, p[1])
            time.sleep(0.6 * base0.SLOW)
            m.pointer(*p)
            time.sleep(0.6 * base0.SLOW)
            x, y = p
            at = len(text)
        click(x, y)
        return True

    def type_text(text):
        for ch in text:
            m.keys('shift', ch.lower()) if ch.isupper() else m.keys('spc' if ch == ' ' else ch)
            time.sleep(0.1)

    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        notepad = base0.app_prg('Notepad')  # (AXAPPS: the build since the disk)
        r, out = base0.ssh('ls -l %s; ls %s/lang' % (notepad, os.path.dirname(notepad)), timeout=30)
        check('Notepad.axf: its program and its words (%s)' % notepad, r == 0 and 'strings.msg' in out, out[-300:])

        # ---- a file named on its command line; the menus; keys, the text drawn, Ctrl+S, the mouse, Ctrl+Q ----
        base0.ssh('printf "GemX\\n" > /tmp/np.txt', timeout=30)
        start(notepad, 'notepad.out', ' +/tmp/np.txt')
        text = wait_log('notepad.out', r'^NOTEPAD: ready', 90)
        check('the file named on its command line opened',
              re.search(r'^NOTEPAD: opened /tmp/np.txt, 5 bytes$', text, re.M), text[-500:])
        text = wait_log('notepad.out', r'^AESXCL: menu bar .*"View"', 30)
        titles = bar_titles(text)
        check("its menus in GEM's bar (%s)" % ', '.join(titles),
              all(t in titles for t in ('File', 'Edit', 'View', 'Encoding')), text[-500:])
        check("the bar's first title its name (%s)" % (titles[0] if titles else '-'),
              titles and titles[0] == 'Notepad', text[-300:])
        time.sleep(2 * base0.SLOW)
        m.keys('ctrl', 'end')
        time.sleep(0.3)
        type_text('typed on GEM')
        time.sleep(1)
        text = wait_log('notepad.out', r'^AESXCL: control NotepadForm\.Editor ', 5)
        ed = editor(text)
        m.pointer(1000, 740)
        time.sleep(0.5)
        img = shot('notepad')
        dark, rows = 0, set()
        if ed:
            w, h, px = img
            x0, y0, ew, eh = ed
            for y in range(max(y0, 0), min(y0 + eh, h)):
                for x in range(max(x0, 0), min(x0 + ew, w)):
                    r_, g_, b_ = px(x, y)
                    if r_ < 110 and g_ < 110 and b_ < 110:
                        dark += 1
                        rows.add((y - y0) // 8)
        check('the text drawn in its paint box (%s: %d dark pixels, in %d bands)' % (ed, dark, len(rows)),
              ed and dark > 150 and len(rows) >= 2, text[-400:])
        n0 = len(text)
        m.keys('ctrl', 's')
        text = wait_log('notepad.out', r'^NOTEPAD: saved /tmp/np.txt', 20, n0)
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('Ctrl+End, words typed, Ctrl+S saved them (%r)' % saved[:60],
              'NOTEPAD: saved /tmp/np.txt' in text[n0:] and saved == 'GemX\ntyped on GEM', text[-300:])
        if ed:
            click(ed[0] + ed[2] - 60, ed[1] + 8)    # the first line, past its end: the caret at its end
            time.sleep(0.5)
        type_text(' ok')
        time.sleep(0.5)
        n0 = len(text)
        m.keys('ctrl', 's')
        text = wait_log('notepad.out', r'^NOTEPAD: saved /tmp/np.txt', 20, n0)
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        shot('notepad-clicked')
        check('the mouse: a click at the first line\'s end, words typed there, saved (%r)' % saved[:60],
              saved == 'GemX ok\ntyped on GEM', text[-300:])

        # ---- the keys' order in a busy program: what is chosen (a menu's key, a menu's item by the mouse, the closer)
        # comes after the letters typed before it and before those after it (gem.c's order[]) ----
        r, pid = base0.ssh('pgrep -f "^%s"' % notepad, timeout=30)
        pid = ' '.join(pid.split())
        bar = places(re.findall(r'^GEM: the bar\'s titles:.*$', wait_log('notepad.out', r'^GEM: the bar\'s titles:', 5),
                                re.M)[-1])

        def busy(does, log_wants):
            """Notepad stopped, does(), Notepad let go on; the log from there.  Stopped as it draws it holds the screen
            and GEM opens no menu, by design: File's opened first, to see that it does not (else on, and again)"""
            for _ in range(5):
                time.sleep(1 * base0.SLOW)
                n = len(wait_log('notepad.out', r'^NOTEPAD: ready', 5))
                base0.ssh('kill -STOP ' + pid, timeout=30)
                m.pointer(*bar['File'])
                opened = re.search(r'^GEM: drop-down 0 at ', wait_log('notepad.out', r'^GEM: drop-down 0 at ', 3, n)[n:],
                                   re.M)
                m.pointer(1000, 740)
                if opened:
                    m.keys('esc')           # the menu closed
                    break
                base0.ssh('kill -CONT ' + pid, timeout=30)
                m.keys('esc')
            try:
                does()
                time.sleep(0.5)
            finally:
                base0.ssh('kill -CONT ' + pid, timeout=30)
            return wait_log('notepad.out', log_wants, 20, n)[n:]

        def letters_ctrl_s():
            type_text('xyz')
            m.keys('ctrl', 's')
            type_text('a')

        text = busy(letters_ctrl_s, r'^NOTEPAD: saved in ')
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('busy: letters, Ctrl+S, a letter: saved with those before it alone (%r)' % saved[:60],
              pid and saved == 'GemX okxyz\ntyped on GEM', text[-300:])
        there = []

        def letters_menu():
            type_text('bcd')
            there.append(menu_path('notepad.out', 'File', 'Save'))

        text = busy(letters_menu, r'^NOTEPAD: saved in ')
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('busy: letters, File > Save by the mouse: saved with them (%r)' % saved[:60],
              there == [True] and saved == 'GemX okxyzabcd\ntyped on GEM', text[-300:])
        forms = FORM.findall(wait_log('notepad.out', r'^AESXCL: form NotepadForm ', 5))
        closer = (int(forms[-1][0]) + BOX // 2, int(forms[-1][1]) + BOX // 2) if forms else (0, 0)

        def letters_closer():
            type_text('efg')
            click(*closer)

        text = busy(letters_closer, r'^AESXCL: control AskForm\.Button3 |^NOTEPAD: ended')
        cancel = re.search(r'^AESXCL: control AskForm\.Button3 \S+ "Cancel" at (\d+),(\d+) (\d+)x(\d+)', text, re.M)
        check('busy: letters, the closer: it asks whether to save them', cancel, text[-300:])
        if cancel:
            time.sleep(1 * base0.SLOW)
            click(*mid([int(n) for n in cancel.groups()]))
            time.sleep(1 * base0.SLOW)
        n0 = len(wait_log('notepad.out', r'^NOTEPAD: ready', 5))
        m.keys('ctrl', 's')
        text = wait_log('notepad.out', r'^NOTEPAD: saved in ', 20, n0)
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('Cancel, Ctrl+S: every letter saved (%r)' % saved[:60],
              saved == 'GemX okxyzabcdefg\ntyped on GEM', text[-300:])
        # the caret where it was: after Cancel, and after Next Document with one document alone
        for what, keys, letter, want in (('Cancel', None, 'h', 'GemX okxyzabcdefgh\ntyped on GEM'),
                                         ('Ctrl+Tab, one document', ('ctrl', 'tab'), 'i',
                                          'GemX okxyzabcdefghi\ntyped on GEM')):
            if keys:
                m.keys(*keys)
                time.sleep(1 * base0.SLOW)
            type_text(letter)
            n0 = len(wait_log('notepad.out', r'^NOTEPAD: ready', 5))
            m.keys('ctrl', 's')
            text = wait_log('notepad.out', r'^NOTEPAD: saved in ', 20, n0)
            r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
            check('%s: the caret stays, a letter typed goes there (%r)' % (what, saved[:60]), saved == want,
                  text[-300:])
        # a click and the keys in their order (gem.c's click_order[]): busy, letters, a click, a letter; and at once
        # after a click, within the 230 ms in which GEM waits for a second one: a letter, a menu's key
        def quick_click(x, y):
            m.pointer(x, y)
            time.sleep(0.5 * base0.SLOW)
            for down in (True, False):
                m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': down, 'button': 'left'}}])
                time.sleep(0.02)

        line = [ed[1] + 8, ed[1] + ed[3] // 2] if ed else [0, 0]    # the first; below the last: its end
        right = ed[0] + ed[2] - 60 if ed else 0

        def letters_click_letter():
            type_text('jk')
            quick_click(right, line[1])
            type_text('l')

        busy(letters_click_letter, r'^NOTEPAD: ready')
        time.sleep(1 * base0.SLOW)
        for what, does, want in (
                ('busy: letters, a click on the last line, a letter', None, 'GemX okxyzabcdefghijk\ntyped on GEMl'),
                ('a letter right after a click', lambda: (quick_click(right, line[0]), m.keys('m')),
                 'GemX okxyzabcdefghijkm\ntyped on GEMl')):
            if does:
                does()
                time.sleep(1 * base0.SLOW)
            n0 = len(wait_log('notepad.out', r'^NOTEPAD: ready', 5))
            m.keys('ctrl', 's')
            text = wait_log('notepad.out', r'^NOTEPAD: saved in ', 20, n0)
            r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
            check('%s: each where the caret was then (%r)' % (what, saved[:60]), saved == want, text[-300:])
        # Ctrl+A after a click, then a letter: all of it replaced only when the click came first
        quick_click(right, line[1])
        m.keys('ctrl', 'a')
        time.sleep(1 * base0.SLOW)
        type_text('n')
        n0 = len(wait_log('notepad.out', r'^NOTEPAD: ready', 5))
        m.keys('ctrl', 's')
        text = wait_log('notepad.out', r'^NOTEPAD: saved in ', 20, n0)
        r, saved = base0.ssh('cat /tmp/np.txt', timeout=30)
        check('a menu\'s key right after a click: Ctrl+A, a letter: all of it replaced (%r)' % saved[:60], saved == 'n',
              text[-300:])
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log('notepad.out', r'^GEM: ended', 30, n0)
        check('Ctrl+Q ends it', re.search(r'^NOTEPAD: ended$', text, re.M) and re.search(r'^GEM: ended', text, re.M),
              text[-300:])

        # ---- its encodings (D33, as Notepad++): a file remembered as CP737 (Greek's PC page), one in ~/Atari in
        # the Atari ST's set (not UTF-8: its default there); Convert to > UTF-8 and Ctrl+S, the file read back;
        # Show as > PC 437 for the other, remembered ----
        base0.ssh(r"printf '\202\234\240\230\n' > /tmp/np-gr.txt; mkdir -p ~/Atari ~/.config/gemx; "
                  r"printf 'Gr\201\236\n' > ~/Atari/np-st.txt; printf 'CP737\t/tmp/np-gr.txt\n' > ~/.config/gemx/NOTEPAD.ENC",
                  timeout=30)
        start(notepad, 'notepad2.out', ' +/tmp/np-gr.txt +/home/gate/Atari/np-st.txt')   # (a program's arguments: +)
        text = wait_log('notepad2.out', r'^NOTEPAD: ready', 90)
        encs = re.findall(r'^NOTEPAD: encoding (\S+)$', text, re.M)
        check('the remembered CP737 file and the ~/Atari one in the Atari ST set (%s)' % ', '.join(encs),
              encs == ['CP737', 'ATARI-ST'], text[-500:])
        wait_log('notepad2.out', r'^AESXCL: menu bar ', 30)
        time.sleep(2 * base0.SLOW)
        shot('notepad-atari')
        ok = menu_path('notepad2.out', 'Encoding', 'Convert to', 'UTF-8')
        text = wait_log('notepad2.out', r'^NOTEPAD: converted to ', 10)
        check('Encoding > Convert to > UTF-8 (by the menu)', ok and
              re.search(r'^NOTEPAD: converted to UTF-8$', text, re.M), text[-600:])
        m.keys('ctrl', 's')
        text = wait_log('notepad2.out', r'^NOTEPAD: saved in ', 20)
        r, saved = base0.ssh('od -An -tx1 ~/Atari/np-st.txt', timeout=30)    # (its bytes: ST's if not converted)
        saved = bytes.fromhex(''.join(saved.split())).decode('utf-8', 'replace') if r == 0 else saved
        check('saved in UTF-8, the ST\'s ü and ß kept (%r)' % saved.strip(),
              re.search(r'^NOTEPAD: saved in UTF-8$', text, re.M) and saved.strip() == 'Grüß', text[-300:])
        m.keys('ctrl', 'tab')                       # the Greek file
        time.sleep(1)
        ok = menu_path('notepad2.out', 'Encoding', 'Show as', 'PC 437, United States')
        text = wait_log('notepad2.out', r'^NOTEPAD: shown as ', 10)
        time.sleep(1)
        m.pointer(1000, 740)
        time.sleep(0.5)
        shot('notepad-437')
        r, kept = base0.ssh('cat ~/.config/gemx/NOTEPAD.ENC', timeout=30)
        check('Encoding > Show as > PC 437, remembered for the file', ok and
              re.search(r'^NOTEPAD: shown as CP437$', text, re.M) and 'CP437\t/tmp/np-gr.txt' in kept,
              text[-400:] + kept)
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log('notepad2.out', r'^GEM: ended', 30, n0)
        check('Ctrl+Q ends it again', re.search(r'^GEM: ended', text[n0:], re.M), text[-300:])

        # ---- the window's own sliders: Scintilla's view on them (AESXCL's ax_form_scrollbar), none of its own; a
        # long file (300 lines, the first 405 characters) scrolled by the window's arrows, track and slider ----
        base0.ssh("{ printf 'long:'; i=0; while [ $i -lt 40 ]; do printf abcdefghij; i=$((i+1)); done; echo; "
                  "i=2; while [ $i -le 300 ]; do echo \"line $i of the long file\"; i=$((i+1)); done; } > /tmp/np-long.txt",
                  timeout=60)
        start(notepad, 'notepad3.out', ' +/tmp/np-long.txt')
        text = wait_log('notepad3.out', r'^NOTEPAD: ready', 90)
        text = wait_log('notepad3.out', r'^AESXCL: control NotepadForm\.StatusBar ', 30)
        time.sleep(2 * base0.SLOW)
        text = wait_log('notepad3.out', r'^AESXCL: control NotepadForm\.StatusBar ', 5)
        forms, bars = FORM.findall(text), STATUS.findall(text)
        cur = [int(n) for n in forms[-1][:4]] if forms else None
        work = [int(n) for n in forms[-1][4:]] if forms else None
        edit = re.findall(r'^AESXCL: control NotepadForm\.Editor \S+ "" at (-?\d+),(-?\d+) (\d+)x(\d+)$', text, re.M)
        edit = [int(n) for n in edit[-1]] if edit else None
        own = re.findall(r'^AESXCL: control NotepadForm\.Editor[VH]Bar .*$', text, re.M)
        check('the window has both sliders (form %s, work %s), the editor no scroll bars of its own (%d)'
              % (cur, work, len(own)),
              cur and edit and not own and edit[0] + edit[2] <= cur[0] + cur[2] - 1 - STEP, text[-600:])
        sb = [int(n) for n in bars[-1]] if bars else None
        check('the status bar the window\'s last rows, up to the sizer (%s), the editor above the slider over it (%s)'
              % (sb, edit),
              sb and work and edit and sb[1] + sb[3] == work[1] + work[3] and sb[0] == work[0]
              and sb[2] == work[2] - STEP and edit[1] + edit[3] <= sb[1] - STEP, text[-400:])
        p = frame(cur, sb[3]) if cur and sb else None
        m.pointer(1000, 740)
        time.sleep(0.5)
        shot('notepad-sliders')

        def tops(since):
            t = wait_log('notepad3.out', r'^NOTEPAD: top line ', 10, since)
            return t, [int(n) for n in re.findall(r'^NOTEPAD: top line (\d+)$', t[since:], re.M)]

        n0 = len(text)
        if p:
            click(*mid(p['down']))
        text, top = tops(n0)
        check('the window\'s down arrow: a line (top line %s)' % top,
              top and top[-1] == 1 and
              re.search(r'^AESXCL: control NotepadForm\.VertScrollBar scrolled to 1$', text[n0:], re.M), text[-400:])
        n0 = len(text)
        if p:
            vt = p['vtrack']
            click(vt[0] + BOX // 2, vt[1] + vt[3] - 4)     # (the track's foot: below the slider, a page)
        text, top = tops(n0)
        check('the window\'s track: a page (top line %s)' % top, top and top[-1] > 10, text[-400:])
        m.keys('ctrl', 'home')                      # (the keys: the slider back at the top)
        time.sleep(1)
        n0 = len(wait_log('notepad3.out', r'^NOTEPAD: top line 0$', 10, n0))
        if p:
            vt = p['vtrack']
            x, y = vt[0] + BOX // 2, vt[1] + 6      # the slider, at the track's top
            m.pointer(x, y)
            time.sleep(0.3)
            m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': True, 'button': 'left'}}])
            time.sleep(0.3)
            for k in range(1, 9):
                m.pointer(x, y + (vt[3] + 40) * k // 8)
                time.sleep(0.15)
            m.qmp('input-send-event', events=[{'type': 'btn', 'data': {'down': False, 'button': 'left'}}])
        text, top = tops(n0)
        check('the window\'s slider dragged to the foot: the last lines (top line %s)' % top,
              top and top[-1] >= 250 and
              re.search(r'^AESXCL: control NotepadForm\.VertScrollBar scrolled to \d+$', text[n0:], re.M), text[-400:])
        n0 = len(text)
        m.keys('ctrl', 'home')                      # the long first line in sight
        time.sleep(1)
        n0 = len(wait_log('notepad3.out', r'^NOTEPAD: top line 0$', 10, n0))
        for _ in range(3):
            if p:
                click(*mid(p['right']))
            time.sleep(0.3)
        text = wait_log('notepad3.out', r'^NOTEPAD: x offset [1-9]', 10, n0)
        xs = [int(n) for n in re.findall(r'^NOTEPAD: x offset (\d+)$', text[n0:], re.M)]
        check('the window\'s right arrow: across the long line (x offset %s)' % xs,
              xs and xs[-1] > 0 and
              re.search(r'^AESXCL: control NotepadForm\.HorzScrollBar scrolled to [1-9]', text[n0:], re.M), text[-400:])
        m.keys('ctrl', 'end')                       # the foot again, for the picture: its slider at the bottom
        time.sleep(1)
        m.pointer(1000, 740)
        time.sleep(0.5)
        shot('notepad-scrolled')
        n0 = len(text)
        m.keys('ctrl', 'q')
        text = wait_log('notepad3.out', r'^GEM: ended', 30, n0)
        check('Ctrl+Q ends it a third time', re.search(r'^GEM: ended', text[n0:], re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('app14: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('app14: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
