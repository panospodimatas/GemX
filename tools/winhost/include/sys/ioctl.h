/* sys/ioctl.h - terminal size queries fail on Windows host programs (Gem-X): callers fall back */
#ifndef GEMX_SYS_IOCTL_H
#define GEMX_SYS_IOCTL_H

#include <errno.h>

struct winsize {
	unsigned short ws_row, ws_col, ws_xpixel, ws_ypixel;
};
#define TIOCGWINSZ 0x5413

static inline int ioctl(int fd, unsigned long req, ...)
{
	(void)fd; (void)req;
	errno = ENOTTY;
	return -1;
}

#endif
