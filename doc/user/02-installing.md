# Installing GemX

GemX comes as one disc image, an ISO file. The same file starts GemX from a DVD or from a USB stick without
touching the computer's disks -- the *live system* -- and, from there, installs GemX on one of the computer's
disks. This chapter takes you from the ISO file to your first login.

## The disc image

The ISO is a *hybrid* image: it is a CD/DVD image and a disk image at the same time, so it starts the computer
both ways.

- **On a DVD.** Burn the ISO file to a disc as an image (not as a file on the disc).
- **On a USB stick.** Write the ISO file to the whole stick with a disk-imaging tool, the way you would write
  any other hybrid ISO. Everything on the stick is lost.

The image carries GemX's licences at its top: `COPYING.TXT` (the GNU General Public License) and `LICENSES.TXT`
(every part of the system and its licence). A GemX release also offers the sources of every part, and a list of
the files' checksums signed with the release's key, so you can check that the ISO you have is the one released.

## Starting the computer from the disc or stick

Put the disc or stick in and start the computer from it. How you choose the device depends on the computer:

- **A PC with UEFI.** Use the firmware's boot menu (often F12, F11, F8 or Esc while the computer starts) and
  choose the DVD drive or the USB stick. Secure Boot may have to be turned off in the firmware's settings.
- **A PC with a BIOS** (older computers). Choose the drive in the BIOS's boot menu, or put it first in the BIOS's
  boot order. GemX starts on these through its own BIOS loader.
- **An Intel Mac.** Hold the Option (Alt) key as the Mac starts, then choose GemX's icon in the Mac's start-up
  disk picker.

GemX's boot picture -- its space bee -- appears while the system starts (on a BIOS computer the screen shows
text until Linux takes over the display). A few seconds later the live system's Desktop is on the screen.

## The live system

The live system is the whole of GemX, running from the disc or stick:

- **Nothing is written to the computer's disks.** Your files and settings in the live system are kept in memory
  and are gone when the computer is switched off.
- **You are logged in already**, as the person *live*, an admin with no password. There is no login form.
- **The network** is set up by itself on a wired connection (DHCP).
- **Install GemX** is on the Desktop, and the installer's window opens when the live session starts.

Use the live system to try GemX on your computer -- the display, the sound, the network -- before installing it.

## Installing on a disk

The installer, *Install GemX* (`INSTALL.PRG`), puts GemX on one of the computer's disks. It **erases the whole
disk** it is given: back up anything on it first.

1. **Choose the disk.** The installer lists the computer's disks, each with its size, its maker's name and what
   is on it now; a removable one says so. The disk the live system started from is not offered. A disk that is
   in use (mounted on the Desktop) must be ejected first; one that is too small says how much GemX needs.
1. **Give your name and password.** This is the first person of the installed GemX, who will be its admin. The
   name is what you type at the login form: a small letter first, then letters, digits, `-` and `_`, at most 16
   characters. Type the password twice.
1. **Tick "Erase this disk and install GemX on it".** The Install button works only with the tick.
1. **Install.** The bar shows how far it has got. The installer writes the disk's partitions, the boot program,
   both system slots (copied from the live system, then read back and compared), the swap and the Data partition
   for your files, and gives the firmware its start-up entries.
1. **Restart.** When the installer says "GemX is installed", choose Restart and take the disc or stick out.

What the installer makes on the disk:

| Part | What it holds |
|---|---|
| `EFI` | the boot program and the two systems' kernels |
| `GemX-A` | the system, sealed |
| `GemX-B` | a second copy of the system, for updates |
| `GemX-Swap` | swap space, encrypted with a new key at every start |
| `GemX-Data` | everything that changes: your home folder, installed applications, the computer's settings |

[Files and disks](#files-and-disks) explains why there are two system parts, and [Updates](#updates) how they
are used.

> Settings you made in the live session -- the language, the keyboard, a Wi-Fi network -- are not carried over to
> the installed GemX. Choose them again after the first login.

### Installing many computers

The installer can work without questions. Put a USB stick in with a text file `INSTALL.INF` at its top while the
installer's window is open:

```text
disk = sda
size = 256060514304
name = ann
password = a-password
restart = yes
```

`disk` and `size` (in bytes) must both be those of the computer's disk, so that no other disk is erased; `name`
and `password` are the first person's; `restart = yes` restarts the computer when it is done. The window shows each
step as if it had been typed. Keep such a stick safe: it holds a password in plain text.

## The first start

The installed GemX starts from the computer's disk. The first time, it makes your account from what you gave the
installer, then shows the **login form**.

- The people of the computer are listed by name, as buttons. Click yours, or choose it with Tab or the arrow
  keys.
- Type the password (it shows as stars) and press Return, or click **Log in**.
- **Restart** and **Shut down** on the form restart or switch off the computer without logging in.

After the login, GEM starts with your settings and the Desktop appears. Your home folder is made with the folders
Desktop, Documents, Downloads, Music, Pictures, Videos, Atari, Fonts and Developer.

Good first steps:

1. Choose your language and region, and your keyboard: Options > Set preferences... opens Settings; see
   [Settings](#settings).
1. Set the time zone on the Locale page, so the clock in the menu bar is right.
1. If you use Wi-Fi, give its name and password on the Network page; they are used from the next start.
1. If other people use the computer, give each an account on the Users page.

## Logging out and switching off

- **File > Log out** on the Desktop ends every program of yours and shows the login form again. Save your work
  first.
- **File > Shut down** ends every program, then switches the computer off.
- On the login form, **Shut down** and **Restart** do the same for the computer.

Each of these asks before it acts.
