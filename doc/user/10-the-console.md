# The Console

The Console is GemX's command line: a window where you type commands and read what they answer. You never need
it for everyday work, but some things are quicker there, and a few -- removing an application, syncing from a
script -- are done there today.

## Opening a Console window

- Click the **Console** on the dock.
- On the Desktop, choose **File > Enter Commands** (Alt+C).
- Double-click **Console** in Applications.

The window runs `bash`, the shell, in your home folder. Type a command and press Return. The window can be moved
and resized like any other; the text fits itself to the window. Its **File** menu opens another Console window
(New Window), an EmuCon window (New EmuCon Window), or closes this one. Type `exit`, or close the window, to end
it.

The Console also opens by itself for a text program you start from the Desktop -- a `.TOS` Atari program, or a
program such as Midnight Commander -- and then waits for a key when the program ends.

## A few commands

| Command | What it does |
|---|---|
| `ls` | list the files of the folder you are in (`ls -l` with sizes and dates) |
| `cd Documents` | go into a folder; `cd ..` up, `cd` alone home |
| `pwd` | say which folder you are in |
| `cp FROM TO`, `mv FROM TO` | copy, move or rename |
| `mkdir NAME` | make a folder |
| `rm NAME` | delete a file -- for good, not into the Trash |
| `cat FILE`, `head FILE` | show a text file, or its first lines |
| `df -h` | how much room each disk has left |
| `sysinfo` | the computer's hardware and GemX's version, as System Info shows them |
| `mc` | Midnight Commander, a file manager in the window |
| `tvedit` | a text editor for the Console (Turbo Vision's) |
| `geany` | Geany, a programmer's editor, in a window of its own |
| `ssh`, `scp`, `sftp` | log in to, or copy files to and from, another computer |
| `curl URL -O` | download a file from the web |

File names follow the same rules as everywhere: capitals do not matter. Put a name with spaces in quotes:
`cd "My Letters"`.

## Commands for GemX

| Command | What it does |
|---|---|
| `appinst NAME.axf` | install an application, as dropping it on Applications does (an admin's password is asked) |
| `appinst -r NAME` | remove an installed application into your Trash; `-r -d` removes its data too |
| `pimsync` | sync Calendar, Contacts and Reminders with their accounts |
| `pimsync account KIND URL USER` | set the account of `calendar`, `contacts` or `reminders`; the password is read on the next line |
| `poweroff`, `reboot` | switch off or restart the computer (admins) |

`pimsync` is handy in a script: run it now and then and your calendar stays in step without opening Calendar.

## EmuCon, the TOS command line

**EmuCon** is the command line of the Atari's EmuTOS, with commands named as DOS and Unix name them. Open it
from the Console's File menu (New EmuCon Window) or type `EmuCon`. Its commands include `dir` (or `ls`), `cd`,
`copy`, `move`, `ren`, `del`, `md`, `rd`, `type`, `cls` and `help`; `help COMMAND` explains one.

## Logging in from another computer

When an admin has turned **Remote login (SSH)** on (Settings, Network), you can use GemX's command line from
another computer with `ssh NAME@COMPUTER`, where NAME is your name on GemX and COMPUTER its name or address.
GemX accepts only SSH keys, not passwords. To let your key in, put its public line in `~/.ssh/authorized_keys`
in your home on GemX:

```sh
mkdir -p ~/.ssh && chmod 700 ~/.ssh
cat key.pub >> ~/.ssh/authorized_keys
chmod 600 ~/.ssh/authorized_keys
```

`sftp` and `scp` copy files the same way.
