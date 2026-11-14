# Gem-X

GemBSD's system on the Linux kernel: the TOS layer, GEM, the Desktop and
every GemBSD application, on Linux with musl, built with LLVM, hardened by
default, several users, preemptive SMP, GPU 3D and accelerated video.

The plan is `doc/plan.html` (also published as the "Gem-X Plan" artifact).

## Layout

- Sources live here (`ClaudeSpace\Gem-X`, synced). Nothing generated is
  committed or written here.
- Builds, the build VM, toolchains, downloads and caches live outside the
  synced tree, in `%USERPROFILE%\claudelocal\gemx\`:
  - `vm\` — the Linux build VM (QEMU, WHPX)
  - `out\` — build output and disk images
  - `dl\` — downloaded archives, pinned by checksum
  - `host\` — host tools

## Licence

GPL-2.0-or-later for Gem-X's own code. The Linux kernel is GPL-2.0-only;
musl is MIT; LLVM is Apache-2.0 with LLVM exceptions.
