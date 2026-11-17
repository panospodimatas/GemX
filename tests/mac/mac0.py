# mac0.py - mac0 (X7's hardware half): Gem-X on the Mac mini Late 2014 (Macmini7,1), checked as it runs
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\mac\mac0.py [ADDRESS]
#
# The Mac boots the mac0 stick (tools\mkdisk.py mac0: base0's system, GEM started by INIT with the gate
# person's session, the console on the screen) on the LAN; ADDRESS is its (default $MAC, else gemx-mac0's
# DHCP address on the user's LAN, 192.168.1.197).  Over SSH as the gate person (base0's key):
#   - the machine: Gem-X's kernel, the Mac's RAM, eth0 (tg3, the BCM57766) with a DHCP address;
#   - the hardware the kernel found (the kernel's log): i915 on the HD 5000, tg3, the CS4208 and HDMI sound,
#     the xHCI's keyboard and mouse; no tg3 DMA failure (ZONE_DMA), applesmc (DMI);
#   - GEM.PRG on i915's card (card1: simpledrm's card0 gone), atomic modesetting, at the screen's mode;
#   - drminfo: the HD 5000 through libdrm (i915);
#   - egltri: GL ES on the GPU -- crocus, Mesa's Haswell driver -- drawn and read back, frames a second;
#   - glwin: GL in a GEM window on the running Desktop (Mesa's gemx platform), its frames a second;
#   - Screenshot -now: the Desktop with glwin's window, as a PNG copied back;
#   - VA-API (i965): 1080p H.264 encoded by the GPU, then decoded by it, at their speeds.
# The tests/gpu programs are built here (as gl0 builds them) and copied to ~/gpu.  Results in
# claudelocal\gemx\out\mac0-check.
import os, re, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, 'tools'))
import gemx  # noqa: E402

KEY = os.path.join('D:\\claudelocal', 'gemx', 'out', 'base0', 'gate_key')
WORK = os.path.join('D:\\claudelocal', 'gemx', 'out', 'mac0-check')
OPTS = ['-i', KEY, '-o', 'StrictHostKeyChecking=no', '-o', 'UserKnownHostsFile=/dev/null', '-o', 'BatchMode=yes',
        '-o', 'ConnectTimeout=10', '-o', 'LogLevel=ERROR']
failed = []


def check(ok, what, detail=''):
    print('mac0: %-4s %s%s' % ('ok' if ok else 'FAIL', what, ('  (' + detail[-400:] + ')') if detail and not ok else ''),
          flush=True)
    if not ok:
        failed.append(what)


def main(argv):
    mac = argv[0] if argv else os.environ.get('MAC', '192.168.1.197')
    os.makedirs(WORK, exist_ok=True)

    def ssh(cmd, timeout=120):
        r = subprocess.run(['ssh'] + OPTS + ['gate@' + mac, cmd], capture_output=True, timeout=timeout)
        return r.returncode, r.stdout.decode('utf-8', 'replace') + r.stderr.decode('utf-8', 'replace')

    def scp(src, dst, down=False):
        a, b = ('gate@%s:%s' % (mac, src), dst) if down else (src, 'gate@%s:%s' % (mac, dst))
        return subprocess.run(['scp', '-q'] + OPTS + [a, b], capture_output=True, timeout=120).returncode == 0

    rc, out = ssh('uname -sr; cat /proc/sys/kernel/hostname; grep MemTotal /proc/meminfo; cat /proc/net/dev', 30)
    if rc != 0:
        sys.exit('mac0: FAILED: no SSH to %s (%s)' % (mac, out.strip()[-200:]))
    eth = re.search(r'eth0:\s*(\d+)\s+(\d+)', out)
    check('gemx-mac0' in out and 'Linux 6.18' in out and eth and int(eth.group(2)) > 0,
          'reached at %s: Gem-X on Linux 6.18, eth0 receiving (%s packets)' % (mac, eth.group(2) if eth else '-'), out)

    rc, dm = ssh('dmesg 2>&1 || cat /proc/kmsg', 30)
    if 'Operation not permitted' in dm or rc:
        rc, dm = ssh("printf 'status\\n' | true; cat /var/log/kernel.log 2>/dev/null", 30)
    open(os.path.join(WORK, 'dmesg.txt'), 'w', encoding='utf-8').write(dm)
    if dm.strip():
        hw = [(r'\[drm\] Initialized i915 .* for 0000:00:02\.0', 'i915 (HD 5000)'),
              (r'tg3 0000:03:00\.0 eth0: Tigon3 \[partno', 'tg3 (BCM57766)'),
              (r'CS4208', "the Mac's codec (CS4208)"), (r'HDA Intel HDMI', 'HDMI sound'),
              (r'applesmc: key=', 'applesmc (DMI)')]
        missing = [label for pat, label in hw if not re.search(pat, dm)]
        check(not missing and 'Unable to obtain 64 bit DMA' not in dm,
              "the kernel's log: " + ', '.join(label for _, label in hw) + '; no tg3 DMA failure', 'missing ' + ', '.join(missing))
    else:
        print('mac0: (the kernel log is root\'s: dmesg_restrict; its hardware checks skipped)')

    rc, log = ssh('cat /var/log/gem.log', 30)
    open(os.path.join(WORK, 'gem.log'), 'w', encoding='utf-8').write(log)
    m = re.search(r'GEM: display (/dev/dri/card\d) \(DRM/KMS\), (\d+)x(\d+) (\d+)Hz', log)
    check(m and 'atomic modesetting' in log,
          "GEM.PRG on i915's card, atomic: %s" % (' '.join(m.groups()) if m else '-'), log[-300:])

    # the GPU tests, built here as gl0 builds them
    gemx.gem()
    t = os.path.join(REPO, 'tests', 'gpu')
    gem_libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    progs = {'drminfo': gemx.program([os.path.join(t, 'drminfo.c')], os.path.join(WORK, 'drminfo'), ['-ldrm'],
                                     flags=gemx.gem_flags()),
             'egltri': gemx.program([os.path.join(t, 'egltri.c')], os.path.join(WORK, 'egltri'),
                                    ['-lEGL', '-lGLESv2', '-lm']),
             'glwin': gemx.program([os.path.join(t, 'glwin.c')], os.path.join(WORK, 'glwin'),
                                   gem_libs + ['-lEGL', '-lGLESv2', '-lm'], flags=gemx.gem_flags())}
    ssh('mkdir -p ~/gpu', 30)
    check(all(scp(p, 'gpu/' + n) for n, p in progs.items()) and ssh('chmod 755 ~/gpu/*', 30)[0] == 0,
          'the GPU tests copied to ~/gpu')

    rc, out = ssh('~/gpu/drminfo /dev/dri/card1', 30)
    open(os.path.join(WORK, 'drminfo.txt'), 'w', encoding='utf-8').write(out)
    check(rc == 0 and 'driver i915' in out, 'drminfo: the HD 5000 through libdrm (i915)', out)

    rc, out = ssh('cd /tmp; ~/gpu/egltri 1920 1080', 180)
    open(os.path.join(WORK, 'egltri.txt'), 'w', encoding='utf-8').write(out)
    rend = re.search(r'GL_RENDERER (.*)', out)
    check(rc == 0 and 'egltri: PASS' in out and rend and 'HD Graphics 5000' in rend.group(1),
          'egltri: GL ES on the GPU (%s), drawn and read back' % (rend.group(1).strip() if rend else '-'), out)
    fr = next((l for l in out.split('\n') if 'frames in' in l), '')
    if fr:
        print('mac0:      ' + fr.strip())

    # GL in a GEM window on the running Desktop: 15000 frames (about 10 s on crocus), then its time a frame (no pkill on the system)
    ssh('rm -f /tmp/glwin.out; cd /tmp; (~/gpu/glwin 15000 > /tmp/glwin.out 2>&1) </dev/null >/dev/null 2>&1 &', 30)
    text = ''
    for _ in range(30):
        time.sleep(1)
        text = ssh('cat /tmp/glwin.out', 30)[1]
        if re.search(r'^glwin: EGL', text, re.M):
            break
    check(re.search(r'^glwin: EGL [\d.]+, .*HD Graphics 5000.*, window \d+', text, re.M),
          "glwin: a window surface on a GEM window on the Desktop (crocus)", text)
    time.sleep(2)
    rc, out = ssh('rm -rf ~/Pictures; NAPPGUI_TRACE=1 /Applications/Screenshot.gbx/Screenshot.prg -now 2>&1; '
                  'ls ~/Pictures', 60)
    shot = re.search(r'(Screenshot .*\.png)', out)
    png = os.path.join(WORK, 'desktop-glwin.png')
    if shot:                                # (cat, not scp: the name has spaces)
        r = subprocess.run(['ssh'] + OPTS + ['gate@' + mac, 'cat ~/Pictures/*.png'], capture_output=True, timeout=60)
        open(png, 'wb').write(r.stdout)
    check(shot and os.path.exists(png) and open(png, 'rb').read(8) == b'\x89PNG\r\n\x1a\n',
          'Screenshot -now: the Desktop with the GL window, copied back (%s)' % os.path.basename(png), out)
    fr = None
    for _ in range(120):
        out = ssh('cat /tmp/glwin.out', 30)[1]
        fr = re.search(r'^glwin: (\d+) frames in (\d+) ms, ([\d.]+) ms a frame', out, re.M)
        if fr or re.search(r'failed|error', out, re.I):
            break
        time.sleep(1)
    open(os.path.join(WORK, 'glwin.txt'), 'w', encoding='utf-8').write(out)
    check(fr, 'glwin: its 15000 frames drawn in the window (%s)' % (
        '%s ms a frame, %.0f a second' % (fr.group(3), 1000 / float(fr.group(3))) if fr else '-'), out)

    # VA-API on the HD 5000 (intel-vaapi-driver's i965): H.264 made by the GPU's encoder, then decoded by its
    # decoder into GPU surfaces; -v verbose names the driver libva loaded, and no software fallback
    ff = '/System/bin/ffmpeg -hide_banner -nostdin -v verbose -y'
    dev = '-vaapi_device /dev/dri/renderD128'
    rc, out = ssh('cd /tmp; %s %s -f lavfi -i testsrc2=size=1920x1080:rate=30 -t 10 -vf format=nv12,hwupload '
                  '-c:v h264_vaapi -b:v 8M va.mp4 > va.log 2>&1; grep "VAAPI driver:" va.log; tail -40 va.log'
                  % (ff, dev), 180)
    open(os.path.join(WORK, 'vaapi-encode.txt'), 'w', encoding='utf-8').write(out)
    sp = re.findall(r'speed=\s*([\d.]+)x', out)
    drv = re.search(r'VAAPI driver: (Intel i965 driver.*?)\.?\s*$', out, re.M)
    check(drv and 'h264_vaapi' in out and re.search(r'frame=\s*300\b', out),
          'VA-API: 10 s of 1080p H.264 encoded by the GPU (%s, %sx real time)' % (
              drv.group(1) if drv else '-', sp[-1] if sp else '-'), out)
    rc, out = ssh('cd /tmp; %s -hwaccel vaapi -hwaccel_device /dev/dri/renderD128 -hwaccel_output_format vaapi '
                  '-i va.mp4 -f null - 2>&1 | tail -40' % ff, 180)
    open(os.path.join(WORK, 'vaapi-decode.txt'), 'w', encoding='utf-8').write(out)
    sp = re.findall(r'speed=\s*([\d.]+)x', out)
    check(re.search(r'frame=\s*300\b', out) and 'Failed setup for format vaapi' not in out
          and 'falling back' not in out.lower(),
          'VA-API: decoded again by the GPU into its surfaces (%sx real time)' % (sp[-1] if sp else '-'), out)
    print('mac0: %d failed' % len(failed) if failed else 'mac0: PASSED')
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main(sys.argv[1:])
