# gem0m.py - gate gem0m (X6i): one look, one language (D19) -- theme, font and language changed once in
# the settings; a GEM program, an AESXCL program and Geany follow; one text stack (the NetBSD edition's N8d gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem0m.py [DISK]
#
# A copy of the base0 disk boots with a display, QEMU's virtio keyboard, mouse and tablet; as the
# first person over SSH, GEM.PRG /X starts the Desktop (GEM's), Notepad (AESXCL's since X22: base0.app_prg, with
# AXAPPS the build since the disk) and Geany (GTK's), GTK_GEMX_MENU_TRACE and AXTRACE set.
#   - At the start: GEM.PRG's LANG the settings' (none written: INIT's); TOS4 with TOS-X4 (Geany's); Notepad's
#     menu bar GEM's.
#   - The settings, as the Desktop writes them (tests/gem/settheme.c, setlang.c): Platinum with the text
#     font Noto Sans 12 -- GEM's theme Platinum, Notepad drawn in it again at once (AP_THEME: the AES's look,
#     AESXCL's controls), GTK's Mac-OS-9 and its font Noto Sans 12 in Geany at once; then Greek, el_GR -- the
#     Desktop's words its catalogue's and the AES's (AP_LANG, gem/lang's .po), Notepad's menus relabelled at
#     once (AESXCL's OnLanguageChange, its pack's po/el.po), Geany told and its words GTK's and its own catalogue's at its
#     next start: Geany started again by GEM.PRG (tests/gem/launch.c) comes up in Greek.
#   - One text stack: a Greek line with an Arabic word in a GEM window (libvdi: FreeType, FriBidi) and a
#     GTK window (Pango: HarfBuzz, FriBidi), the same faces by fontconfig -- the screenshot shows both.
# (The NetBSD edition's check of Greek number and date formats is left out: they are the C library's locale data,
# which NetBSD has and musl does not -- musl translates messages, its formats stay C's.)
# Screenshots of each are kept in out\gem0m.
import os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import base0, gem0a, gem0i, gemx  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem0m')
GEM = '/System/GEM/libexec/GEM.PRG'
DESKTOP = '/System/GEM/libexec/Desktop.axf/Desktop.prg'
GEANY = '/System/bin/geany'
T = '~/gemt/'
LOG = '/tmp/gem0m.out'
KILL = 'for p in /proc/[0-9]*; do case $(readlink $p/exe 2>/dev/null) in %s) kill ${p#/proc/};; esac; done'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem0m: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def found(pattern, text):
    return re.search(pattern, text, re.M) is not None


def log(pattern, secs=60):
    text = ''
    for _ in range(secs):
        r, text = base0.ssh('cat %s' % LOG, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, 'gem0m.out.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem0m: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos', '-lm']
    progs = {n: gemx.program([os.path.join(REPO, 'tests', 'gem', n + '.c')], os.path.join(OUT, n), libs,
                             flags=gemx.gem_flags()) for n in ('settheme', 'setlang', 'launch', 'textmix')}
    progs['textmix-gtk'] = gem0i.gtk_program([os.path.join(REPO, 'tests', 'gtk', 'textmix.c')],
                                             os.path.join(OUT, 'textmix-gtk'))
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 25, gem=True)

    def shot(name):
        m.screendump(os.path.join(OUT, name + '.ppm'))
        base0.png_from_ppm(os.path.join(OUT, name + '.ppm'), os.path.join(OUT, name + '.png'))

    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/gemt')
        check('the test programs copied to ~/gemt', all(gem0a.put(p, 'gemt/' + n) for n, p in progs.items()))
        base0.ssh('rm -f ~/.config/gemx/THEME.INF ~/.config/gemx/LANG.INF; printf "One look, one language\\n" > '
                  '/tmp/gem0m.txt; printf "GemX\\n" > /tmp/np.txt', timeout=30)
        notepad = base0.app_prg('Notepad')  # (AXAPPS: Notepad on AESXCL, the build since the disk)
        base0.ssh('cd /tmp; (GTK_GEMX_MENU_TRACE=1 AXTRACE=1 %s /X %s +/T %s +/tmp/np.txt %s '
                  '+/tmp/gem0m.txt > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, DESKTOP, notepad, GEANY, LOG),
                  timeout=30)
        log(r'^GTKGEM: theme TOS-X4$', 120)
        text = log(r'^AESXCL: menu bar "Notepad" ', 30)
        check("GEM.PRG: LANG from the settings (none written: INIT's)", found(r'^GEM: LANG ', text), text[-600:])
        check('Geany: TOS-X4', found(r'^GTKGEM: theme TOS-X4$', text), text[-600:])
        check("Notepad: over the AES, its menu bar GEM's", found(r'^AESXCL: menu bar "Notepad" .*"File"', text),
              text[-600:])
        time.sleep(8)
        shot('start')

        # theme and font, once
        r, out = base0.ssh('%ssettheme platinum "Noto Sans 12"' % T, timeout=30)
        check('settheme platinum, Noto Sans 12: written, GEM.PRG told', 'SETTHEME: platinum' in out, out)
        log(r'^GTKGEM: font Noto Sans 12$', 40)
        log(r'^GTKGEM: theme Mac-OS-9$', 20)    # (Geany: the font's line first, its theme's after it)
        text = log(r'^AESXCL: theme ', 20)
        check('GEM: Platinum', found(r'^GEM: theme platinum', text), text[-600:])
        check("Notepad: drawn again in Platinum at once (the AES's look, AP_THEME)",
              re.search(r'^AESXCL: theme platinum', text, re.M | re.I), text[-600:])
        check('Geany: Mac-OS-9 at once', found(r'^GTKGEM: theme Mac-OS-9$', text), text[-600:])
        check('Geany: its text font Noto Sans 12 at once', found(r'^GTKGEM: font Noto Sans 12$', text), text[-600:])
        time.sleep(6)
        shot('platinum-12')

        # the language, once
        r, out = base0.ssh('%ssetlang el_GR' % T, timeout=30)
        check("setlang el_GR: written, GEM.PRG's LANG, every program told", 'SETLANG: el_GR.UTF-8' in out, out)
        log(r'^GTKGEM: language el_GR.UTF-8, 0 told$', 40)
        text = log(r'^DESKTOP: language el_GR.UTF-8', 20)
        po = open(os.path.join(REPO, 'gem', 'lang', 'el', 'desktop.po'), encoding='utf-8').read()
        el = [(re.search(r'^msgid "%s"\nmsgstr "(.*)"$' % w, po, re.M).group(1) or w) for w in ('File', 'Cancel')]
        check("the Desktop: its words and the AES's in Greek at once (desktop.mo, aes.mo: \"%s\", \"%s\")" % tuple(el),
              found(r'^DESKTOP: language el_GR.UTF-8: "%s", "%s"$' % tuple(re.escape(w) for w in el), text), text[-600:])
        text = log(r'^AESXCL: language "el', 20)  # (after Notepad's menu bar is built again and traced)
        check("Notepad: told (AP_LANG, AESXCL's)", found(r'^AESXCL: language "el', text), text[-600:])
        check('Geany: told (no one asked: next start)', found(r'^GTKGEM: language el_GR.UTF-8, 0 told$', text),
              text[-600:])
        time.sleep(3)
        text = log(r'^AESXCL: menu bar "Notepad" .*"Αρχείο"', 20)
        check("Notepad: its menus relabelled at once (po/el.po's pack)",
              found(r'^AESXCL: menu bar "Notepad" .*"Αρχείο"', text), text[-600:])
        time.sleep(5)
        shot('greek')

        # Geany at its next start: GEM.PRG's LANG, GTK's and Geany's catalogues
        base0.ssh(KILL % '*/geany', timeout=30)
        log(r'^GEM: GEANY +\(slot \d+\) gone', 30)
        r, out = base0.ssh('%slaunch %s /tmp/gem0m.txt' % (T, GEANY), timeout=30)
        check('Geany started again by GEM.PRG', 'LAUNCH: ' in out and 'not' not in out, out)
        text = log(r'^GTKGEM: menu _?Αρχείο', 60)
        check("Geany: its menus in Greek at its next start (geany.mo)",
              found(r'^GTKGEM: menu (_?)Αρχείο', text), text[-800:])
        time.sleep(8)
        shot('geany-greek')

        # one text stack: the same line in a GEM window and a GTK window
        base0.ssh('rm -f /tmp/textmix.done', timeout=30)
        base0.ssh('%slaunch %stextmix' % (T, T), timeout=30)
        base0.ssh('%slaunch %stextmix-gtk' % (T, T), timeout=30)
        log(r'^TEXTMIX-GTK: shown', 40)
        text = log(r'^TEXTMIX: drawn', 20)
        check('libvdi: the line drawn, Noto Sans found', found(r'^TEXTMIX: drawn, font [2-9]', text), text[-400:])
        check('Pango: the line shown', found(r'^TEXTMIX-GTK: shown', text), text[-400:])
        time.sleep(4)
        shot('textmix')
        base0.ssh('touch /tmp/textmix.done', timeout=30)

        # a language of 2026-11-22 with a three-letter code (D33): Upper Sorbian, its catalogue's words at once
        po = open(os.path.join(REPO, 'gem', 'lang', 'hsb', 'desktop.po'), encoding='utf-8').read()
        want = [(re.search(r'^msgid "%s"\nmsgstr "(.*)"$' % w, po, re.M).group(1) or w)   # (no donor's: English)
                for w in ('File', 'Cancel')]
        r, out = base0.ssh('%ssetlang hsb_DE' % T, timeout=30)
        text = log(r'^DESKTOP: language hsb_DE.UTF-8', 20)
        check('the Desktop in Upper Sorbian at once, hsb_DE ("%s", "%s")' % tuple(want),
              'SETLANG: hsb_DE.UTF-8' in out and
              found(r'^DESKTOP: language hsb_DE.UTF-8: "%s", "%s"$' % tuple(re.escape(w) for w in want), text),
              out + text[-600:])
        time.sleep(4)
        shot('sorbian')

        base0.ssh(KILL % '*/GEM.PRG', timeout=30)
        text = log(r'^GEM: ended|^GEM: quit', 40)
        check('the session ended', found(r'^GEM: ended|^GEM: quit', text), text[-300:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gem0m: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem0m: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
