# Settings

Settings is the Desktop's window for the computer's and your own preferences. Open it with **Options > Set
preferences...** on the Desktop (it opens at the Desktop page), or **Options > Change resolution...** (the Screen
page); **View > Set background...** opens the Appearance dialog directly. The dock's space bee brings Settings to
the front when it is open behind other windows.

The window lists its pages on the left; click one to show it. **Close** closes the window.

| Page | What it sets | Whose |
|---|---|---|
| Network | the connections, the computer's name, Wi-Fi, remote login | the computer's |
| Screen | the display's resolution | yours |
| Sound | (what the sound device is) | -- |
| Appearance | the theme, light or dark, the accent colour, the desktop's colour | yours |
| Locale | the language and region, the formats; the time zone | yours; the time zone the computer's |
| Keyboard | your keyboard layouts | yours |
| Printers | the printers and the print queue | the computer's |
| Desktop | the Desktop's questions, the double-click, the cursor, the web browser | yours |
| Users | the people of the computer | the computer's |

**Your** settings are kept in your home folder and change nothing for anyone else. **The computer's** settings
need an admin: GemX asks for an admin's name (yours is filled in) and password, once while the Settings window
stays open. If you are not an admin, ask one to type theirs.

## Network

The top of the page shows each connection now: wired or Wi-Fi, connected or not, its address and how it got it.

- **The machine's name**: type it and click Set. It is the name the computer has on the network.
- **Wi-Fi**: the network's name and its password, then Set. They are used from the computer's next start.
- **Remote login (SSH)**: On lets people log in to this computer over the network with the `ssh` program, using
  SSH keys (never passwords). It is Off unless an admin turns it on, and the change takes effect at the next
  start.

A wired connection is set up by itself (DHCP). GemX's firewall lets nothing from outside connect to the
computer, but SSH when it is on; [Security](#security) says more.

The network icon in the menu bar shows the connection at a glance; rest the mouse on it for the details.

## Screen

**Now** shows the display's resolution in use. **At GEM's next start** chooses another from the modes the display
says it can show. GEM changes to it the next time it starts: log out and in again.

## Sound

The Sound page says which sound device GemX plays through. Every program's sound is mixed and played together;
there is nothing to set up. The volume and Mute are in the menu bar's sound icon ([The menu bar](#the-menu-bar)).

## Appearance

The **Appearance...** button (or View > Set background... on the Desktop) opens the Appearance dialog:

- **Theme**: TOS4, the look of the Atari's TOS 4 (the default), or Platinum, a classic Macintosh look.
- **Light or dark**.
- **The accent**: the theme's own, or blue, teal, green, yellow, orange, red, pink, purple or slate.
- **The desktop's colour**: the theme's own, or one of muted ST green, teal, slate blue, steel grey, midnight
  navy and classic ST green.

**OK** changes the whole screen at once: the menu bar, every window, every program's dialogs, and the ported
programs too.

## Locale: language, region and time zone

**Language and region** opens a list of the languages, each in its own words, then the countries where a
language has more than one. GemX speaks English and 46 other languages; where a word of GemX has not been
translated into yours, it stays English. The choice sets:

- the language of the menus and dialogs, which every running program switches to at once;
- the region's **formats** for dates, times and numbers, shown as samples under the choice;
- the **code pages**: the eight-bit character sets used for old files and for Atari programs in your
  language (Notepad uses them, and [Running Atari programs](#running-atari-programs) explains why).

**Time zone** chooses the computer's zone, by region and then city. It is the computer's, for everyone, and needs
an admin. With none chosen, the time is UTC.

## Keyboard

The page lists **your keyboards**; the one selected is in force for every program.

- **Add...** offers the layouts GemX has (38 of them: US and 37 others, from Albanian to Ukrainian), each by
  its own name.
- **Remove** takes the selected one off your list.
- **The arrows** move the selected one up or down your list.
- **Try it** is a field to type in with the layout in force.

**Ctrl+Shift**, anywhere, switches to the next layout in your list; with a single layout of a language with its
own alphabet (Greek, Russian, Ukrainian, Belarusian, Bulgarian), it switches between that alphabet and Latin
letters. The keyboard's two letters in the menu bar show the one in force, and clicking them chooses another.

## Printers

The list starts with **Print to PDF**, GemX's own printer, which is always there; then the computer's printers.
The default printer is marked.

- **Find...** looks for printers on the network, and adds the one you choose.
- **Add** adds a printer by its address, typed in the field: `ipp://host/ipp/print` (a network printer that
  speaks IPP, as most do), `ipps://...`, or `socket://host` (a printer that takes raw jobs on port 9100), or `usb://lp0` (a printer on a USB port).
- **Make default**, **Remove** and **Test page** work on the printer selected. Print to PDF cannot be removed;
  its test page is a PDF file in Documents.
- Under the list is the **queue**: the jobs waiting, printing or failed. **Print queue...** opens it in a window,
  where you can cancel or retry a job.

Adding, removing or choosing the default printer is the computer's business, and needs an admin. GemX holds up
to nine printers besides Print to PDF.

### Printing

An application prints through its print dialog, where you choose the printer and the paper.

- **Print to PDF** writes a PDF file, named after the document, in `~/Documents`. A program that prints without
  a dialog -- an Atari program, say -- gets a save dialog at its first page, with a name made of the program's
  name, the date and the time. Cancel prints nothing.
- **A real printer** gets the job through the queue. If the printer is off or out of reach, the job waits and is
  tried again, more and more slowly; after many tries it is marked failed. Retry in the queue tries again.

## Desktop

- **Confirm copies, Confirm deletes, Confirm overwrites**: whether the Desktop asks before copying, before moving
  to the Trash, and before replacing a file. Yes is safer.
- **Double-click speed**, 1 (slow) to 5 (fast), for every program.
- **Cursor blinks**: whether the text cursor blinks.
- **Web browser**: NetsurfWPE or NetSurf, for links opened from other programs.

## Users

The page lists **the people of this machine**, the admins marked. An admin can:

- **Add...** a person: their name (what they type at the login form), their password, and whether they are an
  admin. Their home folder is made with its folders.
- **Remove** a person. Their home folder and everything in it are deleted; GemX asks first.
- **Password...**: give the person selected a new password.
- **Make admin**, **Not admin**: make the person selected an admin or not.

Each needs an admin's password. To change your own password, an admin does it here for you (you can be that
admin). [Security](#security) explains admins.
