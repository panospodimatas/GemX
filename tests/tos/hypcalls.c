/*	hypcalls.c - gate tos1's program: tos.hyp's GEMDOS, BIOS and XBIOS calls from a program recompiled for
 *	Gem-X (libtos's mint.c, xbiosx.c, xbsound.c)
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	One line a check on standard output, "ok" or "FAILED"; it ends with 42 when every check passed, else
 *	1.  Run in a folder it may write (/tmp), by tests/qemu/tos1.py over SSH.
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <poll.h>
#include <unistd.h>

#include <falcon.h>
#include <mint/cookie.h>
#include <mintbind.h>
#include <osbind.h>

static int failed;

static void check(const char *what, int ok, long got)
{
	printf("%-64s %s", what, ok ? "ok" : "FAILED");
	if (!ok)
		printf(" (%ld)", got);
	printf("\n");
	fflush(stdout);
	failed |= !ok;
}

static volatile long caught, ticks, mfp_ticks;

static void on_signal(long sig)
{
	caught = sig;
}

static void on_tick(void)
{
	ticks++;
}

static void on_mfp(void)
{
	mfp_ticks++;
}

static long super_func(void)
{
	return 0x5A5A;
}

int main(void)
{
	char buf[256], buf2[256];
	short fds[2];
	long r;

	/* ---- GEMDOS: TOS's, MagiC's, the network's locks ---- */
	check("Maddalt: taken", Maddalt(0, 0) == 0, 0);
	check("Sconfig(0): MagiC's flags", Sconfig(0, 0) == 0, Sconfig(0, 0));
	check("Nversion: 1.0", Nversion() == 0x0100, Nversion());
	long h = Fcreate("hyptest.dat", 0);
	check("Fcreate", h >= 6, h);
	Fwrite((short)h, 10, "0123456789");
	check("Flock on, off", Flock((short)h, 1, 0, 5) == 0 && Flock((short)h, 0, 0, 5) == 0, 0);
	check("Frlock, Frunlock, Funlock", Frlock((short)h, 2, 3) == 0 && Frunlock((short)h, 2) == 0 && Funlock((short)h) == 0, 0);
	check("Fflush, Fsync", Fflush((short)h) == 0 && Fsync((short)h) == 0, 0);
	check("Ffchmod 0640", Ffchmod((short)h, 0640) == 0, 0);
	struct mint_stat st;
	check("Ffstat64: 10 bytes, mode 0640", Ffstat64((short)h, &st) == 0 && st.st_size == 10 && (st.st_mode & 0777) == 0640,
	      (long)st.st_size);
	long pos = 0;
	check("Fseek64 to 4", Fseek64(0, 4, (short)h, 0, &pos) == 0 && pos == 4, pos);
	Fclose((short)h);
	check("Fchmod 0600", Fchmod("hyptest.dat", 0600) == 0, 0);
	check("Fchown to its own ids", Fchown("hyptest.dat", (short)Pgetuid(), (short)Pgetgid()) == 0, 0);
	check("Fstat64", Fstat64(0, "hyptest.dat", &st) == 0 && (st.st_mode & 0777) == 0600, (long)st.st_mode);
	Fdelete("hyplink.dat");
	Fdelete("hypsym.dat");
	check("Flink", Flink("hyptest.dat", "hyplink.dat") == 0, 0);
	check("Fsymlink", Fsymlink("hyptest.dat", "hypsym.dat") == 0, 0);
	memset(buf, 0, sizeof(buf));
	r = Freadlink(sizeof(buf), buf, "hypsym.dat");
	check("Freadlink: the link's text", r == 11 && !memcmp(buf, "hyptest.dat", 11), r);
	Fdelete("hyplink.dat");
	Fdelete("hypsym.dat");
	r = Dreadlabel("/tmp", buf, sizeof(buf));
	check("Dreadlabel: a label", r == 0 && buf[0], r);
	check("Dwritelabel: refused", Dwritelabel("/tmp", "X") == -36, 0);

	/* pipes, characters, poll, scatter and gather */
	check("Fpipe", Fpipe(fds) == 0 && fds[0] >= 6 && fds[1] >= 6, fds[0]);
	check("Fputchar, Fgetchar", Fputchar(fds[1], 'Z', 0) == 1 && Fgetchar(fds[0], 0) == 'Z', 0);
	struct iovec iv[2] = { { "ab", 2 }, { "cd", 2 } };
	check("Fwritev", Fwritev(fds[1], iv, 2) == 4, 0);
	struct pollfd pf = { fds[0], POLLIN, 0 };
	check("Fpoll: something to read", Fpoll(&pf, 1, 1000) == 1 && (pf.revents & POLLIN), 0);
	char r1[2], r2[2];
	struct iovec ov[2] = { { r1, 2 }, { r2, 2 } };
	check("Freadv", Freadv(fds[0], ov, 2) == 4 && !memcmp(r1, "ab", 2) && !memcmp(r2, "cd", 2), 0);
	Fclose(fds[1]);
	check("Fgetchar at the end: MINTEOF", Fgetchar(fds[0], 0) == 0xFF1A, 0);
	Fclose(fds[0]);

	/* memory */
	void *m = (void *)Mmap(0, 65536, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	check("Mmap", (long)m > 0, (long)m);
	memset(m, 1, 65536);
	check("Maccess: its own, writable", Maccess(m, 65536, 1) == 0, 0);
	check("Munmap", Munmap(m, 65536) == 0, 0);
	check("Maccess: not mapped", Maccess((void *)8, 16, 0) == -40, 0);
	check("Mvalidate: its stack", Mvalidate(0, buf, sizeof(buf), 0) == 0, 0);

	/* folders */
	long d = Dopendir("/tmp", 0);
	check("Dopendir, Fdirfd, Ffdopendir", d > 0 && Fdirfd(d) >= 6, d);
	long d2 = Ffdopendir(Fdirfd(d));
	check("Ffdopendir: a handle of its own", d2 >= 6, d2);
	Fclose((short)d2);
	Dclosedir(d);

	/* ---- processes ---- */
	check("Pusrval", Pusrval(1234) == 0 && Pusrval(-1) == 1234, 0);
	long rus[8];
	check("Prusage", Prusage(rus) == 0, 0);
	check("Psetlimit(2, -1): asked", Psetlimit(2, -1) >= 0, 0);
	short grp[64];
	check("Pgetgroups", Pgetgroups(64, grp) >= 0, 0);
	check("Pgetauid: the user", Pgetauid() == Pgetuid(), Pgetauid());
	check("Pnice, Pgetpriority", Pnice(1) <= 0 && Pgetpriority(0, 0) >= 20, Pgetpriority(0, 0));
	int name[2] = { 1, 1 };
	unsigned long len = sizeof(buf);
	r = Psysctl(name, 2, buf, &len, 0, 0);
	check("Psysctl kern.ostype: Gem-X", r == 0 && !strcmp(buf, "Gem-X"), r);
	int ncpu = 0;
	name[0] = 6, name[1] = 3, len = sizeof(ncpu);
	check("Psysctl hw.ncpu", Psysctl(name, 2, &ncpu, &len, 0, 0) == 0 && ncpu > 0, ncpu);
	long up = 0, ld[3];
	check("Suptime", Suptime(&up, ld) == 0 && up > 0, up);
	struct timeval tv;
	check("Tgettimeofday", Tgettimeofday(&tv, NULL) == 0 && tv.tv_sec > 1700000000, (long)tv.tv_sec);

	/* signals, FreeMiNT's numbers: SIGUSR1 29 */
	check("Psignal(29, handler)", Psignal(29, (long)on_signal) == 0, 0);
	Pkill((short)Pgetpid(), 29);
	check("Pkill(self, 29): the handler, with 29", caught == 29, caught);
	check("Psigblock(1 << 29), Psigpending", Psigblock(1UL << 29) == 0 && (Pkill((short)Pgetpid(), 29), Psigpending() & (1UL << 29)), 0);
	caught = 0;
	Psigsetmask(0);
	check("Psigsetmask(0): delivered", caught == 29, caught);
	struct ot_sigaction sa = { (unsigned long)on_signal, 0, 0, 0 }, old;
	check("Psigaction(14), Tmalarm(50), Pause", Psigaction(14, &sa, &old) == 0 && Tmalarm(50) == 0 && (Pause(), caught == 14), caught);

	/* Pfork, Pwaitpid, Pmsg between them */
	PMSG msg = { 7, 9, 0 };
	long pid = Pfork();
	if (pid == 0) {
		PMSG out = { 11, 22, 0 };
		Pmsg(1, 0x48595054L, &out);	/* 'HYPT' */
		_exit(5);
	}
	r = Pmsg(0, 0x48595054L, &msg);
	check("Pfork; Pmsg: the child's message", pid > 0 && r == 0 && msg.msg1 == 11 && msg.msg2 == 22 && msg.pid == pid, r);
	long rc = Pwaitpid((short)pid, 0, NULL);
	check("Pwaitpid: its code 5", (rc & 0xffff) == 5, rc);

	/* Psemaphore */
	Psemaphore(1, 0x48595053L, 0);
	check("Psemaphore: made, let go, taken, destroyed",
	      Psemaphore(0, 0x48595053L, 0) == 0 && Psemaphore(3, 0x48595053L, 0) == 0 &&
	      Psemaphore(2, 0x48595053L, 0) == 0 && Psemaphore(2, 0x48595053L, 0) == -1 &&
	      Psemaphore(1, 0x48595053L, 0) == 0, 0);

	/* ---- sockets ---- */
	check("Fsocketpair", Fsocketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0, 0);
	struct iovec sv = { "hello", 5 };
	struct msghdr mh = { .msg_iov = &sv, .msg_iovlen = 1 };
	check("Fsendmsg", Fsendmsg(fds[0], &mh, 0) == 5, 0);
	char rb[8] = "";
	struct iovec rv = { rb, sizeof(rb) };
	struct msghdr rh = { .msg_iov = &rv, .msg_iovlen = 1 };
	check("Frecvmsg", Frecvmsg(fds[1], &rh, 0) == 5 && !memcmp(rb, "hello", 5), 0);
	Fclose(fds[0]);
	Fclose(fds[1]);
	long ls = Fsocket(AF_INET, SOCK_STREAM, 0);
	struct sockaddr_in sin = { .sin_family = AF_INET, .sin_addr.s_addr = ot_ipv4(127, 0, 0, 1) };
	int one = 1;
	check("Fsocket, Fsetsockopt", ls >= 6 && Fsetsockopt((short)ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one)) == 0, ls);
	check("Fbind, Flisten", Fbind((short)ls, &sin, sizeof(sin)) == 0 && Flisten((short)ls, 2) == 0, 0);
	unsigned long sl = sizeof(sin);
	check("Fgetsockname: a port", Fgetsockname((short)ls, &sin, &sl) == 0 && sin.sin_port != 0, 0);
	long cs = Fsocket(AF_INET, SOCK_STREAM, 0);
	check("Fconnect", Fconnect((short)cs, &sin, sizeof(sin)) == 0, 0);
	struct sockaddr_in peer;
	sl = sizeof(peer);
	long as = Faccept((short)ls, &peer, &sl);
	check("Faccept", as >= 6, as);
	sl = sizeof(peer);
	check("Fgetpeername", Fgetpeername((short)cs, &peer, &sl) == 0 && peer.sin_port == sin.sin_port, 0);
	int val = 0;
	sl = sizeof(val);
	check("Fgetsockopt SO_TYPE: a stream", Fgetsockopt((short)cs, SOL_SOCKET, SO_TYPE, &val, &sl) == 0 && val == SOCK_STREAM, val);
	check("Fsendto, Frecvfrom", Fsendto((short)cs, "xyz", 3, 0, NULL, 0) == 3 && Frecvfrom((short)as, buf, 3, 0, NULL, NULL) == 3, 0);
	check("Fshutdown", Fshutdown((short)cs, 2) == 0, 0);
	Fclose((short)cs), Fclose((short)as), Fclose((short)ls);

	/* System V IPC */
	long shm = Pshmget(IPC_PRIVATE, 4096, IPC_CREAT | 0600);
	char *sp = (char *)Pshmat(shm, 0, 0);
	check("Pshmget, Pshmat", shm >= 0 && (long)sp > 0, shm);
	strcpy(sp, "shared");
	check("Pshmdt, Pshmctl(IPC_RMID)", Pshmdt(sp) == 0 && Pshmctl(shm, IPC_RMID, NULL) == 0, 0);
	long sem = Psemget(IPC_PRIVATE, 1, IPC_CREAT | 0600);
	struct sembuf sb = { 0, 1, 0 };
	check("Psemget, Psemop, Psemctl", sem >= 0 && Psemop(sem, &sb, 1) == 0 && Psemctl(sem, 0, GETVAL, 0) == 1 &&
	      Psemctl(sem, 0, IPC_RMID, 0) == 0, sem);
	long q = Pmsgget(IPC_PRIVATE, IPC_CREAT | 0600);
	struct { long type; char text[8]; } qm = { 3, "queued" }, qr;
	check("Pmsgget, Pmsgsnd, Pmsgrcv, Pmsgctl", q >= 0 && Pmsgsnd(q, &qm, 7, 0) == 0 && Pmsgrcv(q, &qr, 8, 3, 0) == 7 &&
	      !strcmp(qr.text, "queued") && Pmsgctl(q, IPC_RMID, NULL) == 0, q);

	/* ---- the BIOS ---- */
	struct { void *mfl, *mal, *rover; } mpb;
	check("Getmpb: a free block", Getmpb(&mpb) == 0 && mpb.mfl != NULL, 0);
	check("Rwabs: no BIOS disk", Rwabs(0, buf, 1, 0, 0) == -2, 0);
	check("Setexc(0x100): etv_timer", Setexc(0x100, (long)on_tick) == 0, 0);
	usleep(300000);
	check("etv_timer called at 50 Hz", ticks >= 8 && ticks <= 30, ticks);
	Setexc(0x100, 0);

	/* ---- the XBIOS ---- */
	unsigned short pal[16];
	for (int i = 0; i < 16; i++)
		pal[i] = (unsigned short)(i * 0x111 & 0x777);
	Setpalette(pal);
	check("Setpalette, Setcolor(-1) asks", Setcolor(5, -1) == (5 * 0x111 & 0x777), Setcolor(5, -1));
	check("Supexec: the routine's answer", Supexec(super_func) == 0x5A5A, 0);
	unsigned char boot[512];
	memset(boot, 0, sizeof(boot));
	Protobt(boot, 0x123456, 3, 1);
	unsigned short sum = 0;
	for (int i = 0; i < 512; i += 2)
		sum = (unsigned short)(sum + (boot[i] << 8 | boot[i + 1]));
	check("Protobt: executable, its serial, a double-sided BPB", sum == 0x1234 && boot[8] == 0x56 && boot[26] == 2, sum);
	unsigned char nv[4] = { 1, 2, 3, 4 }, nr[4] = { 0 };
	check("NVMaccess: written, read back", NVMaccess(1, 10, 4, nv) == 0 && NVMaccess(0, 10, 4, nr) == 0 && !memcmp(nv, nr, 4), 0);
	check("Xbtimer: timer A at 100 Hz", Xbtimer(0, 7, 123, on_mfp) == 0, 0);
	usleep(300000);
	Xbtimer(0, 0, 0, NULL);
	check("Xbtimer: its routine called", mfp_ticks >= 15 && mfp_ticks <= 60, mfp_ticks);
	check("Floprd: no floppy", Floprd(buf, 0, 0, 1, 0, 0, 1) == -2, 0);
	check("DMAread: no ACSI", DMAread(0, 1, buf, 0) == -15, 0);
	check("Bconmap(-1): AUX 6", Bconmap(-1) == 6, 0);
	check("Iorec, Kbdvbase", Iorec(0) != NULL && Kbdvbase() != NULL, 0);
	check("Blitmode: no blitter", Blitmode(-1) == 0, 0);
	check("VgetMonitor: VGA", VgetMonitor() == 2, 0);
	check("VsetMode(-1): the Falcon's default", VsetMode(-1) == 0x3a, VsetMode(-1));
	check("VgetSize(VGA 640x480x16)", VgetSize(0x3a) == 153600, VgetSize(0x3a));
	long rgb[2] = { 0x112233, 0x445566 }, rgb2[2];
	check("VsetRGB, VgetRGB", VsetRGB(20, 2, rgb) == 0 && VgetRGB(20, 2, rgb2) == 0 && rgb2[1] == 0x445566, 0);
	short tp[2] = { 0x123, 0x456 }, tp2[2];
	check("EsetPalette, EgetPalette", EsetPalette(30, 2, tp) == 0 && EgetPalette(30, 2, tp2) == 0 && tp2[1] == 0x456, 0);
	check("EsetShift, EgetShift", (EsetShift(0x400), EgetShift() == 0x400), 0);
	check("Giaccess: register 0 written, read", (Giaccess(0x55, 0x80), Giaccess(0, 0) == 0x55), Giaccess(0, 0));
	/* a tone on channel A for a second, then silence and the end */
	static const unsigned char tune[] = { 0, 0x40, 1, 0, 7, 0xfe, 8, 10, 0x82, 50, 8, 0, 0x82, 0 };
	Dosound(tune);
	check("Dosound(-1): its list running", Dosound(-1) != 0, Dosound(-1));
	check("Locksnd, Unlocksnd", locksnd() == 1 && locksnd() == -129 && unlocksnd() == 0, 0);
	check("Soundcmd(6, 0x8000): the prescale 3", soundcmd(6, (short)0x8000) == 3, 0);
	long bp[4];
	check("Buffptr", buffptr(bp) == 0, 0);

	long ck;
	check("Getcookie _MCH", Getcookie(C__MCH, &ck) == C_FOUND, 0);
	Fdelete("hyptest.dat");
	printf("%s\n", failed ? "hypcalls: FAILED" : "hypcalls: every check ok");
	return failed ? 1 : 42;
}
