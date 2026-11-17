/*	aesxtest.c - gate gemlib0's AES dialects program: MagiC's, GEM/3's, GEM/4's, GEM/XM's, FreeGEM's,
 *	XaAES's and Geneva's calls from a program recompiled for Gem-X (libaes's aesx.c), and MagiC's editor
 *	object by MagiC's numbers
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	Run under GEM.PRG /X; one line a check; ends with 42 when every check passed.
 */
#include <stdio.h>
#include <string.h>

#include <aes.h>

static int failed;

static void check(const char *what, int ok, long got)
{
	printf("AESX: %-60s %s", what, ok ? "ok" : "FAILED");
	if (!ok)
		printf(" (%ld)", got);
	printf("\n");
	fflush(stdout);
	failed |= !ok;
}

int main(void)
{
	char buf[256];
	short a, b, c, d, e;
	uint32_t disk = 0, hard = 0;

	check("appl_init", appl_init() >= 0, 0);

	/* MagiC's system calls: nothing replaced */
	void *disp = (void *)1, *err = (void *)1;
	sys_set_getdisp(&disp, &err);
	check("sys_set_getdisp: no dispatcher to give", disp == NULL && err == NULL, 0);
	check("sys_set_setfn: refused", sys_set_setfn(1, NULL) == 0, 0);

	/* GEM/4's drive vectors */
	check("appl_xbvget: C:", appl_xbvget(&disk, &hard) == 1 && (disk & 4) && (hard & 4), (long)disk);
	check("appl_xbvset, appl_xbvget", appl_xbvset(0x0c, 0x04) == 1 && appl_xbvget(&disk, &hard) && disk == 0x0c, (long)disk);
	appl_xbvset(4, 4);
	check("appl_search still answers (opcode 18 shared)", appl_search(0, buf, &a, &b) >= 0, 0);

	/* GEM/3's step calculation (opcode 130, shared with appl_getinfo) */
	check("xgrf_stepcalc", xgrf_stepcalc(10, 10, 100, 100, 50, 50, &a, &b, &c, &d, &e) == 1 && c == 5, c);
	short o1, o2, o3, o4;
	check("appl_getinfo still answers (opcode 130)", appl_getinfo(0, &o1, &o2, &o3, &o4) == 1, 0);

	/* FreeGEM's properties and shell */
	check("prop_put", prop_put("AESXTEST", "colour", "blue", 0) == 1, 0);
	memset(buf, 0, sizeof(buf));
	check("prop_get: blue", prop_get("AESXTEST", "colour", buf, sizeof(buf), 0) == 1 && !strcmp(buf, "blue"), 0);
	check("prop_del, prop_get: gone", prop_del("AESXTEST", "colour", 0) == 1 &&
	      prop_get("AESXTEST", "colour", buf, sizeof(buf), 0) == 0, 0);
	check("prop_gui_set, prop_gui_get", prop_gui_set(3, 7) == 0 && prop_gui_get(3) == 7, prop_gui_get(3));
	check("xshl_getshell: the Desktop", xshl_getshell(buf) == 1 && strstr(buf, "Desktop") != NULL, 0);
	check("xapp_getinfo: appl_getinfo's", xapp_getinfo(0, &o1, &o2, &o3, &o4) == 1, 0);

	/* XaAES's */
	check("appl_options: nothing set", appl_options(0, 0, 0, 0, 0, &a, &b, &c, &d) == 1 && a == 0, a);
	check("xa_shutdown: refused", xa_shutdown() == 0, 0);

	/* Geneva's */
	x_sprintf(buf, "%d-%s", 42, "geneva");
	check("x_sprintf", !strcmp(buf, "42-geneva"), 0);
	int n = 0;
	x_sscanf("17", "%d", &n);
	check("x_sscanf", n == 17, n);
	void *m = NULL;
	x_malloc(&m, 100);
	check("x_malloc, x_realloc, x_mfree", m && x_realloc(&m, 200) == 0 && x_mfree(m) == 0, 0);
	short wh = x_wind_create(NAME | MOVER | CLOSER, 0, 100, 100, 300, 200);
	check("x_wind_create", wh > 0, wh);
	wind_open(wh, 100, 100, 300, 200);
	check("wind_apfind: this program's window", wind_apfind(150, 150) == gl_apid, wind_apfind(150, 150));
	check("x_wind_calc", x_wind_calc(1, NAME | MOVER | CLOSER, 0, 100, 100, 300, 200, &a, &b, &c, &d) == 1 && c > 0, c);
	check("wind_draw", wind_draw(wh, 0) >= 0, 0);
	wind_close(wh);
	wind_delete(wh);

	/* MagiC's editor object, by MagiC's numbers: dirty 7, the selection 8, scroll info 9, position 5 */
	XEDITINFO *ed = edit_create();
	OBJECT tree[1];
	memset(tree, 0, sizeof(tree));
	tree[0].ob_type = G_EDIT, tree[0].ob_next = tree[0].ob_head = tree[0].ob_tail = -1;
	tree[0].ob_flags = LASTOB, tree[0].ob_width = 200, tree[0].ob_height = 100;
	tree[0].ob_spec.index = (long)ed;
	char text[64] = "one\ntwo\nthree";
	edit_set_buf(tree, 0, text, sizeof(text));
	edit_set_dirty(tree, 0, 1);
	check("edit_set_dirty, edit_get_dirty (7)", edit_get_dirty(tree, 0) == 1, edit_get_dirty(tree, 0));
	long lines = 0, ys = -1;
	short yvis = 0;
	edit_get_scrollinfo(tree, 0, &lines, &ys, &yvis, NULL, NULL, NULL, NULL);
	check("edit_get_scrollinfo (9): three lines", lines == 3 && ys == 0, lines);
	edit_set_pos(tree, 0, 0, 1, NULL, text + 5, 0, 0);
	short xs = -1, cx = 0, cy = 0;
	long yscr = -1;
	char *cys = NULL, *cur = NULL;
	edit_get_pos(tree, 0, &xs, &yscr, &cys, &cur, &cx, &cy);
	check("edit_set_pos, edit_get_pos (5)", yscr == 1 && cur == text + 5 && cys == text + 4, yscr);
	check("edit_scroll (9)", edit_scroll(tree, 0, 0, 1, 0) == 1, 0);
	edit_delete(ed);

	appl_exit();
	printf("AESX: %s\n", failed ? "FAILED" : "every check ok");
	return failed ? 1 : 42;
}
