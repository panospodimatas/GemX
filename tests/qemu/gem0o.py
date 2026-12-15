# gem0o.py - gate gem0o (B14b): the editor's and terminal's font and colour scheme, chosen once in the settings;
# Notepad and both consoles (bash's, EmuCon's) drawn in them at once, without a restart
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0o.py [DISK]
#
# A copy of the base0 disk boots with a display; as the first person over SSH, GEM.PRG /X starts the Desktop and
# Notepad (AXTRACE set), then two Console windows by GEM.PRG (tests/gem/launch.c): /T, the person's shell, bash,
# and /T EmuCon.
#   - At the start: nothing chosen -- Notepad in Fira Code 10 on the theme's colours, each console Fira Code 10 in
#     8x16 cells, black on white (today's look).
#   - The choice, as the Desktop's Appearance writes it (tests/gem/settheme.c --mono: THEME.INF's mono-font and
#     colors, then AP_THEME): Liberation Mono 12 and the scheme Night -- Notepad restyled at once (its font and the
#     scheme's editor and syntax colours), each console too (its cells the font's own, more columns and rows than
#     fit, the scheme's term.* ground and ink); the screenshot's last cell of the console on top is Night's ground.
#   - The scheme's files on the disk: /System/GEM/share/colors, AES-X's (tools/aesxcl.py colors).
#   - Back to the theme's own (settheme --mono "" ""): the consoles in 8x16 cells, black on white, again.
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

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0o: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def log(pattern, secs=60, count=1):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % LOG, timeout=30)
        if len(re.findall(pattern, text, re.M)) >= count:
            break
        time.sleep(1)
    open(os.path.join(OUT, 'gem0o.out.log'), 'w', encoding='utf-8').write(text)
    return text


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
        base0.ssh('cd /tmp; (AXTRACE=1 %s /X %s %s +/tmp/b14.c > %s 2>&1) </dev/null >/dev/null 2>&1 &'
                  % (GEM, DESKTOP, notepad, LOG), timeout=30)
        text = log(r'NOTEPAD: look ', 90)
        check('Notepad: Fira Code 10, the theme\'s colours (nothing chosen)',
              re.search(r'NOTEPAD: look Fira Code 10, colors \(theme\)', text, re.M), text[-600:])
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

        # the font and the scheme, once
        r, out = base0.ssh('%ssettheme --mono "%s" %s' % (T, FONT, SCHEME), timeout=30)
        check('settheme --mono "%s" %s: written, GEM.PRG told' % (FONT, SCHEME),
              'SETTHEME: mono %s, colors %s' % (FONT, SCHEME) in out, out)
        r, inf = base0.ssh('cat ~/.config/gemx/THEME.INF', timeout=30)
        check("THEME.INF: mono-font and colors (Appearance's keys)",
              'mono-font = %s' % FONT in inf and 'colors = %s' % SCHEME in inf, inf)
        text = log(r'CONSOLE: look Liberation Mono', 40, count=2)
        np = re.escape('NOTEPAD: look Liberation Mono 12, colors night, ground %(ground)s ink %(ink)s keyword %(keyword)s'
                       % NIGHT)
        check("Notepad: restyled at once -- Liberation Mono 12, Night's ground, ink and keywords",
              re.search(np, text), text[-800:])
        after = re.findall(r'CONSOLE: look Liberation Mono 12, cells (\d+)x(\d+), colors night, '
                           r'ground (\w+) ink (\w+)', text, re.M)
        check("both consoles restyled at once: Liberation Mono 12 in its own cells, Night's ground and ink",
              len(after) >= 2 and all((g, i) == (NIGHT['ground'], NIGHT['ink']) and (w, h) != ('8', '16')
                                      for w, h, g, i in after[:2]), text[-800:])
        cells = last(r'^CONSOLE: cells at (\d+),(\d+), (\d+) by (\d+), each (\d+)x(\d+)$', text)
        check('the console on top laid out again in the new cells',
              cells and after and (cells[4], cells[5]) == after[-1][:2], str(cells))
        time.sleep(4)
        ppm = shot('night')
        if cells:
            x0, y0, cols, rows, cw, ch = (int(v) for v in cells)
            px = pixel(ppm, x0 + cols * cw - 2, y0 + rows * ch - 2)     # its last cell: empty, the ground
            check("the screen: the console's last cell in Night's ground (#%s)" % NIGHT['ground'],
                  px == NIGHT['ground'], px)

        # back to the theme's own
        r, out = base0.ssh('%ssettheme --mono "" ""' % T, timeout=30)
        text = log(r'CONSOLE: look Fira Code 10, cells 8x16', 40, count=4)
        back = re.findall(r'CONSOLE: look (.*)$', text, re.M)
        check("the theme's own again: both consoles Fira Code 10 in 8x16 cells, black on white",
              len(back) >= 6 and all(s.startswith('Fira Code 10, cells 8x16, colors (theme), ground ffffff ink 000000')
                                     for s in back[-2:]), text[-800:])
        check('Notepad: the theme\'s colours again',
              re.findall(r'NOTEPAD: look (.*)$', text, re.M)[-1:] and
              re.findall(r'NOTEPAD: look (.*)$', text, re.M)[-1].startswith('Fira Code 10, colors (theme)'),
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
