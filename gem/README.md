# gem/ -- GEM on GemX

The bare-metal edition's GEM (its cd100b4, GPL-2.0-or-later), rebuilt as Linux
programs and shared libraries and made a display service of its own (D16, N6):

| Folder | What | On the disk |
|---|---|---|
| `lib/vdi` | the VDI on cairo | `/System/GEM/lib/libvdi.so.0` |
| `lib/aes`, `lib/theme` | the AES and its theme engine | `libaes.so.0` |
| `lib/gemlib` | gemlib's bindings (libgem, N6e) | |
| `lib/sys` | `gemsys.c`: what GEM asks of the system -- the server's socket, the memfds, POSIX shared memory | in libvdi |
| `server` | GEM.PRG, the AES's server | `/System/GEM/libexec/GEM.PRG` |

`lib/sys/gemsys.c` describes the transport; the plan's X5 row has the steps.
