/*	calls.c - the tos0 gate's program: GEMDOS's calls on GemX (X3; the NetBSD edition's N3 test)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	The bare-metal edition's tests/el0/calls.c, by way of the NetBSD edition's, for GemX: the same calls,
 *	answered by libtos in user space, on GemX's paths and rules (no drives,
 *	\ as /, names as stored and found in any case, D27), Greek names,
 *	FreeMiNT's folder calls, and the fallback scan in ~/Developer/Exact, the
 *	folder that keeps exact names.  tests\qemu\tos0.py copies it and child
 *	to the machine and runs it as the first person (an admin) over SSH, in
 *	/tmp, as "calls boot" with GEMX=TOS0 in the environment.  One line a
 *	check on standard output; it ends with 42 when every check passed, else 1.
 */
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <basepage.h>
#include <gemerror.h>
#include <mintbind.h>
#include <osbind.h>

#define	FILE1	"\\tmp\\TOS0TEST.TXT"
#define	TEXT	"GemX: a line from a TOS program\r\n"

static char CHILD[1024];		/* child, beside this program */

static int failed, passed;
static int supexec_ran;

/* Supexec's routine: run as the program's own (the GEM libraries' merge, 534f17f) */
static long
supexec_fn(void)
{
	supexec_ran++;
	return 0x5ec;
}

static void
check(const char *what, long got, long want)
{
	if (got == want) {
		passed++;
		printf("tos0: ok   %s\n", what);
	} else {
		failed++;
		printf("tos0: FAIL %s: got %ld, wanted %ld\n", what, got, want);
	}
	fflush(stdout);
}

static int
count(const char *pattern, int attr, char *first)
{
	_DTA *dta = Fgetdta();
	int n = 0;

	for (long r = Fsfirst(pattern, attr); r == 0; r = Fsnext()) {
		if (n++ == 0 && first != NULL)
			strcpy(first, dta->dta_name);
	}
	return n;
}

static void
files(void)
{
	char buf[128];
	_DTA dta;
	_DISKINFO di;
	long h, n = (long)strlen(TEXT);

	check("Dgetdrv: one drive, A:", Dgetdrv(), 0);
	check("Dsetdrv: its map", Dsetdrv(0), 1);
	check("Dfree", Dfree(&di, 0), 0);
	check("Dfree has clusters", di.b_total > 0 && di.b_free <= di.b_total, 1);

	h = Fcreate(FILE1, 0);
	check("Fcreate is a handle, 6 or more", h >= 6, 1);
	check("Fwrite", Fwrite(h, n, TEXT), n);
	check("Fclose", Fclose(h), 0);
	h = Fopen("/TMP/tos0test.txt", 0);		/* other case, / as well as \ */
	check("Fopen in another case", h >= 6, 1);
	memset(buf, 0, sizeof(buf));
	check("Fread", Fread(h, sizeof(buf), buf), n);
	check("Fread's text is Fwrite's", memcmp(buf, TEXT, n) == 0, 1);
	check("Fseek to the end", Fseek(0, h, 2), n);
	check("Fseek back", Fseek(4, h, 0), 4);
	check("Fseek mode 3 refused", Fseek(0, h, 3), -64);
	Fclose(h);
	check("Fclose of a closed handle", Fclose(h), EIHNDL);

	Fsetdta(&dta);
	check("Fgetdta is the program's", (long)Fgetdta(), (long)&dta);
	check("Fsfirst", Fsfirst(FILE1, 0), 0);
	check("Fsfirst's name, as made", strcmp(dta.dta_name, "TOS0TEST.TXT"), 0);
	check("Fsfirst's size", dta.dta_size, n);
	check("Fsfirst's date is set", dta.dta_date != 0, 1);
	check("Fsfirst, lower case", Fsfirst("\\tmp\\tos0test.txt", 0), 0);
	check("Fsnext after one name", Fsnext(), ENMFIL);
	check("Fsfirst *.TXT finds it", count("\\tmp\\*.txt", 0, NULL) >= 1, 1);
	check("Fattrib: a plain file", Fattrib(FILE1, 0, 0), 0);
	check("Fattrib: made read-only", Fattrib(FILE1, 1, FA_RDONLY), FA_RDONLY);
	check("Fopen to write, read-only", Fopen(FILE1, 1), EACCDN);
	check("Fattrib: writable again", Fattrib(FILE1, 1, 0), 0);
	check("Frename", Frename(0, FILE1, "\\tmp\\Renamed.txt"), 0);
	check("Fsfirst, renamed", Fsfirst("\\tmp\\renamed.TXT", 0), 0);
	check("its name as Frename wrote it", strcmp(dta.dta_name, "Renamed.txt"), 0);
	check("Frename to its own name in another case", Frename(0, "\\tmp\\Renamed.txt", "\\tmp\\RENAMED.TXT"), 0);
	check("Fsfirst after the case change", Fsfirst("\\tmp\\renamed.txt", 0) == 0 &&
	    strcmp(dta.dta_name, "RENAMED.TXT") == 0, 1);
	check("Fdelete", Fdelete("\\tmp\\renamed.txt"), 0);
	check("Fsfirst, deleted", Fsfirst("\\tmp\\renamed.txt", 0), EFILNF);
	check("Fopen of no file", Fopen("\\tmp\\none.txt", 0), EFILNF);
	check("Fopen in no folder", Fopen("\\tmp\\nofolder\\none.txt", 0), EPTHNF);
	check("a drive other than A:", Fopen("C:\\tmp\\x", 0), EDRIVE);
	check("Tgetdate is set", Tgetdate() != 0, 1);
	check("Tgettime", Tgettime() >= 0, 1);
	check("Tsetdate: an admin may set the clock (INIT)", Tsetdate(Tgetdate()), 0);
	check("Tsettime: an admin may set the clock (INIT)", Tsettime(Tgettime()), 0);
	check("Tsetdate of no month", Tsetdate(0x0020 * 13 + 1), -64);
	check("Sversion", Sversion(), 0x2000);
}

/* the case rules: one file whatever the case; two names in different cases are not guessed at */
static void
cases(void)
{
	char first[96];
	long h;
	int fd;

	h = Fcreate("\\tmp\\Case.txt", 0);
	Fclose(h);
	h = Fcreate("\\tmp\\CASE.TXT", 0);		/* the same file, kept as Case.txt */
	Fclose(h);
	check("Fcreate in another case: still one file", count("\\tmp\\case.*", 0, first), 1);
	check("its name as first made", strcmp(first, "Case.txt"), 0);
	check("Dcreate", Dcreate("\\tmp\\TosDir"), 0);
	check("Dcreate again", Dcreate("\\tmp\\TosDir"), EACCDN);
	check("Dcreate in another case", Dcreate("\\tmp\\TOSDIR"), EACCDN);
	check("Frename onto another file", Frename(0, "\\tmp\\Case.txt", "\\tmp\\tosdir"), EACCDN);
	Fdelete("\\tmp\\case.txt");

	/* the kernel folds: POSIX's open in another case is the same file too (D27) */
	fd = open("/tmp/POSIX.TXT", O_CREAT | O_WRONLY, 0644);
	close(fd);
	fd = open("/tmp/posix.txt", O_CREAT | O_WRONLY, 0644);
	close(fd);
	check("POSIX in two cases: one file", count("\\tmp\\posix.*", 0, first), 1);
	check("its name as POSIX first made it", strcmp(first, "POSIX.TXT"), 0);
	unlink("/tmp/posix.txt");
	check("Dpathconf DP_CASE: insensitive, case kept", Dpathconf("\\tmp", 6), 2);

	/* ~/Developer/Exact keeps exact names: the fallback scan; two names in different cases
	 * (POSIX can make them there) are never guessed between */
	{
		char ex[600], p[700];
		const char *home = getenv("HOME");

		snprintf(ex, sizeof(ex), "%s/Developer/Exact", home ? home : "");
		snprintf(p, sizeof(p), "%s/Notes.txt", ex);
		fd = open(p, O_CREAT | O_WRONLY, 0644);
		close(fd);
		snprintf(p, sizeof(p), "%s\\notes.TXT", ex);
		h = Fopen(p, 0);
		check("the fallback scan: notes.TXT finds Notes.txt", h >= 6, 1);
		Fclose(h);
		snprintf(p, sizeof(p), "%s/Notes.txt", ex);
		unlink(p);
		snprintf(p, sizeof(p), "%s/dup.txt", ex);
		fd = open(p, O_CREAT | O_WRONLY, 0644);
		close(fd);
		snprintf(p, sizeof(p), "%s/DUP.TXT", ex);
		fd = open(p, O_CREAT | O_WRONLY, 0644);
		close(fd);
		snprintf(p, sizeof(p), "%s\\dup.txt", ex);
		h = Fopen(p, 0);
		check("two in different cases: the exact one", h >= 6, 1);
		Fclose(h);
		snprintf(p, sizeof(p), "%s\\Dup.txt", ex);
		check("two in different cases, neither exact: EACCDN", Fopen(p, 0), EACCDN);
		snprintf(p, sizeof(p), "%s/dup.txt", ex);
		unlink(p);
		snprintf(p, sizeof(p), "%s/DUP.TXT", ex);
		unlink(p);
	}

	/* Greek, folded as Unicode does */
	h = Fcreate("\\tmp\\Σημείωση.txt", 0);
	check("Fcreate of a Greek name", h >= 6, 1);
	Fclose(h);
	h = Fopen("\\tmp\\ΣΗΜΕΊΩΣΗ.TXT", 0);
	check("Fopen of it in capitals", h >= 6, 1);
	Fclose(h);
	check("Fdelete of it in small letters", Fdelete("\\tmp\\σημείωση.txt"), 0);
}

static void
folders(void)
{
	char cwd[1024], name[300];
	XATTR x;
	long dh, xr = 0;
	int seen = 0, h;

	h = Fcreate("\\tmp\\tosdir\\Inside.txt", 0);
	check("Fcreate in a folder found in another case", h >= 6, 1);
	Fwrite(h, 5, "12345");
	Fclose(h);
	check("Dsetpath", Dsetpath("\\TMP\\TOSDIR"), 0);
	check("Dgetpath", Dgetpath(cwd, 0), 0);
	check("Dgetpath is the folder", strcmp(cwd, "/tmp/TosDir"), 0);
	check("Dgetcwd too small", Dgetcwd(cwd, 0, 4), -64);
	check("a relative Fsfirst", count("*.*", 0, NULL), 1);
	check("Fsfirst with folders", count("*.*", FA_DIR, NULL), 3);	/* ., .., Inside.txt */
	check("Dsetpath ..", Dsetpath(".."), 0);
	check("Fxattr", Fxattr(0, "TosDir\\inside.txt", &x), 0);
	check("Fxattr's size", x.size, 5);
	check("Fxattr's mode: a file", x.mode & 0xf000, 0x8000);
	dh = Dopendir("tosdir", 0);
	check("Dopendir", dh >= 6, 1);
	for (;;) {
		long r = Dxreaddir(sizeof(name), dh, name, &x, &xr);

		if (r != 0) {
			check("Dxreaddir ends with ENMFIL", r, ENMFIL);
			break;
		}
		if (strcmp(name + 4, "Inside.txt") == 0) {
			seen = 1;
			check("Dxreaddir's XATTR", x.size == 5 && xr == 0, 1);
		}
	}
	check("Dxreaddir found the file", seen, 1);
	check("Drewinddir", Drewinddir(dh), 0);
	check("Dreaddir after rewinding", Dreaddir(sizeof(name), dh, name), 0);
	check("Dreaddir too small", Dreaddir(5, dh, name), -64);
	check("Dclosedir", Dclosedir(dh), 0);
	check("Ddelete of a folder with a file", Ddelete("\\tmp\\tosdir"), EACCDN);
	Fdelete("\\tmp\\tosdir\\inside.txt");
	check("Ddelete", Ddelete("\\tmp\\tosdir"), 0);
	check("Dsetpath to no folder", Dsetpath("\\tmp\\tosdir"), EPTHNF);
}

static void
memory(void)
{
	long big = (long)Malloc(-1);
	char *a = Malloc(100000), *b;

	check("Malloc(-1) is megabytes", big > 16L * 1024 * 1024, 1);
	check("Malloc gives memory", a != NULL, 1);
	if (a == NULL)
		return;
	memset(a, 0x5a, 100000);
	check("Malloc's memory is the program's", a[99999], 0x5a);
	check("Mshrink smaller", Mshrink(a, 4096), 0);
	check("Mshrink larger again", Mshrink(a, 8192), 0);
	check("Mshrink's new part is zero", a[5000], 0);
	check("Mshrink past the block", Mshrink(a, 200000), EGSBF);
	check("Mfree", Mfree(a), 0);
	check("Mfree twice", Mfree(a), EIMBA);
	b = Mxalloc(5000, 3);
	check("Mxalloc gives memory", b != NULL, 1);
	check("Mshrink of the basepage", Mshrink(_base, 256), 0);
	check("Malloc(0)", (long)Malloc(0), 0);
}

static void
basepage(void)
{
	const char *e = _base->p_env;
	int found = 0;

	for (; *e; e += strlen(e) + 1)
		if (strcmp(e, "GEMX=TOS0") == 0)
			found = 1;
	check("its basepage's text is its code",
	    _base->p_tbase <= (char *)basepage && (char *)basepage < _base->p_tbase + _base->p_tlen, 1);
	check("its basepage's bss", _base->p_bbase <= (char *)&failed &&
	    (char *)&failed < _base->p_bbase + _base->p_blen + 4096, 1);
	check("its environment has GEMX=TOS0", found, 1);
	check("its command line", _base->p_cmdlin[0] == 5 && memcmp(_base->p_cmdlin + 1, " boot", 5) == 0, 1);
	check("its DTA is in its basepage", (long)Fgetdta(), (long)_base->p_cmdlin);
	check("Pgetpid is getpid", Pgetpid(), getpid());
	check("Pgetppid is getppid", Pgetppid(), getppid());
	check("Pgetuid: the first person", Pgetuid(), 1000);
}

static void
children(void)
{
	static const char env[] = "CHILD=1\0";		/* and the last NUL */
	static const char argv_env[] = "CHILD=1\0ARGV=\0child\0ARGV\0two words\0x\0";
	long pid, rc;
	int fd;

	check("Pexec 0, child's code", Pexec(0, CHILD, "\003abc", env), 7);
	pid = Pexec(100, CHILD, "\003abc", env);
	check("Pexec 100 is a pid", pid > 0, 1);
	rc = Pwaitpid(pid, 0, NULL);
	check("Pwaitpid, its pid", rc >> 16, pid);
	check("Pwaitpid, its code", rc & 0xffff, 7);
	check("Pwaitpid, no more", Pwaitpid(-1, 1, NULL), EFILNF);
	check("Pexec with ARGV=", Pexec(0, CHILD, "\177", argv_env), 9);
	check("Pexec of what is not there", Pexec(0, "\\tmp\\none", "", NULL), EFILNF);
	/* executable, not a program (in /var/tmp, on Data) */
	fd = open("/var/tmp/notprog", O_CREAT | O_WRONLY | O_TRUNC, 0755);
	write(fd, "hello\n", 6);
	close(fd);
	check("Pexec of what is no program", Pexec(0, "\\var\\tmp\\notprog", "", NULL), -66);
	unlink("/var/tmp/notprog");
	check("Pexec 3 refused", Pexec(3, CHILD, "", NULL), EINVFN);
	check("Pexec of a Linux program", Pexec(0, "/bin/test", "\0050 = 0", NULL), 0);
	check("Pexec of a Linux program, false", Pexec(0, "/bin/test", "\0050 = 1", NULL), 1);
}

static void
console(void)
{
	check("Cconws: its length", Cconws("tos0: Cconws writes\r\n"), 21);
	check("Cconout", Cconout('.'), 0);
	check("Cconos", Cconos(), -1);
	check("Cauxout", Cauxout('+'), 0);
	check("Bconout(2)", Bconout(2, '\n'), 0);
	check("Bcostat(2)", Bcostat(2), -1);
}

/* an admin may end the system, through INIT (the gate runs it last, alone) */
static void
power_off(void)
{
	check("Shutdown of no mode", Shutdown(4), EINVFN);
	check("Shutdown(3): the system powers off", Shutdown(3), 0);
}

/* N4: the cookie jar, Ssystem, Keytbl, Fselect, Fcntl */
static void
sys_calls(void)
{
	long v = 0, h, n;
	long rd, wr;
	char **kt;
	XATTR x;

	check("Ssystem(-1): it is there", Ssystem(-1, 0, 0), 0);
	check("Ssystem's OS name: GEMX", Ssystem(0, 0, 0), 0x47454d58L);
	check("_MCH: no ST hardware", Ssystem(8, 0x5f4d4348L, &v) == 0 && v == 0xffffffffL, 1);
	check("_CPU's value as the answer", Ssystem(8, 0x5f435055L, 0), 0);
	check("no such cookie", Ssystem(8, 0x58595a5aL, 0), -1);
	check("_IDT set", Ssystem(9, 0x5f494454L, 0x1100 | '.'), 0);
	check("_IDT read back", Ssystem(8, 0x5f494454L, 0), 0x1100 | '.');
	Ssystem(9, 0x5f494454L, 0x122d);
	check("another cookie may not be set", Ssystem(9, 0x5f4d4348L, 0), EACCDN);

	kt = (char **)Keytbl(-1, -1, -1);
	check("Keytbl", kt != NULL, 1);
	if (kt) {
		check("Keytbl: q unshifted", kt[0][0x10], 'q');
		check("Keytbl: Q shifted", kt[1][0x10], 'Q');
		check("Keytbl: Q with Caps Lock", kt[2][0x10], 'Q');
		check("Keytbl: 1 shifted is !", kt[1][0x02], '!');
		check("Keytbl's block is the same each time", (long)Keytbl(-1, -1, -1), (long)kt);
	}
	check("Bioskeys", Bioskeys(), 0);

	h = Fcreate("\\tmp\\select.txt", 0);
	Fwrite(h, 10, "0123456789");
	Fseek(3, h, 0);
	check("Fcntl FIONREAD: what is left to read", Fcntl(h, &n, FIONREAD) == 0 && n == 7, 1);
	check("Fcntl F_GETFL: read and write", Fcntl(h, 0, F_GETFL) & 3, 2);
	check("Fcntl F_SETFL O_NDELAY", Fcntl(h, O_NDELAY, F_SETFL), 0);
	check("Fcntl F_GETFL has it, FreeMiNT's O_NDELAY", (Fcntl(h, 0, F_GETFL) & 0x100) != 0, 1);
	check("Fcntl F_GETFD", Fcntl(h, 0, F_GETFD), 0);
	check("Finstat", Finstat(h), 7);
	rd = 1L << h;
	wr = 1L << h;
	check("Fselect: a file may be read and written", Fselect(100, &rd, &wr, NULL), 2);
	check("Fselect's masks", rd == (1L << h) && wr == (1L << h), 1);
	Fclose(h);
	Fdelete("\\tmp\\select.txt");
	rd = 1L << 40;
	check("Fselect of a closed handle", Fselect(10, &rd, NULL, NULL), EIHNDL);
	n = Tgettime();
	check("Fselect as a sleep (300 ms)", Fselect(300, NULL, NULL, NULL), 0);
	(void)n;
	(void)x;
}

/* a thread's calls while the program changes its environment, as the VDI's pointer thread in GEM.PRG: a call that is
 * not the clock's reads nothing there (each was given the local time first, TZ read: a rare crash, 2026-12-26) */
static void *
caller(void *stop)
{
	while (!__atomic_load_n((int *)stop, __ATOMIC_RELAXED))
		(void)Sremote(4, 0, 0, 0);
	return NULL;
}

static void
threads(void)
{
	int st = -1;
	pid_t pid;

	fflush(stdout);
	if ((pid = fork()) == 0) {			/* its own process: a crash is its answer */
		static int stop;
		pthread_t t;
		time_t end = time(NULL) + 5;

		if (pthread_create(&t, NULL, caller, &stop))
			_exit(1);
		while (time(NULL) < end)
			for (int k = 0; k < 1000; k++) {
				setenv("TZ", "/System/share/zoneinfo/Europe/Athens", 1);
				unsetenv("TZ");
			}
		__atomic_store_n(&stop, 1, __ATOMIC_RELAXED);
		pthread_join(t, NULL);
		_exit(0);
	}
	if (pid > 0)
		waitpid(pid, &st, 0);
	check("a thread's calls while the environment changes", st, 0);
}

static void
devices(void)
{
	check("Drvmap: one drive", Drvmap(), 1);
	check("Kbshift", Kbshift(-1) >= 0, 1);
	check("Tickcal", Tickcal(), 20);
	check("Random", Random() >= 0 && Random() <= 0xffffff, 1);
	check("Getrez", Getrez() >= 0, 1);
}

int
main(int argc, char **argv)
{
	char *slash;

	printf("tos0: GEMDOS from a GemX program\n");
	if (!realpath(argv[0], CHILD))
		snprintf(CHILD, sizeof(CHILD), "%s", argv[0]);
	slash = strrchr(CHILD, '/');
	snprintf(slash ? slash + 1 : CHILD, sizeof(CHILD) - (size_t)(slash ? slash + 1 - CHILD : 0), "child");
	if (argc > 2) {		/* "calls boot files memory ...": those parts alone */
		static const struct { const char *name; void (*fn)(void); } parts[] = {
			{ "basepage", basepage }, { "files", files }, { "cases", cases },
			{ "folders", folders }, { "memory", memory }, { "children", children },
			{ "console", console }, { "devices", devices }, { "shutdown", power_off },
			{ "system", sys_calls }, { "threads", threads },
		};
		for (int i = 2; i < argc; i++)
			for (size_t k = 0; k < sizeof(parts) / sizeof(parts[0]); k++)
				if (strcmp(argv[i], parts[k].name) == 0)
					parts[k].fn();
		printf("tos0: %d passed, %d failed\n", passed, failed);
		return failed ? 1 : 42;
	}
	basepage();		/* first: files() moves the DTA */
	files();
	cases();
	folders();
	memory();
	children();
	console();
	devices();
	sys_calls();
	threads();

	/* Setexc and Supexec, a program's own since the GEM libraries (534f17f): the vectors are kept by
	 * libtos, Supexec's routine is called as the user's */
	check("Setexc(2, -1) asks: no vector set", Setexc(2, -1L), 0);
	check("Supexec calls its routine, as the user's", Supexec(supexec_fn), 0x5ec);
	check("Supexec's routine ran once", supexec_ran, 1);

	/* what a program may not do */
	check("Super refused", Super(0), EINVFN);
	check("Ptermres refused", gemdos(0x31, 0, 0, 0, 0), EINVFN);
	check("Cconws of the kernel's memory", Cconws((char *)0xffff800000080000UL), EIMBA);
	check("Fwrite from the kernel's memory", Fwrite(1, 16, (char *)0xffff800000080000UL), EIMBA);
	check("an unknown function", gemdos(0x7fff, 0, 0, 0, 0), EINVFN);

	printf("tos0: %d passed, %d failed\n", passed, failed);
	printf(failed ? "tos0: some calls failed\n" : "tos0: every call answered\n");
	return failed ? 1 : 42;
}
