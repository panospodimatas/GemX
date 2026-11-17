/* aesx.c - the AES's other dialects: MagiC's system calls, GEM/3's and GEM/4's, GEM/XM's processes,
 * FreeGEM's properties and shell, ViewMAX's, N.AES's, MyAES's, MultiGEM's, XaAES's and Geneva's
 * (tos.hyp coverage)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each call two ways, as the rest of the AES: its C binding (a program recompiled for Gem-X) fills a
 * parameter block and calls aes(); aes() gives the opcodes it does not answer itself to aesx() (GEM68's
 * Atari programs, a binding's arrays).  They are built on the AES's own calls: windows, forms, the scrap,
 * the shell, the programs' list.  What a dialect's call did inside its own AES's kernel -- MagiC's
 * dispatcher and window-frame hooks, XaAES's client bookkeeping -- answers as that AES did when the
 * thing asked for is not there: nothing changed, the old value 0 or NULL.
 *
 * Where two dialects gave one opcode two meanings, the parameter block's counts tell them apart: 68
 * GEM/XM's proc_shrink (an address) or MyAES's graf_vmem; 130 appl_getinfo (one word) or GEM/3's
 * xgrf_stepcalc (six); 131 GEM/3's xgrf_2box (nine words) or MyAES's appl_getcicon; 135 MagiC's
 * form_popup (two words) or xfrm_popup.
 *
 * FreeGEM's properties are ~/.config/gemx/GEM.CFG's lines "program.section=value"; its shell's name the
 * file's "shell=" line.  XaAES's shutdown (opcode 253) is refused: a system's shutdown is INIT's, asked
 * through shel_write.
 */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <aes.h>
#include <vdi.h>
#include "aes_int.h"

/* ---- a binding's call ------------------------------------------------------------------------------- */

static short xcall(short op, short nin, short *in, short nout, short *out, short nai, void **ai, void **ao)
{
	short control[5] = { op, nin, nout, nai, ao ? 1 : 0 };
	static short dummy[16];
	static void *dai[8], *dao[4];
	AESPB pb = { control, _GemParBlk_global, in ? in : dummy, out ? out : dummy, ai ? ai : dai, ao ? ao : dao };
	aes(&pb);
	return out ? out[0] : dummy[0];
}

/* ---- FreeGEM's properties: ~/.config/gemx/GEM.CFG ---------------------------------------------------- */

static void cfg_path(char *p, size_t n)
{
	const char *home = getenv("HOME");
	snprintf(p, n, "%s/.config/gemx", home ? home : "/tmp");
	mkdir(p, 0700);
	snprintf(p, n, "%s/.config/gemx/GEM.CFG", home ? home : "/tmp");
}

/* the value of key in the file, into buf; 0 found, -1 not */
static int cfg_get(const char *key, char *buf, size_t len)
{
	char path[512], line[1024];
	size_t kl = strlen(key);
	FILE *f;
	int r = -1;

	cfg_path(path, sizeof(path));
	if (!(f = fopen(path, "r")))
		return -1;
	while (fgets(line, sizeof(line), f))
		if (!strncmp(line, key, kl) && line[kl] == '=') {
			line[strcspn(line, "\r\n")] = 0;
			snprintf(buf, len, "%s", line + kl + 1);
			r = 0;
			break;
		}
	fclose(f);
	return r;
}

/* key set to value (NULL: removed) */
static int cfg_put(const char *key, const char *value)
{
	char path[512], tmp[520], line[1024];
	size_t kl = strlen(key);
	FILE *f, *o;
	int found = 0;

	cfg_path(path, sizeof(path));
	snprintf(tmp, sizeof(tmp), "%s.new", path);
	if (!(o = fopen(tmp, "w")))
		return -1;
	if ((f = fopen(path, "r"))) {
		while (fgets(line, sizeof(line), f)) {
			if (!strncmp(line, key, kl) && line[kl] == '=') {
				found = 1;
				if (value)
					fprintf(o, "%s=%s\n", key, value);
				continue;
			}
			fputs(line, o);
		}
		fclose(f);
	}
	if (!found && value)
		fprintf(o, "%s=%s\n", key, value);
	fclose(o);
	return rename(tmp, path) ? -1 : found || value ? 0 : -1;
}

static void prop_key(char *key, size_t n, const char *program, const char *section)
{
	snprintf(key, n, "%s.%s", program && *program ? program : "GEM", section ? section : "");
}

/* ---- the dispatcher: aes()'s opcodes beyond its own ---------------------------------------------------- */

static void *(*getinfo_hook)(void);
static long bvdisk = 1L << 2, bvhard = 1L << 2;	/* C: (Gem-X's one drive) */
static short gui[16];				/* prop_gui_get/set's options */

void aesx(AESPB *pb)
{
	short *c = pb->control, *in = pb->intin, *io = pb->intout, op = c[0];
	void **ai = pb->addrin, **ao = pb->addrout;
	short x, y, w, h;
	char key[512];

	switch (op) {
	case 0:				/* MagiC's sys_set(sub, ...) */
		switch (in[0]) {
		case 0:			/* sys_set_getdisp: its object dispatcher -- none to give */
			if (ai[0]) *(void **)ai[0] = NULL;
			if (ai[1]) *(void **)ai[1] = NULL;
			io[0] = 0;
			break;
		case 1:			/* sys_set_getfn(fn): an AES function's address -- none */
			ao[0] = NULL, c[4] = 1, io[0] = 0;
			break;
		case 2:			/* sys_set_setfn(fn, f): not replaced */
			io[0] = 0;
			break;
		case 3:			/* sys_set_appl_getinfo(f): kept; the old */
			ao[0] = (void *)getinfo_hook, c[4] = 1;
			getinfo_hook = (void *(*)(void))ai[0];
			io[0] = 1;
			break;
		case 4:			/* sys_set_editob(f): the editor object stays the AES's */
			ao[0] = NULL, c[4] = 1, io[0] = 0;
			break;
		case 5:			/* sys_recalc_cicon_colours: the colour icons follow the palette already */
			ao[0] = NULL, c[4] = 1, io[0] = 1;
			break;
		case 6:			/* sys_set_winframe_manager: the window frames stay GEM.PRG's */
			io[0] = 0;
			break;
		default:
			io[0] = 0;
		}
		break;
	case 18:			/* GEM/4's appl_xbvget/xbvset(mode; longs): the drives' bit vectors */
		if (in[0] == 0) {
			LONG_TO(io, 1, bvdisk);
			LONG_TO(io, 3, bvhard);
			c[2] = 5;
		} else {
			bvdisk = LONG_AT(in, 1), bvhard = LONG_AT(in, 3);
		}
		io[0] = 1;
		break;
	case 60:			/* GEM/XM's proc_create(address, size, swap, gem; num): no memory images */
		io[0] = 0, io[1] = -1, c[2] = 2;
		break;
	case 61:			/* proc_run(pid, graphical, options; command, tail): the program started */
		io[0] = shel_write(1, in[1], 0, ai[0], ai[1]) > 0;
		break;
	case 62:			/* proc_delete(pid): the program ended */
		io[0] = appl_control(in[0], 1, NULL) >= 0;
		break;
	case 63: {			/* proc_info(pid; ...): what is known of a program */
		char name[16];
		short type, id = -1, mode = 0;
		io[0] = 0;
		while (appl_search(mode, name, &type, &id)) {
			if (id == in[0]) {
				io[0] = 1, io[1] = 0, io[2] = (type & 2) != 0;
				break;
			}
			mode = 1;
		}
		c[2] = 3;
		break;
	}
	case 64: {			/* proc_malloc(size (long); ret_size): memory, the program's */
		long size = LONG_AT(in, 0);
		ao[0] = malloc((size_t)(size > 0 ? size : 1)), c[4] = 1;
		LONG_TO(io, 1, ao[0] ? size : 0);
		io[0] = ao[0] != NULL, c[2] = 3;
		break;
	}
	case 65:			/* proc_mfree(id): Mfree's, nothing kept by number */
		io[0] = 1;
		break;
	case 66:			/* proc_switch(pid): that program on top */
		io[0] = appl_control(in[0], 12 /* APC_TOP */, NULL) >= 0;
		break;
	case 67:			/* proc_setblock(pid) */
		io[0] = 1;
		break;
	case 68:
		if (c[3] >= 1) {	/* GEM/XM's proc_shrink(pid, swap; address, size) */
			if (ai[1])
				*(long *)ai[1] = LONG_AT(in, 2);
			io[0] = 1;
		} else {		/* MyAES's graf_vmem: the screen's memory -- GEM.PRG's, not a program's */
			io[0] = 0;
		}
		break;
	case 69: {			/* N.AES's graf_multirubber(x, y, minw, minh; rects): a rubber box */
		short lw, lh;
		io[0] = graf_rubberbox(in[0], in[1], in[2], in[3], &lw, &lh);
		io[1] = lw, io[2] = lh, c[2] = 3;
		break;
	}
	case 99:			/* N.AES's wind_draw(handle, start): its work area drawn again */
		if (wind_get(in[0], WF_WORKXYWH, &x, &y, &w, &h))
			io[0] = form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
		else
			io[0] = 0;
		break;
	case 119: {			/* MultiGEM's wind_apfind(x, y): the program whose window is there */
		short hd = wind_find(in[0], in[1]), owner = -1, d1, d2, d3;
		if (hd > 0 && wind_get(hd, WF_OWNER, &owner, &d1, &d2, &d3))
			io[0] = owner;
		else
			io[0] = -1;
		break;
	}
	case 128:			/* N.AES's shel_help(mode; file, key): no help viewer (ST-Guide) here */
		io[0] = 0;
		break;
	case 130: {			/* GEM/3's xgrf_stepcalc(orgw, orgh, xc, yc, w, h) -> cx, cy, cnt, xstep, ystep */
		short cnt = 5;
		io[1] = (short)(in[2] + (in[4] - in[0]) / 2), io[2] = (short)(in[3] + (in[5] - in[1]) / 2);
		io[3] = cnt, io[4] = (short)((in[4] - in[0]) / (2 * cnt)), io[5] = (short)((in[5] - in[1]) / (2 * cnt));
		io[0] = 1, c[2] = 6;
		break;
	}
	case 131:
		if (c[1] >= 9) {	/* GEM/3's xgrf_2box(...): the growing boxes, drawn by graf_growbox's code */
			io[0] = graf_growbox(in[0], in[1], in[2], in[3], in[0] - in[5] * in[6],
					     in[1] - in[5] * in[7], in[2] + 2 * in[5] * in[6], in[3] + 2 * in[5] * in[7]);
		} else {		/* MyAES's appl_getcicon(type, size; name, w, h, data): no icons by program */
			io[0] = 0;
		}
		break;
	case 132:			/* ViewMAX's xgrf_color(color, fg, bg, style, pattern): the desktop's look, kept */
		io[0] = 1;
		break;
	case 133:			/* ViewMAX's xgrf_dtimage(image): the desktop picture is the Desktop's */
		io[0] = 0;
		break;
	case 135: {			/* MagiC's xfrm_popup(x, y, first, last, nlines; tree, init, param, lastpos) */
		void (*init)(OBJECT *, short, short, void *) = (void (*)(OBJECT *, short, short, void *))ai[1];
		if (init)
			init((OBJECT *)ai[0], 0, in[4], ai[2]);
		io[0] = form_popup((OBJECT *)ai[0], in[0], in[1]);
		if (ai[3])
			*(short *)ai[3] = 0;
		break;
	}
	case 137:			/* XaAES's appl_options(mode, opts[4]) -> opts[4]: none set */
		io[0] = 1, io[1] = io[2] = io[3] = io[4] = 0, c[2] = 5;
		break;
	case 140:			/* XaAES's objc_data(obj, mode; tree, data): an object's ob_spec */
		if (ai[0] && ai[1]) {
			OBJECT *t = (OBJECT *)ai[0];
			if (in[1] == 0)
				*(void **)ai[1] = (void *)t[in[0]].ob_spec.free_string;
			else
				t[in[0]].ob_spec.free_string = *(char **)ai[1];
			io[0] = 1;
		} else
			io[0] = 0;
		break;
	case 250: case 251: case 252: case 254: case 255: case 256:	/* XaAES's own kernel's calls: done */
		io[0] = 1;
		break;
	case 253:			/* XaAES's shutdown: refused (INIT's, through shel_write) */
		io[0] = 0;
		break;
	case 260:			/* XaAES's appl_pipe: the AES's messages come by appl_read, no pipe */
		io[0] = -1;
		break;
	case 1010:			/* FreeGEM's prop_get(buflen, options; program, section, buffer) */
		prop_key(key, sizeof(key), ai[0], ai[1]);
		io[0] = cfg_get(key, ai[2], (size_t)(in[0] > 0 ? in[0] : 1)) ? 0 : 1;
		break;
	case 1011:			/* prop_put(options; program, section, buffer) */
		prop_key(key, sizeof(key), ai[0], ai[1]);
		io[0] = cfg_put(key, ai[2]) ? 0 : 1;
		break;
	case 1012:			/* prop_del(options; program, section) */
		prop_key(key, sizeof(key), ai[0], ai[1]);
		io[0] = cfg_put(key, NULL) ? 0 : 1;
		break;
	case 1013:			/* prop_gui_get(option) */
		io[0] = in[0] >= 0 && in[0] < 16 ? gui[in[0]] : 0;
		break;
	case 1014:			/* prop_gui_set(option, value): the old */
		if (in[0] >= 0 && in[0] < 16) {
			io[0] = gui[in[0]];
			gui[in[0]] = in[1];
		} else
			io[0] = 0;
		break;
	case 1020: {			/* FreeGEM's xapp_getinfo(type) -> four words: appl_getinfo's */
		short o1, o2, o3, o4;
		io[0] = appl_getinfo(in[0], &o1, &o2, &o3, &o4);
		io[1] = o1, io[2] = o2, io[3] = o3, io[4] = o4, c[2] = 5;
		break;
	}
	case 1030:			/* xshl_getshell(; shell) */
		if (cfg_get("shell", ai[0], 128))
			strcpy(ai[0], "/System/GEM/libexec/Desktop.gbx/Desktop.prg");
		io[0] = 1;
		break;
	case 1031:			/* xshl_setshell(; shell) */
		io[0] = cfg_put("shell", ai[0]) ? 0 : 1;
		break;
	default:
		if (op >= 0x7100 && op <= 0x7185)
			aesx_geneva(pb);	/* Geneva's x_ calls */
		else
			io[0] = 0;
	}
}

/* ---- Geneva's x_ calls (opcodes 0x7100 ..): on the AES's own --------------------------------------------- */

static short app_flags[64];

void aesx_geneva(AESPB *pb)
{
	short *c = pb->control, *in = pb->intin, *io = pb->intout;
	void **ai = pb->addrin;
	short x, y, w, h;

	io[0] = 1;
	switch (pb->control[0]) {
	case 0x7100:			/* x_appl_flags(getset, index; flags): a program's flags, kept */
		if (in[1] >= 0 && in[1] < 64 && ai[0]) {
			if (in[0])
				app_flags[in[1]] = *(short *)ai[0];
			else
				*(short *)ai[0] = app_flags[in[1]];
		}
		break;
	case 0x7101:			/* x_appl_font(getset, zero; info): the system font, 1 at 10 points */
		if (!in[0] && ai[0]) {
			short *f = ai[0];
			f[0] = 1, f[1] = 10, f[2] = 0;
		}
		break;
	case 0x7102:			/* x_appl_sleep(id, sleep): asleep is hidden (MagiC's appl_control) */
		io[0] = appl_control(in[0], in[1] ? 10 /* APC_HIDE */ : 11 /* APC_SHOW */, NULL) >= 0;
		break;
	case 0x7103:			/* x_appl_term(apid, retrn, set_me): ended */
		io[0] = appl_control(in[0], 1, NULL) >= 0;
		break;
	case 0x7110:			/* x_form_center(; tree, x, y, w, h): form_center, the shadow's room kept */
		io[0] = form_center(ai[0], &x, &y, &w, &h);
		if (ai[1]) *(short *)ai[1] = x;
		if (ai[2]) *(short *)ai[2] = y;
		if (ai[3]) *(short *)ai[3] = w;
		if (ai[4]) *(short *)ai[4] = h;
		break;
	case 0x7111: {			/* x_form_error(errnum; fmt): the error's alert, the format its words */
		char msg[300];
		snprintf(msg, sizeof(msg), "[1][%s|(%d)][ OK ]", ai[0] ? (char *)ai[0] : "Error", in[0]);
		io[0] = form_alert(1, msg);
		break;
	}
	case 0x7112:			/* x_form_filename(obj, to_from; tree, string): a file's name in a field */
		if (ai[0] && ai[1]) {
			OBJECT *t = ai[0];
			TEDINFO *te = t[in[0]].ob_spec.tedinfo;
			if (in[1])
				snprintf(te->te_ptext, (size_t)(te->te_txtlen > 0 ? te->te_txtlen : 1), "%s", (char *)ai[1]);
			else
				strcpy(ai[1], te->te_ptext);
		}
		break;
	case 0x7113: {			/* x_form_mouse(x, y, clicks; tree, edit, next, idx): form_button's */
		short next = 0, obj = objc_find(ai[0], 0, 8, in[0], in[1]);
		io[0] = obj >= 0 ? form_button(ai[0], obj, in[2], &next) : 1;
		if (ai[2]) *(short *)ai[2] = next;
		break;
	}
	case 0x7120: {			/* x_fsel_input(pathlen, sels; inpath, files, exbutton, label): one file */
		char file[256] = "";
		short button = 0;
		io[0] = fsel_exinput(ai[0], file, &button, ai[3]);
		if (ai[1])
			strcpy(ai[1], file), ((char *)ai[1])[strlen(file) + 1] = 0;
		if (ai[2]) *(short *)ai[2] = button;
		break;
	}
	case 0x7130: {			/* x_graf_blit(; source, dest): a part of the screen copied */
		GRECT *s = ai[0], *d = ai[1];
		short pxy[8], vh = graf_handle(&x, &y, &w, &h);
		MFDB scr = { 0 };
		if (!s || !d) { io[0] = 0; break; }
		pxy[0] = s->g_x, pxy[1] = s->g_y, pxy[2] = s->g_x + s->g_w - 1, pxy[3] = s->g_y + s->g_h - 1;
		pxy[4] = d->g_x, pxy[5] = d->g_y, pxy[6] = d->g_x + s->g_w - 1, pxy[7] = d->g_y + s->g_h - 1;
		graf_mouse(256, NULL);
		vro_cpyfm(vh, 3, pxy, &scr, &scr);
		graf_mouse(257, NULL);
		break;
	}
	case 0x7131: {			/* x_graf_rubberbox(minw, minh, maxw, maxh, snap, lag; area, outer) */
		GRECT *a = ai[0];
		short lw, lh;
		if (!a) { io[0] = 0; break; }
		io[0] = graf_rubberbox(a->g_x, a->g_y, in[0], in[1], &lw, &lh);
		a->g_w = in[2] > 0 && lw > in[2] ? in[2] : lw;
		a->g_h = in[3] > 0 && lh > in[3] ? in[3] : lh;
		break;
	}
	case 0x7132:			/* x_graf_rast2rez(plane_len, old_planes, devspef; src, mfdb): vr_trnfm's */
		if (ai[0] && ai[1]) {
			MFDB src = *(MFDB *)ai[1];
			src.fd_addr = ai[0], src.fd_stand = 1;
			vr_trnfm(graf_handle(&x, &y, &w, &h), &src, ai[1]);
		}
		break;
	case 0x7140:			/* x_objc_edit(edit_obj, key, shift, mode; tree, idx): objc_edit's */
		if (ai[0] && ai[1]) {
			short idx = *(short *)ai[1];
			io[0] = objc_edit(ai[0], in[0], in[1], &idx, in[3]);
			*(short *)ai[1] = idx;
		}
		break;
	case 0x7150: {			/* x_wdial_draw(handle, start, depth): the window's dialog drawn again */
		short d1, d2, d3;
		if (wind_get(in[0], WF_WORKXYWH, &x, &y, &w, &h))
			io[0] = form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
		(void)d1, (void)d2, (void)d3;
		break;
	}
	case 0x7151:			/* x_wdial_change(handle, object, newstate): its window's dialog redrawn */
		if (wind_get(in[0], WF_WORKXYWH, &x, &y, &w, &h))
			io[0] = form_dial(FMD_FINISH, 0, 0, 0, 0, x, y, w, h);
		break;
	case 0x7152:			/* x_wind_tree(mode; wtree): a window's toolbar (WF_TOOLBAR's) */
		if (ai[0]) {
			struct { short handle, flag, dummy; OBJECT *tree; } *wt = ai[0];
			if (in[0])
				io[0] = wind_set(wt->handle, 30 /* WF_TOOLBAR */, (short)((uintptr_t)wt->tree >> 16),
						 (short)(uintptr_t)wt->tree, 0, 0);
		}
		break;
	case 0x7153:			/* x_wind_create(kind, xkind, x, y, w, h): wind_create's */
		io[0] = wind_create(in[0], in[2], in[3], in[4], in[5]);
		break;
	case 0x7154: {			/* x_wind_calc(type, kind, xkind, x, y, w, h) -> x, y, w, h */
		short ox, oy, ow, oh;
		io[0] = wind_calc(in[0], in[1], in[3], in[4], in[5], in[6], &ox, &oy, &ow, &oh);
		io[1] = ox, io[2] = oy, io[3] = ow, io[4] = oh, c[2] = 5;
		break;
	}
	case 0x7160:			/* x_scrp_get(delete; path): the scrap's folder */
		io[0] = scrp_read(ai[0]);
		break;
	case 0x7180:			/* x_settings(getset, length; user): no Geneva settings to keep */
		io[0] = 0;
		break;
	case 0x7181:			/* x_shel_get(mode, length; buf): shel_get's */
		io[0] = shel_get(ai[0], in[1]);
		break;
	case 0x7182:			/* x_shel_put(mode; buf) */
		io[0] = shel_put(ai[0], (short)strlen(ai[0] ? ai[0] : ""));
		break;
	case 0x7185:			/* x_help(sensitive; topic, file): no help viewer */
		io[0] = 0;
		break;
	default:
		io[0] = 0;
	}
	(void)c;
}

/* ---- the C bindings ----------------------------------------------------------------------------------- */

void sys_set_getdisp(void **disp_addr, void **disp_err)
{
	short in[1] = { 0 }, o[1];
	void *ai[2] = { disp_addr, disp_err };
	xcall(0, 1, in, 1, o, 2, ai, NULL);
}

void *sys_set_getfn(short fn)
{
	short in[2] = { 1, fn }, o[1];
	void *ao[1] = { NULL };
	xcall(0, 2, in, 1, o, 0, NULL, ao);
	return ao[0];
}

short sys_set_setfn(short fn, void *f)
{
	short in[2] = { 2, fn }, o[1];
	void *ai[1] = { f };
	return xcall(0, 2, in, 1, o, 1, ai, NULL);
}

void *sys_set_appl_getinfo(void *f)
{
	short in[1] = { 3 }, o[1];
	void *ai[1] = { f }, *ao[1] = { NULL };
	xcall(0, 1, in, 1, o, 1, ai, ao);
	return ao[0];
}

void *sys_set_editob(short (*editob)(PARMBLK *pb))
{
	short in[1] = { 4 }, o[1];
	void *ai[1] = { (void *)editob }, *ao[1] = { NULL };
	xcall(0, 1, in, 1, o, 1, ai, ao);
	return ao[0];
}

void *sys_recalc_cicon_colours(unsigned short colour_values[3 * 256])
{
	short in[1] = { 5 }, o[1];
	void *ai[1] = { colour_values }, *ao[1] = { NULL };
	xcall(0, 1, in, 1, o, 1, ai, ao);
	return ao[0];
}

short sys_set_winframe_manager(void *old_wfh, void *new_wfh, void **set)
{
	short in[1] = { 6 }, o[1];
	void *ai[3] = { old_wfh, new_wfh, set };
	return xcall(0, 1, in, 1, o, 3, ai, NULL);
}

short appl_xbvget(uint32_t *bvdisk_, uint32_t *bvhard_)
{
	short in[1] = { 0 }, o[5] = { 0 };
	xcall(18, 1, in, 5, o, 0, NULL, NULL);
	if (bvdisk_) *bvdisk_ = (uint32_t)LONG_AT(o, 1);
	if (bvhard_) *bvhard_ = (uint32_t)LONG_AT(o, 3);
	return o[0];
}

short appl_xbvset(uint32_t bvdisk_, uint32_t bvhard_)
{
	short in[5] = { 1 }, o[1];
	LONG_TO(in, 1, (long)bvdisk_);
	LONG_TO(in, 3, (long)bvhard_);
	return xcall(18, 5, in, 1, o, 0, NULL, NULL);
}

short proc_create(void *address, int32_t size, short is_swap, short is_gem, short *num)
{
	short in[4] = { 0, 0, is_swap, is_gem }, o[2] = { 0 };
	void *ai[1] = { address };
	LONG_TO(in, 0, size);
	xcall(60, 4, in, 2, o, 1, ai, NULL);
	if (num) *num = o[1];
	return o[0];
}

short proc_run(short pid, short is_graphical, short options, char *command, char *tail)
{
	short in[3] = { pid, is_graphical, options }, o[1];
	void *ai[2] = { command, tail };
	return xcall(61, 3, in, 1, o, 2, ai, NULL);
}

short proc_delete(short pid)
{
	short in[1] = { pid }, o[1];
	return xcall(62, 1, in, 1, o, 0, NULL, NULL);
}

short proc_info(short pid, short *is_swap, short *is_gem, void **address, int32_t *csize, void **endmem,
		int32_t *ssize, void **intaddr)
{
	short in[1] = { pid }, o[3] = { 0 };
	xcall(63, 1, in, 3, o, 0, NULL, NULL);
	if (is_swap) *is_swap = o[1];
	if (is_gem) *is_gem = o[2];
	if (address) *address = NULL;
	if (csize) *csize = 0;
	if (endmem) *endmem = NULL;
	if (ssize) *ssize = 0;
	if (intaddr) *intaddr = NULL;
	return o[0];
}

void *proc_malloc(int32_t size, int32_t *ret_size)
{
	short in[2], o[3] = { 0 };
	void *ao[1] = { NULL };
	LONG_TO(in, 0, size);
	xcall(64, 2, in, 3, o, 0, NULL, ao);
	if (ret_size) *ret_size = (int32_t)LONG_AT(o, 1);
	return ao[0];
}

short proc_mfree(short id) { short in[1] = { id }, o[1]; return xcall(65, 1, in, 1, o, 0, NULL, NULL); }
short proc_switch(short pid) { short in[1] = { pid }, o[1]; return xcall(66, 1, in, 1, o, 0, NULL, NULL); }
short proc_setblock(short pid) { short in[1] = { pid }, o[1]; return xcall(67, 1, in, 1, o, 0, NULL, NULL); }

short proc_shrink(short pid, short createswap, void *address, int32_t *size)
{
	short in[4] = { pid, createswap }, o[1];
	void *ai[2] = { address, size };
	LONG_TO(in, 2, size ? *size : 0);
	return xcall(68, 4, in, 1, o, 2, ai, NULL);
}

short graf_vmem(short mode, void **addr, int32_t *size)
{
	short in[1] = { mode }, o[1];
	if (addr) *addr = NULL;
	if (size) *size = 0;
	return xcall(68, 1, in, 1, o, 0, NULL, NULL);
}

short graf_multirubber(short x, short y, short minw, short minh, GRECT *rec, short *outw, short *outh)
{
	short in[4] = { x, y, minw, minh }, o[3] = { 0 };
	void *ai[1] = { rec };
	xcall(69, 4, in, 3, o, 1, ai, NULL);
	if (outw) *outw = o[1];
	if (outh) *outh = o[2];
	return o[0];
}

short wind_apfind(short x, short y) { short in[2] = { x, y }, o[1]; return xcall(119, 2, in, 1, o, 0, NULL, NULL); }

short xgrf_stepcalc(short orgw, short orgh, short xc, short yc, short w, short h, short *pcx, short *pcy,
		    short *pcnt, short *pxstep, short *pystep)
{
	short in[6] = { orgw, orgh, xc, yc, w, h }, o[6] = { 0 };
	xcall(130, 6, in, 6, o, 0, NULL, NULL);
	*pcx = o[1], *pcy = o[2], *pcnt = o[3], *pxstep = o[4], *pystep = o[5];
	return o[0];
}

short xgrf_2box(short cx, short cy, short w, short h, short corners, short cnt, short xstep, short ystep,
		short doubled)
{
	short in[9] = { cx, cy, w, h, corners, cnt, xstep, ystep, doubled }, o[1];
	return xcall(131, 9, in, 1, o, 0, NULL, NULL);
}

short appl_getcicon(short type, char *name, short size, short *w, short *h, CICON **data)
{
	short in[2] = { type, size }, o[1];
	void *ai[4] = { name, w, h, data };
	if (data) *data = NULL;
	return xcall(131, 2, in, 1, o, 4, ai, NULL);
}

short xgrf_color(short color, short fg, short bg, short style, short pattern)
{
	short in[5] = { color, fg, bg, style, pattern }, o[1];
	return xcall(132, 5, in, 1, o, 0, NULL, NULL);
}

short xgrf_dtimage(MFDB *image)
{
	short o[1];
	void *ai[1] = { image };
	return xcall(133, 0, NULL, 1, o, 1, ai, NULL);
}

short xfrm_popup(OBJECT *tree, short x, short y, short firstscrlob, short lastscrlob, short nlines,
		 void (*init)(OBJECT *, short, short, void *), void *param, short *lastscrlpos)
{
	short in[6] = { x, y, firstscrlob, lastscrlob, nlines, 0 }, o[1];
	void *ai[4] = { tree, (void *)init, param, lastscrlpos };
	return xcall(135, 6, in, 1, o, 4, ai, NULL);
}

short appl_options(short mode, short o0, short o1, short o2, short o3, short *out0, short *out1, short *out2,
		   short *out3)
{
	short in[5] = { mode, o0, o1, o2, o3 }, o[5] = { 0 };
	xcall(137, 5, in, 5, o, 0, NULL, NULL);
	if (out0) *out0 = o[1];
	if (out1) *out1 = o[2];
	if (out2) *out2 = o[3];
	if (out3) *out3 = o[4];
	return o[0];
}

short objc_data(OBJECT *tree, short obj, short mode, void *data)
{
	short in[2] = { obj, mode }, o[1];
	void *ai[2] = { tree, data };
	return xcall(140, 2, in, 1, o, 2, ai, NULL);
}

short lbox_get_avis(LIST_BOX *box)
{
	short in[2] = { 2, 0 }, o[1] = { 0 };
	void *ai[2] = { box, NULL }, *ao[1] = { NULL };
	xcall(174, 2, in, 1, o, 2, ai, ao);
	return o[0];
}

void button_click(void) { short o[1]; xcall(250, 0, NULL, 1, o, 0, NULL, NULL); }
void new_client(void) { short o[1]; xcall(251, 0, NULL, 1, o, 0, NULL, NULL); }
void client_exit(void) { short o[1]; xcall(252, 0, NULL, 1, o, 0, NULL, NULL); }
short xa_shutdown(void) { short o[1]; return xcall(253, 0, NULL, 1, o, 0, NULL, NULL); }
short objc_setscroll(OBJECT *tree, short obj) { short in[1] = { obj }, o[1]; void *ai[1] = { tree }; return xcall(254, 1, in, 1, o, 1, ai, NULL); }
void rregen(void *w) { short o[1]; void *ai[1] = { w }; xcall(255, 0, NULL, 1, o, 1, ai, NULL); }
void wredraw(void *w) { short o[1]; void *ai[1] = { w }; xcall(256, 0, NULL, 1, o, 1, ai, NULL); }
short appl_pipe(void) { short o[1]; return xcall(260, 0, NULL, 1, o, 0, NULL, NULL); }

short prop_get(char *program, char *section, char *buffer, short buflen, short options)
{
	short in[2] = { buflen, options }, o[1];
	void *ai[3] = { program, section, buffer };
	return xcall(1010, 2, in, 1, o, 3, ai, NULL);
}

short prop_put(char *program, char *section, char *buffer, short options)
{
	short in[1] = { options }, o[1];
	void *ai[3] = { program, section, buffer };
	return xcall(1011, 1, in, 1, o, 3, ai, NULL);
}

short prop_del(char *program, char *section, short options)
{
	short in[1] = { options }, o[1];
	void *ai[2] = { program, section };
	return xcall(1012, 1, in, 1, o, 2, ai, NULL);
}

short prop_gui_get(short option) { short in[1] = { option }, o[1]; return xcall(1013, 1, in, 1, o, 0, NULL, NULL); }
short prop_gui_set(short option, short value) { short in[2] = { option, value }, o[1]; return xcall(1014, 2, in, 1, o, 0, NULL, NULL); }

short xapp_getinfo(short type, short *o1, short *o2, short *o3, short *o4)
{
	short in[1] = { type }, o[5] = { 0 };
	xcall(1020, 1, in, 5, o, 0, NULL, NULL);
	if (o1) *o1 = o[1];
	if (o2) *o2 = o[2];
	if (o3) *o3 = o[3];
	if (o4) *o4 = o[4];
	return o[0];
}

short xshl_getshell(char *shell) { short o[1]; void *ai[1] = { shell }; return xcall(1030, 0, NULL, 1, o, 1, ai, NULL); }
short xshl_setshell(char *shell) { short o[1]; void *ai[1] = { shell }; return xcall(1031, 0, NULL, 1, o, 1, ai, NULL); }

short wind_draw(short handle, short startob) { short in[2] = { handle, startob }, o[1]; return xcall(99, 2, in, 1, o, 0, NULL, NULL); }

short shel_help(short mode, const char *file, const char *key)
{
	short in[1] = { mode }, o[1];
	void *ai[2] = { (void *)file, (void *)key };
	return xcall(128, 1, in, 1, o, 2, ai, NULL);
}

/* Geneva's */
short x_appl_flags(short getset, short index, void *flags)
{ short in[2] = { getset, index }, o[1]; void *ai[1] = { flags }; return xcall(0x7100, 2, in, 1, o, 1, ai, NULL); }
short x_appl_font(short getset, short zero, void *info)
{ short in[2] = { getset, zero }, o[1]; void *ai[1] = { info }; return xcall(0x7101, 2, in, 1, o, 1, ai, NULL); }
short x_appl_sleep(short id, short sleep)
{ short in[2] = { id, sleep }, o[1]; return xcall(0x7102, 2, in, 1, o, 0, NULL, NULL); }
short x_appl_term(short apid, short retrn, short set_me)
{ short in[3] = { apid, retrn, set_me }, o[1]; return xcall(0x7103, 3, in, 1, o, 0, NULL, NULL); }
short x_form_center(OBJECT *tree, short *cx, short *cy, short *cw, short *ch)
{ short o[1]; void *ai[5] = { tree, cx, cy, cw, ch }; return xcall(0x7110, 0, NULL, 1, o, 5, ai, NULL); }
short x_form_error(char *fmt, short errnum)
{ short in[1] = { errnum }, o[1]; void *ai[1] = { fmt }; return xcall(0x7111, 1, in, 1, o, 1, ai, NULL); }
short x_form_filename(OBJECT *tree, short obj, short to_from, char *string)
{ short in[2] = { obj, to_from }, o[1]; void *ai[2] = { tree, string }; return xcall(0x7112, 2, in, 1, o, 2, ai, NULL); }
short x_form_mouse(OBJECT *tree, short mx, short my, short clicks, short *edit_obj, short *next_obj, short *edit_idx)
{ short in[3] = { mx, my, clicks }, o[1]; void *ai[4] = { tree, edit_obj, next_obj, edit_idx }; return xcall(0x7113, 3, in, 1, o, 4, ai, NULL); }
short x_fsel_input(char *inpath, short pathlen, char *files, short sels, short *exbutton, char *label)
{ short in[2] = { pathlen, sels }, o[1]; void *ai[4] = { inpath, files, exbutton, label }; return xcall(0x7120, 2, in, 1, o, 4, ai, NULL); }
short x_graf_blit(GRECT *source, GRECT *dest)
{ short o[1]; void *ai[2] = { source, dest }; return xcall(0x7130, 0, NULL, 1, o, 2, ai, NULL); }
short x_graf_rubberbox(GRECT *area, GRECT *outer, short minw, short minh, short maxw, short maxh, short snap, short lag)
{ short in[6] = { minw, minh, maxw, maxh, snap, lag }, o[1]; void *ai[2] = { area, outer }; return xcall(0x7131, 6, in, 1, o, 2, ai, NULL); }
void x_graf_rast2rez(unsigned short *src, long plane_len, short old_planes, MFDB *mfdb, short devspef)
{ short in[4] = { 0, 0, old_planes, devspef }, o[1]; void *ai[2] = { src, mfdb }; LONG_TO(in, 0, plane_len); xcall(0x7132, 4, in, 1, o, 2, ai, NULL); }
short x_objc_edit(OBJECT *tree, short edit_obj, short key, short shift, short *edit_idx, short mode)
{ short in[4] = { edit_obj, key, shift, mode }, o[1]; void *ai[2] = { tree, edit_idx }; return xcall(0x7140, 4, in, 1, o, 2, ai, NULL); }
short x_wdial_draw(short handle, short start, short depth)
{ short in[3] = { handle, start, depth }, o[1]; return xcall(0x7150, 3, in, 1, o, 0, NULL, NULL); }
short x_wdial_change(short handle, short object, short newstate)
{ short in[3] = { handle, object, newstate }, o[1]; return xcall(0x7151, 3, in, 1, o, 0, NULL, NULL); }
short x_wind_tree(short mode, void *wtree)
{ short in[1] = { mode }, o[1]; void *ai[1] = { wtree }; return xcall(0x7152, 1, in, 1, o, 1, ai, NULL); }
short x_wind_create(short kind, short xkind, short x, short y, short w, short h)
{ short in[6] = { kind, xkind, x, y, w, h }, o[1]; return xcall(0x7153, 6, in, 1, o, 0, NULL, NULL); }
short x_wind_calc(short type, short kind, short xkind, short x, short y, short w, short h, short *ox, short *oy,
		  short *ow, short *oh)
{
	short in[7] = { type, kind, xkind, x, y, w, h }, o[5] = { 0 };
	xcall(0x7154, 7, in, 5, o, 0, NULL, NULL);
	*ox = o[1], *oy = o[2], *ow = o[3], *oh = o[4];
	return o[0];
}
short x_scrp_get(char *path, short del)
{ short in[1] = { del }, o[1]; void *ai[1] = { path }; return xcall(0x7160, 1, in, 1, o, 1, ai, NULL); }
short x_settings(short getset, short length, void *user)
{ short in[2] = { getset, length }, o[1]; void *ai[1] = { user }; return xcall(0x7180, 2, in, 1, o, 1, ai, NULL); }
short x_shel_get(short mode, short length, char *buf)
{ short in[2] = { mode, length }, o[1]; void *ai[1] = { buf }; return xcall(0x7181, 2, in, 1, o, 1, ai, NULL); }
short x_shel_put(short mode, char *buf)
{ short in[1] = { mode }, o[1]; void *ai[1] = { buf }; return xcall(0x7182, 1, in, 1, o, 1, ai, NULL); }
short x_help(char *topic, char *helpfile, short sensitive)
{ short in[1] = { sensitive }, o[1]; void *ai[2] = { topic, helpfile }; return xcall(0x7185, 1, in, 1, o, 2, ai, NULL); }

/* Geneva's library calls, the program's own: formatted strings and memory */
void x_sprintf(char *buf, char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsprintf(buf, fmt, ap);
	va_end(ap);
}

void x_sscanf(char *buf, char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsscanf(buf, fmt, ap);
	va_end(ap);
}

void x_malloc(void **addr, int32_t size) { *addr = malloc((size_t)(size > 0 ? size : 1)); }
short x_mfree(void *addr) { free(addr); return 0; }
short x_mshrink(void *addr, int32_t newsize) { (void)addr; (void)newsize; return 0; }
short x_realloc(void **addr, int32_t newsize)
{
	void *p = realloc(*addr, (size_t)(newsize > 0 ? newsize : 1));
	if (!p)
		return -39;
	*addr = p;
	return 0;
}
