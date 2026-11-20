# mac1.py - mac1: X8 to X14 on the Mac mini Late 2014's hardware, checked as it runs
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\mac\mac1.py [ADDRESS[:PORT]]
#
# The Mac boots the mac0 stick (tools\mkdisk.py mac0) on the LAN, as mac0 has it; ADDRESS is its DHCP address
# (default $MAC).  A dry run in QEMU: tools\mkdisk.py mac0 qemu, its disk booted with a display, and
# 127.0.0.1:2231 (base0's port) -- the Mac's hardware checks then fail, as they should.  Over SSH as the gate
# person (base0's key), every program in the session already on the Mac's screen:
#   - the kernel's log (INIT's boot log on a test stick writes /var/log/kernel.log; dmesg is root's): i915,
#     tg3, the CS4208 and HDMI sound, applesmc; no oops, no tg3 DMA failure (mac0's owed check);
#   - the guards: lockdown integrity, IPE and Landlock among the LSMs, Yama's ptrace scope;
#   - Movies (X11's owed check): a 1080p H.264 film with a 440 Hz tone, made by the GPU's encoder, opened in
#     Movies and decoded by the i965 through VA-API (mpv's vaapi-copy), its frames at the film's rate, its sound
#     running in an ALSA device of the Mac's; a screenshot of the Desktop;
#   - WebKit (X14) on the Mac's CPU: JavaScriptCore's tiers, the JIT's pool two views of one memfd, no mapping
#     in the web process both writable and executable, the JIT well ahead of the interpreter; the web process
#     in bubblewrap's sandbox (its own user, PID, network and UTS namespaces, seccomp, no ~/web);
#   - WebKit's media (web3's page): a clip in ~/media through GStreamer in the sandboxed web process, its
#     frames painted and Web Audio running; a screenshot of the Desktop.
# Results and screenshots in claudelocal\gemx\out\mac1-check.
import os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tests', 'qemu'))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import web0  # noqa: E402
import web2  # noqa: E402

KEY = os.path.join('D:\\claudelocal', 'gemx', 'out', 'base0', 'gate_key')
WORK = os.path.join('D:\\claudelocal', 'gemx', 'out', 'mac1-check')
OPTS = ['-i', KEY, '-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'BatchMode=yes',
        '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR']
WEB = '/home/gate/web'
MEDIA = '/home/gate/media'
MOVIES = '/Applications/Movies.gbx/Movies.prg'
SHOT = '/Applications/Screenshot.gbx/Screenshot.prg'
# a program of the session's, ended by its path (no pkill on the system; the shell's own line starts "sh")
STOP = "for p in /proc/[0-9]*; do grep -qa '^%s' $p/cmdline 2>/dev/null && kill ${p#/proc/}; done; true"
# the ALSA playback devices a program (by its path) holds open: "PCM CARD-ID pcmCxDyp" (dmix plays inside the
# program; the kernel has no SND_VERBOSE_PROCFS, so no PCM status files)
PLAYING = ("for p in /proc/[0-9]*; do grep -qa '^%s' $p/cmdline 2>/dev/null || continue; for f in $p/fd/*; do "
           "l=$(readlink $f); case $l in /dev/snd/pcmC*p) c=${l#/dev/snd/pcmC}; c=${c%%D*}; "
           "echo PCM $(cat /proc/asound/card$c/id) ${l#/dev/snd/};; esac; done; done")
failed = []


def check(ok, what, detail=''):
    print('mac1: %-4s %s%s' % ('ok' if ok else 'FAIL', what, ('  (' + detail[-500:] + ')') if detail and not ok else ''),
          flush=True)
    if not ok:
        failed.append(what)


def main(argv):
    where = argv[0] if argv else os.environ.get('MAC', '')
    if not where:
        sys.exit('mac1: the Mac\'s address, please (py -I tests\\mac\\mac1.py ADDRESS)')
    host, _, port = where.partition(':')
    port_opt = ['-p', port] if port else []
    os.makedirs(WORK, exist_ok=True)

    def ssh(cmd, timeout=120):
        r = subprocess.run(['ssh'] + OPTS + port_opt + ['gate@' + host, cmd], capture_output=True, timeout=timeout)
        return r.returncode, r.stdout.decode('utf-8', 'replace') + r.stderr.decode('utf-8', 'replace')

    def put(src, dst):
        return subprocess.run(['scp', '-q'] + OPTS + (['-P', port] if port else []) + [src, 'gate@%s:%s' % (host, dst)],
                              capture_output=True, timeout=120).returncode == 0

    def save(name, text):
        open(os.path.join(WORK, name), 'w', encoding='utf-8').write(text)

    def wait_log(log, pattern, secs, start=0):
        text = ''
        for _ in range(secs):
            text = ssh('cat %s 2>/dev/null' % log, 30)[1]
            if re.search(pattern, text[start:], re.M):
                break
            time.sleep(1)
        return text

    def screenshot(name):
        rc, out = ssh('rm -rf ~/Pictures; %s -now 2>&1; ls ~/Pictures' % SHOT, 60)
        png = os.path.join(WORK, name)
        if re.search(r'Screenshot .*\.png', out):            # (cat, not scp: the name has spaces)
            r = subprocess.run(['ssh'] + OPTS + port_opt + ['gate@' + host, 'cat ~/Pictures/*.png'], capture_output=True,
                               timeout=60)
            open(png, 'wb').write(r.stdout)
        return os.path.exists(png) and open(png, 'rb').read(8) == b'\x89PNG\r\n\x1a\n'

    rc, out = ssh('uname -sr; cat /proc/sys/kernel/hostname; grep MemTotal /proc/meminfo', 30)
    if rc != 0:
        sys.exit('mac1: FAILED: no SSH to %s (%s)' % (where, out.strip()[-200:]))
    check('gemx-mac0' in out and 'Linux 6.18' in out, 'reached at %s: Gem-X on Linux 6.18' % where, out)

    # ---- the kernel's log and the guards
    rc, kl = ssh('cat /var/log/kernel.log', 30)
    save('kernel.log', kl)
    hw = [(r'\[drm\] Initialized i915 .* for 0000:00:02\.0', 'i915 (HD 5000)'),
          (r'tg3 0000:03:00\.0 eth0: Tigon3 \[partno', 'tg3 (BCM57766)'),
          (r'CS4208', "the Mac's codec (CS4208)"), (r'HDA Intel HDMI|HDMI/DP', 'HDMI sound'),
          (r'applesmc: key=', 'applesmc (DMI)')]
    missing = [label for pat, label in hw if not re.search(pat, kl)]
    bad = re.findall(r'^.*(?:Oops|BUG:|Unable to obtain 64 bit DMA|segfault at).*$', kl, re.M)
    check(rc == 0 and kl.strip() and not missing and not bad,
          "the kernel's log: " + ', '.join(label for _, label in hw) + '; no oops, no DMA failure, no segfault',
          ('missing ' + ', '.join(missing) + ' ' if missing else '') + ' | '.join(bad))
    rc, g = ssh('for f in /sys/kernel/security/lockdown /sys/kernel/security/lsm /proc/sys/kernel/yama/ptrace_scope; '
                'do cat $f; echo; done', 30)      # (the LSM list ends without a newline)
    check('[integrity]' in g and all(x in g for x in ('landlock', 'ipe', 'yama')) and re.search(r'^[123]$', g, re.M),
          'the guards: lockdown integrity; Landlock, IPE and Yama loaded; ptrace scope 1 or more', g)

    # ---- Movies on VA-API (X11's owed check): the film made by the GPU's encoder, with a tone
    ff = '/System/bin/ffmpeg -hide_banner -nostdin -v error -y'
    rc, out = ssh('cd /tmp; %s -vaapi_device /dev/dri/renderD128 -f lavfi -i testsrc2=size=1920x1080:rate=30 '
                  '-f lavfi -i sine=frequency=440:sample_rate=48000 -t 12 -vf format=nv12,hwupload -c:v h264_vaapi '
                  '-b:v 8M -c:a aac -b:a 96k -shortest film.mp4 || '    # (QEMU's dry run: no encoder on its GPU)
                  '%s -f lavfi -i testsrc2=size=1920x1080:rate=30 -f lavfi -i sine=frequency=440:sample_rate=48000 '
                  '-t 12 -c:v mpeg4 -q:v 4 -c:a aac -b:a 96k -shortest film.mp4; ls -l film.mp4' % (ff, ff), 300)
    check(rc == 0 and 'film.mp4' in out, 'the film: 12 s of 1080p H.264 by the GPU, AAC at 440 Hz', out)
    log = '/tmp/movies.out'
    ssh('cd /tmp; (NAPPGUI_TRACE=1 %s /tmp/film.mp4 > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (MOVIES, log), 30)
    text = wait_log(log, r'^MOVIES: at 4 s', 40)
    play = ssh(PLAYING % MOVIES, 30)[1]
    shot = screenshot('desktop-movies.png')
    text = wait_log(log, r'^MOVIES: at 8 s', 20)
    ssh(STOP % MOVIES, 30)
    save('movies.out', text)
    save('asound.txt', play)
    # (mpv's codec names: "H.264 / AVC / MPEG-4 AVC / MPEG-4 part 10")
    op = re.search(r'^MOVIES: opened /tmp/film.mp4: (\d+x\d+), ([\d.]+) s, video (.+), audio (\S+)$', text, re.M)
    check(op and op.group(1) == '1920x1080' and op.group(3).startswith('H.264'),
          'Movies: the film opened (%s)' % (', '.join(op.groups()) if op else '-'), text)
    hw = re.search(r'^MOVIES: decoding by (\S+)$', text, re.M)
    check(hw and hw.group(1).startswith('vaapi'), 'Movies: decoded by the i965 through VA-API (%s)' % (
        hw.group(1) if hw else '-'), text)
    fr = [(int(s), int(n)) for s, n in re.findall(r'^MOVIES: at (\d+) s, (\d+) frames$', text, re.M)]
    rate = (fr[-1][1] - fr[0][1]) / float(fr[-1][0] - fr[0][0]) if len(fr) >= 2 and fr[-1][0] > fr[0][0] else 0
    check(rate >= 27, 'Movies: its frames at the film\'s rate (%.1f a second, the film 30)' % rate, text[-400:])
    run = sorted(set(re.findall(r'^PCM (\S+ pcmC\d+D\d+p)$', play, re.M)))
    check(run, "Movies: its sound playing through an ALSA device of the Mac's (%s)" % (', '.join(run) or 'none'), play)
    check(shot, 'Screenshot -now: the Desktop with Movies playing (desktop-movies.png)')

    # ---- WebKit (X14): the JIT, its two views, the sandbox
    exe = web0.webwin(WORK)
    ssh('mkdir -p %s %s' % (WEB, MEDIA), 30)
    ok = all(put(s, d) for s, d in ((exe, WEB + '/webwin'),
                                     (os.path.join(REPO, 'tests', 'web', 'jit.html'), WEB + '/jit.html'),
                                     (os.path.join(REPO, 'tests', 'web', 'media.html'), MEDIA + '/media.html')))
    check(ok and ssh('chmod 755 %s/webwin' % WEB, 30)[0] == 0, 'webwin, jit.html and media.html copied')

    def page(name, env, url, secs):
        log = '/tmp/%s.out' % name
        ssh('cd /tmp; (env %s %s/webwin %s %d 640 420 > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (env, WEB, url, secs, log),
            30)
        return log, wait_log(log, r'^WEBWIN (js|load failed)', 90)

    log, text = page('jit', 'JSC_reportCompileTimes=true', 'file://%s/jit.html' % WEB, 30)
    maps = ssh(web2.MAPS, 30)[1]
    rc, sb = ssh(web0.SANDBOX, 30)
    save('jit.out', text)
    save('jit-maps.log', maps)
    save('sandbox.log', sb)
    r = re.search(web2.RESULT, text, re.M)
    tiers = set(re.findall(r'^Optimized work#.*? using (\w+) with ', text, re.M))
    check(r and 'Baseline' in tiers and 'DFG' in tiers and any(t.startswith('FTL') for t in tiers),
          "JavaScriptCore: the page's results; compiled by %s" % ', '.join(sorted(tiers)), text[-500:])
    v = web2.views(maps)
    check(v.get('r-xs', 0) >= 500 and v.get('rw-s') == v.get('r-xs') and maps and not web2.wx(maps),
          "the JIT's pool: two views of one memfd (%s MB r-x, %s MB rw-); %d mappings writable and executable"
          % (v.get('r-xs'), v.get('rw-s'), len(web2.wx(maps))), maps[-400:])
    apart = sorted(n for n, a, b in re.findall(r'^NS (\w+) (\S+) (\S+)$', sb, re.M) if a != b)
    check(re.search(r'^PARENT \S*bwrap ', sb, re.M) and apart == ['net', 'pid', 'user', 'uts']
          and re.search(r'^SECCOMP 2$', sb, re.M) and re.search(r'^WEBDIR unseen$', sb, re.M),
          'the web process in the sandbox: bwrap, its own %s namespaces, seccomp, ~/web unseen' % '/'.join(apart), sb)
    ssh(STOP % (WEB + '/webwin'), 30)
    time.sleep(2)
    jit_ms = int(r.group(1)) if r else None
    _, text = page('jit-time', 'JSC_useJIT=true', 'file://%s/jit.html' % WEB, 30)
    r = re.search(web2.RESULT, text, re.M)
    jit_ms = int(r.group(1)) if r else jit_ms
    ssh(STOP % (WEB + '/webwin'), 30)
    time.sleep(2)
    _, text = page('nojit', 'JSC_useJIT=false', 'file://%s/jit.html' % WEB, 60)
    r = re.search(web2.RESULT, text, re.M)
    int_ms = int(r.group(1)) if r else None
    ssh(STOP % (WEB + '/webwin'), 30)
    check(jit_ms and int_ms and jit_ms * 1.5 <= int_ms,
          'the JIT well ahead of the interpreter (%s ms against %s ms)' % (jit_ms, int_ms), text[-400:])

    # ---- WebKit's media in the sandbox (web3's page and clip)
    rc, out = ssh('%s -f lavfi -i testsrc2=size=320x240:rate=25 -f lavfi -i sine=frequency=880:sample_rate=48000 -t 3 '
                  '-c:v mpeg4 -q:v 4 -c:a aac -b:a 96k -shortest %s/clip.mp4 && ls -l %s/clip.mp4' % (ff, MEDIA, MEDIA), 120)
    time.sleep(2)
    log, text = page('media', 'WEBWIN_SANDBOX=' + MEDIA, 'file://%s/media.html?tone=1500' % MEDIA, 20)
    shot = screenshot('desktop-media.png')
    ssh(STOP % (WEB + '/webwin'), 30)
    save('media.out', text)
    r = re.search(r'^WEBWIN js (.*)$', text, re.M)
    res = r.group(1) if r else ''
    pl = re.search(r'played (\d+\.\d) frames (-?\d+)', res)
    check(rc == 0 and pl and float(pl.group(1)) >= 2.9 and int(pl.group(2)) > 0 and re.search(r'meta 320x240 3\.0', res),
          'the page: the clip in ~/media played to its end in the sandbox (%s s, %s frames painted)'
          % (pl.group(1) if pl else '?', pl.group(2) if pl else '?'), text[-500:])
    check(re.search(r'audio running \d+', res), "Web Audio's context running", res)
    check(shot, 'Screenshot -now: the Desktop with the page (desktop-media.png)')

    print('mac1: %d failed' % len(failed) if failed else 'mac1: PASSED')
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
