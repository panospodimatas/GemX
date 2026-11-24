/* basepage.c - a GemX program's basepage, made when libtos loads (X3; the NetBSD edition's
 * lib/libtos/basepage.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A TOS program finds its segments, command line, environment and DTA in its basepage
 * (basepage.h).  A GemX program is a Linux program, so libtos makes one from what Linux gives
 * it, before main():
 *   p_tbase/p_tlen, p_dbase/p_dlen, p_bbase/p_blen  the program's own segments (its executable,
 *       segment by segment, dl_iterate_phdr)
 *   p_cmdlin  its arguments after argv[0] (/proc/self/cmdline: musl gives a library's
 *       constructor no argv), each after a space, as TOS's command line: a length (127 when
 *       longer than 126), then the text
 *   p_env     its environment as TOS's block: strings, an empty one last
 *   p_dta     p_cmdlin, and Fsetdta(p_cmdlin): the DTA TOS starts with
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <link.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>

#include <basepage.h>
#include <osbind.h>

BASEPAGE *_base;

static BASEPAGE base;
extern char **environ;

static int segments(struct dl_phdr_info *info, size_t size, void *arg)
{
	BASEPAGE *bp = arg;

	(void)size;
	for (int i = 0; i < info->dlpi_phnum; i++) {
		const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
		char *at = (char *)(info->dlpi_addr + ph->p_vaddr);

		if (ph->p_type != PT_LOAD)
			continue;
		if ((ph->p_flags & PF_X) && bp->p_tbase == NULL) {
			bp->p_tbase = at;
			bp->p_tlen = (long)ph->p_memsz;
		} else if (ph->p_flags & PF_W) {	/* the last: .data and .bss (the first, RELRO's) */
			bp->p_dbase = at;
			bp->p_dlen = (long)ph->p_filesz;
			bp->p_bbase = at + ph->p_filesz;
			bp->p_blen = (long)(ph->p_memsz - ph->p_filesz);
		}
	}
	return 1;			/* the first object is the program: enough */
}

static char *env_block(void)
{
	size_t len = 1;
	char *block, *p;

	for (char **e = environ; e != NULL && *e != NULL; e++)
		len += strlen(*e) + 1;
	if ((block = malloc(len)) == NULL)
		return NULL;
	p = block;
	for (char **e = environ; e != NULL && *e != NULL; e++) {
		size_t n = strlen(*e) + 1;

		memcpy(p, *e, n);
		p += n;
	}
	*p = 0;
	return block;
}

/* the arguments, from /proc/self/cmdline */
static void cmdline(BASEPAGE *bp)
{
	char args[8192], *a;
	size_t n = 0;
	ssize_t have = 0, got;
	bool longer = false;
	int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);

	bp->p_cmdlin[0] = bp->p_cmdlin[1] = 0;
	if (fd < 0)
		return;
	while (have < (ssize_t)sizeof(args) - 1 && (got = read(fd, args + have, sizeof(args) - 1 - (size_t)have)) > 0)
		have += got;
	close(fd);
	args[have] = 0;
	a = args + strlen(args) + 1;			/* argv[0] skipped */
	for (; a < args + have; a += strlen(a) + 1) {
		size_t alen = strlen(a);

		if (n + 1 + alen > 126) {
			longer = true;
			break;
		}
		bp->p_cmdlin[1 + n++] = ' ';
		memcpy(bp->p_cmdlin + 1 + n, a, alen);
		n += alen;
	}
	bp->p_cmdlin[0] = longer ? 127 : (char)n;
	bp->p_cmdlin[1 + n] = 0;
}

__attribute__((constructor(101)))
static void tos_basepage(void)
{
	BASEPAGE *bp = &base;

	memset(bp, 0, sizeof(*bp));
	bp->p_lowtpa = (char *)bp;
	bp->p_hitpa = (char *)(bp + 1);
	dl_iterate_phdr(segments, bp);
	cmdline(bp);
	bp->p_env = env_block();
	bp->p_dta = bp->p_cmdlin;
	getrandom(bp->p_ad64 + 0x28, 16, 0);	/* the bare-metal edition's 16 random bytes (its H2) */
	_base = bp;
	Fsetdta(bp->p_cmdlin);
}
