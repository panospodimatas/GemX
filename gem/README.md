# gem/ -- GEM on GemX

The bare-metal edition's GEM (its cd100b4, GPL-2.0-or-later), brought over as the
plan's section 2 says ("kept, rebuilt as NetBSD programs and .so") and
made a NetBSD display service (D16, N6):

| Folder | What | On the disk |
|---|---|---|
| `lib/vdi` | the VDI on cairo | `/usr/lib/libvdi.so.0` |
| `lib/aes`, `lib/theme` | the AES and its theme engine | `libaes.so.0` |
| `lib/gemlib` | gemlib's bindings (libgem, N6e) | |
| `lib/sys` | `gemsys.c`: what GEM asks of the system -- the server's socket, the memfds, POSIX shared memory (the NetBSD edition's own) | in libvdi |
| `server` | GEM.PRG, the AES's server | `/System/GEM/libexec/GEM.PRG` |

`doc/design.md` (section 11b) describes the transport; the plan's N6 row
has the steps. NAppAES is not brought over (D13).
