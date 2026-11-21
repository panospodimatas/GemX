<p align="center"><img src="doc/images/gemx-boot.png" alt="GemX: From MiNT and beyond !" width="100%"></p>

# GemX

The Atari's TOS, MiNT and GEM on the Linux kernel: the TOS layer, GEM, the Desktop
and its applications, on Linux with musl, built with LLVM, hardened by default,
several users, preemptive SMP, GPU 3D and accelerated video.

The plan is `doc/plan.html` (also published as the "GemX Plan" artifact).

## What's in the box

### MiNT: from a Linux-like kernel to the full Linux kernel

MiNT spent the nineties bravely pretending to be Unix on a 68030. GemX ends the
pretending: underneath is the real Linux kernel, so whatever Linux can do (SMP,
USB, Wi-Fi, namespaces, the works), GemX can switch on. Your Falcon would be
proud. Or jealous. Probably jealous.

### AES, VDI and the Atari libraries at native speed

No emulator in the middle, no counting cycles, no waiting for the blitter. The
AES, the VDI, GEMDOS, CF-Lib, WinDom and friends are compiled for your CPU and
run at whatever gigahertz you paid for. Your dialog boxes will open before you
have finished clicking.

### 3D graphics and video acceleration

The ST's idea of a graphics card was a shifter and good intentions. GemX hands
GEM windows to Mesa on real GPUs, and lets the GPU decode your films through
VA-API: 1080p H.264 at full frame rate while the CPU sits back and sips coffee.

### x64, Arm64, i386, PowerPC, Arm32, RISC-V 32, RISC-V 64: not one processor, any processor!

The 68000 was a lovely chip in 1985, and we still send it a card every year.
GemX runs on x86-64 and Arm64 today; i386, PowerPC, 32-bit Arm and both RISC-Vs
are lined up and checking their watches.

### Bring your Atari ST or Amiga to the new CPU world with PiStorm

PiStorm swaps your old machine's 68000 for a Raspberry Pi, with the case, the
keyboard and the nostalgia kept. Supporting it is on the plan. Not yet, but we
wrote it down, which in project terms is practically a blood oath.

### Native Atari ST programs run too: don't throw your software away

GEM68 is a Falcon030 inside GemX. Its `C:` drive is the folder `~/Atari`, on
the Desktop as "Atari C:": copy Atari programs and folders there, run one from
the Desktop or any shell and it just starts, its windows sitting among
everyone else's. It behaves as an ST's `C:`, and its programs can't touch your files outside it.
That floppy you've carried across five house moves? Keep it. It finally has
somewhere to live.

## Layout

- Sources live here (`ClaudeSpace\GemX`, synced). Nothing generated is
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

GPL-2.0-or-later for GemX's own code. The Linux kernel is GPL-2.0-only;
musl is MIT; LLVM is Apache-2.0 with LLVM exceptions. In `third_party/`:
Musashi and FlyDials are MIT; CF-Lib is LGPL-2.1; WinDom is LGPL. Each one
keeps its own licence file and its README.GemX, which lists the
patches to it.
