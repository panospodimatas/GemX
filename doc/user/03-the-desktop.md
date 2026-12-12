# The Desktop

The Desktop is the first thing you see after logging in, and the place you come back to between programs. It
shows your disks and folders as icons, opens them in windows, copies and moves files, starts programs, and holds
the dock. Everything on the screen -- the Desktop's windows and every application's -- is drawn by GEM, so it all
looks and works the same way.

## The screen

| Part | Where | What it is |
|---|---|---|
| The menu bar | the top line | the menus of the program in front, and the system's own corner at the right |
| The desktop | the background | the icons of your disks, the Trash, and anything you put there |
| Windows | anywhere | each program's windows, and the Desktop's own windows showing folders |
| The dock | the bottom | the Desktop, the Assistant, the Console, the applications you keep there and those running |

## The menu bar

There is one menu bar, at the top of the screen, and it belongs to the program in front. When you click
another program's window, the bar changes to that program's menus. Point at a title (or click it) to open its
menu; click an item to choose it. An item that shows a key, such as `^W`, can also be chosen with that key while
its program is in front.

The first menu is always named after the program. It holds the program's About item, then the **desk
accessories** -- small programs that are there whatever program is in front. GemX's desk accessory is the
**Calculator**: a pocket calculator with a memory, which also takes the keys of the keyboard (the digits,
`+ - * /`, Return for `=`, Esc to clear).

### The system's corner

The right end of the bar is the system's, whatever program's menus are shown. From right to left:

- **The time**, in your region's format (24 hours, or 12 with am and pm, as the Locale page of Settings chose).
- **The sound.** Its icon shows the level, or that it is muted. Click it for a slider that sets the volume, and
  Mute. Your level is kept and put back at your next login.
- **The network.** Its icon shows a wired connection, Wi-Fi, or none. Rest the mouse on it to see each
  connection's address, the gateway and the name servers.
- **The keyboard** in force, by its two letters (US, DE, GR ...). Click it for your list of keyboards and choose
  one. Ctrl+Shift switches to the next keyboard in your list from anywhere.

## Windows

Every program's windows have GEM's frame: the title bar at the top, which you drag to move the window; the
close box at its left, which closes it; the full box at its right, which makes the window fill the screen and
back; the size box at the bottom right, which you drag to resize it; and, where the contents are larger than the
window, the arrows and sliders at the right and bottom, which scroll it.

Clicking a window brings it to the front with its program's menu bar. The program in front gets what you type.

## The Desktop's icons

The desktop shows these icons at the start:

| Icon | What it opens |
|---|---|
| **GemX** | the computer's own disk: the four folders at its top, Applications, home, Media and System |
| **Home** | your home folder, `/home/NAME`, with your Documents, Pictures, Music and the rest |
| **Applications** | every application of the computer: the system's own and the ones installed |
| **Atari C:** | your Atari C: drive, the folder `~/Atari`, where Atari programs live ([Running Atari programs](#running-atari-programs)) |
| **Trash** | what you have deleted, until you empty it |

A USB stick, a memory card or a disc gets an icon of its own while it is in, named by its label;
[Files and disks](#files-and-disks) says more. An Atari floppy image that has been put in drive A: shows as
**Atari A:**.

You can arrange the icons by dragging them, and put shortcuts of your own on the desktop (below).

## Folders and files

Double-click a disk or a folder to open it in a window. Double-click a folder in a window to see its contents
there; **File > Close folder** goes back up to the folder above.

| To | Do this |
|---|---|
| select one item | click it |
| select more | Shift+click each |
| select every item of the window | File > Select all items |
| open a file, start a program | double-click it |
| see a file's details, rename it | select it, then File > Info/Rename... (Alt+I) |
| make a folder | File > New folder... in the folder's window |
| close the window in front | File > Close top window (Ctrl+W) |
| bring the next window forward | File > Cycle windows |
| show only some files | File > Set file mask... (for example `*.txt`) |

**The View menu** shows the window in front as icons (Alt+S) or as text (Alt+X), and sorts it by name (Alt+N),
type (Alt+P), size (Alt+Z) or date (Alt+T), or not at all. Size to fit makes the window just big enough for its
contents.

### Opening a document

Double-clicking a document starts the application that opens that kind of document, with the document in it: a
`.txt` file opens in Notepad, a `.pdf` in Preview, an `.mp3` in Music, a `.zip` is expanded by Archives. Each
application says which kinds it opens ([Applications](#applications) lists them). If no application takes a
document, the Desktop says so.

### Copying and moving

Drag the selected items onto a folder, a window or a disk's icon:

- **On the same disk**, they are moved.
- **To another disk** (a stick, say), they are copied.
- **With Ctrl held** as you drop them, they are always copied.
- **Dropped on Applications**, a program or application bundle is installed rather than copied: see
  [Installing applications](#installing-applications).

The Desktop asks before copying, deleting and replacing files, unless you turn that off on the Desktop page of
Settings.

**File > Compress** puts the selected items of a window into a `.zip` file in the same folder: `NAME.zip` for
one item, `Archive.zip` for several.

### Shortcuts on the desktop

Drag a file, folder or program from a window onto an empty place on the desktop, and a shortcut to it is made
there: the icon opens the item, which stays where it was. Dragging a shortcut onto the Trash, or **Options >
Remove desktop icon**, removes the shortcut, never the item.

**Options > Install icon...** gives a selected icon another picture and label, or chooses the picture used for
files whose names match a pattern.

## The Trash

**File > Delete...** (the Delete key), or dragging items onto the Trash, moves them into the Trash. Nothing is
lost yet: double-click the Trash to see what is in it, and drag an item out to keep it. The Trash is shared with
the ported programs (GTK's), which list the same items.

**File > Empty trash** deletes everything in the Trash for good, after asking.

> Dragging the icon of a stick or a disc onto the Trash ejects it: nothing on it is deleted.

## Searching

- **File > Search...** finds files by name, starting from the folder in front (or from the top of the GemX disk
  when no window is open) and looking in the folders inside it. It opens the first folder that has such a file,
  with the files that match selected. `*` and `?` stand for any characters, as in `*.pdf`.
- **File > Find everywhere...** searches your contacts, calendar events, reminders and notes at once, by the
  words in them: see [Find everywhere](#find-everywhere).

## The dock

The dock along the bottom of the screen holds, from left to right:

| Icon | What a click does |
|---|---|
| **The space bee** (the Desktop) | brings the Desktop's windows, and Settings, to the front with the Desktop's menus. Clicking the empty desktop does the same. |
| **The owl** (the Assistant) | the place of Mentor, GemX's assistant. Mentor is planned: for now the owl says it is not here yet. |
| **The Console** | opens a Console window: see [The Console](#the-console). |
| **Kept applications** | starts the application, or brings it to the front if it is running. |
| **Running applications** | the others that are running now; a click brings one to the front. |

A dot under a kept application shows that it is running. Rest the mouse on an icon to see its name.
**Right-click** a running application and choose **Keep in Dock** to keep it there; right-click a kept one and
choose **Remove from Dock** to take it off.

## The Desktop's menus

| Menu | Items |
|---|---|
| **Desk** | Desktop info... (GemX's version and the credits), System Info... (the computer's hardware), the desk accessories |
| **File** | Open, Show contents, Run in Hatari, Info/Rename..., Search..., Find everywhere..., Compress; New folder..., Close folder, Close top window, Cycle windows, Select all items, Set file mask...; Delete...; Enter Commands, Log out, Shut down; Empty trash |
| **View** | Show as icons, Show as text; Sort by name, type, size or date, No sort; Size to fit; Set background... |
| **Options** | Install icon..., Install application..., Install devices, Remove desktop icon; Set preferences..., Desktop configuration..., Change resolution...; Read .INF file..., Save desktop... |

Some of these need a word more:

- **Show contents** opens an application bundle (`NAME.axf`) as a folder instead of starting it.
- **Run in Hatari** starts the selected Atari disk image or program in Hatari ([Games in Hatari](#games-in-hatari)).
- **Enter Commands** (Alt+C) opens a Console window.
- **System Info...** names the computer and lists its firmware, processor, memory, graphics and displays, disks,
  network, sound and battery, and GemX's version and the system slot it started from. The `sysinfo` command
  prints the same in the Console.
- **Install application...** is GEM's classic dialog for a selected program: arguments, the documents it opens,
  a function key that starts it (F1 to F10, and Shift+F1 to F10), and how it is started. It does not copy
  anything into Applications.
- **Install devices** puts back the icons of the disks if you removed them, and takes away those of disks that
  are gone.
- **Set preferences...** and **Change resolution...** open Settings at its Desktop and Screen pages; **Set
  background...** opens the Appearance dialog. [Settings](#settings) covers them.
- **Save desktop...** keeps the desktop's icons and windows as they are, for your next login; **Read .INF
  file...** reads such a file back.

## Keys on the Desktop

| Key | What it does |
|---|---|
| Ctrl+W | close the window in front |
| Delete | move the selected items to the Trash |
| Alt+I | Info/Rename |
| Alt+S, Alt+X | show as icons, as text |
| Alt+N, Alt+P, Alt+Z, Alt+T | sort by name, type, size, date |
| Alt+C | open a Console window |
| F1 to F10, Shift+F1 to F10 | start the application installed with that key |
| Ctrl+Shift | the next keyboard layout (anywhere) |

## Find everywhere

Find everywhere searches what your own applications keep: the contacts of Contacts, the events of Calendar,
the reminders of Reminders and the notes of Notes, all together. Open it from the Desktop's **File > Find
everywhere...**, or from the Edit menu of any of those four applications (Shift+Ctrl+F).

- Type in the field; what matches shows as you type, the best first, each with its kind (Event, Contact,
  Reminder, Note).
- Every word you type must be found. The start of a word is enough ("chr" finds "Christmas"), and capitals and
  accents do not matter: Greek written without accents finds words written with them.
- **Open** (Return, or a double click) opens the item in its own application.
- **Close** (Esc) closes the window.

The search knows your notes' text and your contacts', events' and reminders' fields. It does not search other
files: use File > Search... for files by name.
