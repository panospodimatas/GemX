# gem68.py - gate gem68 (X12): Atari programs on GemX -- GEM68 (Musashi's 68030), C:, binfmt_misc
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gem68.py [DISK]
#
# A copy of the base0 disk boots with a display and QEMU's HD Audio (its output a WAV file here).  The bare-metal edition's G11
# test programs (tests/68k/mkprogs.py, assembled here by tools/asm68.py) go to the gate person's ~/Atari, C:'s
# folder.  As the gate person, over SSH and at the keyboard:
#   - /System/GEM/libexec/GEM68.PRG there; the kernel's binfmt_misc has INIT's GEM68 rule (magic 601Ah, F);
#   - run from a shell like any program (the kernel gives each to GEM68): HELLO.TOS (VT52, the ST's sharp s as
#     UTF-8, its exit code 3), FILES.TOS (its files on C:, Fsfirst on its folder), SYS.TOS, FALCON.TOS (a
#     Falcon030 with its 68881), SPEED.TOS (Musashi's speed: its exit code the 200 Hz ticks of 9 million
#     instructions), TONE68.TOS (the Falcon's DMA sound and the YM2149);
#   - C:'s old view: DIR.TOS lists its root, a long name upper case 8.3;
#   - GEMWIN.PRG under GEM.PRG /X: its alert answered, its window with "Atari on GemX" (screenshot), a key
#     closes it, GEM.PRG /X ends;
#   - QEMU's WAV: TONE68's 1001 Hz and 440 Hz.
#   - C: and nothing more (2026-11-21): ~/Atari there from the account's start; HELLO.TOS outside it (~, ~/Documents,
#     given to GEM68.PRG) not run, "not on C:" and 126; a link in C: to a program outside not run, one from
#     ~/Desktop into C: runs; ESCAPE.TOS: through C:\OUTSIDE (a link to ~/Documents) nothing read, made or run;
#     ~/Atari gone: GEM68 makes it again.
# A screenshot in out\gem68.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import base0  # noqa: E402
import pim0  # noqa: E402
from snd0 import goertzel, wav_samples  # noqa: E402

OUT = os.path.join(os.path.dirname(base0.OUT), 'gem68')
PROGS = os.path.join(os.path.dirname(base0.OUT), 'tests68k')
GEM = '/System/GEM/libexec/GEM.PRG'
ATARI = '/home/gate/Atari'

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gem68: %-96s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail[-700:]) if detail and not ok else ''))
    sys.stdout.flush()


def wait_log(log, pattern, secs=60, since=0):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % log, timeout=30)
        if re.search(pattern, text[since:], re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(log) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gem68: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    r = subprocess.run([sys.executable, '-I', os.path.join(REPO, 'tests', '68k', 'mkprogs.py'), PROGS],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit('gem68: mkprogs: ' + r.stderr[-800:])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    wav = os.path.join(OUT, 'out.wav')
    if os.path.exists(wav):
        os.remove(wav)
    m = base0.Machine(disk, 123, gem=True, wav=wav)
    try:
        up = m.wait_for(r'^GemX INIT: ready$', 120) and base0.ssh_ready()
        check('INIT ready, SSH', up)
        r, out = base0.ssh('ls -l /System/GEM/libexec/GEM68.PRG; cat /proc/sys/fs/binfmt_misc/GEM68', timeout=30)
        check("GEM68.PRG there; binfmt_misc's GEM68 rule (magic 601a, F) INIT's",
              'GEM68.PRG' in out and 'enabled' in out and 'interpreter /System/GEM/libexec/GEM68.PRG' in out
              and 'magic 601a' in out and 'flags: F' in out, out)
        r, out = base0.ssh('test -d %s && echo there' % ATARI, timeout=30)
        check("~/Atari, C:, there from the account's start (account add's folders)", 'there' in out, out)
        base0.ssh('mkdir -p %s/TEMP' % ATARI, timeout=30)          # (FILES.TOS's C:\TEMP)
        ok = all(pim0.put(open(os.path.join(PROGS, n), 'rb').read(), '%s/%s' % (ATARI, n), '755')
                 for n in sorted(os.listdir(PROGS)))
        check('the 68000 programs in ~/Atari (C:)', ok)

        r, out = base0.ssh('cd ~/Atari && ./HELLO.TOS; echo "rc=$?"', timeout=60)
        check('HELLO.TOS from a shell: its text (VT52 reverse video, the sharp s), its exit code 3',
              'HELLO from an ST program:' in out and 'straße' in out and 'rc=3' in out, out)
        r, out = base0.ssh('cd ~ && ~/Atari/FILES.TOS; echo "rc=$?"', timeout=60)
        check('FILES.TOS: its files on C: (its own folder), Fsfirst there', 'FILES ok' in out and 'rc=0' in out, out)
        r, out = base0.ssh('~/Atari/SYS.TOS; echo "rc=$?"; ~/Atari/FALCON.TOS; echo "rc=$?"', timeout=60)
        check('SYS.TOS and FALCON.TOS: the system variables, the cookies, a Falcon030 and its 68881',
              'SYS ok' in out and 'FALCON ok' in out, out)
        r, out = base0.ssh('~/Atari/SPEED.TOS; echo "rc=$?"', timeout=120)
        ticks = re.search(r'rc=(\d+)', out)
        mips = 9.0 / (int(ticks.group(1)) / 200.0) if ticks and int(ticks.group(1)) else 0
        # under TCG (base0.SLOW: an arm64 emulated) Musashi's speed is the emulator's: it ran and was timed, no limit
        check("SPEED.TOS: 9 million instructions in %s ticks (%.0f MIPS; a Falcon's about 5)%s"
              % (ticks.group(1) if ticks else '?', mips, ' -- under TCG, no limit' if base0.SLOW > 1 else ''),
              ticks and 0 < int(ticks.group(1)) < (256 if base0.SLOW > 1 else 255), out)

        pim0.put(b'x', ATARI + '/Report for 2026.txt', '644')
        r, out = base0.ssh('cd /tmp && ~/Atari/DIR.TOS; echo "rc=$?"', timeout=60)
        names = out.split()
        check("C:'s old view: DIR.TOS's Fsfirst/Fsnext lists \"Report for 2026.txt\" as REPORT F.TXT, the rest 8.3",
              'REPORT F.TXT' in out and 'Report' not in out and 'TEMP' in names and 'DIR.TOS' in names
              and 'rc=0' in out, out)

        r, out = base0.ssh('cd /tmp && ~/Atari/MINT68.TOS; echo "rc=$?"', timeout=120)
        check("MINT68.TOS (tos.hyp's calls through GEM68): Fpipe, Tgettimeofday, a handler of Psignal's, the DSP's "
              "echo program, Line-A", 'MINT68 ok' in out and 'rc=0' in out, out)

        r, out = base0.ssh('~/Atari/TONE68.TOS; echo "rc=$?"', timeout=60)
        check('TONE68.TOS: the Falcon\'s DMA sound and the YM2149 played', 'TONE68 done' in out and 'rc=0' in out, out)

        # C: and nothing more (2026-11-21): an Atari program runs only from C:, and GEM68 reaches nothing outside it
        base0.ssh('cp ~/Atari/HELLO.TOS ~/HELLO.TOS && cp ~/Atari/HELLO.TOS ~/Documents/HELLO.TOS && '
                  'chmod 755 ~/HELLO.TOS ~/Documents/HELLO.TOS && echo secret > ~/Documents/SECRET.TXT && '
                  'ln -sfn ~/Documents ~/Atari/OUTSIDE && ln -sf ~/HELLO.TOS ~/Atari/LINK.TOS && '
                  'ln -sf ~/Atari/HELLO.TOS ~/Desktop/HELLO.TOS', timeout=30)
        r, out = base0.ssh('cd ~ && ./HELLO.TOS; echo "rc=$?"; ~/Documents/HELLO.TOS; echo "rc=$?"; '
                           '/System/GEM/libexec/GEM68.PRG ~/HELLO.TOS; echo "rc=$?"', timeout=60)
        check('an Atari program outside C: not run -- from a shell, from ~/Documents, given to GEM68.PRG itself: '
              '"not on C:", exit code 126', 'HELLO from' not in out and out.count('not on C:') == 3
              and out.count('rc=126') == 3, out)
        r, out = base0.ssh('~/Atari/LINK.TOS; echo "rc=$?"; ~/Desktop/HELLO.TOS; echo "rc=$?"', timeout=60)
        check("links: one in C: to a program outside not run; one elsewhere to a program in C: runs (HELLO's 3)",
              out.count('not on C:') == 1 and 'rc=126' in out and 'HELLO from' in out and 'rc=3' in out, out)
        r, out = base0.ssh('cd ~/Atari && ./ESCAPE.TOS; echo "rc=$?"; ls ~/Documents', timeout=60)
        check('ESCAPE.TOS: through C:/OUTSIDE (a link to ~/Documents) no file read or made, no program run; '
              '../../ stays on C:; C:/TEMP written','ESCAPE ok' in out and 'rc=0' in out and 'MADE' not in out
              and 'HELLO from' not in out, out)
        r, out = base0.ssh('mv ~/Atari ~/AtariKeep && /System/GEM/libexec/GEM68.PRG ~/AtariKeep/HELLO.TOS; '
                           'echo "rc=$?"; test -d ~/Atari && echo "made again"; '
                           'rmdir ~/Atari && mv ~/AtariKeep ~/Atari && ls ~/Atari | head -3', timeout=60)
        check('C: always there: ~/Atari gone, GEM68 makes it again (and a program left outside it is not run)',
              'made again' in out and 'rc=126' in out and 'HELLO from' not in out, out)
        base0.ssh('rm -f ~/Atari/OUTSIDE ~/Atari/LINK.TOS ~/Desktop/HELLO.TOS', timeout=30)

        log = '/tmp/gemwin.out'
        base0.ssh('cd /tmp; (%s /X %s/GEMWIN.PRG > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, ATARI, log), timeout=30)
        time.sleep(8 * base0.SLOW)
        p = os.path.join(OUT, 'alert.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, 'alert.png'))
        m.keys('ret')                               # (its alert: the default button)
        time.sleep(4 * base0.SLOW)
        m.pointer(1000, 740)
        p = os.path.join(OUT, 'gemwin.ppm')
        m.screendump(p)
        base0.png_from_ppm(p, os.path.join(OUT, 'gemwin.png'))
        w, h, px = base0.ppm(p)
        white = sum(1 for x in range(0, w, 4) for y in range(0, h, 4) if px(x, y) == (255, 255, 255))
        m.keys('spc')                               # (evnt_keybd: a key closes it)
        text = wait_log(log, r'^GEM: ended', 30)
        check('GEMWIN.PRG under GEM.PRG /X: its alert, its window (%d white points), a key ended it' % white,
              white > 2000 and re.search(r'^GEM: ended$', text, re.M) and 'failed' not in text, text[-500:])

        log = '/tmp/nvdi.out'
        base0.ssh('cd /tmp; (GEM68CONSOLE=- %s /X %s/NVDI.PRG > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, ATARI, log), timeout=30)
        text = wait_log(log, r'^GEM: ended', 60)
        check("NVDI.PRG: NVDI 5's font calls as Atari's binding reads them -- the cookie, Arial (Liberation Sans), "
              "vst_arbpt32's fix31, vqt_advance32's ptsout[4..5], v_getbitmap_info's words and its bitmap, "
              "vqt_fontinfo's last character 255 at most",
              'NVDI ok' in text, text[-500:])

        # GDOS (2026-11-22): a program's fonts its fonts, as GDOS gives them (Timeworks Publisher's FONTWID.PRG) --
        # C:\ASSIGN.SYS's, else the GEM fonts it brought in its own folder (found there, nothing written; a DEGAS
        # font, an .FNT too, not one), none for a program in C:'s root; the printer's workstation opens with its own
        # pixel size, none set up (the PDF file's), nothing made when nothing is printed
        sys.path.insert(0, os.path.join(REPO, 'tests', '68k'))
        import mkprogs  # noqa: E402
        base0.ssh('mkdir -p %s/GDOS/FONTS; rm -f ~/Documents/PRINT.PDF; cp %s/GDOS.PRG %s/GDOS/'
                  % (ATARI, ATARI, ATARI), timeout=30)
        pim0.put(mkprogs.gate_fnt(), ATARI + '/GDOS/FONTS/GATE.FNT', '644')
        pim0.put(bytes(2048), ATARI + '/GDOS/FONTS/DEGAS.FNT', '644')

        def gdos_run(prog):
            log = '/tmp/gdos.out'
            base0.ssh('cd /tmp; rm -f %s; (GEM68CONSOLE=- %s /X %s > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (log, GEM, prog, log),
                      timeout=30)
            return wait_log(log, r'^GEM: ended', 60)
        own = gdos_run(ATARI + '/GDOS/GDOS.PRG')        # its own folder's GEM font
        root = gdos_run(ATARI + '/GDOS.PRG')            # in C:'s root: the system's fonts
        pim0.put(b'; the gem68 gate\'s GDOS\r\npath = C:\\GDOS\\FONTS\\\r\n01p SCREEN.SYS\r\nGATE.FNT\r\n'
                 b'21 PRINTER.SYS\r\nGATE.FNT\r\n', ATARI + '/ASSIGN.SYS', '644')
        assign = gdos_run(ATARI + '/GDOS.PRG')          # C:\ASSIGN.SYS's, GDOS's own place
        r, out = base0.ssh('rm -rf %s/ASSIGN.SYS %s/GDOS; ls ~/Documents/PRINT.PDF 2>&1' % (ATARI, ATARI), timeout=30)
        check("GDOS.PRG: the GEM font in its own folder alone (GATE.FNT, id 77; DEGAS.FNT not one), none in C:'s "
              "root, C:\\ASSIGN.SYS's; vqt_fontinfo 255 at most; v_opnwk(21) the printer's, its pixel not the "
              "screen's 372 um, nothing made",
              'GDOS ok' in own and 'GDOS bad A' in root and 'GDOS ok' in assign and 'No such file' in out,
              own[-300:] + root[-300:] + assign[-300:] + out[-200:])
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    x, rate = wav_samples(wav)
    best = {1001: 0.0, 440: 0.0}
    if rate:
        step = rate // 4
        for at in range(0, len(x) - step, step):
            seg = x[at:at + step]
            p = {f: goertzel(seg, rate, f) for f in (300, 440, 700, 1001, 1500, 2500)}
            for f in best:
                best[f] = max(best[f], p[f] / max(max(v for k, v in p.items() if k != f), 1.0))
    check("QEMU's sound output: TONE68's 1001 Hz (%.0f times) and 440 Hz (%.0f times its neighbours)"
          % (best[1001], best[440]), best[1001] > 20 and best[440] > 20)
    print('gem68: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gem68: PASSED (screenshots in %s)' % OUT)


if __name__ == '__main__':
    main(sys.argv[1:])
