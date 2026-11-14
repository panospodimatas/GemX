/* sys/sendfile.h - copy between files for host programs on Windows (Gem-X); in winhost.c */
#ifndef GEMX_SYS_SENDFILE_H
#define GEMX_SYS_SENDFILE_H

#include <sys/types.h>

ssize_t sendfile(int out_fd, int in_fd, off_t *offset, size_t count);

#endif
