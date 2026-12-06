# app14.py - gate app14 (X22): Notepad on AESXCL -- Scintilla in an AESXCL paint box (nap0's Notepad part, which
# was NAppGUI's)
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
#   - Ctrl+Q ends it;
#   - its encodings (D33, as Notepad++): a file remembered as CP737 and one in ~/Atari in the Atari ST's set opened
#     in them; Encoding > Convert to > UTF-8 and Ctrl+S (the file read back); Ctrl+Tab, Encoding > Show as > PC 437,
#     remembered (GEM.PRG's GEMTRACE_MENU: the titles' and the rows' places).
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
        base0.ssh('cd /tmp; (AXTRACE=1 NAPPGUI_TRACE=1 GEMTRACE_MENU=1 %s /X %s%s > /tmp/%s 2>&1) </dev/null '
                  '>/dev/null 2>&1 &' % (GEM, prg, args, log), timeout=30)

    def places(line):
        """a GEMTRACE_MENU line's words and places: {"File": (x, y), ...} (AESXCL's rows end with a space)"""
        return {w.strip(): (int(x), int(y)) for w, x, y in re.findall(r'"([^"]*)" (\d+),(\d+);', line)}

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
        check('Notepad.gbx: its program and its words (%s)' % notepad, r == 0 and 'strings.msg' in out, out[-300:])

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
