# gem0n.py - gate gem0n (X6g): one keyboard path and the input settings (D19) -- the server's characters,
# as Unicode, in GTK, the Console and an AES field alike; Compose; Greek's and Arabic's layouts; the
# double-click speed and the cursor's blink chosen once, GTK and the Console following (the NetBSD edition's N7j gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0n.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH:
#   - Geany under GEM.PRG /X: Compose (the right-hand Windows key) with ' e, " u, e =, o / -- é ü € ø;
#     the Greek layout (tests/gem/setinput.c kbd GR, its Greek half by Control+Shift) and a b c -- three
#     Greek letters; the Arabic one (SA) and h g l -- ا ل م; Ctrl+S, the file read back.  The
#     double-click speed 1 and the blink off (setinput 1 no: INPUT.INF, evnt_dclick, AP_INPUT): GTK's
#     double-click time 390 ms and its blink off at once.
#   - The Console (bash): cat > a file, Compose ' e and the Greek layout's a typed, the file read back;
#     its cursor's blink from INPUT.INF at its start (off), then on again (setinput 3 yes).
#   - An AES dialog's field (tests/gem/fieldt.c, form_do): Compose ' e, Greek a, Return -- "éα".
#   - A key's byte in GemX's PC code page (tests/gem/keybyte.c, D33): Compose's € D5h in 858, the Arabic
#     layout's alef 9Fh in 720 (the layouts' Atari sets have neither there), the Ukrainian layout's й A9h in
#     1125 (tools/genkbd.py's), GEM.PRG started in ar_SA and uk_UA; GEM.PRG's CODEPAGE and ATARICP from the locale.
# Screenshots are kept in out\gem0n.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0n')
GEM = '/System/GEM/libexec/GEM.PRG'
CONSOLE = '/Applications/Console.axf/Console.prg'
GEANY = '/System/bin/geany'
T = '~/gemt/'
KILL_GEM = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in */GEM.PRG) kill ${p#/proc/};; esac; done'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0n: %-84s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def found(pattern, text):
    return re.search(pattern, text, re.M) is not None


def start(cmd, out):            # "cd /tmp;" not "cd /tmp &&" (gem0e.py says why)
    base0.ssh('cd /tmp; (%s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (cmd, out), timeout=30)


def log(out, pattern, secs=60):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % out, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(out) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def setinput(*a):
    r, out = base0.ssh('%ssetinput %s' % (T, ' '.join(a)), timeout=30)
    return out


def end_session(out):
    base0.ssh(KILL_GEM, timeout=30)
    return log(out, r'^GEM: ended|^GEM: quit', 40)


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0n: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    progs = {n: gemx.program([os.path.join(REPO, 'tests', 'gem', n + '.c')], os.path.join(OUT, n), libs,
                             flags=gemx.gem_flags()) for n in ('setinput', 'fieldt', 'keybyte')}
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 23, gem=True)

    def shot(name):
        img = m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return img

    def compose(*seq):
        m.keys('meta_r')
        for k in seq:
            m.keys(*k) if isinstance(k, tuple) else m.keys(k)

    def greek_half():
        m.keys('ctrl', 'shift')             # the dual keyboard's hot switch: its other half

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/gemt')
        check('setinput, fieldt and keybyte copied', all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
        base0.ssh('rm -f ~/.config/gemx/INPUT.INF ~/.config/gemx/LANG.INF /tmp/kb.txt /tmp/con.txt; touch /tmp/kb.txt',
                  timeout=30)

        # ---- Geany: Compose, Greek, Arabic; the input settings ----
        out = '/tmp/gem0n-geany.out'
        start('GTK_GEMX_MENU_TRACE=1 GEMTRACE_INPUT=1 %s /X %s +/tmp/kb.txt' % (GEM, GEANY), out)
        text = log(out, r'^GTKGEM: theme TOS-X4$', 120)
        check("Geany: GTK's double-click time and blink the settings' (speed 3: 230 ms, blink on)",
              found(r'^GTKGEM: double click 230 ms, cursor blink on$', text), text[-500:])
        time.sleep(6)
        compose('apostrophe', 'e')
        compose(('shift', 'apostrophe'), 'u')
        compose('e', 'equal')
        compose('o', 'slash')
        text = log(out, r'(^GEM: composed U\+[0-9A-F]+$(.|\n)*){4}', 20)
        check('Compose: é ü € ø made by the server',
              re.findall(r'^GEM: composed U\+([0-9A-F]+)$', text, re.M)[-4:] == ['00E9', '00FC', '20AC', '00F8'],
              ' '.join(re.findall(r'^GEM: composed (U\+\w+)$', text, re.M)))
        o = setinput('kbd', 'GR')
        check('the Greek layout in force', 'SETINPUT: keyboard GR' in o, o)
        time.sleep(1)
        greek_half()
        time.sleep(3)                       # (Geany relabels its menus for the new layout: slow under TCG, X18)
        for k in ('a', 'b', 'c'):
            m.keys(k)
        time.sleep(2)
        greek_half()
        o = setinput('kbd', 'SA')
        check('the Arabic layout in force', 'SETINPUT: keyboard SA' in o, o)
        time.sleep(1)
        for k in ('h', 'g', 'l'):
            m.keys(k)
        setinput('kbd', 'US')
        time.sleep(1)
        m.keys('ctrl', 's')
        time.sleep(3)
        r, saved = base0.ssh('cat /tmp/kb.txt', timeout=30)
        shot('geany')
        mm = re.match(r'^éü€ø([Ͱ-Ͽ]{3})الم$', saved.strip())
        check('Geany: typed "éü€ø" by Compose, three Greek letters, "الم" -- saved as UTF-8 (%s)'
              % (mm.group(1) if mm else '-'), mm, repr(saved))
        o = setinput('1', 'no')
        check("setinput 1 no: written, GEM.PRG's speed, AP_INPUT", 'SETINPUT: double click 1, blink no' in o, o)
        text = log(out, r'GTKGEM: double click 390 ms, cursor blink off', 20)   # (the input trace's lines interleave)
        check("Geany: GTK's double-click time 390 ms and its blink off at once",
              found(r'GTKGEM: double click 390 ms, cursor blink off', text), text[-400:])
        m.keys('ctrl', 'q')
        log(out, r'^GEM: GEANY +\(slot \d+\) gone', 30)
        end_session(out)

        # ---- the Console: bash, Compose and Greek; its blink ----
        out = '/tmp/gem0n-con.out'
        start('%s /X %s +/T' % (GEM, CONSOLE), out)
        text = log(out, r'^CONSOLE: row \d+: gate@[\w-]+:\S*\$', 90)
        check("the Console: bash's prompt (gate@host)", found(r'^CONSOLE: row \d+: gate@[\w-]+:\S*\$', text), text[-300:])
        time.sleep(2)
        for k in 'cat':
            m.keys(k)
        m.keys('spc')
        m.keys('shift', 'dot')
        m.keys('spc')
        for k in ('slash', 't', 'm', 'p', 'slash', 'c', 'o', 'n', 'dot', 't', 'x', 't', 'ret'):
            m.keys(k)
        time.sleep(1)
        compose('apostrophe', 'e')
        setinput('kbd', 'GR')
        time.sleep(1)
        greek_half()
        m.keys('a')
        greek_half()
        setinput('kbd', 'US')
        time.sleep(1)
        m.keys('ret')
        m.keys('ctrl', 'd')
        time.sleep(2)
        r, saved = base0.ssh('cat /tmp/con.txt', timeout=30)
        check('the Console: "é" by Compose and a Greek letter, sent to bash as UTF-8',
              re.match(r'^é[Ͱ-Ͽ]$', saved.strip()), repr(saved))
        shot('console')
        setinput('3', 'yes')
        text = log(out, r'^CONSOLE: cursor blink on$', 20)
        check('the Console: its cursor blinks again at once (AP_INPUT)', found(r'^CONSOLE: cursor blink on$', text),
              text[-300:])
        for k in ('e', 'x', 'i', 't', 'ret'):
            m.keys(k)
        end_session(out)

        # ---- an AES field: form_do, objc_edit ----
        out = '/tmp/gem0n-field.out'
        start('%s /X %sfieldt' % (GEM, T), out)
        log(out, r'^FIELDT: ready', 60)
        time.sleep(2)
        before = shot('field-ready')
        compose('apostrophe', 'e')
        setinput('kbd', 'GR')
        time.sleep(1)
        greek_half()
        m.keys('a')
        greek_half()
        setinput('kbd', 'US')
        time.sleep(1)
        after = shot('field')
        changed = sum(1 for y in range(352, 376) for x in range(360, 480) if before[2](x, y) != after[2](x, y))
        check('the field drawn as typed, form_do holding the screen (%d pixels changed)' % changed, changed > 40)
        m.keys('ret')
        text = log(out, r'^FIELDT: \[', 20)
        mm = re.search(r'^FIELDT: \[(.*)\] (\d+) characters$', text, re.M)
        check('an AES field: "é" by Compose and a Greek letter, 2 characters in its UTF-8 text',
              mm and re.match(r'^é[Ͱ-Ͽ]$', mm.group(1)) and mm.group(2) == '2', text[-300:])
        end_session(out)

        # ---- a key's byte in GemX's PC code page (D33): 858's euro, 720's alef (the layouts' sets have neither) ----
        # (the page from the locale GEM.PRG starts in, as a person's session has it: GEM.PRG takes no program arguments)
        for page, lang, what, want_word, want_u, typing in (
                ('858', '', "Compose's euro", 0xD5, 0x20AC, lambda: compose('e', 'equal')),
                ('720', 'ar_SA.UTF-8', "the Arabic layout's alef", 0x9F, 0x0627,
                 lambda: (setinput('kbd', 'SA'), time.sleep(1), m.keys('h'), setinput('kbd', 'US'), time.sleep(1))),
                # a layout of GemX's own (tools/genkbd.py, its bytes in 1125): the Ukrainian half's q, й
                ('1125', 'uk_UA.UTF-8', "the Ukrainian layout's й (GemX's own layout)", 0xA9, 0x0439,
                 lambda: (setinput('kbd', 'UA'), time.sleep(1), greek_half(), m.keys('q'), greek_half(),
                          setinput('kbd', 'US'), time.sleep(1)))):
            out = '/tmp/gem0n-keybyte-%s.out' % page
            start('%s%s /X %skeybyte' % ('LANG=%s ' % lang if lang else '', GEM, T), out)
            text = log(out, r'^KEYBYTE: ready', 60)
            given = re.search(r'^KEYBYTE: CODEPAGE (\S+), ATARICP (\S+)$', text, re.M)
            if page == '858':
                check("GEM.PRG gives every program the locale's sets (CODEPAGE %s, ATARICP %s)" %
                      (given.group(1) if given else '?', given.group(2) if given else '?'),
                      given and given.group(1) in ('437', '858') and given.group(2) == 'ST', text[-300:])
            else:
                check('%s: GEM.PRG gives code page %s (CODEPAGE %s, ATARICP %s)' % (
                    lang, page, given.group(1) if given else '?', given.group(2) if given else '?'),
                    given and given.group(1) == page, text[-300:])
            time.sleep(2)
            shot('keybyte-%s' % page)          # (its dialog, before the keys)
            typing()
            time.sleep(1)
            m.keys('ret')
            text = log(out, r'^KEYBYTE: done', 20)
            keys = [(int(a, 16), int(b, 16)) for a, b in re.findall(r'^KEYBYTE: ([0-9A-F]{4}) U\+([0-9A-F]+)$', text, re.M)]
            hit = [k for k in keys if k[1] == want_u]
            check('%s: its byte %02Xh in code page %s' % (what, hit[0][0] & 0xFF if hit else 0, page),
                  hit and (hit[0][0] & 0xFF) == want_word, text[-300:])
            end_session(out)
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0n: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0n: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
