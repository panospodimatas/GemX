/* account.c - GemX's accounts: people added, removed, their passwords, keys and admins (X2;
 * from the NetBSD edition's init/account.c, D22)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * /System/libexec/account, root's (INIT runs it for a headless install's first person; admind
 * for the Desktop's Users page from X8).  The accounts are Linux's files, /etc/passwd,
 * /etc/shadow and /etc/group: /etc is /System/Settings, an overlay whose changes land on Data
 * (/var/Settings, D26), so people survive an update of the slot.  Each file is written whole
 * beside the old one and renamed over it, under a lock (/run/account.lock).
 *
 *   account list                      name, uid, admin or not, home, one a line
 *   account add NAME [-a] [-r REAL]   a person: the next uid from 1000, a group of their own, a
 *                                     home /home/NAME (0700, theirs) with Desktop, Documents,
 *                                     Downloads, Music, Pictures, Videos, Atari (GEM68's C:), Fonts,
 *                                     Developer and
 *                                     Developer/Exact (exact names, D27) and what
 *                                     /System/share/skel holds; bash; the password the input's
 *                                     first line (none: keys only); -a an admin (wheel)
 *   account password NAME             the password from the input's first line
 *   account key NAME                  the input's first line added to ~/.ssh/authorized_keys
 *   account admin NAME yes|no         in wheel or not
 *   account remove NAME [-k]          the account gone, its home too unless -k
 *   account check NAME                the input's first line is NAME's password: exit 0, else 1
 * Exit 0 done; 1 refused (a check that failed); 2 wrong use; 3 no such person; 4 there already;
 * 5 the files could not be written.
 */
#define _GNU_SOURCE
#include <crypt.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fs.h>
#include <pwd.h>
#include <shadow.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef FS_CASEFOLD_FL
#define FS_CASEFOLD_FL 0x40000000
#endif

extern char **environ;

#define PASSWD		"/etc/passwd"
#define SHADOW		"/etc/shadow"
#define GROUP		"/etc/group"
#define LOCKF		"/run/account.lock"
#define SKEL		"/System/share/skel"
#define HOMES		"/home"
#define SHELL		"/System/bin/bash"
#define FIRST_UID	1000
#define LAST_UID	29999

#define E_REFUSED	1
#define E_USE		2
#define E_NOUSER	3
#define E_EXISTS	4
#define E_WRITE		5

static const char *const folders[] = { "Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos", "Atari", "Fonts",
				       "Developer" };

static void say(const char *fmt, const char *a)
{
	fprintf(stderr, "account: ");
	fprintf(stderr, fmt, a);
	fprintf(stderr, "\n");
}

/* the input's first line (its newline gone) */
static void read_line(char *buf, size_t n)
{
	if (!fgets(buf, (int)n, stdin))
		buf[0] = 0;
	buf[strcspn(buf, "\r\n")] = 0;
}

/* a password's hash, SHA-512 crypt with 200000 rounds and a random salt; "*" for none: no password
 * matches it, but the account is not locked ("!" is, and OpenSSH then refuses even keys) */
static int hash_of(const char *pw, char *out, size_t n)
{
	static const char abc[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
	unsigned char rnd[16];
	char salt[64];
	struct crypt_data cd;
	char *h;

	if (!pw[0]) {
		snprintf(out, n, "*");
		return 0;
	}
	if (getrandom(rnd, sizeof(rnd), 0) != sizeof(rnd))
		return -1;
	int k = snprintf(salt, sizeof(salt), "$6$rounds=200000$");
	for (int i = 0; i < 16; i++)
		salt[k++] = abc[rnd[i] & 63];
	salt[k++] = '$';
	salt[k] = 0;
	memset(&cd, 0, sizeof(cd));
	h = crypt_r(pw, salt, &cd);
	if (!h || h[0] != '$' || strlen(h) >= n)
		return -1;
	snprintf(out, n, "%s", h);
	explicit_bzero(&cd, sizeof(cd));
	return 0;
}

/* a name a person may have: a lowercase letter, then letters, digits, - and _; 1 to 16 */
static int good_name(const char *s)
{
	size_t n = strlen(s);

	if (n < 1 || n > 16 || !(s[0] >= 'a' && s[0] <= 'z'))
		return 0;
	for (size_t k = 1; k < n; k++)
		if (!((s[k] >= 'a' && s[k] <= 'z') || (s[k] >= '0' && s[k] <= '9') || s[k] == '-' || s[k] == '_'))
			return 0;
	return 1;
}

static int run(char *const argv[])
{
	pid_t pid;
	int st;

	if (posix_spawn(&pid, argv[0], NULL, NULL, argv, environ) != 0)
		return -1;
	while (waitpid(pid, &st, 0) < 0)
		if (errno != EINTR)
			return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* ---- the files, read whole and written whole ---- */

struct lines {
	char **l;
	int n;
};

static int slurp(const char *path, struct lines *ls)
{
	FILE *f = fopen(path, "re");
	char buf[1024];

	ls->l = NULL;
	ls->n = 0;
	if (!f)
		return -1;
	while (fgets(buf, sizeof(buf), f)) {
		buf[strcspn(buf, "\n")] = 0;
		ls->l = realloc(ls->l, sizeof(char *) * (size_t)(ls->n + 1));
		ls->l[ls->n++] = strdup(buf);
	}
	fclose(f);
	return 0;
}

static void append(struct lines *ls, const char *line)
{
	ls->l = realloc(ls->l, sizeof(char *) * (size_t)(ls->n + 1));
	ls->l[ls->n++] = strdup(line);
}

/* PATH.new written, synced and renamed over PATH */
static int spill(const char *path, const struct lines *ls, mode_t mode)
{
	char tmp[256];
	FILE *f;
	int fd;

	snprintf(tmp, sizeof(tmp), "%s.new", path);
	if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode)) < 0 || !(f = fdopen(fd, "w"))) {
		say("%s: not written", path);
		return E_WRITE;
	}
	for (int k = 0; k < ls->n; k++)
		if (ls->l[k])
			fprintf(f, "%s\n", ls->l[k]);
	if (fflush(f) || fchmod(fd, mode) || fchown(fd, 0, 0) || fsync(fd) || fclose(f) || rename(tmp, path)) {
		unlink(tmp);
		say("%s: not written", path);
		return E_WRITE;
	}
	return 0;
}

/* the field k (0 the first) of a colon-separated line, into buf */
static const char *field(const char *line, int k, char *buf, size_t n)
{
	const char *p = line;

	for (int i = 0; i < k && p; i++)
		if ((p = strchr(p, ':')))
			p++;
	if (!p) {
		buf[0] = 0;
		return buf;
	}
	size_t l = strcspn(p, ":");
	if (l >= n)
		l = n - 1;
	memcpy(buf, p, l);
	buf[l] = 0;
	return buf;
}

static int find(const struct lines *ls, const char *name)
{
	char f0[64];

	for (int k = 0; k < ls->n; k++)
		if (ls->l[k] && !strcmp(field(ls->l[k], 0, f0, sizeof(f0)), name))
			return k;
	return -1;
}

/* LINE with field K replaced by VALUE */
static void set_field(struct lines *ls, int row, int k, const char *value)
{
	char out[2048] = "", f[1024];
	int nf = 1;

	for (const char *p = ls->l[row]; *p; p++)
		nf += *p == ':';
	for (int i = 0; i < nf; i++) {
		if (i)
			strlcat(out, ":", sizeof(out));
		strlcat(out, i == k ? value : field(ls->l[row], i, f, sizeof(f)), sizeof(out));
	}
	free(ls->l[row]);
	ls->l[row] = strdup(out);
}

static int in_group(const struct lines *g, const char *grp, const char *name)
{
	char members[1600];
	int k = find(g, grp);

	if (k < 0)
		return 0;
	field(g->l[k], 3, members, sizeof(members));
	for (char *t = strtok(members, ","); t; t = strtok(NULL, ","))
		if (!strcmp(t, name))
			return 1;
	return 0;
}

/* GRP's member list with NAME in it or not */
static void set_member(struct lines *g, const char *grp, const char *name, int in)
{
	char members[1600], out[1600] = "";
	int k = find(g, grp), first = 1;

	if (k < 0)
		return;
	field(g->l[k], 3, members, sizeof(members));
	for (char *t = strtok(members, ","); t; t = strtok(NULL, ","))
		if (strcmp(t, name)) {
			strlcat(out, first ? "" : ",", sizeof(out));
			strlcat(out, t, sizeof(out));
			first = 0;
		}
	if (in) {
		strlcat(out, first ? "" : ",", sizeof(out));
		strlcat(out, name, sizeof(out));
	}
	set_field(g, k, 3, out);
}

/* a copy of the skeleton's tree, every entry the person's */
static int copy_tree(const char *from, const char *to, uid_t uid, gid_t gid)
{
	DIR *d = opendir(from);
	struct dirent *e;
	int bad = 0;

	if (!d)
		return 0;			/* no skeleton: the folders alone */
	while ((e = readdir(d)) && !bad) {
		char a[1024], b[1024];
		struct stat sb;

		if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, ".."))
			continue;
		snprintf(a, sizeof(a), "%s/%s", from, e->d_name);
		snprintf(b, sizeof(b), "%s/%s", to, e->d_name);
		if (lstat(a, &sb))
			continue;
		if (S_ISDIR(sb.st_mode)) {
			bad = (mkdir(b, sb.st_mode & 0777) && errno != EEXIST) || chown(b, uid, gid) ||
			      copy_tree(a, b, uid, gid);
		} else if (S_ISREG(sb.st_mode)) {
			int in = open(a, O_RDONLY | O_CLOEXEC), out = open(b, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
									 sb.st_mode & 0777);
			char buf[8192];
			ssize_t n;

			while (in >= 0 && out >= 0 && (n = read(in, buf, sizeof(buf))) > 0)
				if (write(out, buf, (size_t)n) != n)
					bad = 1;
			bad |= in < 0 || out < 0 || fchown(out, uid, gid);
			if (in >= 0)
				close(in);
			if (out >= 0)
				close(out);
		}
	}
	closedir(d);
	return bad ? -1 : 0;
}

/* a folder of the home, the person's; EXACT: without case folding (it must be empty, D27) */
static int home_folder(const char *path, mode_t mode, uid_t uid, int exact)
{
	if (mkdir(path, mode) && errno != EEXIST)
		return -1;
	if (exact) {
		int fd = open(path, O_RDONLY | O_DIRECTORY | O_CLOEXEC), flags = 0, r = -1;

		if (fd >= 0 && ioctl(fd, FS_IOC_GETFLAGS, &flags) == 0)
			r = (flags & FS_CASEFOLD_FL) ? (flags &= ~FS_CASEFOLD_FL, ioctl(fd, FS_IOC_SETFLAGS, &flags)) : 0;
		if (fd >= 0)
			close(fd);
		if (r)
			return -1;
	}
	return chown(path, uid, uid) || chmod(path, mode) ? -1 : 0;
}

static int make_home(const char *home, uid_t uid)
{
	char p[600];

	if (home_folder(home, 0700, uid, 0))
		return -1;
	for (size_t i = 0; i < sizeof(folders) / sizeof(folders[0]); i++) {
		snprintf(p, sizeof(p), "%s/%s", home, folders[i]);
		if (home_folder(p, 0755, uid, 0))
			return -1;
	}
	snprintf(p, sizeof(p), "%s/Developer/Exact", home);
	if (home_folder(p, 0755, uid, 1))
		return -1;
	snprintf(p, sizeof(p), "%s/.config", home);
	if (home_folder(p, 0700, uid, 0))
		return -1;
	return copy_tree(SKEL, home, uid, uid);
}

/* ---- the commands ---- */

static int cmd_list(void)
{
	struct lines p, g;
	char f[4][256];

	if (slurp(PASSWD, &p) || slurp(GROUP, &g))
		return E_WRITE;
	for (int k = 0; k < p.n; k++) {
		int uid = atoi(field(p.l[k], 2, f[2], sizeof(f[2])));

		if (uid < FIRST_UID || uid > LAST_UID)
			continue;
		field(p.l[k], 0, f[0], sizeof(f[0]));
		printf("%s %d %s %s %s\n", f[0], uid, in_group(&g, "wheel", f[0]) ? "admin" : "user",
		       field(p.l[k], 5, f[1], sizeof(f[1])), field(p.l[k], 4, f[3], sizeof(f[3])));
	}
	return 0;
}

static int cmd_add(const char *name, int admin, const char *real)
{
	struct lines p, s, g;
	char pw[256], hash[256], line[1024], home[512], f[64];
	int uid = FIRST_UID, r;

	if (!good_name(name)) {
		say("%s: not a name a person may have", name);
		return E_USE;
	}
	if (slurp(PASSWD, &p) || slurp(SHADOW, &s) || slurp(GROUP, &g))
		return E_WRITE;
	if (find(&p, name) >= 0 || find(&g, name) >= 0) {
		say("%s: there already", name);
		return E_EXISTS;
	}
	for (int k = 0; k < p.n; k++) {
		int u = atoi(field(p.l[k], 2, f, sizeof(f)));
		if (u >= uid && u <= LAST_UID)
			uid = u + 1;
	}
	for (int k = 0; k < g.n; k++) {
		int gg = atoi(field(g.l[k], 2, f, sizeof(f)));
		if (gg >= uid && gg <= LAST_UID)
			uid = gg + 1;
	}
	read_line(pw, sizeof(pw));
	r = hash_of(pw, hash, sizeof(hash));
	explicit_bzero(pw, sizeof(pw));
	if (r) {
		say("%s: the password could not be hashed", name);
		return E_WRITE;
	}
	snprintf(home, sizeof(home), "%s/%s", HOMES, name);
	if (make_home(home, (uid_t)uid)) {
		say("%s: the home not made", home);
		return E_WRITE;
	}
	/* name:x:uid:gid:gecos:home:shell; name:hash:last change (days):min:max:warn::: ; name:x:gid: */
	snprintf(line, sizeof(line), "%s:x:%d:%d:%s:%s:%s", name, uid, uid, real && *real ? real : name, home, SHELL);
	append(&p, line);
	snprintf(line, sizeof(line), "%s:%s:%ld:0:99999:7:::", name, hash, (long)(time(NULL) / 86400));
	append(&s, line);
	snprintf(line, sizeof(line), "%s:x:%d:", name, uid);
	append(&g, line);
	if (admin)
		set_member(&g, "wheel", name, 1);
	if (!(r = spill(GROUP, &g, 0644)) && !(r = spill(SHADOW, &s, 0600)))
		r = spill(PASSWD, &p, 0644);
	if (!r)
		printf("account: %s added, uid %d%s\n", name, uid, admin ? ", an admin" : "");
	return r;
}

static int cmd_password(const char *name)
{
	struct lines s;
	char pw[256], hash[256];
	int k, r;

	if (slurp(SHADOW, &s))
		return E_WRITE;
	if ((k = find(&s, name)) < 0) {
		say("%s: no such person", name);
		return E_NOUSER;
	}
	read_line(pw, sizeof(pw));
	r = hash_of(pw, hash, sizeof(hash));
	explicit_bzero(pw, sizeof(pw));
	if (r)
		return E_WRITE;
	set_field(&s, k, 1, hash);
	if (!(r = spill(SHADOW, &s, 0600)))
		printf("account: %s's password set\n", name);
	return r;
}

/* the input's first line, an SSH public key, added to the person's authorized_keys */
static int cmd_key(const char *name)
{
	struct passwd *pw = getpwnam(name);
	char key[2048], dir[600], path[640];
	int fd;

	if (!pw || pw->pw_uid < FIRST_UID) {
		say("%s: no such person", name);
		return E_NOUSER;
	}
	read_line(key, sizeof(key));
	if (strncmp(key, "ssh-", 4) && strncmp(key, "ecdsa-", 6) && strncmp(key, "sk-", 3)) {
		say("%s: the input is not an SSH public key", name);
		return E_USE;
	}
	snprintf(dir, sizeof(dir), "%s/.ssh", pw->pw_dir);
	snprintf(path, sizeof(path), "%s/authorized_keys", dir);
	if ((mkdir(dir, 0700) && errno != EEXIST) || chown(dir, pw->pw_uid, pw->pw_gid) || chmod(dir, 0700) ||
	    (fd = open(path, O_WRONLY | O_CREAT | O_APPEND | O_NOFOLLOW | O_CLOEXEC, 0600)) < 0) {
		say("%s: not written", path);
		return E_WRITE;
	}
	int bad = dprintf(fd, "%s\n", key) < 0 || fchown(fd, pw->pw_uid, pw->pw_gid) || fchmod(fd, 0600) || fsync(fd);
	close(fd);
	if (bad) {
		say("%s: not written", path);
		return E_WRITE;
	}
	printf("account: a key added for %s\n", name);
	return 0;
}

static int cmd_admin(const char *name, const char *yes)
{
	struct lines p, g;
	int in = !strcmp(yes, "yes"), r;

	if (!in && strcmp(yes, "no"))
		return E_USE;
	if (slurp(PASSWD, &p) || slurp(GROUP, &g))
		return E_WRITE;
	if (find(&p, name) < 0) {
		say("%s: no such person", name);
		return E_NOUSER;
	}
	set_member(&g, "wheel", name, in);
	if (!(r = spill(GROUP, &g, 0644)))
		printf("account: %s %s an admin\n", name, in ? "is" : "is not");
	return r;
}

static int cmd_remove(const char *name, int keep)
{
	struct lines p, s, g;
	char home[512], f[64];
	int k, r;

	if (slurp(PASSWD, &p) || slurp(SHADOW, &s) || slurp(GROUP, &g))
		return E_WRITE;
	if ((k = find(&p, name)) < 0 || atoi(field(p.l[k], 2, f, sizeof(f))) < FIRST_UID) {
		say("%s: no such person", name);
		return E_NOUSER;
	}
	field(p.l[k], 5, home, sizeof(home));
	free(p.l[k]);
	p.l[k] = NULL;
	if ((k = find(&s, name)) >= 0) {
		free(s.l[k]);
		s.l[k] = NULL;
	}
	if ((k = find(&g, name)) >= 0) {
		free(g.l[k]);
		g.l[k] = NULL;
	}
	set_member(&g, "wheel", name, 0);
	if (!(r = spill(PASSWD, &p, 0644)) && !(r = spill(SHADOW, &s, 0600)))
		r = spill(GROUP, &g, 0644);
	if (!r && !keep && !strncmp(home, HOMES "/", sizeof(HOMES)) && !strstr(home, "..")) {
		char *argv[] = { "/System/bin/rm", "-rf", home, NULL };
		run(argv);
	}
	if (!r)
		printf("account: %s removed%s\n", name, keep ? ", the home kept" : "");
	return r;
}

/* the input's first line against the person's hash (admind's, the login form's) */
static int cmd_check(const char *name)
{
	struct spwd *sp = getspnam(name);
	struct crypt_data cd;
	char pw[256];
	char *h = NULL;

	read_line(pw, sizeof(pw));
	if (sp && sp->sp_pwdp && sp->sp_pwdp[0] == '$' && pw[0]) {
		memset(&cd, 0, sizeof(cd));
		h = crypt_r(pw, sp->sp_pwdp, &cd);
	}
	explicit_bzero(pw, sizeof(pw));
	if (!sp)
		return E_NOUSER;
	return h && !strcmp(h, sp->sp_pwdp) ? 0 : E_REFUSED;
}

int main(int argc, char **argv)
{
	int lk, r;

	if (argc < 2)
		goto use;
	if (getuid() != 0 && strcmp(argv[1], "list")) {
		say("%s: root's alone (the Desktop asks the admin helper)", argv[1]);
		return E_REFUSED;
	}
	umask(022);
	if (!strcmp(argv[1], "list") && argc == 2)
		return cmd_list();		/* anyone's: reads the files that everyone may read */
	if ((lk = open(LOCKF, O_RDWR | O_CREAT | O_CLOEXEC, 0600)) < 0 || flock(lk, LOCK_EX)) {
		say("%s: not locked", LOCKF);
		perror("account");
		return E_WRITE;
	}
	if (!strcmp(argv[1], "list") && argc == 2) {
		r = cmd_list();
	} else if (!strcmp(argv[1], "add") && argc >= 3) {
		int admin = 0;
		const char *real = NULL;

		for (int k = 3; k < argc; k++)
			if (!strcmp(argv[k], "-a"))
				admin = 1;
			else if (!strcmp(argv[k], "-r") && k + 1 < argc)
				real = argv[++k];
			else
				goto use;
		r = cmd_add(argv[2], admin, real);
	} else if (!strcmp(argv[1], "password") && argc == 3) {
		r = cmd_password(argv[2]);
	} else if (!strcmp(argv[1], "key") && argc == 3) {
		r = cmd_key(argv[2]);
	} else if (!strcmp(argv[1], "admin") && argc == 4) {
		r = cmd_admin(argv[2], argv[3]);
	} else if (!strcmp(argv[1], "remove") && (argc == 3 || (argc == 4 && !strcmp(argv[3], "-k")))) {
		r = cmd_remove(argv[2], argc == 4);
	} else if (!strcmp(argv[1], "check") && argc == 3) {
		r = cmd_check(argv[2]);
	} else {
		goto use;
	}
	close(lk);
	return r;
use:
	fprintf(stderr, "usage: account list | add NAME [-a] [-r REAL] | password NAME | key NAME |\n"
			"               admin NAME yes|no | remove NAME [-k] | check NAME\n"
			"       (a password or a key: the input's first line)\n");
	return E_USE;
}
