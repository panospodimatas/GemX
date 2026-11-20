<p align="center"><img src="doc/images/gemx-boot.png" alt="GemX: From MiNT and beyond !" width="100%"></p>

# Gem-X

GemBSD's system on the Linux kernel: the TOS layer, GEM, the Desktop and
every GemBSD application, on Linux with musl, built with LLVM, hardened by
default, several users, preemptive SMP, GPU 3D and accelerated video.

The plan is `doc/plan.html` (also published as the "Gem-X Plan" artifact).

## Layout

- Sources live here (`ClaudeSpace\Gem-X`, synced). Nothing generated is
  committed or written here.
- Everything builds on the Windows host (plan D5, v4); there is no build VM.
  QEMU only runs the gates.
- Builds, toolchains, downloads and caches live outside the synced tree, in
  `D:\claudelocal\gemx\`:
  - `dl\` — downloaded archives, pinned by checksum
  - `host\` — host tools: GNU make, busybox-w32, Kbuild's host programs, objtool
  - `src\` — unpacked sources, in case-sensitive NTFS folders
  - `sysroot\` — musl, the LLVM libraries and headers
  - `obj\` — objects
  - `out\` — the system tree and disk images

## Building

On the Windows host, with Python, Git for Windows and QEMU:

    py -I tools\fetch.py                 the pinned downloads (tools\pins.txt)
    py -I tools\hostw.py all             the host tools
    py -I tools\sysroot.py all           headers, musl, compiler-rt, libunwind, libc++
    py -I tools\pkg.py chimerautils bash openssh dhcpcd e2fsprogs dosfstools
    py -I tools\userland.py check        the listed userland (tools\userland.list)
    py -I tools\mkdisk.py base0          the kernel, the slot, Data: out\base0\disk.img
    py -I tests\qemu\base0.py            the gate (tests\qemu has one per phase)

The folders: `init/` INIT, the account tool and the settings' defaults;
`kernel/` configuration fragments; `recipes/` per-package patches (the flags
are in `tools/pkg.py`, taken from Chimera's cports); `patches/` what the
Windows host build needs; `tools/` the build; `tests/` the gates.

## Licence

GPL-2.0-or-later for Gem-X's own code. The Linux kernel is GPL-2.0-only;
musl is MIT; LLVM is Apache-2.0 with LLVM exceptions. In `third_party/`:
Musashi and FlyDials are MIT; CF-Lib is LGPL-2.1; WinDom is LGPL. Each one
keeps its own licence file and its README.OpenTOS, which lists OpenTOS's
patches to it.
