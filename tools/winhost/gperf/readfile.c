/* gperf_readfile.c - gnulib's fread_file for gperf's Windows build (tools\hosttools.py gperf, N12b)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The NetBSD edition's own: a stream read whole into a buffer of malloc's, its length in *length, NULL on
 * an error (errno set).  gperf reads its input with it; flags (gnulib's RF_BINARY,
 * RF_SENSITIVE) do not matter here: the stream is binary already (tools\host\binmode.c).
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* gnulib's xalloc_die: gl_xmap's answer to running out of memory */
void xalloc_die(void)
{
    fputs("gperf: memory exhausted\n", stderr);
    exit(1);
}

char *fread_file(FILE *stream, int flags, size_t *length)
{
    size_t size = 0, alloc = 8192;
    char *buf = malloc(alloc);

    (void)flags;
    if (buf == NULL)
        return NULL;
    for (;;) {
        size_t n;

        if (size + 1 >= alloc) {
            char *nb = realloc(buf, alloc *= 2);
            if (nb == NULL) {
                free(buf);
                errno = ENOMEM;
                return NULL;
            }
            buf = nb;
        }
        n = fread(buf + size, 1, alloc - size - 1, stream);
        size += n;
        if (n == 0) {
            if (ferror(stream)) {
                free(buf);
                return NULL;
            }
            break;
        }
    }
    buf[size] = '\0';
    *length = size;
    return buf;
}
