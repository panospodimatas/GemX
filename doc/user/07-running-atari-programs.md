# Running Atari programs

GemX runs the Atari's own programs -- written for the ST, STE, TT and Falcon -- beside its own. A GEM program
from the Atari opens its windows on the GemX Desktop among everyone else's, in GemX's theme, and prints and plays
sound through GemX. There are two ways to run them:

- **GEM68** runs programs that use TOS, MiNT and GEM the proper way: word processors, drawing programs,
  utilities, programming tools. It runs them in windows, quickly.
- **Hatari** is an emulator of the whole Atari machine, for games and demos that drive the Atari's hardware
  themselves. It takes the whole screen.

## Atari C:

Atari programs live in your **Atari C:** drive, the folder `~/Atari` (its icon on the Desktop). It is the Atari's
hard disk: an Atari program runs only from inside it, or from a floppy image in drive A:.

**To install an Atari program**, copy it into Atari C: with its whole folder, as it came: its resource files,
fonts and data next to it. Do not rename or change its files.

Inside C:, a program sees an Atari's drive: names in capitals, eight letters and three for the end, as the Atari
had them. Outside C:, an Atari program cannot read your files: it can only make new files in `~/Documents` (as
when it prints to PDF), and see drive A:.

## Starting a program

Double-click it in the Atari C: window:

- A `.PRG`, `.APP` or `.GTP` file is a GEM program: its windows and dialogs appear on the Desktop, and the menu bar
  is its own while it is in front. Its name in the bar is followed by "(68K)", as in "PAPYRUS (68K)".
- A `.TOS` or `.TTP` file is a text program: it runs in a Console window, which waits for a key when the program
  ends, so you can read what it wrote.

You can also start one in the Console, from its folder, as any program: `./PAPYRUS.PRG`.

An Atari program outside C: is not started; GemX tells you so. Copy it to Atari C: first.

## What an Atari program sees

GEM68 makes the program think it is on a Falcon030 with TOS 4.04, a VGA monitor in high resolution, 14 MB of
ST-RAM and 16 MB of fast RAM:

- **Text and keys** are in the Atari character set of your language, so its accented letters are right. GEM68
  turns them to GemX's text and back.
- **Fonts** are GemX's, at any size, through NVDI's calls. GDOS fonts are read from `C:\ASSIGN.SYS` if you
  have one, else from the program's own folder.
- **Printing** goes to the default printer: Print to PDF writes a PDF in `~/Documents`, after a save dialog.
- **Sound**: the Falcon's sound and the ST's sound chip play through GemX. The Falcon's DSP is emulated too.

## What does not work in GEM68

GEM68 emulates the Atari's processor, not its hardware. Programs that need the hardware do not work in it:

- programs that write to the screen's memory themselves instead of drawing through GEM (their drawing is not
  seen);
- programs that program the hardware's chips directly, use the floppy drive's calls, or need a 68040;
- most games and demos.

Run those in Hatari.

## Games in Hatari

Hatari emulates a whole ST, STE, TT or Falcon, cycle by cycle, with EmuTOS as its operating system. GEM gives it
the whole screen while it runs and takes the screen back afterwards.

- **A floppy image** (`.ST`, `.MSA`, `.STX`, `.DIM`) of a game: double-click it. A disk that starts by itself
  offers **Boot** (Hatari) or **Drive A:** (GEM68); an `.STX` goes to Hatari alone. **File > Run in Hatari**
  starts a selected disk image in Hatari too.
- **A program in Atari C:** select it and choose **File > Run in Hatari**: it is started at once, and Hatari ends
  when the program ends.

While Hatari runs:

| Key | What it does |
|---|---|
| F12 | Hatari's options |
| AltGr+N | the next disk of a game on several disks |
| AltGr+Q | quit Hatari |

Hatari keeps its settings in `~/.config/hatari`. Like GEM68, it can reach only Atari C: and the folder the disk
image is in.

## When an Atari program misbehaves

- **It says it is not on C: or A:**: copy it, with its folder, into Atari C:.
- **It shows nothing, or "bombs"**: it may need the hardware; try it in Hatari.
- **It hangs**: end it with Activity (Force quit).
- **Its text is wrong**: check the language in Settings, Locale; Atari programs get the Atari character set of
  your language.

GemX's rule is that an Atari program is never changed to make it run: a program that does not work in GEM68
shows something GEM68 itself should do better. The Developer's Manual has the tools for finding out why.
