# Files and disks

This chapter says where your files are, how GemX names them, how sticks and discs come and go, and how the
computer's disk is divided between the system, which never changes while GemX runs, and your data.

## The four places

The GemX disk's icon on the Desktop opens to four folders:

| Folder | What it holds | Who may write in it |
|---|---|---|
| **Applications** | every application of the computer | only the installer, with an admin's password |
| **home** | the people's home folders, one each | each person their own |
| **Media** | one folder for each stick, card or disc that is in | the person at the screen |
| **System** | GemX itself | nobody |

That is all there is to see. (The Console shows a few more names at the top, which belong to Linux; you can
leave them alone.)

## Your home folder

Your home folder is `/home/NAME`, the **Home** icon on the Desktop. Nobody else can open it. It is made with these
folders:

| Folder | What for |
|---|---|
| Desktop, Documents, Downloads, Music, Pictures, Videos | your files; Music is where the Music application finds your songs, Pictures where Screenshot keeps its pictures, Documents where Print to PDF writes |
| Atari | your Atari C: drive, the **Atari C:** icon ([Running Atari programs](#running-atari-programs)) |
| Fonts | fonts you add: put `.ttf` or `.otf` files here and GEM programs can use them |
| Developer | for building your own programs |

Your settings are kept in hidden folders of your home: GEM's in `~/.config/gemx`, each application's data in
`~/.local/share`. Keep everything of yours in your home folder: it is the part of the computer that updates never
touch.

## File names

- **Names are long and can hold any letters**: spaces, accents, Greek or Cyrillic, up to 255 bytes.
- **Capitals do not matter, but are kept.** `Letter.txt`, `letter.TXT` and `LETTER.TXT` are the same file, and
  its name stays as you wrote it, as on Windows and the Mac. A second file whose name differs only in capitals
  cannot be made beside the first.
- **The end of the name** -- `.txt`, `.pdf`, `.prg` -- tells the Desktop which application opens it.

Disks from elsewhere keep their own rules: a USB stick formatted for Windows (FAT or exFAT) ignores capitals as
GemX does; a Linux disk from another computer keeps exact names, though GEM programs still find a file whatever
capitals they use.

## Sticks, cards and discs

Put in a USB stick, a memory card or a disc, and it appears on the Desktop as an icon named by its label, and as
a folder in `/Media`. Open it and use it like any folder.

- **To take it out**, drag its icon onto the Trash: it is ejected (a disc's tray opens), and nothing on it is
  deleted. Close any file on it first; one in use cannot be ejected, and the Desktop says so.
- **Discs are read-only.**
- **Nothing on a stick or disc runs.** GemX never starts a program from removable media, so a stick cannot run
  anything behind your back. Copy a program to your home folder first if you want to run it (an Atari program to
  Atari C:).

## Atari floppy images and drive A:

An Atari floppy image -- a file ending `.ST`, `.MSA` or `.DIM` -- double-clicked on the Desktop is put into
**drive A:** and shows as the **Atari A:** icon. Atari programs see it as their A: drive, and you can open it
like a folder. Changes are written to the image; an `.MSA` image is packed again when the disk is taken out.
Drag Atari A: onto the Trash to take the disk out. A disk image that starts a game is offered to Hatari as well:
see [Games in Hatari](#games-in-hatari).

## The system and your data

The computer's disk holds GemX in parts with different jobs:

| Part | What it holds | Changes? |
|---|---|---|
| The system slot in use (A or B) | GemX: its programs, libraries, fonts, the applications that come with it | never while GemX runs |
| The other system slot | the system before or after an update | only when an update is installed |
| Data | your home folder and everyone's, installed applications, the computer's settings | yes: everything that changes is here |
| Swap | room for memory the computer runs short of | encrypted with a new key at each start |

**The system is sealed.** It sits in a slot that is read-only, and the computer checks every piece of it as it
reads it: a changed byte -- by a fault of the disk, a program or a person -- is refused, not used. You cannot
damage GemX by deleting the wrong file, and neither can a program.

**What you change lives on Data.** Your files, the applications you install, and every setting an admin changes
are kept on the Data part, laid over the system's own: `/Applications` shows the system's applications and the
installed ones together; the computer's settings are the system's defaults with the admin's changes over them.

**Two system slots.** Slot A and slot B each hold a whole system. One runs; the other waits. An update is
written into the waiting slot, and the computer starts from it only once it has proved it works -- see
[Updates](#updates). System Info (Desk menu) and `sysinfo` in the Console say which slot the computer started
from.

## Backups

GemX keeps your data on one disk, the Data part. Back up what matters to you -- your home folder -- by copying it
to a stick or another disk now and then. Your calendar, contacts and reminders back themselves up every day
inside your home folder ([Applications](#where-they-are-kept-and-the-backups)), but that copy is on the same disk:
copy your home folder elsewhere too.
