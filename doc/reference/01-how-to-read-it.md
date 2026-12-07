# How to read it

This book lists what GemX has, in tables: its calls, libraries, files, settings, programs, build tools and
gates. The Programmer's and Developer's Manual explains how to use them; this book is where you look them up.

Most of the tables are made from the sources by `tools/mkref.py` when the book is built
(`py -I tools\mkmanual.py reference`), so they are as current as the commit named at the top of the page. The
generated chapters are the calls (chapters 2 to 6), the build tools and the gates. The other chapters are
written by hand and kept in step with the code.

## The calls

GemX has the Atari's programming interfaces twice over:

- **Natively.** A program recompiled for GemX calls GEMDOS, BIOS, XBIOS, MiNT, Line-A, the AES and the VDI by
  their Atari names, as C functions or macros from GemX's headers (`<osbind.h>`, `<mintbind.h>`, `<linea.h>`,
  `<aes.h>`, `<vdi.h>`, `<gem.h>`). They are answered by libtos, libaes, libvdi and libgem, on Linux.
- **For Atari programs.** A 68000 program from an ST, STE, TT or Falcon runs in GEM68. Its `TRAP #1`, `#2`,
  `#13`, `#14` and Line-A opcodes reach the same code.

The list of calls is the one in *The documentation for TOS* (tos.hyp, `https://freemint.github.io/tos.hyp/en/`),
kept in the tree as `tools/toshyp.csv`. GemX's rule is: every call of those lists, both ways, except the calls of
hardware and third-party extensions that no Atari ST, STE, TT or Falcon had. Those are left out and listed at the
end of each chapter. `tools/hypcover.py` checks the rule; `doc/tos-hyp-coverage.html` is its report.

Today's totals:

<!-- mkref: summary -->

## The columns of a call table

| Column | What it says |
|---|---|
| No. | The call's number: GEMDOS's and Line-A's in hex, the others as tos.hyp gives them (the AES's and VDI's opcode, with its sub-opcode after a comma) |
| Call | The call's name, as tos.hyp spells it |
| C binding | Its declaration in GemX's header: a macro's parameters, or a function's prototype |
| Header | The header that declares it |
| From | Where tos.hyp says the call comes from: TOS, MiNT, MagiC, NVDI, WDialog, a TOS version ... |
| GemX | `yes`: native and for Atari programs. Otherwise `native only`, `GEM68 only` or `no` |

The meaning of each call, its parameters and its results are tos.hyp's to describe: follow the link at the head of
each table. Where GemX differs from an Atari (a 64-bit pointer, a Linux path behind a drive letter), the header
says so beside the declaration, and the chapter on GemX's own calls lists what GemX adds.

## Conventions

- Paths are GemX's (`/System/GEM/lib`); paths in the source tree are relative to the repository's root
  (`gem/lib/aes/aes.c`).
- Build commands are run on the Windows build host from the repository's root: `py -I tools\NAME.py ...`.
- Decision numbers (D26) and step numbers (X22) refer to the plan, `doc/plan.html`, where the reasoning is.
