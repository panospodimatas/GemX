# Updates

GemX is updated whole: an update brings a complete new system and puts it in place of the old one. Nothing is
patched file by file, so a system cannot end up half updated. Your files, the applications you installed and
the settings you made are not part of the system, and an update never touches them.

## What an update is

An update is one file, signed by the people who made it. Before anything is written, the computer checks that:

- the file is signed by a key the computer trusts;
- the system inside it is exactly the one that was signed, byte for byte;
- the system is newer than the one running. GemX never goes back to an older system through an update.

A file that fails any of these checks is refused, and nothing on the disk changes.

## How an update is installed

GemX has two system slots, A and B ([Files and disks](#the-system-and-your-data)). When the computer runs from A:

1. The update is written into **B**, the slot that is not in use, and read back to check it. The running system
   in A is not touched; you can go on working.
1. At the **next start**, the computer starts from B, once, as a trial.
1. If GEM comes up on B within two minutes, B is **confirmed**: from now on the computer starts from B, and A
   keeps the previous system.
1. If B does not come up -- it cannot start, or GEM does not appear in time -- the computer restarts on **A**,
   the system that worked, and B is marked as failed until another update is written into it.

You see only the restart. If an update failed and the computer went back, it starts as it was before, and your
data is as it was.

The next update goes into A, and so on: the two slots take turns, and one of them always holds a system that has
started on this computer.

## Going back

An admin can put the previous system first again (a *rollback*): the computer then starts from the other slot. A
slot whose trial failed is never chosen this way.

## Which system is running

- **Desk > Desktop info...** shows GemX's version.
- **Desk > System Info...**, or `sysinfo` in the Console, shows the version and the slot the computer started
  from.

## Installing an update today

The updater, its checks and the trial start are part of every GemX, and an admin's request to install an update
file is what the system's admin helper takes. What GemX does not have yet is a page in Settings or a command of
its own that lets you pick an update file and install it; until it has, updates are for those who build and test
GemX. This chapter will describe that page when it comes.
