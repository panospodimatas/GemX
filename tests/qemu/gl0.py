# gl0.py - gate gl0 (X7a): GL with Mesa -- without a window and in a GEM window (the NetBSD edition's N12 gate)
#
# SPDX-License-Identifier: GPL-2.0-or-later
#
#   py -I tests\qemu\gl0.py [DISK]
#
# A copy of the base0 disk boots under QEMU with its virtio GPU (KMS, no 3D: QEMU on Windows has no
# virgl), so Mesa draws on the CPU -- llvmpipe on the PC (X26a: LLVM's code for each shader), softpipe on the
# Pis -- the same EGL and GL as the Mac mini's crocus, which mac0 checks on the machine.  Over SSH, as the first
# person (tests/gpu, built here):
#   - drminfo: the DRM device, virtio_gpu's;
#   - egltri: GL ES without a window (EGL's surfaceless platform), llvmpipe (softpipe) its renderer, a triangle
#     drawn into a framebuffer object and read back;
#   - vkcompute (the PC, X26a): Vulkan through the loader, lavapipe the device, a compute shader (vkcompute.comp,
#     its SPIR-V by the build machine's glslangValidator) squaring a million values, read back and checked;
#     NVK (X26b): the loader with NVK's ICD alone, the driver loaded and no NVIDIA device found (QEMU has none)
#   - GEM.PRG /X glwin: Mesa's gemx platform (recipes/mesa) -- a window surface on a GEM window, a lit
#     cube turning, eglSwapBuffers putting each frame on the window's visible rectangles (libaes's
#     ot_egl_window_present): the window's work area on QEMU's screen holds the cube's blues and the
#     clear colour, the desktop around it untouched;
#   - the window closed by its closer: glwin ends, GEM.PRG /X with it.
# X26 G2 (D42), the GPU by right:
#   - tests/gem/boxt.c as bundles through /System/libexec/sandbox: GPUBOX (rights = gpu) opens the GPU's render
#     node, NOGPU (rights = none) does not, neither opens /dev/dri/card0 (the display: GEM.PRG's); PLAIN (no rights
#     line, not boxed) opens both -- the devices are the person's;
#   - egltri as a bundle without the gpu right still draws its triangle (Mesa's CPU driver, no device needed);
#   - (the PC) the GPUs' and NPUs' drivers on the disk -- i915, xe, amdgpu, nouveau, Intel's NPU (intel_vpu) and
#     AMD's (amdxdna) -- and every firmware file they name in /System/Drivers/Firmware, but those linux-firmware has
#     not (FW_ABSENT).
# (The NetBSD edition's FFmpeg part comes with video, vid0.)  A screenshot of the window is kept in out\gl0.
import os, re, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'tools'))
import arch, base0, gem0a, gemx  # noqa: E402

# X26 G2: firmware the drivers name that the pinned linux-firmware (20261019) does not have: amdgpu's optional
# files (virtualization's caps, a discovery override, a ToC and a MES of chips that load others) and an AMD NPU
# newer than it
FW_ABSENT = {'amdgpu/aldebaran_cap.bin', 'amdgpu/cyan_skillfish_gpu_info.bin', 'amdgpu/gc_11_0_0_toc.bin',
             'amdgpu/gc_11_0_3_mes.bin', 'amdgpu/ip_discovery.bin', 'amdgpu/navi12_cap.bin',
             'amdgpu/sienna_cichlid_cap.bin', 'amdgpu/vega10_cap.bin', 'amdnpu/17f0_20/npu.sbin'}
AI_DRIVERS = ('i915', 'xe', 'amdgpu', 'nouveau', 'intel_vpu', 'amdxdna')


def firmware_names():
    """every firmware file the GPU and NPU drivers name (their modules' .modinfo firmware= lines)"""
    from compression import zstd
    mods = os.path.join(os.path.dirname(base0.OUT), 'kernel', arch.MACHINE, 'modules')
    names = set()
    for mod in AI_DRIVERS:
        data = zstd.decompress(open(os.path.join(mods, mod + '.ko.zst'), 'rb').read())
        names |= {x.decode() for x in re.findall(rb'firmware=([^\x00]+)\x00', data)}
    return sorted(names)

OUT = os.path.join(os.path.dirname(base0.OUT), 'gl0')
GEM = '/System/GEM/libexec/GEM.PRG'
PC = base0.ARCH == 'x86_64'
CPU_GL = 'llvmpipe' if PC else 'softpipe'           # (X26a: Mesa with LLVM on the PC)

checks = []


def check(name, ok, detail=''):
    ok = bool(ok)
    checks.append(ok)
    print('gl0: %-80s %s%s' % (name, 'ok' if ok else 'FAILED', ('  (%s)' % detail) if detail and not ok else ''))
    sys.stdout.flush()


def wait_for(path, pattern, secs=60):
    text = ''
    for _ in range(secs * base0.SLOW):
        r, text = base0.ssh('cat %s' % path, timeout=30)
        if re.search(pattern, text, re.M):
            break
        time.sleep(1)
    open(os.path.join(OUT, os.path.basename(path) + '.log'), 'w', encoding='utf-8').write(text)
    return text


def main(argv):
    src = argv[0] if argv else os.path.join(base0.OUT, 'disk.img')
    if not os.path.exists(src):
        sys.exit('gl0: no %s (py -I tools\\mkdisk.py base0)' % src)
    os.makedirs(OUT, exist_ok=True)
    gemx.gem()
    t = os.path.join(REPO, 'tests', 'gpu')
    gem_libs = ['-L' + os.path.join(gemx.OUT, 'gem'), '-laes', '-lvdi', '-ltos']
    progs = {'drminfo': gemx.program([os.path.join(t, 'drminfo.c')], os.path.join(OUT, 'drminfo'), ['-ldrm'],
                                     flags=gemx.gem_flags()),
             'egltri': gemx.program([os.path.join(t, 'egltri.c')], os.path.join(OUT, 'egltri'),
                                    ['-lEGL', '-lGLESv2', '-lm']),
             'glwin': gemx.program([os.path.join(t, 'glwin.c')], os.path.join(OUT, 'glwin'),
                                   gem_libs + ['-lEGL', '-lGLESv2', '-lm'], flags=gemx.gem_flags())}
    progs['boxt'] = gemx.program([os.path.join(REPO, 'tests', 'gem', 'boxt.c')], os.path.join(OUT, 'boxt'), ['-ltos'])
    if PC:                                  # (X26a: the compute shader's SPIR-V by the build machine's glslang)
        import mesaclc
        hdr = os.path.join(OUT, 'vkcompute.h')
        subprocess.run([os.path.join(mesaclc.PREFIX, 'bin', 'glslangValidator.exe'), '-V', '--quiet', '--vn',
                        'vkcompute_spv', '-o', hdr, os.path.join(t, 'vkcompute.comp')], check=True)
        progs['vkcompute'] = gemx.program([os.path.join(t, 'vkcompute.c')], os.path.join(OUT, 'vkcompute'),
                                          ['-lvulkan'], flags=['-I' + OUT])
    disk = os.path.join(base0.OUT, 'run.img')
    shutil.copyfile(src, disk)
    shutil.copy(base0.VARS, os.path.join(base0.OUT, 'efivars.fd'))
    kh = os.path.join(base0.OUT, 'known_hosts')
    if os.path.exists(kh):
        os.remove(kh)
    m = base0.Machine(disk, 26, gem=True)
    try:
        check('INIT ready', m.wait_for(r'^GemX INIT: ready$', 120), '%.1f s' % (time.time() - m.t0))
        check('SSH', base0.ssh_ready())
        m.pointer(40, 40)                   # the tablet's first event (Linux drops one equal to QEMU's 0, 0)
        base0.ssh('mkdir -p ~/gpu')
        check('the GPU tests copied to ~/gpu', all(gem0a.put(p, 'gpu/' + n) for n, p in progs.items()))

        r, out = base0.ssh('~/gpu/drminfo', timeout=30)
        check("drminfo: the DRM device, virtio_gpu's", r == 0 and 'driver virtio_gpu' in out, out[-300:])

        # X26 G2 (D42): the GPU by right
        ok = True
        for name, rights in (('GPUBOX', 'rights = gpu\n'), ('NOGPU', 'rights = none\n'), ('PLAIN', ''),
                             ('EGLBOX', 'rights = none\n')):
            inf = os.path.join(OUT, name + '.INF')
            open(inf, 'w', newline='\n').write('id = org.gemx.gate.%s\nname = %s\nversion = 1.0\nkind = console\n%s' %
                                               (name.lower(), name, rights))
            base0.ssh('mkdir -p ~/%s.AXF' % name, timeout=20)
            ok &= gem0a.put(progs['egltri' if name == 'EGLBOX' else 'boxt'], '%s.AXF/%s.PRG' % (name, name))
            ok &= gem0a.put(inf, '%s.AXF/%s.INF' % (name, name))
        check('boxt as GPUBOX.AXF (gpu), NOGPU.AXF (none) and PLAIN.AXF, egltri as EGLBOX.AXF (none)', ok)
        want = {'GPUBOX': (1, 0), 'NOGPU': (0, 0), 'PLAIN': (1, 1)}
        for name, (render, card) in want.items():
            r, out = base0.ssh('cd /tmp; /System/libexec/sandbox ~/%s.AXF/%s.PRG' % (name, name), timeout=60)
            got = {w: v == 'ok' for w, v in re.findall(r'^BOXT: (open the .+?): (ok|refused)', out, re.M)}
            check('%s: the render node %s, the display device %s' % (
                      name, 'opened' if render else 'refused', 'opened' if card else 'refused'),
                  got.get("open the GPU's render node") == bool(render) and
                  got.get('open the display device') == bool(card), out[-500:])
        r, out = base0.ssh('cd /tmp; /System/libexec/sandbox ~/EGLBOX.AXF/EGLBOX.PRG 64 64', timeout=180 * base0.SLOW)
        open(os.path.join(OUT, 'eglbox.log'), 'w', encoding='utf-8').write(out)
        check('egltri boxed without the gpu right: GL ES still on %s' % CPU_GL,
              r == 0 and 'egltri: PASS' in out and re.search(r'GL_RENDERER ' + CPU_GL, out), out[-400:])
        if PC:
            r, out = base0.ssh('ls /System/Modules', timeout=30)
            have = [d for d in AI_DRIVERS if re.search(r'^%s\.ko' % d, out, re.M)]
            check('the GPUs\' and NPUs\' drivers on the disk (%s)' % ', '.join(have), len(have) == len(AI_DRIVERS), out[-300:])
            names = firmware_names()
            fw = os.path.join(OUT, 'firmware.txt')
            open(fw, 'w', newline='\n').write('\n'.join(names) + '\n')
            gem0a.put(fw, 'gpu/firmware.txt')
            r, out = base0.ssh('cd /System/Drivers/Firmware && while read f; do [ -e "$f" ] || [ -e "$f.zst" ] || '
                               '[ -e "$f.xz" ] || echo "absent $f"; done < ~/gpu/firmware.txt; echo done', timeout=120)
            absent = set(re.findall(r'^absent (\S+)$', out, re.M))
            check('their firmware: %d files named, all there but %d linux-firmware has not' % (len(names), len(absent)),
                  'done' in out and absent <= FW_ABSENT, ' '.join(sorted(absent - FW_ABSENT))[:500])

        r, out = base0.ssh('cd /tmp; ~/gpu/egltri 192 128', timeout=180 * base0.SLOW)
        open(os.path.join(OUT, 'egltri.log'), 'w', encoding='utf-8').write(out)
        check('egltri: GL ES on %s, a triangle drawn into a framebuffer object and read back' % CPU_GL,
              r == 0 and 'egltri: PASS' in out and re.search(r'GL_RENDERER ' + CPU_GL, out), out[-400:])
        if r == 0:
            print('gl0:      %s' % next((l for l in out.split('\n') if 'frames in' in l), ''))

        if PC:                              # Vulkan: the loader, lavapipe, a compute shader (X26a)
            r, out = base0.ssh('cd /tmp; ~/gpu/vkcompute', timeout=180 * base0.SLOW)
            open(os.path.join(OUT, 'vkcompute.log'), 'w', encoding='utf-8').write(out)
            check('vkcompute: Vulkan through the loader, lavapipe its device',
                  re.search(r'^vkcompute: device 0: llvmpipe', out, re.M), out[-400:])
            check('vkcompute: a compute shader squared 1048576 values, read back',
                  r == 0 and 'vkcompute: PASS' in out and '1048576 values, 0 wrong' in out, out[-400:])
            print('gl0:      %s' % next((l for l in out.split('\n') if ' wrong, ' in l), ''))
            # NVK (X26b): QEMU has no NVIDIA GPU, so the loader with NVK's ICD alone -- the driver loads, finds no
            # device and says so: no device, or -3 from the loader when no driver has one (an ICD that fails to load
            # ends vkCreateInstance instead)
            r, out = base0.ssh('cd /tmp; VK_DRIVER_FILES=/System/share/vulkan/icd.d/nouveau_icd.x86_64.json '
                               'VK_LOADER_DEBUG=error ~/gpu/vkcompute', timeout=120 * base0.SLOW)
            open(os.path.join(OUT, 'vkcompute-nvk.log'), 'w', encoding='utf-8').write(out)
            check('vkcompute: NVK (NVIDIA) loaded by the loader, no NVIDIA device in QEMU',
                  r == 1 and 'vkCreateInstance' not in out and re.search(r'^vkcompute: no device$|^vkcompute: vkEnumeratePhysicalDevices\(.*\): -3$', out, re.M), out[-400:])

        # GL in a GEM window
        log = '/tmp/glwin.out'
        base0.ssh('cd /tmp; (%s /X ~/gpu/glwin +0 > %s 2>&1) </dev/null >/dev/null 2>&1 &' % (GEM, log), timeout=30)
        text = wait_for(log, r'^glwin: EGL', 120)
        check("glwin: a window surface on a GEM window (Mesa's gemx platform, %s)" % CPU_GL,
              re.search(r'^glwin: EGL 1\.5, ' + CPU_GL + r'\b.*, window \d+', text, re.M), text[-400:])
        time.sleep(4 * base0.SLOW)
        m.pointer(1000, 740)
        w, h, at = m.screendump(os.path.join(OUT, 'glwin.ppm'))
        base0.png_from_ppm(os.path.join(OUT, 'glwin.ppm'), os.path.join(OUT, 'glwin.png'))
        # the window's work area: glwin asks for 480x360 at 120,80 (its border's), the cube in its middle
        blue = dark = 0
        for y in range(110, 420, 2):
            for x in range(130, 590, 2):
                r_, g, b = at(x, y)
                if b > 90 and b > r_ + 40 and b > g:
                    blue += 1
                elif r_ < 40 and g < 40 and b < 60:
                    dark += 1
        desk = at(900, 600)
        check("the window holds the cube's blues (%d) and the clear colour (%d)" % (blue, dark), blue > 1500 and dark > 8000)
        check('the desktop around the window untouched (%s)' % (desk,), desk == at(1000, 300))

        # the closer: glwin's window is the top one, its closer at its border's top left
        m.pointer(127, 70)
        time.sleep(0.5)
        m.pointer(127, 70, click='left')
        text = wait_for(log, r'^GEM: ended', 60)
        frames = re.search(r'^glwin: (\d+) frames in (\d+) ms, ([\d.]+) ms a frame', text, re.M)
        check('the closer clicked: glwin ended, GEM.PRG /X with it', frames and re.search(r'^GEM: ended', text, re.M),
              text[-400:])
        if frames:
            print('gl0:      %s frames, %s ms a frame on %s' % (frames.group(1), frames.group(3), CPU_GL))
        base0.ssh('poweroff')
        m.ended(60)
    finally:
        m.kill()
    print('gl0: %d of %d checks passed' % (sum(checks), len(checks)))
    if not all(checks):
        sys.exit(1)
    print('gl0: PASSED')


if __name__ == '__main__':
    main(sys.argv[1:])
