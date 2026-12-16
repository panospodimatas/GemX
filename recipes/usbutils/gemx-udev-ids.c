/* gemx-udev-ids.c - the part of libudev lsusb asks for (names.c), answered from hwdata's usb.ids (X28g)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * GemX has no udev and no hardware database of its own: lsusb's names come from udev's hwdb, which
 * systemd builds from the same usb.ids hwdata ships (/usr/share/hwdata/usb.ids, D-hwdata).  names.c
 * asks five questions, each a modalias and a key:
 *
 *   usb:vVVVV*                    ID_VENDOR_FROM_DATABASE        the vendor's name
 *   usb:vVVVVpPPPP*               ID_MODEL_FROM_DATABASE         the product's name
 *   usb:v*p*d*dcCC*               ID_USB_CLASS_FROM_DATABASE     the class's name
 *   usb:v*p*d*dcCCdscSS*          ID_USB_SUBCLASS_FROM_DATABASE  the subclass's
 *   usb:v*p*d*dcCCdscSSdpPP*      ID_USB_PROTOCOL_FROM_DATABASE  the protocol's
 *
 * usb.ids is read once, at the first question; each answer is a list of one entry (its key, its name).
 * Nothing else of libudev is here: usbutils' meson.build builds this file in, no libudev is installed.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "libudev.h"

#ifndef USB_IDS
#define USB_IDS "/usr/share/hwdata/usb.ids"
#endif

struct udev { int refs; };
struct udev_list_entry { const char *name, *value; };
struct udev_hwdb { int refs; struct udev_list_entry entry; };

struct id { unsigned a, b, c; int level; char *name; };     /* level 0 vendor, 1 product; 2 class, 3 sub, 4 protocol */
static struct id *ids;
static size_t nids, capids;
static int loaded;

static void add(int level, unsigned a, unsigned b, unsigned c, const char *name)
{
	if (nids == capids) {
		size_t n = capids ? capids * 2 : 4096;
		struct id *p = realloc(ids, n * sizeof *p);
		if (!p)
			return;
		ids = p, capids = n;
	}
	ids[nids].a = a, ids[nids].b = b, ids[nids].c = c, ids[nids].level = level;
	ids[nids].name = strdup(name);
	if (ids[nids].name)
		nids++;
}

/* usb.ids: "vvvv  name", "\tpppp  name"; "C cc  name", "\tss  name", "\t\tpp  name"; other sections end the
 * vendors' and classes' blocks (a line that starts with another letter) */
static void load(void)
{
	FILE *f;
	char line[512];
	int section = 0;                        /* 1 vendors, 2 classes, 0 another */
	unsigned v = 0, c = 0, s = 0;

	loaded = 1;
	f = fopen(getenv("GEMX_USB_IDS") ? getenv("GEMX_USB_IDS") : USB_IDS, "r");
	if (!f)
		return;
	while (fgets(line, sizeof line, f)) {
		char *e = line + strlen(line), *name;
		unsigned x;
		int tabs = 0;

		while (e > line && (e[-1] == '\n' || e[-1] == '\r'))
			*--e = 0;
		if (!line[0] || line[0] == '#')
			continue;
		while (line[tabs] == '\t')
			tabs++;
		if (!tabs) {
			if (line[0] == 'C' && line[1] == ' ' && sscanf(line + 2, "%x", &x) == 1) {
				section = 2, c = x;
				name = line + 2;
			} else if (isxdigit((unsigned char)line[0]) && isxdigit((unsigned char)line[1]) &&
				   isxdigit((unsigned char)line[2]) && isxdigit((unsigned char)line[3]) &&
				   line[4] == ' ' && sscanf(line, "%4x", &x) == 1) {   /* (not BIAS's "BIAS 0") */
				section = 1, v = x;
				name = line + 4;
			} else {
				section = 0;
				continue;
			}
			while (*name && !isspace((unsigned char)*name))
				name++;
			while (isspace((unsigned char)*name))
				name++;
			add(section == 1 ? 0 : 2, section == 1 ? v : c, 0, 0, name);
			continue;
		}
		if (!section || sscanf(line + tabs, "%x", &x) != 1)
			continue;
		name = line + tabs;
		while (*name && !isspace((unsigned char)*name))
			name++;
		while (isspace((unsigned char)*name))
			name++;
		if (section == 1 && tabs == 1)
			add(1, v, x, 0, name);
		else if (section == 2 && tabs == 1)
			s = x, add(3, c, x, 0, name);
		else if (section == 2 && tabs == 2)
			add(4, c, s, x, name);
	}
	fclose(f);
}

static const char *find(int level, unsigned a, unsigned b, unsigned c)
{
	size_t i;

	if (!loaded)
		load();
	for (i = 0; i < nids; i++)
		if (ids[i].level == level && ids[i].a == a && (level < 1 || level == 2 || ids[i].b == b) &&
		    (level != 4 || ids[i].c == c))
			return ids[i].name;
	return NULL;
}

struct udev *udev_new(void)
{
	struct udev *u = calloc(1, sizeof *u);

	if (u)
		u->refs = 1;
	return u;
}

struct udev *udev_unref(struct udev *u)
{
	if (u && --u->refs == 0)
		free(u);
	return NULL;
}

struct udev_hwdb *udev_hwdb_new(struct udev *u)
{
	struct udev_hwdb *h = calloc(1, sizeof *h);

	(void)u;
	if (h)
		h->refs = 1;
	return h;
}

struct udev_hwdb *udev_hwdb_unref(struct udev_hwdb *h)
{
	if (h && --h->refs == 0)
		free(h);
	return NULL;
}

struct udev_list_entry *udev_hwdb_get_properties_list_entry(struct udev_hwdb *h, const char *modalias,
							    unsigned flags)
{
	unsigned a, b, c;
	const char *key = NULL, *name = NULL;

	(void)flags;
	if (!h || !modalias)
		return NULL;
	if (sscanf(modalias, "usb:v*p*d*dc%2xdsc%2xdp%2x*", &a, &b, &c) == 3)
		key = "ID_USB_PROTOCOL_FROM_DATABASE", name = find(4, a, b, c);
	else if (sscanf(modalias, "usb:v*p*d*dc%2xdsc%2x*", &a, &b) == 2 && strstr(modalias, "dsc"))
		key = "ID_USB_SUBCLASS_FROM_DATABASE", name = find(3, a, b, 0);
	else if (sscanf(modalias, "usb:v*p*d*dc%2x*", &a) == 1)
		key = "ID_USB_CLASS_FROM_DATABASE", name = find(2, a, 0, 0);
	else if (sscanf(modalias, "usb:v%4xp%4x*", &a, &b) == 2)
		key = "ID_MODEL_FROM_DATABASE", name = find(1, a, b, 0);
	else if (sscanf(modalias, "usb:v%4x*", &a) == 1)
		key = "ID_VENDOR_FROM_DATABASE", name = find(0, a, 0, 0);
	if (!name)
		return NULL;
	h->entry.name = key;
	h->entry.value = name;
	return &h->entry;
}

struct udev_list_entry *udev_list_entry_get_next(struct udev_list_entry *e)
{
	(void)e;
	return NULL;
}

const char *udev_list_entry_get_name(struct udev_list_entry *e)
{
	return e ? e->name : NULL;
}

const char *udev_list_entry_get_value(struct udev_list_entry *e)
{
	return e ? e->value : NULL;
}
