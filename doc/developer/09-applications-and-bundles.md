# Applications and bundles

On GemX an application is a folder, a **bundle**, that holds the program and everything it needs: its description,
its icon, its words, its forms, and its signature. The Desktop shows a bundle as one icon and starts the program
inside when it is opened. This chapter describes the bundle, where bundles live, how the Desktop finds the
documents an application opens, how a bundle is signed and installed, and the sandbox a bundle can ask for. It ends
with a checklist for shipping an application.

There is no package format. A bundle travels as a folder, or inside an ordinary archive (`.zip`, `.tar.*`) that is
unpacked before it is installed.

## The bundle

A bundle is a folder named `NAME.axf` (the type in any case: `NAME.AXF` too) that holds `NAME.prg`. `NAME` may be
long, in mixed case and with spaces: `My big application.axf/My big application.prg`. It may not contain
`\ / : * ? " < > |`, and it must leave room in a file name for `.NEW.axf`, which the installer uses while it works.

| In the bundle | What it is | Who reads it |
|---|---|---|
| `NAME.prg` | the program: a GemX (Linux) program, or a `.PRG`, `.TOS`, `.TTP`, `.APP`, `.GTP` (any case) | the Desktop, `Pexec` |
| `NAME.inf` | what the application is: its id, names, icon, document types, kind, rights | the Desktop, `appinst`, the sandbox |
| `RESOURCE/` | its own files; the icon named in `NAME.inf` (`RESOURCE/NAME.ico`) | the Desktop, the program |
| `lang/` | an AESXCL program's words: `strings.msg` and `po/LL.po` | the program (`ax_lang_load`) |
| `LOCALE/` | a gettext program's catalogues, `LOCALE/LL/LC_MESSAGES/DOMAIN.mo` | the program (`bindtextdomain`) |
| `*.xfm` | an AESXCL program's form files | the program |
| `LIBS/` | its own libraries | the program |
| `SIGN/` | its signature: `MANIFEST`, `MANIFEST.SIG`, `SIGNER.PEM` | `appinst`, the Desktop |

Only `NAME.prg` is required. The volumes fold case, so `NAME.inf` and `NAME.INF` are the same file. GemX does not add
`LIBS/` to the library path; a program that keeps libraries there must find them itself.

The system's own applications are bundles of this shape, built by `tools/axapps.py` (`apps/NAME` becomes
`Name.axf`) and `tools/gemx.py` (`Console.axf`). The Desktop itself is a bundle in `/System/GEM/libexec`
(`Desktop.axf`), whose words are in its `LOCALE` folder as gettext catalogues.

A program finds its own bundle through `/proc/self/exe`: the folder that holds the program is the bundle. Its
writable data belongs in `~/.local/share/NAME`, its cache in `~/.cache/NAME`; the bundle itself is read-only once
installed.

```c example c09_bundle
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void)
{
    char bundle[PATH_MAX], data[PATH_MAX + 64];
    ssize_t n = readlink("/proc/self/exe", bundle, sizeof(bundle) - 1);
    if (n <= 0)
        return 1;
    bundle[n] = 0;
    char *slash = strrchr(bundle, '/');
    if (!slash)
        return 1;
    *slash = 0;                                 /* the bundle: /Applications/Hello.axf */
    const char *name = strrchr(bundle, '/') ? strrchr(bundle, '/') + 1 : bundle;
    size_t len = strlen(name);
    const char *home = getenv("HOME");
    snprintf(data, sizeof(data), "%s/.local/share/%.*s", home ? home : "/tmp",
             (int)(len > 4 ? len - 4 : len), name);    /* the name without .axf */
    mkdir(data, 0700);
    printf("bundle %s\ndata   %s\n", bundle, data);
    return 0;
}
```

## Where applications live

Every application is in `/Applications`. That folder is an overlay of two others (D26), mounted by INIT at boot
(`init/init.c`):

| Folder | What it holds | Written by |
|---|---|---|
| `/System/GEM/Applications` | the applications that come with the system: the lower half | nobody: it is on the sealed, read-only system slot |
| `/var/Applications` | the applications installed later: the upper half, on the Data volume | `admind`, the admin helper, for `appinst` |
| `/Applications` | both, seen as one folder | only through `appinst` |

`/Applications` is mounted `nosuid` and `nodev`. An installed application with the same name as a system one hides
it. Programs name each other by their path in `/Applications`; Screenshot starts Preview as
`/Applications/Preview.axf/Preview.prg`.

## NAME.inf

`NAME.inf` is a UTF-8 text file of `key = value` lines; `#` or `;` starts a comment. It is read by the system's one
`.INF` reader (`ot_inf_parse`, `<gemxsys.h>`) through `gem/desktop/appinst/appinf.c`. Case does not matter in keys.

| Key | Value | Used for |
|---|---|---|
| `id` | a reverse domain name: `org.gemx.notepad` | naming the application |
| `name` | its name in English | the Desktop's label (else the bundle's `NAME`) |
| `name.LL` | its name in language `LL`: `name.el`, `name.de` | the Desktop's label in that language |
| `version` | its version, numbers and dots: `1.2.10` | |
| `icon` | a file in `RESOURCE/`, a Windows `.ICO` | the Desktop's icon for the bundle |
| `types` | the documents it opens: `*.txt,*.md` | the Desktop's double-click on a document |
| `kind` | `gem`, `console` or `accessory` (a desk accessory) | how it is started |
| `min_os` | the oldest GemX it runs on: `0.11` | `appinst` refuses it on an older system |
| `rights` | what it may do in the sandbox: a comma list, or `none` | the sandbox (below) |

Any other key is skipped, for later versions. A line that is not `key = value`, or a `kind` that is none of the
three, makes `appinst` refuse the bundle (`AI_E_INF`, with the line's number). `min_os` and the system's version are
compared a number at a time, so `0.9` is older than `0.11`.

A complete `NAME.inf` for an application that edits text files and fetches from the network:

```ini
# Hello, a GemX application bundle
id = org.example.hello
name = Hello
name.de = Hallo
name.el = Γεια
version = 1.0
icon = HELLO.ICO
types = *.txt,*.md
kind = gem
min_os = 0.11
rights = net.client, files.user
```

`tools/mkaxf.py` has a function `inf()` that writes this text (with CR LF line ends). The system's bundles get
theirs from `tools/gemx.py`'s `system_bundle`, which writes `id`, `name`, a `name.LL` for every language whose
`gem/lang/LL/desktop.po` translates the name, `icon`, `kind = gem` and `types`.

## The icon

The Desktop shows a bundle with the icon `NAME.inf` names: a Windows `.ICO` file in `RESOURCE/` with a 32 by 32
image, 4 bits a pixel, the VDI's sixteen pens as its palette, and a mask for the see-through pixels
(`gem/desktop/icofile.h`). Without one, the Desktop shows a program's icon.

Draw it as a text map and let `tools/mkicons.py` make the `.ICO`: 32 rows of 32 letters, one letter a pixel,
each a pen or `.` for see-through. The map is text, so a change to a picture shows in a diff.

| Letter | Pen | Letter | Pen |
|---|---|---|---|
| `W` | white | `l` | light grey |
| `K` | black | `d` | dark grey |
| `R` | red | `r` | light red |
| `G` | green | `g` | light green |
| `B` | blue | `b` | light blue |
| `C` | cyan | `c` | light cyan |
| `Y` | yellow | `y` | light yellow |
| `M` | magenta | `m` | light magenta |

`tools/mkicons.py SRC OUT [NAME ...]` makes `OUT/NAME.ICO` (the name in capitals) from each map `SRC/NAME.txt`
named, or from every map in `SRC`. A map `NAME16.txt` beside `NAME.txt` adds a 16 by 16 image to the same file.

```sh
py -I tools\mkicons.py icons Hello.axf\RESOURCE hello
```

makes `Hello.axf\RESOURCE\HELLO.ICO` from `icons\hello.txt`; `NAME.inf` then says `icon = HELLO.ICO`. Each of the
system's applications keeps its map as `apps/NAME/icon.txt`, made into `RESOURCE/Name.ico` by `system_bundle`.

## Words and languages

The name the Desktop shows comes from `NAME.inf` (`name.LL` for the language in force, by the first two letters of
`LANG`). The program's own words are its business, and there are two ways:

- **AESXCL programs** keep their words in the bundle's `lang/` folder: `lang/strings.msg` (English) and
  `lang/po/LL.po`, read by `ax_lang_load`, translated again when the person changes language. This is the way for
  a new application; [Applications with AESXCL](#applications-with-aesxcl) shows it.
- **gettext programs** (GTK programs, the Desktop) keep compiled catalogues in `LOCALE/LL/LC_MESSAGES/DOMAIN.mo`
  and bind the domain to the bundle's `LOCALE` folder.

[Languages and keyboards](#languages-and-keyboards) says how translations are made and which sources GemX takes
them from.

## Document types and the double-click

When the Desktop starts, and again after each install, it reads the `types` of every bundle in `/Applications`
(`bundle_types` in `gem/desktop/deskinf.c`) and remembers, for each, which program opens those documents (a `#G`
line, as the Desktop's Install application dialog writes; `#F` for a `console` kind). An application the person has
set up in Install application keeps the person's settings.

When a document is double-clicked, the Desktop takes its extension and looks for an application whose patterns
match it, first among the applications with types, then the default viewer (`app_for` in `gem/desktop/deskwin.c`).

- Patterns are separated by commas, semicolons or spaces: `*.txt,*.md`. `*` matches any run of characters, `?`
  one; case does not matter. Only the extension is compared, so write patterns as `*.EXT`.
- The program is started with the document's full path as its first argument. Read `argv[1]` and open it.
- If nothing matches, the Desktop says that no application opens the document.

The system's applications show the range: Notepad takes text and source files (`*.txt,*.md,*.c,*.h,...`),
Preview PDFs and pictures, Movies films, Music sound files, Archives archives, Calendar `*.ics`, Contacts
`*.vcf,*.vcard`, NetSurf `*.html,*.htm,*.xhtml` (the `TYPES` table in `tools/axapps.py`). A shell script or `.BAT`
file, and an Atari disk image, are handled by the Desktop itself.

## Signing

A bundle is signed in `SIGN/`, made by `tools/mkaxf.py`:

| File | Content |
|---|---|
| `SIGN/MANIFEST` | one line a file of the bundle (all but `SIGN/`'s own), sorted: its SHA-256 in hex, two spaces, its path with `/` between names |
| `SIGN/MANIFEST.SIG` | an ECDSA P-256 signature over `MANIFEST` (SHA-256), DER |
| `SIGN/SIGNER.PEM` | the signer's public key, a `PUBLIC KEY` PEM |

A bundle **matches** its signature when the signature is `MANIFEST`'s under `SIGNER.PEM`'s key, every file is in
`MANIFEST` with its hash, and nothing listed is missing (names compared without case). It is **trusted** when
`SIGNER.PEM`'s key is one of the `.PEM` files in `/System/GEM/share/keys` (the system's, on the sealed slot) or in
`~/.config/gemx/keys` (the person's own). `gem/desktop/appinst/appsign.c` checks this on GemX; `tools/mkaxf.py`
does the same on the build host.

```sh
py -I tools\mkaxf.py genkey mykey.pem                     the key; its public half in mykey.pub
py -I tools\mkaxf.py sign Hello.axf --key mykey.pem       SIGN\ written into the bundle
py -I tools\mkaxf.py verify Hello.axf --trust mykey.pub   trusted, untrusted, unsigned, or what does not match
py -I tools\mkaxf.py pubkey mykey.pem                     the public half, as a PEM
```

Sign last: any change to a file after signing makes the bundle not match. Keep the private key out of every
repository. Without `--key`, `mkaxf.py` signs with the gates' key (`D:\claudelocal\gemx\keys\axf-gate.pem`), which
only the gates' disks trust; never ship a bundle signed with it. A person who wants to trust your bundles puts your
public key in their `~/.config/gemx/keys`.

## Installing

`appinst` (`/bin/appinst`, `gem/desktop/appinst/appinst.c`) installs into `/Applications`, and the Desktop does the
same when something is dropped on the Applications window. Both use the same code (`appcore.c`). What can be
installed:

- a bundle, `NAME.axf` holding `NAME.prg`;
- a folder `NAME` holding `NAME.prg`, which becomes `NAME.axf` (unsigned);
- a program on its own, `NAME.prg` or a Linux program, which becomes `NAME.axf/NAME.prg` (unsigned). The Desktop
  asks first: a program goes in a folder of its own.

```sh
appinst Hello.axf                 install, asking before replacing, or before an unsigned or untrusted one
appinst -y -q Hello.axf           yes to both questions; only the result's line
appinst -r Hello                  move /Applications/Hello.axf into the Trash
appinst -r -d Hello               ... and its data, ~/.local/share/Hello
appinst -A admin Hello.axf        not root: the admin whose password allows it
```

What happens, in order:

1. The signature is checked. A bundle signed by a trusted key is installed. An unsigned one, or one signed by a key
   not trusted, is installed only if the person agrees (on a terminal `appinst` asks; `-y` agrees; without a
   terminal it is refused). One whose files do not match its signature is refused, always.
2. `NAME.inf` is read: a bad line or kind, or a `min_os` newer than the system, refuses it.
3. The bundle is put together in `/Applications/NAME.NEW.axf`. Only when that is whole and checked does it take
   the place of `NAME.axf`, so a failed install leaves the old version as it was.
4. The program is made executable. The Desktop reads the document types again after an install it made itself,
   and at its next start after one `appinst` made.

`/Applications` is root's. Run by anyone else, `appinst` asks for an admin's password and passes the work to
`admind` (`init/admind.c`, over `/run/admin.sock`), which runs `appinst` as root. The exit code is 0 when done,
else the number of the result in `enum ai_result` (`gem/desktop/appinst/appinst.h`): for example `AI_UNSIGNED`
when an unsigned bundle was not agreed to, `AI_E_SIGN` when it does not match its signature.

Removing an application moves its bundle into the person's Trash (`~/.local/share/Trash`); its data stays unless
`-d` is given.

## The sandbox

A bundle whose `NAME.inf` has a `rights` line runs in a sandbox. `Pexec` in `libtos` (`lib/tos/proc.c`) starts every
such bundle's program through `/System/libexec/sandbox` (`init/sandbox.c`), so the Desktop, the dock and
`shel_write` all do; a bundle without a `rights` line runs as before. The sandbox is Landlock for files and TCP
ports, and seccomp for system calls, and it holds for every program the application starts.

What every sandboxed application may do, whatever its rights:

- read and run `/System` and its own bundle;
- read `/proc`, `/sys`, `/run`, `~/Fonts` (the person's fonts) and `~/.config/gemx` (their GEM settings: theme,
  language);
- read and write its own data and cache, `~/.local/share/NAME` and `~/.cache/NAME` (made for it), the clipboard
  (GEM's scrap folder, `~/.local/share/gemx/clipboard`), `/tmp`, `/run/gem` (GEM.PRG's socket), and the devices
  a GEM program uses (null, zero, random, the terminal, shared
  memory, sound).

Nothing it can write can it run. The rights add to that:

| Right | What it allows |
|---|---|
| `files.user` | the person's home folder, read and write |
| `files.media` | `/Media` (sticks and discs), read and write |
| `net.client` | TCP connections out |
| `net.server` | listening on TCP ports |
| `gpu` | the GPUs' render nodes (`/dev/dri/renderD128` and on) and the NPUs (`/dev/accel/accel0` and on): GL, Vulkan, video decoding and AI on the GPU |
| `none` | nothing more: the line is there only to ask for the sandbox |

Without `gpu` an application's GL and Vulkan still work, drawn by Mesa on the CPU (llvmpipe, lavapipe). No
sandboxed application opens `/dev/dri/card0`, the display, whatever its rights: only GEM's server sets modes.

Without `net.client` and `net.server` an application has no TCP at all. (UDP is not something Landlock controls.)
Whatever its rights, a sandboxed application may not signal a process outside its sandbox, connect to an abstract
UNIX socket outside it, or make device files. Seccomp answers `EPERM` to the calls no application needs: `ptrace`
and the other calls on another process's memory, modules, `kexec`, mounts and namespaces, swap, reboot, BPF, perf
events, the kernel keyring, `userfaultfd`, `iopl` and `ioperm`, file handles. Setuid programs run as their caller
(no new privileges).

If the kernel has no Landlock, the program is not run at all: it asked for a sandbox. When the sandbox cannot be
set up, `sandbox` says why on standard error (`sandbox: ...`) and ends with code 126.

Ask for the fewest rights that work. An editor that opens the person's documents needs `files.user`; a game that
keeps its scores in its own data folder needs `none`. The system's own applications have no `rights` line today.

## A checklist for shipping

1. Build the program for GemX with the hardening flags ([First programs](#first-programs)); for AESXCL,
   `aesxcl-cc`.
2. Make the bundle folder, `Name.axf`, and put the program in it as `Name.prg`. Use the same `Name` in both.
3. Write `Name.inf`: `id`, `name` and its translations, `version`, `icon`, `types` if it opens documents, `kind`,
   `min_os`, and `rights`.
4. Draw the icon as a 32 by 32 text map and make its `.ICO` in `RESOURCE/` with `tools/mkicons.py`.
5. Put the words in: `lang/strings.msg` and `lang/po/*.po` for AESXCL, or `LOCALE/` for gettext. Put form files
   and other files the program reads beside it or in `RESOURCE/`.
6. Make the program find everything relative to its own folder (`/proc/self/exe`), write only to
   `~/.local/share/Name` and `~/.cache/Name` unless its rights allow more, and open the document named in
   `argv[1]`.
7. Run it in the sandbox with the rights you chose, and check that it does all it should.
8. Sign the bundle last, with your own key: `py -I tools\mkaxf.py sign Name.axf --key yourkey.pem`. Check it with
   `verify`.
9. Ship it as the folder, or in a `.zip` or `.tar` archive. Install it with `appinst` or by dropping it on the
   Applications window, and give people your public key to trust.
