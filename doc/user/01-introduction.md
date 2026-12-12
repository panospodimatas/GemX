# Introduction

GemX is a desktop operating system in the style of the Atari's TOS and GEM. Its screen has GEM's menu bar at the
top, windows with GEM's frames, and a Desktop with drive icons and a Trash. Underneath is the Linux kernel, so
GemX runs on today's PCs and uses all of their processors, memory, disks and networks. GemX also runs the Atari's
own programs, from the ST to the Falcon, next to its own applications.

This book is for people who **use** GemX: who install it, log in, keep files, run applications and change
settings. It does not assume you know Linux or have used an Atari. The other two GemX books are for programmers:
*The GemX Programmer's and Developer's Manual* explains how to write programs for GemX, and *The GemX Reference*
lists every call, file and setting in tables.

## What GemX gives you

- **A GEM desktop.** One menu bar that belongs to the program in front; windows you can move, size and scroll;
  a Desktop that shows your disks, folders and files as icons; a dock at the bottom of the screen for the
  applications you use most.
- **Applications for everyday work.** A text editor (Notepad), a viewer for PDF documents and pictures
  (Preview), web browsers, a calendar, an address book, a to-do list, notes, a music player and a video player,
  plus ported programs such as AbiWord (word processing), Gnumeric (spreadsheets) and Claws Mail (email).
- **Your language.** The menus and dialogs speak English and 46 other languages, and you can change the
  language at any time without logging out. GemX has 38 keyboard layouts.
- **Several people on one computer.** Each person has an account, a password and a home folder that only they
  can read.
- **A system that protects itself.** The system's files cannot be changed while GemX runs, not even by mistake.
  An update replaces the whole system at once, and if it does not start, the computer goes back to the system
  that worked.
- **Atari programs.** ST, TT and Falcon programs that keep to TOS and GEM run in windows on the GemX Desktop.
  Games and demos run in Hatari, an emulator of the whole machine.

## What you need

GemX runs on 64-bit PCs (x86-64), from early 64-bit processors to current ones, and on Intel Macs. It starts on
computers with UEFI firmware and on older PCs with a BIOS. One GemX disc image (an ISO file) does it all: it runs
GemX without installing it, and it installs GemX on the computer's disk.

- **Memory.** GemX starts and runs its own applications in 512 MB. A web browser, an office program or many
  programs at once want more: 2 GB or more is comfortable.
- **Disk.** Installing GemX erases one whole disk and needs about 8 GB on it. The installer tells you the exact
  size if a disk is too small.
- **Display, keyboard and mouse.** Any display the firmware can show; GemX uses the graphics card's own driver
  where Linux has one. USB and built-in keyboards, mice and touchpads work.

GemX is built for other processors too (64-bit and 32-bit ARM, among them the Raspberry Pis), but the
installable disc image is for x86-64 for now, and this book describes that edition.

## How this book is organised

| Chapter | What it covers |
|---|---|
| 1 *Introduction* | This chapter. |
| 2 [Installing GemX](#installing-gemx) | The disc image, the live system, the installer, the first start, logging in and out. |
| 3 [The Desktop](#the-desktop) | The menu bar, windows, the Desktop's icons and menus, folders, the Trash, the dock, Find everywhere. |
| 4 [Applications](#applications) | Every application that comes with GemX, and installing and removing others. |
| 5 [Settings](#settings) | Network, screen, sound, appearance, language and region, keyboards, printers, the Desktop, the people. |
| 6 [Files and disks](#files-and-disks) | Where your files live, names, sticks and discs, what the system keeps apart, the two system slots. |
| 7 [Running Atari programs](#running-atari-programs) | GEM and TOS programs in GEM68, the Atari C: and A: drives, games in Hatari. |
| 8 [Updates](#updates) | How GemX replaces its system, and how it falls back when an update does not start. |
| 9 [Security](#security) | Accounts and admins, the sealed system, signed applications, rights, the network. |
| 10 [The Console](#the-console) | The Console window, the shell, EmuCon, and the commands a user needs. |
| 11 [Troubleshooting](#troubleshooting) | What to do when something does not work. |

## Conventions used in this book

- **Menu choices** are written with `>` between the menu and the item: File > Open means "open the File menu and
  choose Open".
- **Keys** are written as they are labelled: Ctrl+S means hold Ctrl and press S; Shift+Ctrl+F means hold both
  Shift and Ctrl and press F. In GEM's menus Ctrl is often shown as `^` (`^W` is Ctrl+W).
- `Monospace` marks file and folder names (`~/Documents`), commands you type in the Console (`sysinfo`), and
  text you type exactly as shown.
- `~` stands for your home folder: `~/Documents` is the folder Documents in your home folder.
- **An admin** is a person allowed to change the computer itself. Where a change needs one, GemX asks for an
  admin's name and password; [Security](#security) explains it.
- **Planned** marks something GemX is designed to do but does not do yet. Nothing in this book is described as
  working unless the current GemX does it.

> GemX is under active development. Its menus and dialogs may say a little more than this book does; where the
> two disagree, the system is right.
