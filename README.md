<p align="center"><img src="doc/images/gemx-boot.png" alt="GemX: From MiNT and beyond !" width="90%"></p>

# 🖥️ GemX

🌐 **Website: [panospodimatas.github.io/GemX](https://panospodimatas.github.io/GemX/)** · 🗺️ **[Roadmap](https://panospodimatas.github.io/GemX/#roadmap)**

The Atari's TOS, MiNT and GEM on the Linux kernel:

- TOS layer
- GEM
- Desktop and its applications
- Everything runs on Linux kernel with musl, built with LLVM
- Hardened by default
- Multiuser
- Pre-emptive SMP
- GPU 3D and accelerated video

> 🚧 **There is no releasable distro yet, but it is coming very soon! Stay tuned!** [See what's coming.](https://panospodimatas.github.io/GemX/#roadmap)

## 🛡️ Secure by default!

**On the ST, trouble meant a row of little bombs on the screen. GemX keeps the bombs out.**

- 🔒 **The system is sealed.** It lives on a read-only slot that dm-verity checks block by block. Change one byte and GemX simply refuses it. Malware can knock all it likes; nobody opens the door.
- 🔄 **Updates come signed, and in pairs.** GemX keeps two system slots: an update goes into the spare one and gets a trial start. If it sulks, GemX rolls back to the one that worked. No more "do not turn off your computer" prayers.
- 🧱 **Apps live in a sandbox.** An installed app gets only the rights it asked for (your files, your media, the network) and nothing more, held there by Landlock and seccomp. A folder it can write to can never run code. Your calculator has no business reading your mail, and now it can't.
- 🐧 **The kernel is in lockdown.** Only signed modules load, kCFI checks every indirect call, and memory is zeroed and shuffled the way the kernel's hardening folks recommend.
- 🧪 **Every program is built in armour.** PIE, stack protectors, stack-clash protection, full RELRO, FORTIFY and CFI, on by default. A buffer overflow finds a wall where it used to find a door.
- 🌐 **The web gets a box of its own.** Each web page runs in WebKit's own sandbox, and its JIT is never writable and executable at once.
- 🔥 **The firewall says no first.** Nothing comes in but replies, DHCP and ping. SSH and remote screens stay off until an admin says otherwise.

## 📦 What's inside

### 🐧 MiNT and beyond:

**From a Linux-like, to the full Linux kernel!**

MiNT spent the nineties bravely pretending to be Unix on a 68030.

GemX ends this. Underneath is the real Linux kernel, so whatever Linux can do (SMP, USB, Wi-Fi, namespaces, the works), GemX can switch on.

Your Falcon would be proud. Or jealous. Probably jealous.

### ⚡ AES, VDI and the Atari libraries at native speed

No emulator in the middle, no counting cycles, no waiting for the blitter.

The AES, the VDI, GEMDOS, CF-Lib, WinDom and friends are compiled for your CPU and run at whatever gigahertz you paid for.

Your dialog boxes will open before you have finished clicking!

<p align="center"><img src="doc/images/gemx-desktop.png" alt="The GemX Desktop with Applications, Calendar, Notepad and Activity open, and the dock" width="90%"></p>

### 🎮 3D graphics and video acceleration

The ST's idea of a graphics card was a shifter and good intentions.

GemX hands GEM windows to Mesa on real GPUs and lets the GPU decode your films through VA-API.

1080p H.264 at full frame rate while the CPU sits back and sips coffee.

<p align="center"><img src="doc/images/gemx-gl.png" alt="GL in a GEM window: a spinning cube drawn by the GPU on a Mac mini" width="90%"></p>

### 🧠 No single processor. Any processor!

**x64, Arm64, i386, PowerPC, Arm32, RISC-V 32, RISC-V 64 and ……. 68K at the end!**

The 68000 was a lovely chip in 1985, and we still send it a card every year!

GemX runs on x86-64 and Arm64 today. i386, PowerPC, 32-bit Arm and both RISC-Vs, they wait and checking their watches.

**Full Raspberry Pi support** is on the way. All the models!

### 🧰 AES-X. The new SDK

**Single source code. Compile everywhere, run everywhere.**

AES-X takes the AES and the VDI out of the Atari and puts them on every desk. Its AESXCL is a full set of VCL-style components (buttons, grids, tree views, calendars, menus, the lot) built as AES objects, and on each system they wear that system's own theme, so nobody at the party guesses they grew up on an Atari. Write in C, in C++ the C++Builder way, in Pascal the Delphi way (gxPascal) or in Basic the VB6 way (gxBasic): same forms, same components, same source. Windows runs it today, and on GemX every application of the system's own is written with it: Notepad, NetSurf, Preview, Movies, Music, Calendar, Contacts, Reminders, Notes, Archives, Activity and Screenshot. Linux, BSD and macOS are queuing politely behind.

**Web is supported! Compile for WebAssembly!**

The same program goes to WebAssembly and runs in a browser tab: the AES draws on a canvas, and your dialog box opens on a phone that has never heard of an Atari. No plugin, no server, nothing to install. It comes right after the desktops.

**AES Builder. Runs everywhere, compile AESX natively and cross compile for the other platforms.**

AESBuilder is the IDE: a form designer and an Object Inspector, the way Delphi and C++Builder did it (and VB6 before them). Draw a form, double-click a button, write the handler in C++, Pascal or Basic, press Run. It is made with AES-X itself, so it goes wherever its programs go, and LLVM builds them for its own system and cross-builds them for the others. It works on Windows today; the other systems and the cross-builds follow the SDK.

**Gtk support in GemX : Friends are welcomed!**

Not everything has to be written for the AES. GTK 3 draws straight into GEM windows through GemX's own GDK backend: its menus go into GEM's menu bar, it wears the twin of GEM's theme, and it shares one keyboard and one language with everyone else. Geany has already moved in. Bring your GTK apps: there is a chair for them, and it looks Atari.

### 🍓 Bring your Atari ST or Amiga to the new CPU world with PiStorm!

PiStorm swaps your old machine's 68000 for a Raspberry Pi, with the case, the keyboard and the nostalgia kept.

But it is only a very good 68k emulator with more memory and graphics support.

Supporting it is on the plan and GemX will run natively on Arm keeping alive all your Atari chips, using them when it is needed (That strange game that runs only in real Atari). Amiga gets a modern OS (yes modern OS based on Atari😎).

It is a blood oath, we wrote it down, and it will happen.

### 💾 GemX runs native Atari ST programs too. Don't throw your software away

GEM68 is a Falcon030 inside GemX.

Its C: drive is the folder ~/Atari, on the Desktop as "Atari C:"

Copy Atari programs and folders there, run one from the Desktop or any shell and it just starts its windows sitting among everyone else's. AES and VDI call natively GemX and only the cpu is emulated. So, legacy programs act as native GemX programs. Not Bad!

That floppy you've carried across five house moves? Keep it. It finally has somewhere to live.

<p align="center"><img src="doc/images/gemx-papyrus.png" alt="Papyrus, a 68K Atari program, in a GemX window with its File menu open" width="90%"></p>

## 🗺️ Roadmap

**Next stop: the first release (X28).**

- 💿 An image for PCs and Intel Macs: a live system on a USB stick or DVD, with an installer.
- 🍓 One image for the Raspberry Pi 1, 2 and 3, with a Welcome form and the whole card put to use.
- 🧰 The command-line tools you expect: network time, `ps`, `top`, `tar`, `less`, `nano`, `ping`, `ip`, man pages and more, from Chimera Linux's recipes, plus GemX's own `doas`.
- 🧪 Tested on real Macs, PCs and Pis, then released on GitHub with signed checksums.

**After it: optional components.** Extras you add only if you want them, kept out of the base system. The first ones are `git`, Python, Perl, `lldb`, `strace`, `lsof`, `rsync`, `zip` and `unzip`, `zstd` and `tmux`, which Chimera Linux, too, keeps as add-ons. How components are delivered and installed gets decided once X28 is out.

The roadmap is on the [website](https://panospodimatas.github.io/GemX/#roadmap); the plan in full is [doc/plan.html](doc/plan.html).

## 📜 Licence

GPL-2.0-or-later for GemX's own code. The Linux kernel is GPL-2.0-only; musl is MIT; LLVM is Apache-2.0 with LLVM exceptions. In `third_party/`: Musashi and FlyDials are MIT; CF-Lib is LGPL-2.1; WinDom is LGPL. Each one keeps its own licence file and its README.GemX, which lists the patches to it.
