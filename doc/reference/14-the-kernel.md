# The kernel

GemX runs on an upstream Linux LTS kernel with a small set of GemX patches, configured from fragments in
`kernel/` and built on the Windows host by `tools/kernel.py`. This chapter lists the pinned version, the
configuration fragments and what each sets, the command line built into every image, the patches, and how
modules and firmware are signed and found. The Programmer's and Developer's Manual, chapter *The kernel and
drivers*, explains how to work on them.

## Version and sources

The kernel's source archive is pinned in `tools/pins.txt` with its checksum. `tools/kernel.py` unpacks it once
into a case-sensitive folder named after the version and a hash of the patches, so two sets of patches never
share a tree.

| Item | Value | Where |
|---|---|---|
| Kernel | Linux 6.18.63 (the 6.18 LTS series) | `tools/pins.txt`, line `linux` |
| Archive | `linux-6.18.63.tar.xz` from cdn.kernel.org, SHA-256 pinned | `tools/pins.txt` |
| Firmware | `linux-firmware-20261019.tar.xz`, SHA-256 pinned | `tools/pins.txt`, line `firmware`; staged by `tools/firmware.py` |
| Unpacked tree | `D:\claudelocal\gemx\src\linux-VER-HASH` (per-folder case sensitivity on) | `tools/kernel.py` `srcdir()` |
| Build folder | `D:\claudelocal\gemx\obj\kernel\MACHINE` (`O=`) | `tools/kernel.py` `configure()` |
| Output | `D:\claudelocal\gemx\out\kernel\MACHINE` (image, `config`, `modules\`, `dtbs\`) | `tools/kernel.py` `build()` |
| Compiler | llvm-mingw's clang with `LLVM=1`, ThinLTO, kCFI | `kernel/gemx.config`, `tools/hostw.py` |

Architectures other than x86-64 build into `obj-ARCH` and `out-ARCH` beside these folders (`GEMX_ARCH`,
`tools/arch.py`).

## How the configuration is made

The configuration is `allnoconfig` with the fragments merged over it in this order, a later fragment winning:

1. `kernel/gemx.config` -- what every GemX kernel shares.
1. `kernel/arch-ARCH.config` -- the architecture's additions (`arch-x86_64.config`, `arch-aarch64.config`,
  `arch-arm.config`).
1. `kernel/MACHINE.config` -- the machine's fragment (`pc.config`, `arm64.config`, `rpi.config`).
1. `cmdline.config`, written by `tools/kernel.py` into the output folder: `CONFIG_CMDLINE="..."` and, for a slot's
  kernel, `CONFIG_IPE_BOOT_POLICY`.

A machine fragment that contains the line `gemx-every-driver` (`pc.config` and `arm64.config`) gets a second
pass, `every_driver()` in `tools/kernel.py`: every driver Linux has for the architecture becomes a signed module
(D8), every menu of drivers is turned on, and the fragments are applied over the result again. After either pass
the tool checks that every symbol a fragment sets kept its value; a symbol Kconfig dropped or changed stops the
build.

| Machine fragment | `GEMX_ARCH` | Architecture fragment | Every driver | Image |
|---|---|---|---|---|
| `pc.config` | `x86_64` (default) | `arch-x86_64.config` | yes | `bzImage` |
| `arm64.config` | `aarch64` | `arch-aarch64.config` | yes, plus every SoC family and every board's device tree | `Image` |
| `rpi.config` | `arm` | `arch-arm.config` | no (named drivers, some as modules) | `zImage` plus the Pis' device trees |

The every-driver pass leaves out, by name or folder:

| Rule | What it excludes | Why (from `tools/kernel.py`) |
|---|---|---|
| `NO_MODULES = ['drivers/video/fbdev']` | fbdev's card drivers | they claim the same cards as the DRM drivers |
| `DENY` pattern | symbols matching `DEBUG`, `TEST`/`TESTS`, `SELFTEST`, `KUNIT`, `COMPILE_TEST`, `WERROR`, `FAULT_INJECT`, `EVBUG`, `VERBOSE` | tests and debugging aids are not drivers; `evbug` logs every key |
| a driver that selects something a fragment turns off | for example a driver selecting io_uring | it would turn on what GemX keeps off; set to `n` |

Folders counted as drivers (`DRIVER_DIRS`): `drivers`, `sound`, `net/wireless`, `net/mac80211`,
`net/bluetooth`, `net/rfkill`, `net/nfc`, `net/can`, `net/ieee802154`, `net/mac802154`.

## gemx.config: what every kernel shares

### Machine, scheduler and compiler

| Option | Value | Effect |
|---|---|---|
| `CONFIG_64BIT` | y | 64-bit kernel (turned off by `arch-arm.config`) |
| `CONFIG_SMP`, `CONFIG_NR_CPUS` | y, 64 | several cores, up to 64 |
| `CONFIG_PREEMPT`, `CONFIG_PREEMPT_DYNAMIC` | y | full preemption |
| `CONFIG_SCHED_MC` | y | multi-core scheduling domains |
| `CONFIG_NO_HZ_IDLE`, `CONFIG_HIGH_RES_TIMERS` | y | tickless idle, high-resolution timers |
| `CONFIG_CPU_FREQ_DEFAULT_GOV_SCHEDUTIL` | y | schedutil frequency governor |
| `CONFIG_CPU_IDLE` | y | idle states |
| `CONFIG_RANDOMIZE_BASE`, `CONFIG_RELOCATABLE` | y | kernel address randomisation |
| `CONFIG_LTO_CLANG_THIN` | y | ThinLTO |
| `CONFIG_CFI` | y | kernel control-flow integrity (kCFI) |
| `CONFIG_CC_OPTIMIZE_FOR_PERFORMANCE` | y | `-O2` |
| `CONFIG_EXPERT`, `CONFIG_DEBUG_KERNEL`, `CONFIG_MISC_FILESYSTEMS`, `CONFIG_NET_CORE` | y | menus that make the options below reachable |

### Booting and the console

| Option | Value | Effect |
|---|---|---|
| `CONFIG_EFI`, `CONFIG_EFI_STUB`, `CONFIG_EFI_PARTITION` | y | the kernel is a UEFI program; GPT disks |
| `CONFIG_BLK_DEV_INITRD` | n | no initramfs: the root comes from the command line |
| `CONFIG_PRINTK`, `CONFIG_PRINTK_TIME` | y | kernel log with times |
| `CONFIG_TTY`, `CONFIG_VT`, `CONFIG_VT_CONSOLE` | y | virtual terminals and their console |
| `CONFIG_SERIAL_8250`, `CONFIG_SERIAL_8250_CONSOLE` | y | serial console |
| `CONFIG_UNIX98_PTYS` | y | ptys (Console windows, SSH) |

### Programs and system calls

| Option | Value | Effect |
|---|---|---|
| `CONFIG_BINFMT_ELF`, `CONFIG_BINFMT_SCRIPT` | y | ELF programs and `#!` scripts |
| `CONFIG_BINFMT_MISC` | y | Atari programs (`601A` magic) handed to GEM68 (INIT registers the rule) |
| `CONFIG_FUTEX`, `CONFIG_EPOLL`, `CONFIG_SIGNALFD`, `CONFIG_TIMERFD`, `CONFIG_EVENTFD` | y | used by musl, GEM.PRG and INIT |
| `CONFIG_FILE_LOCKING`, `CONFIG_INOTIFY_USER`, `CONFIG_FHANDLE` | y | locks, inotify, `name_to_handle_at` |
| `CONFIG_CROSS_MEMORY_ATTACH` | y | `process_vm_readv`/`writev`: libtos reads a program's memory safely, so a bad pointer is `EIMBA`, not a crash |
| `CONFIG_SHMEM`, `CONFIG_MEMFD_CREATE` | y | the session's global memory (a memfd) |
| `CONFIG_SYSVIPC`, `CONFIG_POSIX_MQUEUE` | y | System V IPC (ALSA's dmix), POSIX queues |
| `CONFIG_AIO`, `CONFIG_IO_URING` | n | not available |
| `CONFIG_PROC_FS`, `CONFIG_SYSFS`, `CONFIG_TMPFS`, `CONFIG_TMPFS_POSIX_ACL` | y | kernel file systems, tmpfs |
| `CONFIG_DEVTMPFS`, `CONFIG_DEVTMPFS_MOUNT`, `CONFIG_DEVTMPFS_SAFE` | y | device nodes made by the kernel |
| `CONFIG_CGROUPS` | y | control groups |
| `CONFIG_MODULES`, `CONFIG_MODULE_UNLOAD` | y | loadable modules |
| `CONFIG_MODULE_SIG`, `CONFIG_MODULE_SIG_FORCE`, `CONFIG_MODULE_SIG_ALL`, `CONFIG_MODULE_SIG_SHA512` | y | every module signed (SHA-512); unsigned modules refused |
| `CONFIG_MODPROBE_PATH` | `""` | the kernel never starts a helper program; INIT loads modules itself |

### Storage and file systems

| Option | Value | Effect |
|---|---|---|
| `CONFIG_UNICODE` | y | case-folding tables for ext4 and tmpfs (D27) |
| `CONFIG_EXT4_FS`, `CONFIG_EXT4_FS_POSIX_ACL`, `CONFIG_EXT4_FS_SECURITY` | y | the slots and Data |
| `CONFIG_OVERLAY_FS` | y | `/Applications` and `/System/Settings` (D26) |
| `CONFIG_EROFS_FS`, `CONFIG_EROFS_FS_ZIP`, `CONFIG_EROFS_FS_ZIP_LZMA` | y | the `boot0` test disk's slot |
| `CONFIG_BLK_DEV_DM`, `CONFIG_DM_INIT`, `CONFIG_DM_VERITY`, `CONFIG_DM_CRYPT` | y | device-mapper from the command line (`dm-mod.create=`), verified slots, encrypted swap |
| `CONFIG_CRYPTO_SHA256`, `CONFIG_CRYPTO_AES`, `CONFIG_CRYPTO_XTS` | y | dm-verity's hash, dm-crypt's cipher |
| `CONFIG_SWAP` | y | swap |
| `CONFIG_EFIVAR_FS` | y | the updater reads and writes UEFI variables (`BootNext`, `BootOrder`) |
| `CONFIG_BLK_DEV_LOOP` | y | disk images as drive A: (mediad, D32) |
| `CONFIG_VFAT_FS`, `CONFIG_FAT_DEFAULT_UTF8`, `CONFIG_NLS_*` (437, ISO 8859-1, UTF-8) | y | the ESP and FAT media |
| `CONFIG_ISO9660_FS`, `CONFIG_JOLIET`, `CONFIG_ZISOFS`, `CONFIG_UDF_FS` | y | CDs and DVDs |
| `CONFIG_EXFAT_FS`, `CONFIG_NTFS3_FS` | y | exFAT and NTFS media |
| `CONFIG_USB`, `CONFIG_USB_XHCI_HCD`, `CONFIG_USB_EHCI_HCD` (and their PCI parts) | y | USB host controllers |
| `CONFIG_SCSI`, `CONFIG_BLK_DEV_SD`, `CONFIG_BLK_DEV_SR`, `CONFIG_USB_STORAGE`, `CONFIG_USB_UAS` | y | USB sticks, disks, optical drives |
| `CONFIG_HID`, `CONFIG_HID_GENERIC`, `CONFIG_USB_HID` | y | USB keyboards and mice |

### Sound and network

| Option | Value | Effect |
|---|---|---|
| `CONFIG_SOUND`, `CONFIG_SND`, `CONFIG_SND_PCM_TIMER`, `CONFIG_SND_PROC_FS` | y | ALSA's core; the machine fragment names the drivers |
| `CONFIG_NET`, `CONFIG_INET`, `CONFIG_IPV6`, `CONFIG_UNIX`, `CONFIG_PACKET` | y | networking (DHCP needs packet sockets) |
| `CONFIG_NETFILTER`, `CONFIG_NF_CONNTRACK`, `CONFIG_NF_TABLES`, `CONFIG_NF_TABLES_INET`/`IPV4`/`IPV6` | y | the firewall (nftables, loaded by INIT) |
| `CONFIG_NFT_CT`, `CONFIG_NFT_REJECT`, `CONFIG_NFT_REJECT_INET`, `CONFIG_NFT_LIMIT` | y | stateful rules, reject, limit |
| `CONFIG_CFG80211`, `CONFIG_MAC80211`, `CONFIG_MAC80211_RC_MINSTREL`, `CONFIG_RFKILL` | y | Wi-Fi core (wpa_supplicant through nl80211) |
| `CONFIG_INET_DIAG` | n | no socket diagnostics |

### Hardening and security modules

| Option | Value | Effect |
|---|---|---|
| `CONFIG_STRICT_KERNEL_RWX`, `CONFIG_STRICT_MODULE_RWX` | y | kernel and module code never writable |
| `CONFIG_STACKPROTECTOR_STRONG`, `CONFIG_VMAP_STACK` | y | stack canaries, guarded kernel stacks |
| `CONFIG_HARDENED_USERCOPY`, `CONFIG_FORTIFY_SOURCE` | y | checked copies to and from user memory |
| `CONFIG_INIT_ON_ALLOC_DEFAULT_ON`, `CONFIG_INIT_STACK_ALL_ZERO` | y | memory and stack variables zeroed |
| `CONFIG_RANDOMIZE_KSTACK_OFFSET`, `CONFIG_RANDOMIZE_KSTACK_OFFSET_DEFAULT` | y | stack offset randomised per system call |
| `CONFIG_SLAB_FREELIST_RANDOM`, `CONFIG_SLAB_FREELIST_HARDENED`, `CONFIG_SHUFFLE_PAGE_ALLOCATOR` | y | allocator hardening |
| `CONFIG_LIST_HARDENED`, `CONFIG_BUG_ON_DATA_CORRUPTION`, `CONFIG_SCHED_STACK_END_CHECK` | y | corruption checks |
| `CONFIG_SECCOMP`, `CONFIG_SECCOMP_FILTER` | y | seccomp filters (the sandbox, GEM.PRG, WebKit) |
| `CONFIG_NAMESPACES`, `CONFIG_USER_NS`, `CONFIG_PID_NS`, `CONFIG_NET_NS`, `CONFIG_IPC_NS`, `CONFIG_UTS_NS` | y | WebKit's bubblewrap sandbox |
| `CONFIG_SECURITY_YAMA` | y | ptrace limited (Yama) |
| `CONFIG_SECURITY_LANDLOCK` | y | the bundle sandbox (`/System/libexec/sandbox`) |
| `CONFIG_SECURITY_DMESG_RESTRICT` | y | the kernel log for root only |
| `CONFIG_SECURITY_LOCKDOWN_LSM`, `CONFIG_SECURITY_LOCKDOWN_LSM_EARLY`, `CONFIG_LOCK_DOWN_KERNEL_FORCE_INTEGRITY` | y | lockdown in integrity mode from the start |
| `CONFIG_SECURITY_IPE`, `CONFIG_IPE_PROP_DM_VERITY`, `CONFIG_AUDIT`, `CONFIG_AUDITSYSCALL` | y | IPE: modules and firmware only from the running slot |
| `CONFIG_LSM` | `"landlock,lockdown,yama,ipe"` | the security modules and their order |
| `CONFIG_DEVMEM`, `CONFIG_PROC_KCORE` | n | no `/dev/mem`, no `/proc/kcore` |
| `CONFIG_LEGACY_TIOCSTI`, `CONFIG_LDISC_AUTOLOAD` | n | no faked terminal input, no line disciplines loaded on demand |
| `CONFIG_USERFAULTFD`, `CONFIG_KEXEC`, `CONFIG_HIBERNATION`, `CONFIG_COMPAT_BRK` | n | removed attack surface |

## pc.config and arch-x86_64.config: the PC

`kernel/pc.config` is the one kernel for every PC (D8). It names only what must be built in to start a machine
with no initramfs; everything else is a module that INIT loads when a device asks for it.

| Area | Built in | Notes |
|---|---|---|
| Start disk | `ATA`, `SATA_AHCI`, `ATA_PIIX`, `BLK_DEV_NVME`, `MMC`, `MMC_BLOCK`, `MMC_SDHCI` (PCI, ACPI), `USB_OHCI_HCD`, `USB_UHCI_HCD` | SATA, NVMe, SD/eMMC, old USB |
| Virtual machines | `HYPERVISOR_GUEST`, `PARAVIRT`, `KVM_GUEST`, `VIRTIO` (PCI, block, SCSI, input, console), `VMWARE_PVSCSI`, `HYPERV`, `HYPERV_STORAGE`, `HYPERV_VMBUS` | QEMU/KVM, VMware, Hyper-V disks |
| Cores built-in drivers need | `AGP`, `DAX`, `RPMB`, `SCSI_FC_ATTRS` | a module core would hold the drivers back as modules |
| Display before the GPU driver | `DRM`, `DRM_SIMPLEDRM`, `SYSFB_SIMPLEFB`, `DRM_FBDEV_EMULATION`, `FB`, `FRAMEBUFFER_CONSOLE`, `FRAMEBUFFER_CONSOLE_DEFERRED_TAKEOVER` | the firmware's frame buffer; the boot picture kept until text is written |
| Input | `INPUT_EVDEV`, `SERIO_I8042`, `KEYBOARD_ATKBD` | PS/2 and evdev |
| Clock, power button, random | `RTC_DRV_CMOS`, `ACPI_BUTTON`, `HW_RANDOM` | |
| Firmware files | `FW_LOADER`, `FW_LOADER_COMPRESS_ZSTD`; `FW_LOADER_USER_HELPER=n`, `UEVENT_HELPER=n` | zstd-compressed files, never a helper program |
| IOMMU | `INTEL_IOMMU`, `INTEL_IOMMU_DEFAULT_ON`, `AMD_IOMMU`, `IRQ_REMAP`, `IOMMU_DEFAULT_DMA_STRICT` | strict DMA isolation |
| Removed | `DEVPORT=n`, `LEGACY_PTYS=n`, `DEBUG_FS_ALLOW_NONE=y`, `OF=n`, `CMA=n` | no `/dev/port`, BSD ptys, visible debugfs, device tree or CMA |
| Apple | `APPLE_PROPERTIES=n` | the EFI stub's Apple device properties hang the Mac mini 2014 (see the patch below) |
| Modules | `MODULE_COMPRESS_ZSTD`, `MODULE_DECOMPRESS` | modules stored zstd-compressed; the kernel unpacks them |
| Driver options | power and ACPI (`INTEL_IDLE`, `HPET`, `ACPI_APEI`, `PCIEAER`, `PCI_MMCONFIG`, `X86_MCE*`), laptops (pin controllers, PS/2 touchpads, `I8K`, `DELL_WMI_PRIVACY`, `VGA_SWITCHEROO`), sound (`SND_SOC_SOF_INTEL_TOPLEVEL`, `DRM_AMD_ACP`, HD Audio options), Wi-Fi and Bluetooth (`BRCMFMAC_PCIE`/`USB`, RT2800 USB chips, `RTL8XXXU_UNTESTED`, `BT_HCIUART_*`), network (`MLX5_CORE_EN`, `NET_TULIP`, `ETHTOOL_NETLINK`), disks (`SCSI_SAS_ATA`, `MEGARAID_NEWGEN`, `NVME_MULTIPATH`), input (`HIDRAW`, `HID_BATTERY_STRENGTH`, force feedback of game controllers, `LIRC`) | options Kconfig leaves off that the every-driver pass does not turn on |

HD Audio's controller and codecs are modules; INIT loads every `snd_hda_codec_*` module before a controller's
(`init/init.c`).

`kernel/arch-x86_64.config` adds:

| Option | Value | Effect |
|---|---|---|
| `CONFIG_X86_INTEL_PSTATE`, `CONFIG_X86_AMD_PSTATE` | y | CPU frequency drivers |
| `CONFIG_ACPI`, `CONFIG_MTRR`, `CONFIG_X86_PAT`, `CONFIG_MICROCODE` | y | the PC platform |
| `CONFIG_RANDOMIZE_MEMORY` | y | randomised kernel memory regions |
| `CONFIG_CMDLINE_BOOL`, `CONFIG_CMDLINE_OVERRIDE` | y | the built-in command line; the firmware's is ignored |
| `CONFIG_EARLY_PRINTK`, `CONFIG_SERIAL_8250_PCI` | y | early serial output |
| `CONFIG_CRYPTO_AES_NI_INTEL` | y | the CPU's AES for swap |
| `CONFIG_X86_VSYSCALL_EMULATION`, `CONFIG_IA32_EMULATION`, `CONFIG_X86_X32_ABI`, `CONFIG_MODIFY_LDT_SYSCALL` | n | no 32-bit programs, no vsyscall page, no LDT changes |
| `CONFIG_DMI`, `CONFIG_DMIID` | y | the firmware's tables (driver quirks, `applesmc`) |
| `CONFIG_ZONE_DMA` | y | the 16 MB DMA zone (the Mac mini's `tg3` needs it) |

## arm64.config and arch-aarch64.config

`kernel/arm64.config` is the one kernel for arm64 machines: UEFI machines described by ACPI (QEMU's virt) and
the Raspberry Pi 4 from its SD card or USB. It also asks for every driver, every SoC family and every board's
device tree (installed into `/System/Drivers/DeviceTrees`).

| Area | Built in |
|---|---|
| Firmware | `ACPI`, `OF`; `PM=y`, `SUSPEND=n` |
| Start disk | `PCI_HOST_GENERIC`, virtio (PCI, MMIO, block, SCSI), NVMe, AHCI (PCI and platform), SDHCI (platform, ACPI, iProc), `MMC_BCM2835`, `USB_XHCI_PLATFORM` |
| Raspberry Pi 4 | mailbox, firmware, power, clocks, pins, DMA, `PCIE_BRCMSTB`, `RESET_RASPBERRYPI`, mini UART (`SERIAL_8250_BCM2835AUX`), regulators, `GPIO_RASPBERRYPI_EXP` |
| GPU memory | `CMA`, `DMA_CMA`, `CMA_SIZE_MBYTES=256` |
| IOMMU | `ARM_SMMU`, `ARM_SMMU_V3`, `IOMMU_DEFAULT_DMA_STRICT` |
| Clock, random | `RTC_DRV_PL031`, `RTC_DRV_EFI`, `HW_RANDOM_VIRTIO` |
| Display | simpledrm, `DRM_VIRTIO_GPU_KMS`, fbcon with deferred takeover |
| Sound | `SND_HDA_INTEL`, `SND_HDA_GENERIC` (QEMU's HD Audio) |
| Firmware files, modules | as on the PC: zstd, no helper, compressed modules |

`kernel/arch-aarch64.config` adds 4 KB pages and 48-bit addresses, `CMDLINE_FORCE` (the firmware's and the
device tree's command line ignored), pointer authentication (`ARM64_PTR_AUTH`, `ARM64_PTR_AUTH_KERNEL`), branch
target identification for programs (`ARM64_BTI`), `ARM64_SW_TTBR0_PAN`, `UNMAP_KERNEL_AT_EL0`, no 32-bit
programs (`COMPAT=n`), the CPU's AES (`CRYPTO_AES_ARM64_CE_BLK`), PL011 serial consoles and the time from
`rtc0` at boot (`RTC_HCTOSYS`).

## rpi.config and arch-arm.config: the 32-bit Raspberry Pis

`kernel/rpi.config` is the kernel for the Raspberry Pi 1 B+, 2, 3 A+ and 3 B+ and QEMU's raspi and virt
machines (X18). It builds in the SoC's clocks, DMA, regulators, USB (DWC2) and its Ethernet chips (SMSC95xx,
LAN78xx), the SD card, the watchdog, the firmware's frame buffer and CMA (256 MB); vc4, VCHIQ, the camera and
the video codec are modules.

`kernel/arch-arm.config` turns off what 32-bit ARM lacks (`64BIT`, `RANDOMIZE_BASE`, `RELOCATABLE`,
`LTO_CLANG_THIN`, `PREEMPT_DYNAMIC`), sets 4 CPUs, ARMv6 and ARMv7 in one kernel (`ARCH_MULTI_V6`,
`ARCH_MULTI_V7`, `SMP_ON_UP`), a 2 GB/2 GB split (`VMSPLIT_2G`: every program below 2 GB, so ST mode needs no
patch there), `CMDLINE_FORCE`, VFP and NEON, Thumb, `COMPAT_32BIT_TIME`, `OABI_COMPAT=n`, `ARM_PAN`,
`HARDEN_BRANCH_PREDICTOR`, and the scalar AES (`CRYPTO_AES_ARM=y`, `CRYPTO_AES_ARM_BS=n`, because the bit-sliced
one trips kCFI).

## The built-in command line

The kernel ignores the firmware's command line (`CMDLINE_OVERRIDE` on x86-64, `CMDLINE_FORCE` on ARM). Each
slot's kernel carries its own line, built in by `tools/mkdisk.py` `slot_kernel()`, so the slot's dm-verity root
hash is inside the signed image. A slot's line is:

```text
dm-mod.create="gemx-a,,,ro,0 SECTORS verity 1 PARTLABEL=GemX-A PARTLABEL=GemX-A 4096 4096 BLOCKS HASHSTART sha256 ROOT SALT"
dm-mod.waitfor=PARTLABEL=GemX-A root=/dev/dm-0 rootfstype=ext4 ro rootwait panic=10
console=ttyS0,115200 vt.global_cursor_default=0 init=/System/libexec/init
```

(one line in the image; slot B's names `gemx-b` and `GemX-B`).

| Parameter | Value | Effect | Set by |
|---|---|---|---|
| `dm-mod.create=` | `gemx-a` or `gemx-b`, a read-only verity target over the slot's partition (data and hash tree on the same partition, 4096-byte blocks, SHA-256, root hash and salt) | the verified root device, made with no initramfs | `tools/verity.py` `table()` |
| `dm-mod.waitfor=` | `PARTLABEL=GemX-A` or `PARTLABEL=GemX-B` | waits for the slot's partition before making the target | `tools/mkdisk.py` |
| `root=` | `/dev/dm-0` | the root is the verity device | `tools/mkdisk.py` |
| `rootfstype=` | `ext4` | the slot's file system | `tools/mkdisk.py` |
| `ro`, `rootwait` | | mounted read-only; waits for the device | `tools/mkdisk.py` |
| `panic=10` | 10 seconds | a slot that cannot start restarts the machine; with `BootNext` spent, the firmware starts the other slot | `tools/mkdisk.py` |
| `console=` | `ttyS0,115200` (x86-64), `ttyAMA0,115200` (ARM), or `tty0` for a disk whose console is the screen | the kernel's console | `tools/arch.py`, `tools/mkdisk.py` `console()` |
| `vt.global_cursor_default=` | `0` | no text cursor over the boot screen | `tools/mkdisk.py` `screen_options()` |
| `quiet loglevel=3 printk.devkmsg=on` | only when the console is the screen (`tty0`) | errors only on the screen; INIT's lines go to the kernel log without a rate limit | `tools/mkdisk.py` `screen_options()` |
| `init=` | `/System/libexec/init` | INIT as process 1 | `tools/mkdisk.py` |

The test disks use other lines: `boot0` (and the modules' build) uses `tools/kernel.py`'s `DEFAULT_CMDLINE`,
`root=PARTLABEL=GemX-A rootfstype=erofs ro rootwait console=... init=/sbin/init`; `disk0` uses the verity line
with `init=/System/bin/init`.

What INIT and mediad set at run time rather than on the command line:

| Setting | Value | Set by |
|---|---|---|
| `/sys/module/firmware_class/parameters/path` | `/System/Drivers/Firmware` | INIT, before it loads modules (`init/init.c` `modules()`) |
| `/proc/sys/kernel/printk` | `3` | INIT, first step: console messages kept to errors |
| `/proc/sys/fs/binfmt_misc/register` | `:GEM68:M::\x60\x1a::/System/GEM/libexec/GEM68.PRG:F` | INIT (`gem68_format()`), when GEM68 is installed |
| `/sys/module/block/parameters/events_dfl_poll_msecs` | `2000` | mediad: removable media polled every 2 s |

## The IPE boot policy

Each slot's kernel also has an IPE policy built in (`CONFIG_IPE_BOOT_POLICY`, the file `gemx-ipe.pol` in the
build folder), written by `tools/mkdisk.py` `slot_kernel()`:

| Rule | Effect |
|---|---|
| `policy_name=GemX policy_version=0.8.0` | the policy's name and version |
| `DEFAULT action=ALLOW` | programs are not limited by IPE (installed applications live on Data; their sandbox is Landlock's) |
| `DEFAULT op=KMODULE action=DENY` | no module loads ... |
| `op=KMODULE dmverity_roothash=sha256:ROOT action=ALLOW` | ... except from this slot's verified root |
| `DEFAULT op=FIRMWARE action=DENY` | no firmware file is read ... |
| `op=FIRMWARE dmverity_roothash=sha256:ROOT action=ALLOW` | ... except from this slot's verified root |

INIT reports the state of lockdown, IPE, Landlock and Yama at start ("guards: ..." in its log).

## Patches

`tools/kernel.py` applies `patches/linux/*.patch`, then `patches/linux-ARCH/*.patch` for the architecture being
built, then `patches/kbuild-win/*.patch`, whenever they change.

| Patch | Applies to | What it changes |
|---|---|---|
| `patches/linux/gemx-st-mode.patch` | every architecture (the address window part is x86-64's) | An ELF note named `GemX`, type 1, marks an ST-mode program. Flag `0x01` puts the program below 2 GB without address randomisation: loaded at `0x00400000`, mappings bottom-up from `0x40000000`, the stack's top at `0x6fff0000` (64 MB of stack), under the TOS layer's global memory at `0x70000000`-`0x80000000`. Touches `include/linux/mm_types.h`, `fs/binfmt_elf.c`, `arch/x86/kernel/sys_x86_64.c`. The note comes from `lib/st/stnote.S` (D6, D17). |
| `patches/linux/gemx-no-apple-properties.patch` | every architecture | Thunderbolt (`USB4`) no longer selects `APPLE_PROPERTIES`; `pc.config` keeps it off, because reading Apple's device properties in the EFI stub hangs the Mac mini 2014. |
| `patches/linux-arm/rpi-vc04-services.patch` | 32-bit ARM only | The Raspberry Pi kernel's VideoCore services on mainline: VCHIQ, MMAL, `bcm2835-codec` (H.264, JPEG, resize as V4L2 memory-to-memory devices), `vc-sm-cma`, `bcm2835-isp` (off in the configuration), and small V4L2 and videobuf2 additions. Generated by a script from pinned files. |
| `patches/kbuild-win/windows-host.patch` | the build only | Lets Kbuild run on Windows (paths with drive colons, objtool built beforehand, `fixdep` reading CRLF files, `orc_hash.sh`). Changes nothing in the kernel that is built. Written by `py -I tools\kernel.py diff FILE...`. |

The ST note's second flag, `0x02`, is read by libtos, not the kernel: plain `Malloc` then gives global memory
(`lib/tos/global.c`).

## Modules, signing and keys

| Item | Value |
|---|---|
| Modules on the disk | `/System/Modules/NAME.ko.zst` (zstd level 19) on the PC and arm64; `NAME.ko` where compression is off |
| Index files | `/System/Modules/modules.alias` (`alias PATTERN NAME`) and `modules.dep` (`NAME: DEP ...`), written by `tools/kernel.py` (there is no depmod or kmod on the system) |
| Who loads | INIT, with `finit_module`, matching each device's `MODALIAS` against `modules.alias`, again for uevents of new devices |
| Extra modules | `/etc/modules.inf`, key `modules =` (names separated by spaces or commas), for drivers no device asks for |
| Signature | SHA-512, appended by Kbuild's `sign-file` (`scripts/sign-file.exe` in the build folder) |
| Signing key | Kbuild's own generated key: `certs\signing_key.pem` and `certs\signing_key.x509` in `D:\claudelocal\gemx\obj\kernel\MACHINE`; never in the repository |
| Enforcement | `CONFIG_MODULE_SIG_FORCE`: an unsigned module is refused; IPE also refuses a module not on the running slot |
| Firmware | `/System/Drivers/Firmware`, every linux-firmware file zstd-compressed, exact (case-sensitive) names |
| Device trees (arm64) | `/System/Drivers/DeviceTrees`, in their vendors' folders |

The two slot kernels are linked again with their own command lines; the modules and their signing key stay the
same, so one set of modules serves both slots.

Update files are signed separately (ECDSA P-256, `tools/mkupdate.py`): the gates' key is
`D:\claudelocal\gemx\keys\system-gate.pem` on the build host, its public half is `/System/GEM/share/keys/GEMX.PEM`
in every slot, and with the developer setting a person's own keys in `/var/db/gem/keys` are trusted too.

## The boot files on the ESP

The ESP (FAT) holds the boot program and both kernels. The firmware's boot entries are made and changed by the
updater (`init/update.c`).

| File | What it is |
|---|---|
| `EFI/GEMX/A.EFI`, `EFI/GEMX/B.EFI` | GemX's boot program (`boot/gemxboot.c`, built by `tools/efiboot.py`) for each slot; boot entries `Boot0A00` and `Boot0B00`, labels "GemX A" and "GemX B" |
| `EFI/GEMX/KERNELA.EFI`, `EFI/GEMX/KERNELB.EFI` | the slots' kernels, each with its slot's command line and IPE policy built in |
| `EFI/GEMX/BOOT.IMG` | the boot picture (`tools/bootimage.py`: XRGB8888 in one zlib stream) |
| `EFI/BOOT/BOOTX64.EFI` (`BOOTAA64.EFI` on arm64) | the removable-media path; the boot program then starts `KERNEL.EFI` from its own folder |

The boot program draws `BOOT.IMG` on the firmware's screen and starts the kernel named after itself:
`A.EFI` starts `KERNELA.EFI`, `B.EFI` starts `KERNELB.EFI`, any other name starts `KERNEL.EFI`. If the kernel
cannot start, it returns the error to the firmware, which moves to its next entry.
