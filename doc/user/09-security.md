# Security

GemX is built to keep you safe without asking much of you. This chapter explains what protects you, what you are
asked and why, and which protections are still to come.

## People and passwords

Every person who uses the computer has their own account: a name, a password and a home folder.

- **Your home folder is yours.** Nobody else can open it -- not other people, and not their programs.
- **Your session is yours.** When you log out, every program you started is ended. The next person logs in to a
  clean session.
- **There is no "root" login and no master password.** Nobody can log in as the system.

Choose a password you do not use anywhere else. Passwords are shown as stars as you type them, and GemX keeps
only a scrambled form of them, which nobody can read back.

## Admins

An admin is a person allowed to change the computer itself. The first person, made when GemX was installed, is
an admin; an admin can make others admins on the Users page of Settings.

These need an admin's name and password, typed at the moment:

- installing applications into Applications;
- the computer's settings: its name, Wi-Fi, remote login, the time zone, the printers;
- adding and removing people, setting their passwords, making them admins.

Being an admin does not make your programs more powerful. Your programs run with your own rights, admin or not;
the password is asked only for the change at hand. Settings remembers it while its window is open, so that
several changes ask once, and forgets it when the window closes. A
program cannot change the computer without that password, and a wrong password is answered only after a pause,
so guessing is slow.

## The sealed system

The system itself cannot be changed while GemX runs ([Files and disks](#the-system-and-your-data)): not by you,
not by an admin, not by a program. The computer checks every part of the system as it reads it, and refuses what
does not match. Only a signed update can replace it ([Updates](#updates)). Drivers, too, are taken only from the
sealed system.

This means a harmful program cannot hide in the system or change it to start with the computer. What it could
reach is what you can reach: your home folder. Keep backups of it.

## Applications and their signatures

An application can be **signed**: its makers put a signature on it that says who made it and that it is exactly
as they made it. When you install one ([Installing applications](#installing-applications)):

| The application is | GemX |
|---|---|
| signed by a key this computer trusts | installs it |
| not signed | says so and asks: nothing says who made it, or that it is as they made it |
| signed by a key this computer does not trust | says so and asks |
| changed after it was signed | refuses it |

Install an unsigned or untrusted application only when you trust where it came from.

## Rights: applications in a sandbox

An application can declare that it runs in a **sandbox**, with only the rights it names. A sandboxed application
can always use its own data folder, the clipboard and the screen, but nothing else unless it has the right:

| Right | What it allows |
|---|---|
| `files.user` | your home folder |
| `files.media` | sticks, cards and discs |
| `net.client` | connecting to the network |
| `net.server` | being connected to from the network |
| `gpu` | the graphics card and the AI accelerator (NPU) for fast 3D, video and AI; without it, the application still draws, more slowly |

A sandboxed application cannot change anything it could then run, cannot reach other programs, and cannot use
the system's dangerous calls. The rights are in the application's own description (`NAME.inf` in its bundle),
which you can read with File > Show contents on the Desktop.

## Programs from sticks and discs

Nothing on a stick, a card or a disc runs. A program must be copied into your home folder (an Atari program into
Atari C:) before it can be started, so plugging in a stick can never start anything by itself.

## Atari programs

Atari programs run closed in: GEM68 and Hatari let them reach only Atari C: and drive A:, and let them write new
files in Documents (to print to PDF). An old program with a fault, or a harmful one, cannot read your other files.

## The network

- **The firewall** lets nothing in from the network except answers to connections your computer made itself (and
  the messages a network needs to work). Every program can reach the internet; nobody can reach the computer.
- **Remote login (SSH)** is off. An admin can turn it on in Settings, Network; then people can log in only with
  SSH keys, never with a password, and never as root.

## Updates

Updates are signed, checked before they are written, tried once before they are kept, and never take the
computer back to an older system ([Updates](#updates)).

## Protections still to come

These are designed and planned, not yet in GemX:

- **Trusted dialogs.** The login form and the dialogs that ask for passwords and rights will carry a mark that no
  program can copy, and a key combination that only the system sees, so you can tell the system's own questions
  from a program pretending.
- **Files you choose.** A sandboxed application without the right to your home folder will be able to open and
  save just the files you pick in the file selector, and nothing else.
- **Restarts that keep your session.** If GEM's server or the Desktop stops, they will be started again with your
  programs and windows kept.
- **The graphics card through GEM alone**, so that only GEM's server and programs with the right can use it.

The plan, `doc/plan.html`, describes them (step X20).
