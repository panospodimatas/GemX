# GEMDOS and MiNT

GEMDOS is TOS's operating system proper: the console, files, folders, memory and processes. MiNT added
processes, signals, pipes, sockets, users and much more under the same trap. On GemX both are one interface:
`gemdos()` in libtos, called through the macros of `<osbind.h>` (TOS's calls) and `<mintbind.h>` (MiNT's), and
GEM68's `TRAP #1` for Atari programs. libtos answers each call inside the program itself, with Linux's own
system calls (`lib/tos/tos.h`): `Fopen` opens a Linux file descriptor, a drive letter stands for a folder,
`Pexec` is `posix_spawn` (mode 200, FreeMiNT's "replace the program", is `execve`). Linux decides every
permission. A call's answer is a long: a negative number is an error, TOS's code where TOS has one and
FreeMiNT's for the rest (see *Errors, messages and cookies*).

## TOS's calls

<!-- mkref: calls GEMDOS tos -->

## MiNT's calls

MiNT's calls as FreeMiNT, MiNTNet and MagiC have them: processes and signals, pipes and sockets, users and
groups, semaphores and shared memory, all on their Linux counterparts.

<!-- mkref: calls GEMDOS mint -->

## Left out

Calls of third-party GEMDOS extensions no Atari had:

<!-- mkref: dropped GEMDOS -->
