/* sys/select.h - enough for libsubcmd's pager on Windows (Gem-X); select() waits for nothing */
#ifndef GEMX_SYS_SELECT_H
#define GEMX_SYS_SELECT_H

#include <sys/time.h>

#ifndef FD_SETSIZE
#define FD_SETSIZE 64
typedef struct { unsigned long long bits[FD_SETSIZE / 64]; } fd_set;
#define FD_ZERO(s) __builtin_memset((s), 0, sizeof(*(s)))
#define FD_SET(fd, s) ((s)->bits[(fd) / 64] |= 1ULL << ((fd) % 64))
#define FD_CLR(fd, s) ((s)->bits[(fd) / 64] &= ~(1ULL << ((fd) % 64)))
#define FD_ISSET(fd, s) (((s)->bits[(fd) / 64] >> ((fd) % 64)) & 1)
#endif

static inline int gemx_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *t)
{
	(void)n; (void)r; (void)w; (void)e; (void)t;
	return 0;
}
#define select gemx_select

#endif
