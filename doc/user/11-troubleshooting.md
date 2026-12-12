# Troubleshooting

This chapter goes through the problems a person is most likely to meet, and what to do about each.

## Starting the computer

**After an update the computer restarted, and GemX is the version it was before.** The new system did not come
up in time, so the computer went back to the system that worked ([Updates](#updates)). Nothing of yours was
lost. The update can be tried again later.

**The computer does not start GemX from its disk.** The firmware may be starting another disk first. Open its
boot menu as the computer starts (often F12, F11, F8 or Esc) and choose the disk with GemX; on an Intel Mac,
hold Option (Alt) and choose GemX's icon. Then put that disk first in the firmware's settings.

**The computer does not start from the GemX disc or stick.** Check that the ISO was written to the stick whole,
as an image, not copied onto it as a file. On a UEFI PC, turn Secure Boot off in the firmware's settings.

## Logging in

**I forgot my password.** Ask an admin to give you a new one (Settings, Users, Password...). GemX has no back
door: if the only admin has forgotten theirs, nobody can change the computer's settings. Make a second admin
account, or keep the admin's password somewhere safe.

**My name is not on the login form.** Only the people with accounts on this computer are listed. Ask an admin to
add you.

## Programs

**A program does not respond.** Open Activity, select the program and choose Quit; if it still does not end,
Force quit. Its windows disappear as soon as it ends. Work it had not saved is lost.

**A document opens in the wrong application, or in none.** The Desktop chooses by the end of the file's name:
check it (Info/Rename). Options > Install application... lets you tie a kind of document to a program yourself.

**Some words are in English.** They have not been translated into your language yet. GemX takes its
translations from free projects' own translators and leaves a word English rather than guess.

**A ported program (AbiWord, Gnumeric, Claws Mail) looks different from GemX's own.** These keep their own way of
working inside GEM's windows; their colours still follow the theme you chose.

## Installing applications

The Desktop says why an application was not installed:

| GemX says | What to do |
|---|---|
| it is not signed, or signed by a key this computer does not trust | install it only if you trust where it came from; then answer Install |
| it does not match its signature | it was changed after it was signed, perhaps damaged on the way: get it again from its makers |
| it needs a later GemX | it was made for a newer GemX than this one |
| it is no application | an application is a bundle `NAME.axf` holding `NAME.prg`, a folder holding it, or a program |
| it is installed already | answer Replace to install the new one over it |

## Atari programs

**"Atari programs run only from the Atari C: folder".** Copy the program, with its whole folder, into Atari C:
([Running Atari programs](#running-atari-programs)).

**An Atari program shows nothing, crashes or hangs.** It may need the Atari's hardware, which GEM68 does not
emulate. Try it in Hatari: select it and choose File > Run in Hatari.

## Disks and files

**A stick cannot be ejected.** A program still has a file on it open. Close the file, or quit the program, and
try again.

**The disk is full.** Empty the Trash (File > Empty trash): deleted files take room until then. `df -h` in the
Console shows how much room is left. The system's slots are never the problem: they do not fill up.

**A file name cannot be made.** A file with the same name in other capitals is already there: on GemX they are
one name.

## The screen, sound and network

**The screen's resolution is wrong.** Choose another on the Screen page of Settings, then log out and in again.
The list holds only the modes the display says it can show.

**There is no sound.** Look at the sound icon in the menu bar: it may be muted or turned down. If it says there
is no sound device, GemX has found none it can use; the Sound page of Settings says which device it has.

**There is no network.** Rest the mouse on the network icon in the menu bar: it shows each connection and its
address. A wired connection needs no setting. For Wi-Fi, give the network's name and password on the Network
page of Settings, then restart the computer: Wi-Fi settings are used from the next start.

## Calendar, Contacts and Reminders

**"Repaired": the file of my contacts and events was damaged.** GemX put the newest backup in its place
([Where they are kept, and the backups](#where-they-are-kept-and-the-backups)). If you sync with a server, choose
Sync now: what changed since the backup comes back.

**A sync does not go through.** The status line says why. Check the server's address, the user name and the
password in File > Account...; with iCloud, Google and similar services, use an app-specific password made on
the service's website.

**The sync says items were changed on both sides.** They were changed here and on the server since the last
sync. The server's version is the one you now see; yours is kept aside as a conflict, not shown. Make the change
again if yours was the one you wanted.

## When you need more help

- **Desk > System Info...** (or `sysinfo` in the Console) describes the computer: useful to anyone helping you.
- The system keeps logs in `/var/log`: `gem.log` for GEM, and a log for each of the system's servers. Someone who
  knows GemX can read in them what went wrong.
- If you find something that GemX does differently from this book, or a fault, report it to the GemX project,
  with what you did, what you expected and what happened.
