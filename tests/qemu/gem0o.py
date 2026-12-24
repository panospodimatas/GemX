# gem0o.py - gate gem0o (B14b): the editor's and terminal's font and colour scheme, chosen once in the settings;
# Notepad and both consoles (bash's, EmuCon's) drawn in them at once, without a restart
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0o.py [DISK]
#
# A copy of the base0 disk boots with a display; as the first person over SSH, GEM.PRG /X starts the Desktop
# (/T and GEMTRACE: where its dialogs' parts are; AXTRACE), then GEM.PRG starts Notepad and two Console windows
# (tests/gem/launch.c): /T, the person's shell, bash, and /T EmuCon -- all in the theme's look (nothing chosen:
# Fira Code 10, each console in 8x16 cells, black on white).
#   - With the mouse: a click on the desktop's background (the Desktop forward, its menu bar), View, Set
#     background: Appearance.  "Editor and terminal font": the AES's font selector, monospace families only;
#     Liberation Mono, 11, OK -- the button's now.  The scheme Amber: the preview in it (two of its pixels).  OK:
#     THEME.INF's mono-font and colors, and Notepad and both consoles restyled at once (their look lines; the
#     console on top's last cell, on the screen, Amber's ground).
#   - Appearance again: the scheme "Theme" -- no colors line, the theme's colours back at once, the font kept (the
#     font's way back is settheme --mono "" "" here: the selector has no "the theme's").
#   - The same choice as Appearance writes it (tests/gem/settheme.c --mono: THEME.INF's mono-font and colors, then
#     AP_THEME): Liberation Mono 12 and Night -- restyled at once; back to the theme's own: 8x16, black on white.
#   - The schemes' files on the disk: /System/GEM/share/colors, AES-X's (tools/aesxcl.py colors).
# Screenshots are kept in out\gem0o.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0o')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
CONSOLE = '/Applications/Console.axf/Console.prg'
EMUCON = '/System/GEM/bin/EmuCon'
T = '~/gemt/'
LOG = '/tmp/gem0o.out'
KILL = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in %s) kill ${p#/proc/};; esac; done'
FONT, SCHEME = 'Liberation Mono 12', 'night'
NIGHT = {'ground': '1b1d23', 'ink': 'd0d3d8', 'keyword': '6aa5e0'}     # (AES-X's sdk/share/colors/night.colors)
FAMILY2, SIZE2, SCHEME2 = 'Liberation Mono', '11', 'amber'             # (chosen with the mouse)
FONT2 = '%s %s' % (FAMILY2, SIZE2)
BACKGROUND = (950, 600)                                                 # (the desktop: no window, no icon there)
AMBER = {'ground': '100a00', 'ink': 'ffb020', 'keyword': 'ffe0a0', 'term': '100a00', 'term_ink': 'ffb020'}

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0o: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def log(pattern, secs=60, count=1, after=0):
    """the session's log once pattern is in it count times (past after, an offset in it)"""
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % LOG, timeout=30)
        if len(re.findall(pattern, text[after:], re.M)) >= count:
            break
        time.sleep(1)
    open(os.path.join(OUT, 'gem0o.out.log'), 'w', encoding='utf-8').write(text)
    return text


def looks(console, after):
    """the log once both consoles have the look console and Notepad has said its own: each program restyles itself
    when it is told, in no order (on TCG Notepad's line came after both consoles', 2026-12-23)"""
    log(console, 40, count=2, after=after)
    return log(r'NOTEPAD: look .*\n', 40, after=after)


def near(got, want, by=2):
    """rrggbb against rrggbb, each channel within by: the VDI's colours are permille (vs_color), 0x0a through 39
    comes back 0x09"""
    return bool(got) and all(abs(int(got[k:k + 2], 16) - int(want[k:k + 2], 16)) <= by for k in (0, 2, 4))


def pixel(ppm, x, y):
    """the screenshot's pixel at x, y as rrggbb (a binary PPM, P6, 255)"""
    data = open(ppm, 'rb').read()
    fields, at = [], 0
    while len(fields) < 4:              # P6, width, height, maxval -- with # comments
        while data[at:at + 1].isspace():
            at += 1
        if data[at:at + 1] == b'#':
            at = data.index(b'\n', at) + 1
            continue
        end = at
        while not data[end:end + 1].isspace():
            end += 1
        fields.append(data[at:end])
        at = end
    w = int(fields[1])
    at += 1
    o = at + (y * w + x) * 3
    return '%02x%02x%02x' % (data[o], data[o + 1], data[o + 2])


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0o: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos', '-lm']
    progs = {n: gemx.program([os.path.join(REPO, 'tests', 'gem', n + '.c')], os.path.join(OUT, n), libs,
                             flags=gemx.gem_flags()) for n in ('settheme', 'launch')}
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 146, gem=True)

    def shot(name):
        m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))
        return os.path.join(OUT, name + '.ppm')

    def click(x, y):
        m.pointer(x, y)
        time.sleep(0.3)
        m.pointer(x, y, click='left')

    def choose(text, title, item):
        """GEM's menus open under the mouse: onto the title, down to the item, a click (desk0's)"""
        def rect(name):
            r = re.findall(r'DESKTOP: menu %s at (\d+),(\d+) (\d+)x(\d+)$' % name, text, re.M)
            x, y, w, h = map(int, r[-1]) if r else (0, 0, 0, 0)
            return x + w // 2, y + h // 2
        t, i = rect(title), rect(item)
        m.pointer(*t)
        time.sleep(1.5 * base0.SLOW)
        m.pointer(t[0], i[1])
        time.sleep(0.3)
        click(*i)

    def last(pattern, text):
        found = re.findall(pattern, text, re.M)
        return found[-1] if found else None

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/gemt')
        check('the test programs copied to ~/gemt', all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
        r, out = base0.ssh('ls /System/GEM/share/colors', timeout=30)
        names = sorted(f[:-7] for f in out.split() if f.endswith('.colors'))
        check("the colour schemes in /System/GEM/share/colors (AES-X's): night and the others",
              SCHEME in names and len(names) >= 7, out)
        base0.ssh('rm -f ~/.config/gemx/THEME.INF; printf "#include <stdio.h>\\n/* B14b */\\nint main(void)\\n{\\n'
                  '    return 42;\\n}\\n" > /tmp/b14.c', timeout=30)
        notepad = base0.app_prg('Notepad')  # (AXAPPS: Notepad on AESXCL, the build since the disk)

        # the Desktop (/T, GEMTRACE: where its dialogs' parts are), Notepad and both consoles: the theme's look
        base0.ssh('cd /tmp; (GEMTRACE=1 AXTRACE=1 %s /X %s +/T > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, DESKTOP, LOG), timeout=30)
        text = log(r'DESKTOP: menu background at', 90)
        text = log(r'DESKTOP: icon ', 30)                       # (the menus' places, then the icons drawn)
        menus = text
        time.sleep(2)
        base0.ssh('%slaunch %s /tmp/b14.c' % (T, notepad), timeout=30)
        text = log(r'NOTEPAD: look ', 90)
        check("Notepad: Fira Code 10, the theme's colours (nothing chosen)",
              re.search(r'NOTEPAD: look Fira Code 10, colors \(theme\)', text), text[-600:])
        time.sleep(3)
        base0.ssh('%slaunch %s /T' % (T, CONSOLE), timeout=30)
        log(r'CONSOLE: look ', 40)
        base0.ssh('%slaunch %s "/T %s"' % (T, CONSOLE, EMUCON), timeout=30)
        text = log(r'CONSOLE: look ', 40, count=2)
        start = re.findall(r'CONSOLE: look (.*)$', text, re.M)
        check("both consoles (bash's, EmuCon's): Fira Code 10 in 8x16 cells, black on white",
              len(start) >= 2 and all(s.startswith('Fira Code 10, cells 8x16, colors (theme), ground ffffff ink 000000')
                                      for s in start[:2]), text[-800:])
        time.sleep(6)
        shot('start')

        def appearance(text, what):
            """the Desktop brought forward (a click on the desktop's background: its bar), View, Set background:
            Appearance's places"""
            at = len(text)
            click(*BACKGROUND)
            text = log(r'DESKTOP: forward', 20, after=at)
            time.sleep(1)
            choose(menus, 'view', 'background')
            text = log(r'DESKTOP: appearance: OK at', 30, after=at)
            dl = text[at:]
            fb = re.search(r'DESKTOP: appearance: font "([^"]*)" at (\d+),(\d+)', dl)
            schemes = {n: (int(x), int(y)) for n, x, y in re.findall(r'DESKTOP: appearance: colors (\S+) at (\d+),(\d+)', dl)}
            pv = re.search(r'DESKTOP: appearance: preview at (\d+),(\d+) (\d+)x(\d+)', dl)
            ok = re.search(r'DESKTOP: appearance: OK at (\d+),(\d+)', dl)
            check('%s: the Desktop forward (its bar), View > Set background: Appearance' % what,
                  'DESKTOP: forward' in dl and fb and pv and ok and 'theme' in schemes, dl[-800:])
            return text, fb, schemes, pv, ok

        # Appearance with the mouse: the font selector's monospace font, a scheme, the preview, OK
        text, fb, schemes, pv, ok = appearance(text, 'with the mouse')
        check("Appearance: \"Editor and terminal font\" showing the theme's (Fira Code 10), the schemes (Amber, Night)",
              fb and fb.group(1) == 'Fira Code 10' and SCHEME2 in schemes and SCHEME in schemes, str(schemes))
        shot('appearance')
        if not (fb and SCHEME2 in schemes and pv and ok):
            raise RuntimeError('no Appearance dialog to click')
        at = len(text)
        click(int(fb.group(2)), int(fb.group(3)))
        text = log(r'AES: fonts OK at', 30, after=at)
        fl = text[at:]
        fams = {n: (int(x), int(y)) for n, x, y in re.findall(r'AES: fonts family row \d+ "([^"]*)" at (\d+),(\d+)', fl)}
        sizes = {n: (int(x), int(y)) for n, x, y in re.findall(r'AES: fonts size row \d+ "([^"]*)" at (\d+),(\d+)', fl)}
        fok = re.search(r'AES: fonts OK at (\d+),(\d+)', fl)
        check('the font selector: monospace families only (Fira Code, Liberation Mono; no Noto Sans), its sizes',
              'Fira Code' in fams and FAMILY2 in fams and not any(n.startswith('Noto Sans') and 'Mono' not in n
                                                               for n in fams) and SIZE2 in sizes, fl[-800:])
        shot('fonts')
        if FAMILY2 in fams and SIZE2 in sizes and fok:
            click(*fams[FAMILY2])
            time.sleep(1)
            click(*sizes[SIZE2])
            time.sleep(1)
            click(int(fok.group(1)), int(fok.group(2)))
        text = log(r'DESKTOP: appearance: the font ', 30, after=at)
        check("the font chosen with the mouse: %s, on the dialog's button" % FONT2,
              re.search(r'DESKTOP: appearance: the font %s$' % re.escape(FONT2), text[at:], re.M), text[at:][-400:])
        at = len(text)
        click(*schemes[SCHEME2])
        text = log(r'DESKTOP: appearance: preview %s' % SCHEME2, 20, after=at)
        time.sleep(1)
        ppm = shot('preview')
        px, py, pw, ph = (int(v) for v in pv.groups())
        # (its editor's top right, its terminal's bottom right and bottom left: the last under where the font
        # selector was, the dialog's still after it -- no other program's window drawn over it)
        got = (pixel(ppm, px + pw - 4, py + 2), pixel(ppm, px + pw - 4, py + ph - 4), pixel(ppm, px + 2, py + ph - 2))
        check("the preview in Amber, whole: its editor's ground and its terminal's (#%s, #%s)"
              % (AMBER['ground'], AMBER['term']),
              near(got[0], AMBER['ground']) and near(got[1], AMBER['term']) and near(got[2], AMBER['term']), str(got))
        at = len(text)
        click(int(ok.group(1)), int(ok.group(2)))
        text = looks(r'CONSOLE: look %s' % FONT2, at)
        check('OK: the Desktop saved them (mono %s, colors %s)' % (FONT2, SCHEME2),
              re.search(r'DESKTOP: appearance .*, mono %s, colors %s$' % (re.escape(FONT2), SCHEME2), text[at:], re.M),
              text[at:][-400:])
        r, inf = base0.ssh('cat ~/.config/gemx/THEME.INF', timeout=30)
        check("THEME.INF: mono-font = %s, colors = %s" % (FONT2, SCHEME2),
              'mono-font = %s' % FONT2 in inf and 'colors = %s' % SCHEME2 in inf, inf)
        check("Notepad restyled at once: %s, Amber's ground, ink and keywords" % FONT2,
              re.search(re.escape('NOTEPAD: look %s, colors %s, ground %s ink %s keyword %s'
                                  % (FONT2, SCHEME2, AMBER['ground'], AMBER['ink'], AMBER['keyword'])), text[at:]),
              text[at:][-600:])
        want = re.compile(r'%s, cells (\d+)x(\d+), colors %s, ground %s ink %s'
                          % (re.escape(FONT2), SCHEME2, AMBER['term'], AMBER['term_ink']))
        now = re.findall(r'CONSOLE: look (.*)$', text[at:], re.M)
        check("both consoles restyled at once: %s in its own cells, Amber's ground and ink" % FONT2,
              len(now) >= 2 and all(want.match(s) and want.match(s).group(1, 2) != ('8', '16') for s in now[:2]),
              text[at:][-800:])
        cells = last(r'CONSOLE: cells at (\d+),(\d+), (\d+) by (\d+), each (\d+)x(\d+)$', text[at:])
        time.sleep(4)
        ppm = shot('amber')
        if cells:
            x0, y0, cols, rows, cw, ch = (int(v) for v in cells)
            px = pixel(ppm, x0 + cols * cw - 2, y0 + rows * ch - 2)     # its last cell: empty, the ground
            check("the screen: the console's last cell in Amber's ground (#%s)" % AMBER['term'], near(px, AMBER['term']), px)
        else:
            check("the screen: the console's last cell in Amber's ground (#%s)" % AMBER['term'], False, 'no cells line')

        # Appearance again: the scheme "Theme" -- the theme's own colours back (the font kept: the selector's alone)
        text, fb, schemes, pv, ok = appearance(text, 'again')
        check("Appearance's font button: %s now" % FONT2, fb and fb.group(1) == FONT2, fb and fb.group(1))
        at = len(text)
        click(*schemes['theme'])
        text = log(r'DESKTOP: appearance: preview theme', 20, after=at)
        click(int(ok.group(1)), int(ok.group(2)))
        text = looks(r'CONSOLE: look %s, cells \d+x\d+, colors \(theme\)' % FONT2, at)
        r, inf = base0.ssh('cat ~/.config/gemx/THEME.INF', timeout=30)
        check('THEME.INF: no colors line (the theme\'s own), mono-font kept',
              not re.search(r'^colors\b', inf, re.M) and 'mono-font = %s' % FONT2 in inf, inf)
        now = re.findall(r'CONSOLE: look (.*)$', text[at:], re.M)
        check("both consoles at once: the theme's colours (black on white), %s kept" % FONT2,
              len(now) >= 2 and all(re.match(r'%s, cells \d+x\d+, colors \(theme\), ground ffffff ink 000000'
                                             % re.escape(FONT2), s) for s in now[-2:]), text[at:][-800:])
        check("Notepad at once: the theme's colours, %s kept" % FONT2,
              re.search(r'NOTEPAD: look %s, colors \(theme\)' % re.escape(FONT2), text[at:]), text[at:][-600:])

        # all as nothing chosen: settheme --mono "" "" (the font's way back)
        at = len(text)
        base0.ssh('%ssettheme --mono "" ""' % T, timeout=30)
        text = looks(r'CONSOLE: look Fira Code 10, cells 8x16', at)
        time.sleep(3)

        # the font and the scheme, once
        at = len(text)
        r, out = base0.ssh('%ssettheme --mono "%s" %s' % (T, FONT, SCHEME), timeout=30)
        check('settheme --mono "%s" %s: written, GEM.PRG told' % (FONT, SCHEME),
              'SETTHEME: mono %s, colors %s' % (FONT, SCHEME) in out, out)
        r, inf = base0.ssh('cat ~/.config/gemx/THEME.INF', timeout=30)
        check("THEME.INF: mono-font and colors (Appearance's keys)",
              'mono-font = %s' % FONT in inf and 'colors = %s' % SCHEME in inf, inf)
        text = looks(r'CONSOLE: look Liberation Mono 12', at)
        np = re.escape('NOTEPAD: look Liberation Mono 12, colors night, ground %(ground)s ink %(ink)s keyword %(keyword)s'
                       % NIGHT)
        check("Notepad: restyled at once -- Liberation Mono 12, Night's ground, ink and keywords",
              re.search(np, text[at:]), text[at:][-800:])
        after = re.findall(r'CONSOLE: look Liberation Mono 12, cells (\d+)x(\d+), colors night, '
                           r'ground (\w+) ink (\w+)', text[at:], re.M)
        check("both consoles restyled at once: Liberation Mono 12 in its own cells, Night's ground and ink",
              len(after) >= 2 and all((g, i) == (NIGHT['ground'], NIGHT['ink']) and (w, h) != ('8', '16')
                                      for w, h, g, i in after[:2]), text[-800:])
        cells = last(r'CONSOLE: cells at (\d+),(\d+), (\d+) by (\d+), each (\d+)x(\d+)$', text)
        check('the console on top laid out again in the new cells',
              cells and after and (cells[4], cells[5]) == after[-1][:2], str(cells))
        time.sleep(4)
        ppm = shot('night')
        if cells:
            x0, y0, cols, rows, cw, ch = (int(v) for v in cells)
            px = pixel(ppm, x0 + cols * cw - 2, y0 + rows * ch - 2)     # its last cell: empty, the ground
            check("the screen: the console's last cell in Night's ground (#%s)" % NIGHT['ground'],
                  near(px, NIGHT['ground']), px)

        # back to the theme's own
        at = len(text)
        r, out = base0.ssh('%ssettheme --mono "" ""' % T, timeout=30)
        text = looks(r'CONSOLE: look Fira Code 10, cells 8x16', at)
        back = re.findall(r'CONSOLE: look (.*)$', text[at:], re.M)
        check("the theme's own again: both consoles Fira Code 10 in 8x16 cells, black on white",
              len(back) >= 2 and all(s.startswith('Fira Code 10, cells 8x16, colors (theme), ground ffffff ink 000000')
                                     for s in back[-2:]), text[-800:])
        check('Notepad: the theme\'s colours again',
              re.search(r'NOTEPAD: look Fira Code 10, colors \(theme\)', text[at:]),
              text[-600:])
        time.sleep(3)
        shot('theme')

        base0.ssh(KILL % '*/GEM.PRG', timeout=30)
        text = log(r'^GEM: ended|^GEM: quit', 40)
        check('the session ended', re.search(r'^GEM: ended|^GEM: quit', text, re.M), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0o: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0o: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
