# Applications

Every application of the computer is in one folder, **Applications** (the Desktop's icon of that name, or
`/Applications`). Most of them come with GemX; the ones you or an admin install appear beside them. An
application is a *bundle*, a folder named `NAME.axf` that the Desktop shows as one icon: double-click it to
start the application. (File > Show contents opens the bundle as a folder, if you are curious.)

Every application of GemX's own follows your language and your theme, and changes at once when you choose
another in Settings. Each has its menus in the menu bar under its name, and Ctrl+Q quits it.

## Which application opens which document

When you double-click a document on the Desktop, the application for its kind opens it:

| Documents | Application |
|---|---|
| text and source files: `.txt`, `.md`, `.c`, `.h`, `.cpp`, `.py`, `.sh`, `.inf`, `.ini`, `.conf`, `.log`, `.json`, `.xml`, `.css`, `.js` ... | Notepad |
| PDF documents and pictures: `.pdf`, `.png`, `.jpg`, `.gif`, `.bmp`, `.ico`, `.tif`, `.svg` | Preview |
| web pages: `.html`, `.htm`, `.xhtml` | NetSurf |
| films: `.mp4`, `.mkv`, `.webm`, `.mov`, `.avi`, `.mpg`, `.ogv`, `.ts` ... | Movies |
| sound: `.mp3`, `.flac`, `.ogg`, `.opus`, `.m4a`, `.aac`, `.wav`, `.wma`, `.aiff` | Music |
| archives: `.zip`, `.tar`, `.tgz`, `.gz`, `.bz2`, `.xz`, `.7z`, `.rar`, `.iso`, `.cab`, `.lha`, `.deb` ... | Archives |
| calendars: `.ics` | Calendar (imported) |
| address cards: `.vcf`, `.vcard` | Contacts (imported) |
| word processing: `.doc`, `.docx`, `.odt`, `.rtf`, `.abw`, `.wpd` | AbiWord |
| spreadsheets: `.xls`, `.xlsx`, `.ods`, `.csv`, `.gnumeric` | Gnumeric |
| mail: `.eml` | Claws Mail |

Atari programs and Atari disk images are the Desktop's own business: see
[Running Atari programs](#running-atari-programs).

## Notepad

Notepad is the text editor. Each document has a tab; Ctrl+Tab moves to the next.

| Menu | Items |
|---|---|
| File | New (Ctrl+N), Open... (Ctrl+O), Save (Ctrl+S), Save as..., Close (Ctrl+W), Quit (Ctrl+Q) |
| Edit | Undo (Ctrl+Z), Redo (Ctrl+Y), Cut, Copy, Paste, Select all (Ctrl+X, C, V, A); Find... (Ctrl+F), Find next (F3), Replace... (Ctrl+H), Go to line... (Ctrl+G) |
| View | Line numbers, Word wrap, Next document (Ctrl+Tab) |
| Encoding | Show as, Convert to |

The status line under the text shows the line and column, the file's character set, its kind of line ends and
its language. Notepad colours source code by the file's name: C and C++, Markdown, Python, makefiles, INI
files, shell and batch scripts, patches and assembler.

**Character sets.** Notepad writes UTF-8, the text of GemX. A file that is not UTF-8 is read in an eight-bit set
and written back in the same set: in `~/Atari`, the Atari's character set of your language; elsewhere, your
language's PC code page. If a file looks wrong, **Encoding > Show as** reads it again in another set (UTF-8,
a PC code page or an Atari set). **Encoding > Convert to** keeps the text and writes it in another set from the
next save; it warns you about characters that set cannot hold. Notepad remembers the set chosen for each file.

## Preview

Preview shows PDF documents and pictures (PNG, JPEG, GIF, BMP, ICO, TIFF, SVG). A document opens fitted to the
window's width.

| Menu | Items |
|---|---|
| File | Open... (Ctrl+O), Quit |
| View | Zoom in (Ctrl++), Zoom out (Ctrl+-), Actual size (Ctrl+0), Fit (Ctrl+9) |
| Go | Next page (Page Down or Space), Previous page (Page Up), First page (Home), Last page (End) |

The arrow keys and the mouse's wheel scroll the page. A PDF locked with a password is not opened.

## The web browsers: NetSurf and NetsurfWPE

GemX has two web browsers.

- **NetSurf** is small and quick, with its own engine. It has a row of buttons (back, forward, reload, stop,
  home), the address field, the page and a status line. Its menus: Open file... (Ctrl+O), Open location
  (Ctrl+L), Quit; Back (Alt+Left), Forward (Alt+Right), Reload (Ctrl+R), Stop (Esc), Home (Alt+Home).
- **NetsurfWPE** is NetSurf's GTK front end with WebKit (WPE WebKit) as its engine, the engine of the big
  browsers: use it for sites that need modern JavaScript and layouts.

A link you open from another program -- an email, a document -- goes to the browser chosen on the Desktop page
of Settings (Web browser). With no choice, NetsurfWPE is used where it is installed.

## Calendar

Calendar shows a month as a grid of six weeks, Monday first, and beside it the events of the day you select.

- Click a day to select it; double-click it to make an event on it. The arrow keys move the selected day; Page
  Up and Page Down the month.
- **New**, **Edit** and **Delete** under the day's list work on its events.
- An event has a title, a location, a start and an end (or All-day), a repetition (never, every day, week,
  month or year) and notes. Dates are written `YYYY-MM-DD` and times `HH:MM`. An event imported with a
  repetition Calendar has no word for keeps it ("As it was").
- Deleting a repeating event deletes every time it repeats; Calendar asks first.

| Menu | Items |
|---|---|
| File | New event... (Ctrl+N), Import..., Export..., Sync now (Ctrl+R), Account..., Quit |
| Edit | Edit event... (Ctrl+E), Delete event, Find everywhere... (Shift+Ctrl+F), Links... (Ctrl+L) |
| View | Today (Ctrl+T), Previous month, Next month |

**Import...** (or double-clicking an `.ics` file) adds a calendar file's events; **Export...** writes your whole
calendar as one `.ics` file. Times are shown in the computer's time zone (Settings, Locale).

## Contacts

Contacts is the address book. On the left, a search field and the people, by last name; typing a name, company
or address in the field narrows the list. On the right, the one selected: first and last name, company, job
title, two email addresses, two phone numbers, an address (street, city, region, postal code and country, a line
each), a birthday (`YYYY-MM-DD`, or `--MM-DD` without the year) and notes. **Save** keeps your changes,
**Revert** puts them back. What a card holds beyond these fields is kept as it is.

| Menu | Items |
|---|---|
| File | New contact (Ctrl+N), Import..., Export..., Sync now (Ctrl+R), Account..., Quit |
| Edit | Save (Ctrl+S), Delete contact (Ctrl+D), Find (Ctrl+F), Find everywhere... (Shift+Ctrl+F), Links... (Ctrl+L) |

**Import...** (or double-clicking a `.vcf` file) reads vCards of every common version; **Export...** writes
everyone into one `.vcf` file.

## Reminders

Reminders is the to-do list. Each reminder has a box: ticked, it is done. The ones to do come first, by when they
are due; late ones are red. The ones done are grey, and shown only when the box **Show the ones done** is ticked.

A reminder has a title, a day and time when it is due ("On a day"; `YYYY-MM-DD` and `HH:MM`, or no time for the
whole day), a priority (none, high, medium, low) and notes.

| Menu | Items |
|---|---|
| File | New reminder (Ctrl+N), Sync now (Ctrl+R), Account..., Quit |
| Edit | Save (Ctrl+S), Done / not done (Ctrl+K), Delete reminder (Ctrl+D), Find everywhere... (Shift+Ctrl+F), Links... (Ctrl+L) |

## Notes

Notes keeps short texts, written in Markdown. On the left, a search field and the notes, the latest changed
first, each by its first line; on the right, the note selected, to write in. What you write is saved by itself a
moment after you stop typing, and when you choose another note or quit.

Each note is a file, `NAME.md`, in `~/Documents/Notes`: your own files, which the Desktop shows like any others.
A new note is named after its first line. A `.md` or `.txt` file you open with Notes is copied into that folder.

| Menu | Items |
|---|---|
| File | New note (Ctrl+N), Quit |
| Edit | Save (Ctrl+S), Find (Ctrl+F), Find everywhere... (Shift+Ctrl+F), Links... (Ctrl+L), Delete note (Ctrl+D) |

## Your calendar, contacts, reminders and notes together

Calendar, Contacts, Reminders and Notes work as one. Each sees at once what another changed.

### Find everywhere and links

**Edit > Find everywhere...** in any of the four (and File > Find everywhere... on the Desktop) searches all of
them together; [Find everywhere](#find-everywhere) describes the window. An item you open from it is shown in its
own application.

**Edit > Links...** (Ctrl+L) links the item in front with others: a contact with the events you meet them at,
the reminders about them and your notes on them, say.

- The Links window lists what the item is linked with.
- **Link...** (Insert) opens the search: find the other item and choose Link.
- **Unlink** (Delete) removes the link selected; **Open** (Return, a double click) shows the linked item in its
  application.

A link works both ways: the other item shows it too. Deleting an item deletes its links.

### Syncing with a server

Calendar, Contacts and Reminders can keep your items in step with a server that speaks CalDAV (calendars and
reminders) or CardDAV (contacts) -- your own server, or a service such as iCloud or Google.

1. Choose **File > Account...** and give the server's address (`https://...`), your user name and the password.
   With iCloud, Google and the like, make an *app-specific password* on the service's website and use that, not
   your account's password.
1. Choose **File > Sync now** (Ctrl+R). The status line says how many items came and went.

Each of the three has its account; Reminders uses Calendar's when it has none of its own. A sync goes both ways.
When the same item was changed on both sides, the server's version wins and yours is kept beside it as a
conflict, which the status line counts. **Remove** in the Account dialog forgets the account. The `pimsync`
command does the same from the Console ([The Console](#the-console)).

### Where they are kept, and the backups

Contacts, events, reminders and links are kept together in one file of yours, `~/.local/share/gemx/pim/pim.db`.
(Notes stay as `.md` files in `~/Documents/Notes`.) Every day, the first of these applications you open makes a
backup of the file in `~/.local/share/gemx/pim/backup`, keeping the latest seven.

If `pim.db` is ever found damaged, it is set aside, the newest backup is put in its place, and the application
tells you so once ("Repaired"). What changed after that backup comes back at the next sync, if you sync.

## Music

Music plays your songs: those in `~/Music` and the folders in it. They are listed with their title, artist,
album and length, read from the files; click a column's header to sort by it. Double-click a song (or press
Return) to play it; the next one follows. Under the list are the song playing, Previous, Play/Pause, Next, a bar
to move through the song, and the volume.

| Menu | Items |
|---|---|
| File | Open... (Ctrl+O), Reload the songs (Ctrl+R), Quit |
| Playback | Play / Pause (Space), Next song (Ctrl+Right), Previous song (Ctrl+Left), Forward 10 seconds (Right), Back 10 seconds (Left), Louder, Softer |

## Movies

Movies plays films, and sound files too. Under the picture are Play/Pause, a bar to move through the film, its
time and length, and the volume. Subtitles in the file are shown. The graphics card decodes the film where it
can.

| Menu | Items |
|---|---|
| File | Open... (Ctrl+O), Quit |
| Playback | Play / Pause (Space), Forward 10 seconds (Right), Back 10 seconds (Left), Louder (Up), Softer (Down) |

## Screenshot

Screenshot takes a picture of the whole screen or of the front window, at once or after five seconds, and keeps
it as a PNG file in `~/Pictures`, named `Screenshot DATE at TIME.png`. **Open in Preview** shows the last one.
File > Take screenshot is Ctrl+T.

## Archives

Archives expands archives and makes zip files. You rarely start it yourself: double-click an archive on the
Desktop and it is expanded into a folder beside it, named after it; the Desktop's File > Compress uses it to make
a `.zip`. It reads zip, tar and its compressed kinds, 7-Zip, RAR, cpio, ISO images, cab, LHA and ar. For your
safety, it never writes outside the folder it expands into, and says so if an archive tried to.

## Activity

Activity lists your programs as they run -- their processes -- with the share of the processor each takes, its
memory and its threads; click a column's header to sort by it. Under the list are the processor's use, the
memory used and how long the computer has been up. It looks again every two seconds.

- **Quit** asks the process selected to end; it may save its work first.
- **Force quit** ends it at once; what it had not saved is lost.

Both ask first. Process > Find (Ctrl+F) narrows the list by name. Activity shows only your own processes.

## The Console window

The Console is a window with a command line. It has a chapter of its own: [The Console](#the-console).

## The Calculator

The Calculator is a desk accessory: it is in the first menu of every program's menu bar. See
[The menu bar](#the-menu-bar).

## Ported applications

These well-known programs are part of GemX. They keep their own names and their own way of working; they run in
GEM windows with GEM's menu bar and theme.

| Application | What it is |
|---|---|
| AbiWord | a word processor: `.docx`, `.odt`, `.rtf`, `.doc` |
| Gnumeric | a spreadsheet: `.xlsx`, `.ods`, `.csv` |
| Claws Mail | email: IMAP, POP3 and SMTP |
| Midnight Commander | a two-pane file manager, in a Console window |
| NetsurfWPE | the web browser with WebKit (above) |

Geany, a programmer's editor, is installed too, without an icon: type `geany` in the Console to start it.

## Applications for developers

A GemX set up for development has, besides the Developer component's compilers, **AESBuilder**, a visual
builder of applications for GemX and other systems, in Applications. Developing for GemX is the subject of *The
GemX Programmer's and Developer's Manual*.

## The Assistant

The owl on the dock is the place of the **Assistant**, whose voice and name is **Mentor**. Mentor is planned: a
helper that you can ask, in words, to do things on GemX, always asking you before anything that cannot be
undone. For now the owl says that Mentor is not here yet.

## Installing applications

Applications are installed into `/Applications`, which belongs to the computer: installing one needs an admin's
password.

1. Open the Applications window (its icon on the desktop).
1. Drag the application onto it: a bundle `NAME.axf`, a folder that holds `NAME.prg`, or a program on its own
   (which becomes a bundle of its own; the Desktop asks first).
1. Give an admin's name and password when asked.

Before installing, GemX checks the application's signature:

- **Signed by a key this computer trusts:** it is installed.
- **Not signed, or signed by a key the computer does not trust:** GemX says so and asks whether to install it
  anyway. Answer Install only if you trust where it came from.
- **Changed after it was signed:** it is refused, always.

If the application is installed already, GemX asks whether to replace it. An application that needs a later
GemX says so and is not installed. Once installed, its documents open with it from the Desktop.

### Removing an application

The applications that come with GemX cannot be removed. One that was installed is removed from the Console with
`appinst`, which asks for an admin's password:

```sh
appinst -r NAME
```

Its bundle goes into your Trash, so you can still change your mind; its own data, in `~/.local/share/NAME`, stays.
`appinst -r -d NAME` removes that data too.
