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
- `tools/vm.py` and `tools/vm/` are X0's build VM, kept until X0w replaces
  them.

## Licence

GPL-2.0-or-later for Gem-X's own code. The Linux kernel is GPL-2.0-only;
musl is MIT; LLVM is Apache-2.0 with LLVM exceptions.
