/* sys/resource.h - declarations for host programs on Windows (Gem-X); the limits are unknown */
#ifndef GEMX_SYS_RESOURCE_H
#define GEMX_SYS_RESOURCE_H

#include <errno.h>

typedef unsigned long long rlim_t;
struct rlimit {
	rlim_t rlim_cur, rlim_max;
};
#define RLIM_INFINITY (~0ULL)
#define RLIMIT_CPU 0
#define RLIMIT_FSIZE 1
#define RLIMIT_DATA 2
#define RLIMIT_STACK 3
#define RLIMIT_CORE 4
#define RLIMIT_NOFILE 7
#define RLIMIT_AS 9

static inline int getrlimit(int r, struct rlimit *l)
{
	(void)r;
	l->rlim_cur = l->rlim_max = RLIM_INFINITY;
	return 0;
}
static inline int setrlimit(int r, const struct rlimit *l) { (void)r; (void)l; errno = ENOSYS; return -1; }

#endif
