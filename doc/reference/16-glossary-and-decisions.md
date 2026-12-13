# Glossary and decisions

This chapter has three parts. The glossary defines the words GemX's sources and books use in a sense of their own.
The decisions table summarises section 14 of `doc/plan.html`, where each design choice is recorded with its
reasons. The phases table summarises section 12 of the same file: the steps GemX is built in, and how far each
one has got. When you meet an id such as D26 or X22 in a source comment or a commit, look it up here first, then
read the full entry in the plan.

## Glossary

Terms are in alphabetical order. The last column names a source file or another chapter of this Reference
that has the details.

| Term | Meaning | See |
|---|---|---|
| A: (GEM68) | The drive an Atari program sees while a floppy image (`.ST`, `.MSA`) is in. mediad mounts the image on a loop device at `/Media/A` (D32) | `gem/gem68/gemdos.c`; *The file system* |
| A: (libtos) | The only drive a native GemX program sees through GEMDOS: the root `/`. Any other drive letter is refused with `EDRIVE` | `lib/tos/path.c` |
| accessory | A desk accessory: a small program GEM.PRG starts at the beginning of a session from `/System/GEM/share/accessories` (`CALC.PRG`) | *System programs and commands* |
| admin | A person whose account is in the group `wheel`. admind accepts an admin's requests after checking their password | `init/admind.c`, `init/account.c` |
| admind | The server that makes every change to the machine on a person's behalf: installing applications, settings in `/System/Settings`, accounts. The only writer of the two overlays. Its socket is `/run/admin.sock` | `init/admind.c` |
| AES-X | The SDK that carries the AES and the VDI to other systems; its own repository. GemX builds its component library, AESXCL, from it at a pinned commit | `tools/aesxcl.py` |
| AESXCL | AES-X's component library: VCL-style controls built as AES objects, in `libaesxcl.so.0`. GemX's own applications are written on it (X22, D49) | `tools/aesxcl.py`, `tools/axapps.py`, `apps/` |
| affected gates | The gates a change needs, picked by `tools/gates.py` from the paths the change touches | `tools/gates.py`; *Gates* |
| AP_LANG, AP_THEME | GemX's own AES messages: the person changed the language or the theme, so a program relabels or redraws itself | *Errors, messages and cookies* |
| ATARIRUN.PRG | The program that runs an Atari game or demo in Hatari, full screen and in GemX's sandbox (X15) | *System programs and commands* |
| Atari C: | Drive C: of an Atari program under GEM68: always the folder `~/Atari` of the person running it. A 68000 program runs only from inside it (D31) | `gem/gem68/drive68.c` |
| AXTRACE | The environment variable that makes AESXCL and GemX's applications write trace lines, which the gates read | *Environment variables* |
| bare-metal edition | GemX's predecessor that ran on the hardware without a kernel underneath. Source comments cite its steps (G5, C12) and its `design.md` decisions | source comments |
| base0, dev0, mac0 ... | Names of gates and of the disks they boot. base0's disk is the plain system; dev0's adds the Developer component; mac0's is a USB stick for the Mac mini | `tools/mkdisk.py`; *Gates* |
| basepage | TOS's block that describes a running program: its memory, parent, environment and command line. libtos's start code builds one for every TOS program (GemX's layout is 64-bit) | `lib/tos/include/basepage.h` |
| bundle | An application as one folder `NAME.axf`, holding `NAME.INF`, `NAME.PRG`, `RESOURCE/`, `LOCALE/`, `LIBS/` and `SIGN/` (the NetBSD edition's D24) | `tools/mkaxf.py`; *Configuration files* |
| case folding | The kernel's case-insensitive, case-keeping names on ext4 and tmpfs, and on overlayfs over them. Every GemX volume folds, apart from the exact-name folders (D27) | *The file system* |
| component | A part of the system that `tools/userland.list` names as one line and a GemX tool builds: `gemx-tos`, `gemx-gem`, `gemx-init`, `gemx-fonts`, `gemx-tvision`, `gemx-aesxcl` | `tools/userland.list` |
| Console | GEM's terminal application, a bundle in `/System/GEM/Applications` | `gem/console/` |
| Data | The writable partition `GemX-Data` (ext4 with case folding), mounted at `/var`. Homes, installed applications, an admin's settings, logs | *The file system* |
| Desktop | GemX's GEM desktop: the bundle `/System/GEM/libexec/Desktop.axf`, which GEM.PRG starts when it is given no other program to run | `gem/desktop/` |
| Developer component | clang, lld, make and the SDK's headers on the machine itself. `tools/devkit.py` builds it; the dev0 disk carries it | `tools/devkit.py` |
| devkit | Short for the Developer component and its builder, `tools/devkit.py` | `tools/devkit.py` |
| dm-verity | The kernel's check of a read-only block device against a hash tree. Every slot is mounted through it; the root hash is in the slot's kernel command line | `tools/verity.py`; *The kernel* |
| dock | The Desktop's panel of program icons, with the Desktop's bee first | `gem/desktop/deskshm.h` |
| EmuCon | GemX's TOS command line (OpenCon, EmuTOS's console, as a native program on libtos): `/System/GEM/bin/EmuCon` | `cli/`; *System programs and commands* |
| ESP | The EFI system partition (GPT name `EFI`): the boot program and the two slots' kernels | *The file system* |
| every driver | The rule that each architecture's kernel builds every driver Linux has for it as a signed module, and carries all of linux-firmware (D8). `every_driver()` in `tools/kernel.py` makes the configuration | `tools/kernel.py`; *The kernel* |
| exact-name folder | A folder without case folding, for names that differ only in case: `/System/include`, the firmware and device-tree folders, and `~/Developer/Exact` | *The file system* |
| factory reset | Emptying `/var/Settings`: the Settings overlay then shows only the sealed defaults | *The file system* |
| first person | The first account on the machine (the lowest uid from 1000). On an install without a screen INIT makes it from `/var/db/gem/first-person` | `init/init.c`, `init/account.c` |
| gate | A test that boots a GemX disk in QEMU (or on a real machine) and checks a list of things, ending with a count such as `33/33`. A step is done when its gates pass | `tests/`, `tools/gates.py`; *Gates* |
| GEM.PRG | GEM's server: the AES and the VDI for every GEM program of a session, the display on DRM/KMS, input from evdev. Each program talks to it over one socket, `/run/gem/socket` | `gem/server/` |
| GEM68 | `GEM68.PRG`: runs Atari ST, TT and Falcon programs. A Musashi 68030 with a 68881 (D29), GEMDOS, BIOS and XBIOS on GemX's own calls, and the AES and VDI through libaes and libvdi, so its windows sit among GemX's own | `gem/gem68/` |
| GEMX_ARCH | The build tools' choice of architecture (`x86_64`, `aarch64`, ...) | `tools/arch.py`; *Environment variables* |
| global memory | MiNT's shared memory: one region per session at the same address in every GEM process, from a memfd sessiond hands out. `Mxalloc` with the global flag takes a block of it | `lib/tos/global.c` |
| gxPascal, gxBasic | AES-X's Pascal and Basic languages, in the Delphi and VB6 style, over the same forms and components. They live in the AES-X repository, not in GemX | AES-X |
| gxrun | `tools/gxrun.py`: runs a program on a GemX machine in QEMU over SSH, for build steps that must run a target program | `tools/gxrun.py` |
| Hatari | The cycle-exact ST, STE, TT and Falcon emulator GemX uses for games and demos that drive the hardware themselves (X15). GEM68 is for GEM and TOS programs | `gem/hatari/` |
| INIT | Process 1 (`/System/libexec/init`): mounts, the overlays, swap, modules, the firewall, and starting and restarting the servers (D11) | `init/init.c` |
| IPE | Integrity Policy Enforcement, a kernel security module. GemX's boot policy lets the kernel load modules and firmware only from the running slot | *The kernel* |
| .KBD | A keyboard layout file in `/System/GEM/share/keymaps`, read by GEM.PRG | `tools/mkkbd.py`, `gem/kbd/` |
| Landlock | The kernel's unprivileged file and network sandbox, which `/System/libexec/sandbox` and GEM68 use | `init/sandbox.c` |
| libtos | GEMDOS, BIOS, XBIOS and MiNT's calls as a user-space library on Linux's calls: `libtos.so.0` in `/System/GEM/lib` (D6) | `lib/tos/`; *Libraries and headers* |
| listed userland | The rule that only the packages and files named in `tools/userland.list` reach a slot; `tools/userland.py check` enforces it (D10) | `tools/userland.py` |
| mediad | The server that mounts removable volumes under `/Media` and floppy images at `/Media/A`. Its socket is `/run/mediad.sock` | `init/mediad.c` |
| NAME.INF | A bundle's description: its name, document types, icons and its sandbox rights | `tools/mkaxf.py`; *Configuration files* |
| NetBSD edition | GemX's predecessor on the NetBSD kernel, frozen on 2026-11-14 and deleted on 2026-12-05. Many source comments cite its steps (N9b, N11) and decisions | `doc/plan.html` section 2 |
| overlay | `/Applications` and `/System/Settings`: overlayfs mounts whose lower half is sealed in the slot and whose upper half is on Data | *The file system* |
| person at the screen | The person logged in on the display, whose session GEM.PRG serves. The display's devices and `/run/gem` are theirs | `init/sessiond.c` |
| pins | `tools/pins.txt`: every download the build uses, with its URL and checksum | `tools/pins.txt`, `tools/fetch.py` |
| Print to PDF | GemX's own printer, always present and first in every list; the default printer (device 21) unless an admin names another (D47) | `gem/desktop/print/printd.c`; *Configuration files* |
| recipe | `recipes/NAME/`: the flags and patches for one package, taken from Chimera's cports (or Alpine's aports) at a pinned commit | `recipes/`, `tools/pkg.py` |
| regression | Every x86 gate run in a row, before a push or an ISO | `tools/gates.py` |
| rights | What a sandboxed bundle may do beyond its own folders: `files.user`, `files.media`, `net.client`, `net.server`, `gpu`, or `none` | `init/sandbox.c` |
| root hash | The top of a slot's dm-verity hash tree. It is built into that slot's kernel command line, so the signed kernel fixes what the slot may contain | `tools/verity.py`; *The kernel* |
| sandbox | `/System/libexec/sandbox`: starts a bundle that names rights under Landlock and a seccomp deny list, with no new privileges | `init/sandbox.c` |
| seal | The system's signatures: ECDSA P-256 over SHA-256. INIT and the updater trust the keys in `/System/GEM/share/keys` (and, with the developer setting, `/var/db/gem/keys`) | `init/sysseal.h` |
| sealed | Read-only and checked by dm-verity: everything in the slot. Only an update changes it, by writing the other slot | *The file system* |
| session | One person's time at the screen: sessiond starts their GEM.PRG and Desktop and hands out the session's global memory | `init/sessiond.c` |
| sessiond | The server that runs the login form and the people's sessions. Its socket is `/run/session.sock` | `init/sessiond.c` |
| slot | One of the two system partitions, `GemX-A` and `GemX-B`: ext4 with case folding, read-only, under dm-verity. One runs; an update writes the other | *The file system* |
| ST mode | A program marked with the ELF note `GemX` (type 1) lives below 2 GB, so pointers kept in 32 bits stay whole. The kernel patch `gemx-st-mode.patch` gives the cap on x86-64 (D6, D17) | `patches/linux/gemx-st-mode.patch`, `lib/tos/global.c` |
| SystemVersion | `/System/GEM/share/SystemVersion`: the system's version, one line, which the updater compares against | `init/update.c` |
| theme pair | An AES theme and the GTK theme that matches it, so GEM's and GTK's programs look alike (the NetBSD edition's D18) | `gem/lib/theme/theme.h`, `gem/themes/` |
| trial boot | After an update, the firmware starts the new slot once (`BootNext`); INIT makes it permanent (`BootOrder`) when the system is up, else the old slot comes back | `init/update.c`, `init/init.c` |
| update file | A signed file (`.UPD`) with a slot's image and the kernels for both slots, made by `tools/mkupdate.py` and applied by `/System/libexec/update` | `tools/mkupdate.py`, `init/update.c` |
| .xfm | An AESXCL form file: a form's controls and properties as text, beside the program's code | `tools/axapps.py` |

## Decisions

Section 14 of `doc/plan.html` records each design choice with an id, the question, and what was decided. The
status is the plan's own word: **decided**, **revised** (decided, then changed; the later text is summarised),
or **proposed** (written down, not yet confirmed as a decision). Some proposed decisions are already built;
the last column says so where the phases table shows it.

| Id | Subject | Decision | Status |
|---|---|---|---|
| D1 | The kernel | Linux mainline LTS (6.18 now), GemX's own configuration, built with `LLVM=1`, ThinLTO and kCFI, modules signed. Since D8: one kernel per architecture with every driver | revised 2026-11-23 |
| D2 | The C library | musl, with mimalloc and fortify-headers | decided |
| D3 | The toolchain | LLVM alone: clang, lld, compiler-rt, libunwind, libc++ | decided |
| D4 | The base | No binary distribution underneath. Chimera's cports at a pinned commit is the reference for flags and musl patches, Alpine's aports the second | decided |
| D5 | Where it builds | Everything on the Windows host, the kernel's Kbuild included, in case-sensitive NTFS folders. No build VM; target test programs run on a GemX machine in QEMU | decided 2026-11-14 |
| D6 | Where the TOS layer runs | In user space, in libtos. The only kernel change for it is the 2 GB cap for ST-mode programs | decided |
| D7 | The PC's minimum CPU | x86-64 version 1 with CMPXCHG16B (Core 2, Athlon 64 from revision F). No `-march`; faster code is chosen at run time | revised 2026-11-27 |
| D8 | Drivers and firmware | Every driver Linux has for the architecture, as signed modules in `/System/Modules`, and all of linux-firmware in `/System/Drivers/Firmware`. INIT loads only what the devices ask for | decided 2026-11-23 |
| D9 | File systems | ext4 with case folding and dm-verity for the slots, ext4 with case folding for Data, tmpfs with case folding, swap in dm-crypt with a random key; FAT, exFAT, ext4, ISO 9660 and UDF for removable media | proposed (built that way) |
| D10 | The core tools | Chimera's BSD-derived tools (chimerautils) | decided 2026-11-14 |
| D11 | Process 1 | GemX's own INIT, which also loads modules; a fixed set of servers, no service manager | decided |
| D12 | Devices and input | devtmpfs and kernel uevents read by GemX's servers; evdev read directly by GEM.PRG; libinput later; libudev-zero when a program needs libudev | decided 2026-11-23 |
| D13 | The repository | A fresh history, with the NetBSD edition's code imported step by step from named commits | decided 2026-11-23 |
| D14 | Machines | The PC first (QEMU, the Mac mini 2014), then the Raspberry Pi 4; other editions later | decided |
| D15 | The NetBSD edition | Its decisions hold where section 2 does not replace them (see the next table). It is frozen and deleted | decided |
| D26 | The layout | `/Applications`, `/System`, `/home/<user>` and `/Media` visible; `/System` and `/System/GEM` with fixed subfolders; `/Applications` and `/System/Settings` as overlays; only the links `bin`, `usr` and `etc` hidden at the root | decided 2026-11-14 |
| D27 | Names | Case-insensitive, case-keeping names for every program, done by the kernel's file systems (UTF-8, strict). GEMDOS never uppercases; GEM68's C: keeps the 8.3 upper-case view | decided 2026-11-14 |
| D28 | The GPU compositor | GEM.PRG composites windows on the GPU (dma-buf, GL ES, KMS planes for video and the pointer); the VDI stays on the CPU at first | proposed |
| D29 | GEM68's 68000 | Musashi (MIT): a 68030 with an FPU, enough for TOS and GEM programs. Hatari's cycle-exact core is for games | decided 2026-11-17 |
| D30 | The web process's sandbox | WebKit's own bubblewrap sandbox on unprivileged user namespaces, with WebKit's seccomp filter. The web process sees `/System`, never the person's files | decided 2026-11-19 |
| D31 | The Atari's C: | One C: for Atari programs, always `~/Atari`, in every account. A 68000 program runs only from inside it, and Landlock keeps it there | decided 2026-11-21 |
| D32 | Disk images as A: | A `.ST` or `.MSA` image opened goes into drive A:, mounted by mediad like a USB stick; a game boots in Hatari instead | decided 2026-11-21 |
| D33 | Character sets and languages | UTF-8 everywhere; where a program wants an 8-bit set, the PC code page of the person's language (858 for Western Europe). Atari programs keep the Atari's sets. Translations only from free projects' translators, never machine translation | decided 2026-11-22 |
| D34 | PC GEM programs | Running PC GEM's 8086 programs in a GEM86 beside GEM68. Its phase, X17, is dropped | revised 2026-12-01 (X17 dropped) |
| D35 | One build for the 32-bit Pis | One ARMv6 hard-float userland and one ARMv6/ARMv7 kernel for the Pi 1 to 3 | proposed |
| D36 | Starting the 32-bit Pis | The Pi's own firmware on the ESP, `config.txt` naming each slot's kernel; trial start through `tryboot` or INIT | proposed |
| D37 | What the small Pis run | GL ES 2.0 and GL 2.1 through Mesa's vc4 on all four boards; H.264 through the VideoCore's codec; WebKit on the ARMv7 boards | proposed |
| D38 | One build for the 32-bit PCs | One i686 userland with SSE2 and one kernel with PAE and a 2 GB/2 GB split | proposed |
| D39 | Starting the 32-bit PCs | The PC's disk layout; `gemxboot` for 32-bit UEFI, and a small GemX boot program of its own for BIOS machines | proposed |
| D40 | The 32-bit PCs' graphics | Every KMS driver as a module and Mesa's drivers for the GPUs of the time, llvmpipe for the rest | proposed |
| D41 | The web on the 32-bit PCs | WPE WebKit with its C interpreter only (no JIT, no WebAssembly); NetSurf as before | proposed |
| D42 | The GPU through GEM's server alone | The display device stays root's; sessiond passes it to GEM.PRG, which then limits itself to the DRM calls it needs. Programs keep the render nodes | decided 2026-11-28 (design proposed, X20a) |
| D43 | Restarts that keep the session | sessiond restarts a GEM.PRG that ends; libgem reconnects each program and remakes its windows | decided 2026-11-28 (design proposed, X20b) |
| D44 | Trusted dialogs | The system's own dialogs come only from programs in `/System/GEM/libexec` and carry a mark programs cannot draw; Ctrl+Alt+Delete always reaches the system | decided 2026-11-28 (design proposed, X20c) |
| D45 | Files the person chooses | For a sandboxed bundle the file selector runs outside the sandbox and passes the chosen file's descriptor in | decided 2026-11-28 (design proposed, X20d) |
| D46 | The S3 laptop's display | GemX's own KMS driver for S3's chips, written with Haiku's and Plan 9's drivers as the reference | decided 2026-11-28 |
| D47 | Print to PDF | A printer of GemX's own, always first in every list and the default unless an admin names another; a program without a print dialog gets a save dialog | decided 2026-12-01 |
| D48 | AI accounts and providers | GemX never needs an AI account; the Assistant would work with a cloud model, a model server on the person's network, or one on the machine | proposed |
| D49 | GemX's own applications on AESXCL | NAppGUI and NappAES leave GemX; the system's applications are rewritten on AESXCL | proposed (X22 done) |

### Decisions carried over from the NetBSD edition

D15 keeps some of the NetBSD edition's decisions. Their numbers are that edition's, so two of them (its D7 and
D12) clash with GemX's own D7 and D12; source comments that cite D16 to D24 mean these. Section 2 of the plan
lists them.

| Id (NetBSD edition) | Subject |
|---|---|
| D7 | `/` as the path separator |
| D12 | the shells |
| D16 | GEM as a native display service, 64-bit only |
| D17 | the ST address model |
| D18 | theme pairs: an AES theme with its matching GTK theme |
| D19 | one look, one language |
| D20 | WPE WebKit and two browsers |
| D22 | several people on one machine |
| D23 | Rust's librsvg |
| D24 | `.axf` bundles |

The NetBSD edition's D21 (its layout) and v3's D25 are replaced by D26; its D7 case folding inside the TOS layer
is replaced by D27. Source comments also cite decision numbers above D49 (for example D50 and D73 in
`gem/lib/aes/aes.h` and `gem/desktop/`): those come from the earlier editions' design documents and are not in
`doc/plan.html`.

## Phases

Section 12 of `doc/plan.html` divides the work into phases X0 to X24. Each phase ends when its gates pass and
it is committed. Sizes are relative (S, M, L). The state is the plan's, as of plan v58.

| Step | Title | State | Gates | Size |
|---|---|---|---|---|
| X0 | Build VM, first boot | done 2026-11-14; replaced by X0w | boot0 | M |
| X0w | Windows host build, first boot | done 2026-11-14 | boot0 | L |
| X1 | Disk, slots, layout, names | done 2026-11-14 | disk0, boot0 | M |
| X2 | Userland, INIT, accounts | done 2026-11-15 | base0, objtool0 | M |
| X3 | The TOS layer | done 2026-11-15 | tos0, base0 | L |
| X4 | Libraries | done 2026-11-15 | lib0 | M |
| X5 | GEM | done 2026-11-15 | gem0a to gem0d and others | L |
| X6 | GTK 3, NAppGUI, first apps | done 2026-11-15 (NAppGUI since removed by X22) | gem0i to gem0n, gtk0 | M |
| X7 | GPU and video | done 2026-11-16 in QEMU, 2026-11-17 on the Mac mini | gl0, vid0 | L |
| X8 | Admin and hardening | done 2026-11-16 | sec0, app0, app1, upd0 | L |
| X9 | Network, media, printing | done 2026-11-16 | net0, usb0, prt0, vnc0, dev0 | M |
| X10 | WPE and the two browsers | done 2026-11-16 (on the CPU) | web0 to web4 | L |
| X11 | Applications | done 2026-11-17 | app2 to app12, pim0, pim1, desk0 | L |
| X12 | GEM68 and C: | done 2026-11-17 | gem68 | M |
| X13 | Raspberry Pi 4 | under way: X13b to X13e done on QEMU's virt; the board itself owed | boot0, base0 and others on virt | M |
| X14 | WebKit's security | done 2026-11-19 | web0 to web4, gl0 | M |
| X15 | Atari games | done 2026-11-23 in QEMU; the Mac mini and the Pi owed | hat0, atari0, atari1 | L |
| X16 | Every driver (D8) | under way: x86-64 done, arm64 done; Mesa's drivers for the other PC GPUs and the Pi 4 owed | drv0, mac0, the full regression | L |
| X17 | GEM86: PC GEM programs (D34) | dropped 2026-12-02 | none | L |
| X18 | The 32-bit Raspberry Pis (D35 to D37) | under way: X18a to X18e done | boot0, base0 and others on QEMU | L |
| X19 | The 32-bit PCs: i386 (D38 to D41, D46) | planned | | L |
| X20 | Security from other systems (D42 to D45) | planned | sec0, crash0 (new), gem0d, app0, app1 | M |
| X21 | An AI user interface (D48) | proposed; only the Assistant's place on the dock is built | gem0f | L |
| X22 | NAppGUI out: the applications on AESXCL (D49) | done; mac0 on the Mac mini left to the user | ax0, app13, app14, the full regression | |
| X23 | Faster tests | planned (`tools/gates.py`, its third part, is in the tree) | | |
| X24 | One x64 ISO: live and an installer | planned | | |

### Sub-steps

The plan breaks the larger phases into lettered sub-steps. These are the ones it names, with the state it gives.

| Step | What it covers | State |
|---|---|---|
| X13a | `tools/arch.py` and `GEMX_ARCH` for the kernel, sysroot, packages, userland and GEM tools | under way |
| X13b | the core userland and the firewall on arm64 | done 2026-11-17 |
| X13c | the libraries and GEM on arm64 | done 2026-11-17 |
| X13d | GTK 3 and the GPU's libraries on arm64 | done 2026-11-18 |
| X13e | X9 to X12 on arm64 | done 2026-11-19 |
| X15a | sdl2-compat over SDL3, Hatari, EmuTOS as its TOS | done |
| X15b | the screen handed to a program and back (`ot_screen_own`) | done |
| X15c | ATARIRUN.PRG, A: on `/Media/A`, the Desktop's Run in Hatari | done |
| X15d | a free game and a demo played full screen in a gate | done |
| X18a | the 32-bit ARM toolchain and an audit of GemX's code for ILP32 | done 2026-11-23 |
| X18b | one kernel for the four boards | done 2026-11-23 |
| X18c | the boot partition, the slots and the trial start | base system done 2026-11-24 |
| X18d | INIT, the TOS layer, the libraries and GEM on arm32 | done on QEMU 2026-11-24 |
| X18d2 | the VideoCore's video engine | built 2026-11-26 |
| X18e | X8 to X12 and X14 on arm32 | done 2026-11-28 |
| X18f | every driver and firmware for these boards | not stated |
| X18g | the boards themselves on SD cards | not stated |
| X20a | the GPU through the server alone (D42) | planned |
| X20b | restarts that keep the session (D43) | planned |
| X20c | trusted dialogs (D44) | planned |
| X20d | chosen files (D45) | planned |
| X22a | AESXCL on GemX: `libaesxcl.so.0`, the SDK's headers, the ax0 gate | done |
| X22b | what the applications need from AES-X first | done in part: NetSurf's page and Notepad's editor are drawn in a TPaintBox instead of the planned TWebBrowser and TCodeEdit |
| X22c | the small applications: Screenshot, Activity, Archives, Preview, Movies | done |
| X22d | Music | done |
| X22e | pimui, Calendar, Contacts, Reminders, Notes | done |
| X22f | NetSurf | done |
| X22g | Notepad | done |
| X22h | removing NAppGUI and NappAES | done |
| X22i | the manuals and the README | not stated |
