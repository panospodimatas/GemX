/* binmode.c - Unix's file mode for the kernel build's host programs on Windows (GemX, from the NetBSD edition)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Windows' C runtime opens files in text mode unless told otherwise: a 0x0A
 * written becomes 0x0D 0x0A, and a block of a disk image is no longer the
 * block (makefs's writes came out short: "No space left on device").  The
 * tools were written for Unix, where there is no such mode.  Linked into
 * every host tool (tools/hostw.py), this makes binary the default
 * before main() runs, for open() and fopen() alike, and for the standard
 * streams.
 */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>

__attribute__((constructor)) static void
gemx_binmode(void)
{
	_set_fmode(_O_BINARY);
	_setmode(0, _O_BINARY);
	_setmode(1, _O_BINARY);
	_setmode(2, _O_BINARY);
}
