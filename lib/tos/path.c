/* path.c - the path rules: TOS's \ as /, named objects, names as stored (X3; the NetBSD edition's
 * sys/tos/tos_path.c, plan section 5, D27)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every path a GEMDOS call takes comes here first.  \ becomes /; a name such as CON: or
 * SHM:name becomes the file it stands for; "A:", the one drive, is dropped.  GEMDOS never
 * uppercases (D27).  GemX's own volumes fold case in the kernel, so a name is found as it is
 * written.  Only when the kernel doesn't find it (a volume that doesn't fold: an ext4 disk from
 * another machine, a share, ~/Developer/Exact) does the fallback scan look among the folder's
 * names with Unicode's simple case folding: notes.TXT finds Notes.txt.  Two names that differ
 * only in case are never guessed between: the exact one wins, otherwise EACCDN.  Names are
 * compared and matched as UTF-8 (the folding and the wildcards from the bare-metal edition's bios/ot_names.c).
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "tos.h"
#include "casefold.h"

/* ---- names: UTF-8, folding, wildcards (the bare-metal edition's bios/ot_names.c) -------------------- */

static uint32_t tos_fold(uint32_t cp)
{
	size_t lo = 0, hi = sizeof(casefold_table) / sizeof(casefold_table[0]);

	if (cp < 0x80)
		return cp >= 'A' && cp <= 'Z' ? cp + 32 : cp;
	while (lo < hi) {
		size_t mid = (lo + hi) / 2;

		if (casefold_table[mid][0] == cp)
			return casefold_table[mid][1];
		if (casefold_table[mid][0] < cp)
			lo = mid + 1;
		else
			hi = mid;
	}
	return cp;
}

/* the next code point of s (up to end), or -1 for a byte sequence that is not UTF-8 */
static int32_t tos_utf8_next(const char **sp, const char *end)
{
	static const uint32_t min[4] = { 0, 0x80, 0x800, 0x10000 };
	const uint8_t *s = (const uint8_t *)*sp;
	uint32_t c;
	unsigned n;

	if ((const char *)s >= end)
		return -1;
	c = s[0];
	n = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : 4;
	if (n == 4 || (const char *)s + 1 + n > end)
		return -1;
	if (n)
		c &= 0x3f >> n;
	for (unsigned i = 1; i <= n; i++) {
		if ((s[i] & 0xc0) != 0x80)
			return -1;
		c = c << 6 | (s[i] & 0x3f);
	}
	if (c < min[n] || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
		return -1;			/* overlong, too big, a surrogate */
	*sp = (const char *)s + 1 + n;
	return (int32_t)c;
}

/* the same name after folding; a name that is not UTF-8 matches only itself, byte for byte */
bool tos_name_eq(const char *a, size_t alen, const char *b, size_t blen)
{
	const char *ae = a + alen, *be = b + blen;

	if (alen == blen && memcmp(a, b, alen) == 0)
		return true;
	for (;;) {
		int32_t x, y;

		if (a == ae || b == be)
			return a == ae && b == be;
		x = tos_utf8_next(&a, ae);
		y = tos_utf8_next(&b, be);
		if (x < 0 || y < 0 || tos_fold((uint32_t)x) != tos_fold((uint32_t)y))
			return false;
	}
}

/* '*' and '?' over code points, folded */
static bool tos_glob_at(const char *p, const char *pe, const char *n, const char *ne)
{
	while (p < pe) {
		const char *pp;
		int32_t pc, nc;

		if (*p == '*') {
			p++;
			for (const char *t = n;;) {
				if (tos_glob_at(p, pe, t, ne))
					return true;
				if (t == ne || tos_utf8_next(&t, ne) < 0)
					return false;
			}
		}
		if (n == ne)
			return false;
		pp = p;
		pc = tos_utf8_next(&pp, pe);
		nc = tos_utf8_next(&n, ne);
		if (pc < 0 || nc < 0)
			return false;
		if (pc != '?' && tos_fold((uint32_t)pc) != tos_fold((uint32_t)nc))
			return false;
		p = pp;
	}
	return n == ne;
}

/* TOS's wildcards: "*.*" is every name (with or without a dot), as on TOS */
bool tos_glob(const char *pattern, const char *name, size_t len)
{
	if (strcmp(pattern, "*.*") == 0 || strcmp(pattern, "*") == 0)
		return true;
	return tos_glob_at(pattern, pattern + strlen(pattern), name, name + len);
}

/* ---- looking up, reading folders --------------------------------------------------------------------- */

/* stat of a path the TOS layer made; Linux's errno */
int tos_lookup(const char *path, struct stat *sb, bool follow)
{
	struct stat st;
	int r = follow ? stat(*path ? path : ".", sb ? sb : &st) : lstat(*path ? path : ".", sb ? sb : &st);

	return r ? errno : 0;
}

/*
 * Each name in folder dir from position *offp on (0: the first; telldir's otherwise), given to fn
 * until fn answers non-zero; *offp is then the position after that name, or -1 at the folder's end.
 */
int tos_dir_each(const char *dir, long *offp, int (*fn)(void *, const char *, size_t), void *arg)
{
	DIR *d = opendir(*dir ? dir : ".");
	struct dirent *e;
	int error = 0;

	if (!d)
		return errno;
	if (offp && *offp > 0)
		seekdir(d, *offp);
	for (;;) {
		errno = 0;
		if (!(e = readdir(d))) {
			error = errno;
			if (offp && !error)
				*offp = -1;
			break;
		}
		if (fn(arg, e->d_name, strlen(e->d_name))) {
			if (offp)
				*offp = telldir(d);
			break;
		}
	}
	closedir(d);
	return error;
}

/* ---- resolving: the case of each name (the fallback scan) -------------------------------------------- */

struct tos_match {
	const char *want;
	size_t wlen;
	char name[NAME_MAX + 1];
	int n;
};

static int tos_match_one(void *arg, const char *name, size_t len)
{
	struct tos_match *m = arg;

	if (tos_name_eq(name, len, m->want, m->wlen) && m->n++ == 0) {
		memcpy(m->name, name, len);
		m->name[len] = 0;
	}
	return m->n > 1;			/* two: ambiguous, no need to read on */
}

/* append "/name" (or "name" to an empty relative path); false if it does not fit */
static bool tos_append(char *path, const char *name, size_t len)
{
	size_t n = strlen(path);
	bool slash = n > 0 && path[n - 1] != '/';

	if (n + slash + len + 1 > PATH_MAX)
		return false;
	if (slash)
		path[n++] = '/';
	memcpy(path + n, name, len);
	path[n + len] = 0;
	return true;
}

/*
 * path (PATH_MAX) with each name in the case it has on the volume; how is TOS_EXISTS, TOS_CREATE
 * or TOS_NEW (tos.h).  A TOS answer: 0, EFILNF, EPTHNF, EACCDN ...  On a folding volume the first
 * lookup finds it and nothing is scanned.
 */
long tos_resolve(char *path, int how)
{
	struct tos_match m;
	char res[PATH_MAX];
	const char *s;
	int error;
	long r = 0;

	error = tos_lookup(path, NULL, true);
	if (error == 0)
		return how == TOS_NEW ? EACCDN : 0;
	if (error != ENOENT)
		return error == ENOTDIR ? EPTHNF : tos_err(error);

	res[0] = path[0] == '/' ? '/' : 0;
	res[1] = 0;
	for (s = path; *s;) {
		const char *c, *e;
		size_t len, before;
		bool last;

		while (*s == '/')
			s++;
		if (!*s)
			break;
		for (e = s; *e && *e != '/'; e++)
			continue;
		c = s;
		len = (size_t)(e - s);
		s = e;
		while (*s == '/')
			s++;
		last = *s == 0;
		if (len > NAME_MAX) {
			r = last ? EFILNF : EPTHNF;
			break;
		}
		before = strlen(res);
		if (!tos_append(res, c, len)) {
			r = ERANGE_TOS;
			break;
		}
		if ((len == 1 && c[0] == '.') || (len == 2 && c[0] == '.' && c[1] == '.'))
			continue;
		error = tos_lookup(res, NULL, true);
		if (error == 0) {
			if (last && how == TOS_NEW)
				r = EACCDN;
			continue;
		}
		res[before] = 0;		/* not there as written: the folder's names, folded */
		m.want = c;
		m.wlen = len;
		m.n = 0;
		error = tos_dir_each(res, NULL, tos_match_one, &m);
		if (error) {
			r = error == ENOTDIR ? EPTHNF : tos_err(error);
			break;
		}
		if (m.n > 1) {			/* two names that differ only in case: no guessing */
			r = EACCDN;
			break;
		}
		if (m.n == 1) {
			tos_append(res, m.name, strlen(m.name));
			if (last && how == TOS_NEW)
				r = EACCDN;
			continue;
		}
		if (!last) {
			r = EPTHNF;
			break;
		}
		if (how == TOS_EXISTS) {
			r = EFILNF;
			break;
		}
		tos_append(res, c, len);	/* a new name, as written */
	}
	if (r == 0 || r == EACCDN)
		memcpy(path, res, strlen(res) + 1);
	return r;
}

/* ---- a GEMDOS call's path ------------------------------------------------------------------------------ */

static const struct {
	const char *name;		/* up to and with its colon */
	const char *path;
	bool named;			/* takes a name after it (SHM:name) */
} tos_objects[] = {
	{ "CON:",	"/dev/tty",	false },
	{ "AUX:",	"/dev/ttyS0",	false },
	{ "NUL:",	"/dev/null",	false },
	{ "RANDOM:",	"/dev/urandom",	false },
	{ "SHM:",	"/dev/shm/",	true },
	{ "PIPE:",	"/run/pipe/",	true },
};

/*
 * The path a program passed (its memory, at upath) in out (PATH_MAX), its names as written:
 * \ as /, the drive dropped, a named object as its file.  A TOS answer; 1 for a device.
 */
long tos_pathname(long upath, char *out)
{
	size_t len, i;
	char *p;
	int error;

	if (upath == 0)
		return EFILNF;
	error = tos_copyinstr(upath, out, PATH_MAX, &len);
	if (error)
		return error == ENAMETOOLONG ? ERANGE_TOS : EIMBA;
	for (p = out; *p; p++)
		if (*p == '\\')
			*p = '/';
	if (out[0] == 0)
		return EFILNF;

	/* a drive: only the one there is, A: (Dgetdrv's 0); dropped */
	if (((out[0] | 0x20) >= 'a' && (out[0] | 0x20) <= 'z') && out[1] == ':' && (out[2] == '/' || out[2] == 0)) {
		if ((out[0] | 0x20) != 'a')
			return EDRIVE;
		memmove(out, out + 2, strlen(out + 2) + 1);
		if (out[0] == 0)
			strcpy(out, "/");
	}

	/* a named object: CON:, AUX:, NUL:, RANDOM:, SHM:name, PIPE:name */
	for (i = 0; i < sizeof(tos_objects) / sizeof(tos_objects[0]); i++) {
		size_t n = strlen(tos_objects[i].name), tl;
		const char *rest;

		if (strncasecmp(out, tos_objects[i].name, n) != 0)
			continue;
		rest = out + n;
		if (!tos_objects[i].named) {
			if (*rest)
				return EFILNF;
			strcpy(out, tos_objects[i].path);
			return 1;		/* a device: nothing to resolve */
		}
		if (*rest == 0 || strchr(rest, '/') != NULL)
			return EFILNF;
		tl = strlen(tos_objects[i].path);
		if (tl + strlen(rest) + 1 > PATH_MAX)
			return ERANGE_TOS;
		memmove(out + tl, rest, strlen(rest) + 1);
		memcpy(out, tos_objects[i].path, tl);
		break;
	}
	return 0;
}

/* the path a program passed as the file it names (tos_pathname), resolved with how */
long tos_path(long upath, int how, char *out)
{
	long r = tos_pathname(upath, out);

	return r == 0 ? tos_resolve(out, how) : r == 1 ? 0 : r;
}
