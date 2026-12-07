# The kernel and drivers

GemX runs on an upstream Linux LTS kernel, 6.18.63, with very few patches of its own. It is built on the Windows
host by `tools/kernel.py` through Linux's own Kbuild. This chapter explains how the configuration is put together,
what GemX changes in the kernel and why, how modules are signed and loaded without kmod, where firmware comes
from, and what to do when you need a driver. The Reference, *The kernel*, lists every configuration fragment's
settings in tables; this chapter is about working with them.

## Building a kernel

```sh
py -I tools\kernel.py MACHINE [CMDLINE]          configure, check and build
py -I tools\kernel.py config MACHINE [CMDLINE]   configure and check only
py -I tools\kernel.py diff FILE...               rewrite patches\kbuild-win\windows-host.patch
```

MACHINE is the name of a fragment in `kernel/`: `pc` (x86-64), `arm64` or `rpi` (32-bit ARM, with
`GEMX_ARCH=arm`). Without CMDLINE the kernel gets a default command line for testing
(`root=PARTLABEL=GemX-A rootfstype=erofs ro rootwait console=... init=/sbin/init`, the boot0 disk's).

| Folder | Contents |
|---|---|
| `D:\claudelocal\gemx\src\linux-6.18.63-HASH` | the unpacked, patched tree (read-only in practice) |
| `D:\claudelocal\gemx\obj\kernel\MACHINE` | the build (`O=`), `.config`, `certs\signing_key.pem` |
| `D:\claudelocal\gemx\out\kernel\MACHINE` | the image (`bzImage`, `Image`, `zImage`), `config`, `config.log`, `allconfig`, `cmdline.config`, `modules\`, `dtbs\` |

The tree is unpacked once for each set of patches: HASH is a hash of every patch that applies and of
`tools/lp64.py`. Change a patch and the next run unpacks a fresh tree beside the old one; old trees can be deleted
by hand.

You rarely run `kernel.py` on its own. `tools/mkdisk.py` calls `kernel.modules()` to build and install the modules,
then `kernel.build()` once per slot with that slot's command line and IPE policy (see
[Disks, boot and updates](#disks-boot-and-updates)). Run it alone when you change a fragment or a patch and want to
know quickly whether the configuration still holds:

```sh
py -I tools\kernel.py config pc
```

## The configuration

GemX's configuration is not a full `.config` kept in the repository. It is made each time from `allnoconfig` and
small fragments, so that everything built in is named somewhere with a comment saying why.

| Order | Fragment | What it holds |
|---|---|---|
| 1 | `kernel/gemx.config` | what every GemX kernel shares: the scheduler, ThinLTO and kCFI, the EFI stub, no initramfs, signed modules, the file systems, device-mapper, networking, and the hardening |
| 2 | `kernel/arch-ARCH.config` | the architecture's: the built-in command line's mode (`CMDLINE_OVERRIDE` on x86-64, `CMDLINE_FORCE` on arm64), CPU features, 32-bit compatibility off |
| 3 | `kernel/MACHINE.config` | the machine's: what must be built in to start (the boot disk's controller, the display, the keyboard) |
| 4 | `out\kernel\MACHINE\cmdline.config` | written by `kernel.py`: `CONFIG_CMDLINE="..."` and, for a slot's kernel, `CONFIG_IPE_BOOT_POLICY` |

`configure()` concatenates them into `allconfig` and runs `make allnoconfig` with `KCONFIG_ALLCONFIG` pointing at
it, so a later fragment wins over an earlier one. Then it checks the result: every symbol a fragment sets must
have kept that value in `.config`. Kconfig silently drops a symbol whose dependencies are not met; GemX treats that
as an error. A failed check prints one line per symbol and stops:

```text
kernel: CONFIG_FOO=y wanted, got (not set)
kernel: CONFIG_BAR should be off but is m
kernel: configuration check FAILED
```

A good run ends with "kernel: configuration checked (N built in, M modules)" and copies `.config` to
`out\kernel\MACHINE\config`.

### Every driver as a module

A machine fragment containing the line `gemx-every-driver` (`pc.config` and `arm64.config`) gets a second pass,
`every_driver()` (D8). It reads every Kconfig entry under the driver folders (`DRIVER_DIRS`: `drivers`, `sound`
and the device-family cores in `net/`) and asks for each tristate driver as a module and each menu of drivers
turned on, then applies the fragments again on top. So the PC's one kernel can drive any PC GemX boots on, and
INIT loads only what the machine's devices ask for.

Some things are left out on purpose:

| Rule in `tools/kernel.py` | What it keeps out | Why |
|---|---|---|
| `NO_MODULES` | `drivers/video/fbdev` | old framebuffer drivers claim the same cards as the DRM drivers |
| `DENY` | symbols matching `DEBUG`, `TEST`, `SELFTEST`, `KUNIT`, `COMPILE_TEST`, `WERROR`, `FAULT_INJECT`, `EVBUG`, `VERBOSE` | tests and debugging aids are not drivers |
| refused drivers | any driver that would turn on something a fragment turns off | the fragments win; the build prints "kernel: left out, they turn on what GemX keeps off: ..." |

On arm64 the pass also turns on every SoC family in `arch/arm64/Kconfig.platforms` and the bools the kernel's own
arm64 `defconfig` sets, so every board's clocks, pins and device trees are there.

The every-driver configuration is the expensive part of a GemX build: thousands of modules (see
[How long it takes](#how-long-it-takes)). A change to one driver rebuilds only that driver.

### Changing a fragment

1. Edit the fragment that owns the setting; add a comment saying why (and the step or decision id, if there is one).
1. Run `py -I tools\kernel.py config pc` and read every "wanted" line it prints.
1. When a symbol is dropped, find what it depends on (`depends on` in its Kconfig) and set that too, in the same fragment.
1. Build a disk and run the gates the kernel area names (see [Testing and gates](#testing-and-gates)).

Put a setting in `gemx.config` only if every machine needs it; a driver one machine needs built in goes in that
machine's fragment. Everything else is already a module on the PC and arm64.

## GemX's kernel patches

Linux is used as it is (D1). The patches in `patches/` are few, and each starts with a comment saying what it
does and why.

| Folder | Applied to | Patches |
|---|---|---|
| `patches/linux` | every architecture | `gemx-st-mode.patch`: an ELF note `GemX` (type 1, flag 1) makes a program an ST-mode program that lives below 2 GB (D6); `gemx-no-apple-properties.patch`: Thunderbolt no longer selects `APPLE_PROPERTIES`, whose read hangs the Mac mini 2014's EFI stub |
| `patches/linux-ARCH` | one architecture | `linux-arm/rpi-vc04-services.patch`: the Raspberry Pi kernel's VideoCore services for the 32-bit Pis, written by `tools/rpivc04.py` (D37, the one exception to the kernel's own drivers) |
| `patches/kbuild-win` | the build only | `windows-host.patch`: what Kbuild needs to run on Windows; nothing in it changes the kernel that is built |

`kernel.py` applies them in that order with busybox's `patch -p1` whenever they change. A patch is a unified
diff against the pinned tarball with `a/` and `b/` prefixes, preceded by `#` comment lines.

The ST-mode note is what `lib/st/stnote.S` puts into a program; `tools/gemx.py` links it into programs that need
32-bit pointers (see [Atari programs](#atari-programs)).

### Changing the Windows host patch

`patches/kbuild-win/windows-host.patch` is generated, not edited. Change the files in the unpacked tree, then:

```sh
py -I tools\kernel.py diff scripts/basic/fixdep.c scripts/Makefile.build
```

It diffs every file you name against the pristine tarball and rewrites the patch. Name every file the patch
should hold, not only the one you changed. Because a patch change makes a new tree, rebuild afterwards from that
new tree to prove the patch applies cleanly.

> busybox's `patch` skips a malformed hunk without failing. After changing a patch by hand, check in the new tree
> that every hunk really arrived.

## Kbuild on Windows

The kernel is built by its own Makefiles, run by GNU make 4.4.1 and busybox's `sh` from `D:\claudelocal\gemx\host`,
with `ARCH=KARCH LLVM=1`. What makes that work, all in place before you build:

| Piece | Where |
|---|---|
| A case-sensitive source and object folder | `kernel.case_sensitive()` |
| Symbolic links in the tarball replaced by copies | `links_as_copies()` in `tools/kernel.py` |
| Kbuild's host programs compiled for Windows over the POSIX layer, with LP64 rewrites | `tools/winhost/`, `LP64_HOST` and `tools/lp64.py` |
| objtool compiled straight from the tree's sources for Windows, linked only when it changed | `objtool()` in `tools/kernel.py` |
| Module signing with Kbuild's `sign-file` linked against the host's OpenSSL | `tools/hostw.py openssl` |
| Long include and device-tree lists shortened under Windows' command-line limit | `short_includes()`, `short_lists()` |
| The build stamp: `KBUILD_BUILD_USER=gemx`, `KBUILD_BUILD_HOST=windows`, the time in UTC | `make()` in `tools/kernel.py` |

The gate objtool0 checks the Windows objtool against Linux's: it runs both on the same object, Linux's on a GemX
machine, and compares the results byte for byte.

## Locked down by configuration

The kernel's security comes from its configuration, not from patches. The main settings, all in
`kernel/gemx.config` unless said otherwise:

| Area | Settings |
|---|---|
| Modules | `MODULE_SIG`, `MODULE_SIG_FORCE`, `MODULE_SIG_ALL`, `MODULE_SIG_SHA512`; `MODPROBE_PATH` empty, so the kernel never starts a helper |
| Lockdown | the lockdown LSM early, `LOCK_DOWN_KERNEL_FORCE_INTEGRITY` |
| Security modules | `LSM="landlock,lockdown,yama,ipe"`; IPE with dm-verity properties |
| Memory | `STRICT_KERNEL_RWX`, `STRICT_MODULE_RWX`, `VMAP_STACK`, `HARDENED_USERCOPY`, `FORTIFY_SOURCE`, `INIT_ON_ALLOC_DEFAULT_ON`, `INIT_STACK_ALL_ZERO`, `RANDOMIZE_BASE`, `RANDOMIZE_KSTACK_OFFSET`, `SLAB_FREELIST_RANDOM`, `SLAB_FREELIST_HARDENED`, `SHUFFLE_PAGE_ALLOCATOR` |
| Control flow | `CFI` with ThinLTO, `STACKPROTECTOR_STRONG` |
| Off | `DEVMEM`, `KEXEC`, `HIBERNATION`, `PROC_KCORE`, `USERFAULTFD`, `LEGACY_TIOCSTI`, `LDISC_AUTOLOAD`, `IO_URING`, `AIO`; on x86-64 `IA32_EMULATION`, `X32`, `VSYSCALL_EMULATION`, `MODIFY_LDT` |
| Firmware loading | `FW_LOADER_USER_HELPER` and `UEVENT_HELPER` off, `FW_LOADER_COMPRESS_ZSTD` on (`pc.config`, `arm64.config`) |

Before turning any of these off, read the reason in the fragment's comment and in section 9 of `doc/plan.html`.

## Modules on the disk

`modules_install()` in `tools/kernel.py` does what `make modules_install` and `depmod` would, without either (the
first refuses a path with a drive letter, and Windows has no `depmod`):

1. Each module in `modules.order` is signed with Kbuild's `scripts/sign-file.exe`, SHA-512, with the build's own key `certs\signing_key.pem` (Kbuild makes it; it never leaves the build folder).
1. The signature is checked for the trailer "~Module signature appended~".
1. With `CONFIG_MODULE_COMPRESS_ZSTD` (the PC and arm64) the signed module is compressed with zstd level 19 as `NAME.ko.zst`; the kernel unpacks it itself (`MODULE_DECOMPRESS`).
1. Every module goes flat into `out\kernel\MACHINE\modules`, its name with `-` turned into `_`.
1. `modules.alias` gets one line `alias PATTERN NAME` per alias, and `modules.dep` one line `NAME: DEP ...` per module. An alias containing a space can match no device and is left out.

A module whose installed copy is newer than its build is not signed again, and modules no longer built are
removed. `mkdisk.py` copies the folder into the slot's `/System/Modules`, which is read-only and covered by
dm-verity; IPE allows the kernel to load modules from the running slot only.

## How INIT loads modules

There is no kmod, no udev and no modprobe on GemX (D11, D12). INIT (`init/init.c`) does the work in its second
start-up step:

1. It sets the firmware search path by writing `/System/Drivers/Firmware` to `/sys/module/firmware_class/parameters/path`.
1. It opens a uevent socket and reads `modules.alias`.
1. It walks `/sys/devices` and matches every `modalias` against the alias patterns with `fnmatch`.
1. For each match it loads the module's dependencies from `modules.dep`, then the module, with `finit_module` (`MODULE_INIT_COMPRESSED_FILE` for a `.ko.zst`).
1. It repeats the walk, up to 8 rounds, while new modules bring new devices.
1. It prints "GemX INIT: modules: N loaded for M devices".

After "ready" it keeps reading uevents, so a device plugged in later gets its module the same way.

Details worth knowing:

- Every HD Audio codec module (`snd_hda_codec_*`) is loaded before an HD Audio controller's driver
  (`snd_hda_intel`, `snd_sof_pci*`, `snd_soc_avs*`), so the controller binds each codec to its own driver.
- A module that finds no device of its kind (`ENODEV`, `ENXIO`) or a device already taken (`EBUSY`) is logged but
  is not a failed step: with every driver built, that is normal.
- Module parameters come from the command line as `MODULE.PARAM=VALUE`. A slot's command line is built into its
  kernel, so a parameter is set in `slot_kernel()` in `tools/mkdisk.py`, not at the boot prompt.
- A driver no device asks for (a simulated radio, say) is named in `/etc/modules.inf` as `modules = NAME ...`;
  INIT loads those in its network step. The Reference, *Configuration files*, describes the file.

Each load is a console line, "GemX INIT: module NAME", which is what a gate's serial log shows.

## Firmware

Every firmware file linux-firmware has is on the disk (D8), so a driver never lacks its firmware.

```sh
py -I tools\firmware.py
```

unpacks the pinned linux-firmware archive (`firmware` in `tools/pins.txt`) and follows its `WHENCE` file: each
`File:` and `RawFile:` line is a file, stored zstd-compressed as `NAME.zst`; each `Link:` line becomes a symbolic
link to its target's `.zst`, made by a spec line when the slot is written. `WHENCE` and the licence files are kept
uncompressed beside them. The result is made once in `D:\claudelocal\gemx\obj\firmware\VERSION`, a case-sensitive
folder, and copied (never hard-linked) into each slot's `/System/Drivers/Firmware`, a folder with exact names.

The kernel finds `NAME.zst` when a driver asks for `NAME` (`FW_LOADER_COMPRESS_ZSTD`), and IPE lets it read only
firmware on the running slot. Drivers that are not part of Linux, such as NVIDIA's own, are not included.

The gate drv0 checks it all on a real boot: every module signed and listed, the firmware folder complete with its
links resolving, and an Intel 82551 network card that comes up only because its firmware
(`e100/d102e_ucode.bin`) was found, unpacked and allowed.

## When you need a driver

Most of the time you do not need to do anything: on the PC and arm64 every driver Linux has is already a module,
and INIT loads it when the device appears. Work through these cases in order.

| Situation | What to do |
|---|---|
| The device works on Linux 6.18 but not on GemX | Check the serial log for "module NAME: ..." lines. If the module is missing from `out\kernel\pc\modules`, look in `out\kernel\pc\config-drivers.log` and the "left out" line: a `DENY` match or a refused dependency |
| The driver must work before INIT runs (a boot disk controller, the first display, a keyboard) | Build it in: add `CONFIG_NAME=y` to the machine's fragment, with what it depends on |
| The driver has no alias for the device | Name it in `/etc/modules.inf` |
| The driver needs firmware | Nothing: linux-firmware is complete. If the file is newer than the pinned archive, pin a newer linux-firmware |
| The driver is not in Linux | GemX does not carry out-of-tree drivers (D1). A patch under `patches/linux` is an exception that needs a decision in `doc/plan.html` |

After any change, build `base0` and run drv0 and the gates for the area you touched. For a real machine, the
`mac0` disk on a USB stick is the test (see [Testing and gates](#testing-and-gates)).
