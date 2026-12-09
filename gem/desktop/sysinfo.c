/* GemX -- System Info: the computer as its hardware describes itself to Linux (the Desktop's Desk > System Info, the
 * user's of 2026-12-09; and /System/bin/sysinfo, the same as text)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * What it is: DMI's maker and model (/sys/class/dmi/id), a Mac by its own name from its model identifier
 * ("Macmini7,1": Mac mini (Late 2014)), a ThinkPad's name where Lenovo puts it (the product's version), the kind
 * (the chassis' type, or a virtual machine).  Its firmware (UEFI or a BIOS, its maker, version and date), its
 * processor (/proc/cpuinfo: the name, cores and threads, the fastest clock, the x86-64 level), its memory (the
 * firmware's map of it, /sys/firmware/memmap, and what Linux has of it), its graphics (/sys/class/drm: each card's
 * PCI name and driver) and displays (each connected output's EDID: its maker, name, size, best mode), its disks
 * (/sys/block), network (/sys/class/net), sound (/proc/asound), battery (/sys/class/power_supply), the system
 * (GemX's version, the slot started, Linux's version); and in the report, the PCI and USB devices.  PCI and USB
 * names are hwdata's tables' (/System/share/hwdata/pci.ids, usb.ids; displays' makers pnp.ids).  Nothing here
 * needs root: what only root may read (serial numbers, the memory modules' SMBIOS records) is left out.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <ctype.h>
#include <dirent.h>
#include <libintl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <unistd.h>
#include "sysinfo.h"

#define _(s)            gettext(s)
#define N_(s)           s
#define DMI             "/sys/class/dmi/id/"
#define HWDATA          "/System/share/hwdata/"
#define VERSION_FILE    "/System/GEM/share/SystemVersion"
#define MAXN            8                   /* the cards, displays, disks, network interfaces, sound cards shown */

/* ---- reading -------------------------------------------------------------------------------------------- */

/* a small file's text, its trailing white space off; -1 when it cannot be read ("" then) */
static int rd(const char *path, char *buf, size_t n)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        if (n)
            buf[0] = 0;
        return -1;
    }
    size_t k = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[k] = 0;
    while (k && isspace((unsigned char)buf[k - 1]))
        buf[--k] = 0;
    char *s = buf;                          /* (and its leading: SCSI's model, "ATA     ") */
    while (*s == ' ')
        s++;
    if (s != buf)
        memmove(buf, s, strlen(s) + 1);
    return (int)strlen(buf);
}

static int rdf(char *buf, size_t n, const char *fmt, ...)
{
    char p[PATH_MAX];
    va_list a;
    va_start(a, fmt);
    vsnprintf(p, sizeof(p), fmt, a);
    va_end(a);
    return rd(p, buf, n);
}

/* a number in a file (decimal, or 0x hexadecimal); -1 none */
static long long rdnum(const char *fmt, ...)
{
    char p[PATH_MAX], b[64];
    va_list a;
    va_start(a, fmt);
    vsnprintf(p, sizeof(p), fmt, a);
    va_end(a);
    if (rd(p, b, sizeof(b)) <= 0)
        return -1;
    return strtoll(b, NULL, 0);
}

/* a link's last part (a device's driver) */
static void link_name(char *out, size_t n, const char *fmt, ...)
{
    char p[PATH_MAX], t[PATH_MAX];
    va_list a;
    va_start(a, fmt);
    vsnprintf(p, sizeof(p), fmt, a);
    va_end(a);
    out[0] = 0;
    ssize_t l = readlink(p, t, sizeof(t) - 1);
    if (l <= 0)
        return;
    t[l] = 0;
    const char *b = strrchr(t, '/');
    snprintf(out, n, "%s", b ? b + 1 : t);
}

static int exists(const char *fmt, ...)
{
    char p[PATH_MAX];
    va_list a;
    va_start(a, fmt);
    vsnprintf(p, sizeof(p), fmt, a);
    va_end(a);
    return access(p, F_OK) == 0;
}

/* words added to a line: ", " between them (sep) */
static void add(char *d, size_t n, const char *sep, const char *fmt, ...)
{
    size_t l = strlen(d);
    if (l + 1 >= n)
        return;
    if (l && sep)
        l += (size_t)snprintf(d + l, n - l, "%s", sep);
    if (l + 1 >= n)
        return;
    va_list a;
    va_start(a, fmt);
    vsnprintf(d + l, n - l, fmt, a);
    va_end(a);
}

/* what makers write when they write nothing */
static int junk(const char *s)
{
    static const char *const none[] = {
        "none", "not applicable", "not specified", "not available", "default string", "system product name",
        "system version", "system manufacturer", "system serial number", "unknown", "type1productconfigid",
        "oem", "x.x", "0123456789", "1234567890", "n/a", "na", "invalid", "chassis version", "-1", "0", "1.0",
        "0.1", "base board version", "uefi", "ata" };
    while (isspace((unsigned char)*s))
        s++;
    if (!*s || strcasestr(s, "to be filled") || strcasestr(s, "o.e.m"))
        return 1;
    for (size_t k = 0; k < sizeof(none) / sizeof(none[0]); k++)
        if (!strcasecmp(s, none[k]))
            return 1;
    return 0;
}

/* a maker's name without its company's form: "Apple Inc." Apple, "Realtek Semiconductor Co., Ltd." Realtek
 * Semiconductor; "Advanced Micro Devices, Inc. [AMD/ATI]" the brackets' AMD/ATI */
static void maker(char *out, size_t n, const char *s)
{
    const char *o = strchr(s, '['), *c = o ? strchr(o, ']') : NULL;
    if (o && c && c > o + 1) {
        snprintf(out, n, "%.*s", (int)(c - o - 1), o + 1);
        return;
    }
    snprintf(out, n, "%s", s);
    static const char *const forms[] = { ", Inc", " Inc.", " Inc", " INC.", " Corporation", " CORPORATION", " Corp.",
                                         " Co.,", " Co., Ltd", " CO.,", " Ltd", " LTD", " Limited", " GmbH", " AG",
                                         " S.A.", " B.V.", " Computer Inc", " Computer, Inc", " Computer Corp" };
    for (size_t k = 0; k < sizeof(forms) / sizeof(forms[0]); k++) {
        char *p = strstr(out, forms[k]);
        if (p && p > out)
            *p = 0;
    }
    size_t l = strlen(out);
    while (l && (out[l - 1] == ' ' || out[l - 1] == ','))
        out[--l] = 0;
}

/* sizes: memory in binary units (as every system shows it), disks in decimal ones (as they are sold) */
static void size_of(char *out, size_t n, unsigned long long b, int binary)
{
    const double k = binary ? 1024.0 : 1000.0;
    const char *u[] = { "bytes", "KB", "MB", "GB", "TB", "PB" };
    double v = (double)b;
    int i = 0;
    while (v >= k && i < 5)
        v /= k, i++;
    if (i == 0)
        snprintf(out, n, "%llu bytes", b);
    else if (v >= 100 || v == (double)(long long)v)
        snprintf(out, n, "%.0f %s", v, u[i]);
    else
        snprintf(out, n, "%.1f %s", v, u[i]);
}

/* ---- hwdata's tables ------------------------------------------------------------------------------------ */

struct ids { const char *file; char *text; int tried; };
static struct ids pci_ids = { HWDATA "pci.ids", NULL, 0 }, usb_ids = { HWDATA "usb.ids", NULL, 0 },
                  pnp_ids = { HWDATA "pnp.ids", NULL, 0 };

static const char *ids_text(struct ids *d)
{
    if (!d->tried) {
        d->tried = 1;
        FILE *f = fopen(d->file, "rb");
        if (f) {
            fseek(f, 0, SEEK_END);
            long l = ftell(f);
            fseek(f, 0, SEEK_SET);
            d->text = l > 0 ? malloc((size_t)l + 1) : NULL;
            if (d->text) {
                size_t k = fread(d->text, 1, (size_t)l, f);
                d->text[k] = 0;
            }
            fclose(f);
        }
    }
    return d->text;
}

static const char *line_end(const char *p)
{
    const char *e = strchr(p, '\n');
    return e ? e : p + strlen(p);
}

static void copy_name(char *out, size_t n, const char *p, const char *e)
{
    while (p < e && (*p == ' ' || *p == '\t'))
        p++;
    snprintf(out, n, "%.*s", (int)(e - p), p);
}

/* a table's names: the top line id's (a vendor; "C 03" a PCI class), and its sub-line sub's (a device; a subclass);
 * 0 none, 1 the top's alone, 2 both */
static int ids_find(struct ids *d, const char *id, const char *sub, char *top, size_t tn, char *name, size_t nn)
{
    const char *t = ids_text(d);
    if (top)
        top[0] = 0;
    if (name)
        name[0] = 0;
    if (!t || !*id)
        return 0;
    size_t il = strlen(id), sl = sub ? strlen(sub) : 0;
    for (const char *p = t; *p; ) {
        const char *e = line_end(p);
        if (*p != '\t' && *p != '#' && !strncasecmp(p, id, il) && (p[il] == ' ' || p[il] == '\t')) {
            if (top)
                copy_name(top, tn, p + il, e);
            if (!sub)
                return 1;
            for (p = *e ? e + 1 : e; *p; p = *e ? e + 1 : e) {
                e = line_end(p);
                if (*p == '#' || p == e)
                    continue;
                if (*p != '\t')
                    break;
                if (p[1] != '\t' && !strncasecmp(p + 1, sub, sl) && (p[1 + sl] == ' ' || p[1 + sl] == '\t')) {
                    if (name)
                        copy_name(name, nn, p + 1 + sl, e);
                    return 2;
                }
            }
            return 1;
        }
        p = *e ? e + 1 : e;
    }
    return 0;
}

/* a device's name: its maker's and its own -- the brackets' when its own is a code name and a bracket
 * ("GK107M [GeForce GT 650M Mac Edition]"); the ids themselves when the table has not them */
static void device_name(char *out, size_t n, struct ids *d, const char *vendor, const char *device)
{
    char v[160], dn[200], m[96];
    int r = ids_find(d, vendor, device, v, sizeof(v), dn, sizeof(dn));
    maker(m, sizeof(m), v);
    char *o = strchr(dn, '['), *c = o ? strrchr(o, ']') : NULL;
    if (o && c && !memchr(dn, ' ', (size_t)(o - dn - (o > dn && o[-1] == ' ')))) {
        memmove(dn, o + 1, (size_t)(c - o - 1));
        dn[c - o - 1] = 0;
    }
    if (r == 2 && *m && strncasecmp(dn, m, strlen(m)))
        snprintf(out, n, "%s %s", m, dn);
    else if (r == 2)
        snprintf(out, n, "%s", dn);
    else if (r == 1)
        snprintf(out, n, "%s [%s:%s]", *m ? m : v, vendor, device);
    else
        snprintf(out, n, "[%s:%s]", vendor, device);
}

/* a PCI device's ids, "8086", "0a26", from its sysfs folder */
static int pci_ids_of(const char *dir, char *ven, char *dev)
{
    long long v = rdnum("%s/vendor", dir), d = rdnum("%s/device", dir);
    if (v < 0 || d < 0)
        return 0;
    snprintf(ven, 8, "%04llx", v & 0xffff);
    snprintf(dev, 8, "%04llx", d & 0xffff);
    return 1;
}

/* ---- the computer ----------------------------------------------------------------------------------------- */

/* the Intel Macs' model identifiers and their names (Apple's own, as "About This Mac" gives them) */
static const struct { const char *id, *name; } macs[] = {
    { "Macmini1,1", "Mac mini (Early 2006)" }, { "Macmini2,1", "Mac mini (Mid 2007)" },
    { "Macmini3,1", "Mac mini (2009)" }, { "Macmini4,1", "Mac mini (Mid 2010)" },
    { "Macmini5,1", "Mac mini (Mid 2011)" }, { "Macmini5,2", "Mac mini (Mid 2011)" },
    { "Macmini5,3", "Mac mini Server (Mid 2011)" }, { "Macmini6,1", "Mac mini (Late 2012)" },
    { "Macmini6,2", "Mac mini (Late 2012)" }, { "Macmini7,1", "Mac mini (Late 2014)" },
    { "Macmini8,1", "Mac mini (2018)" },
    { "MacBookAir1,1", "MacBook Air (Original)" }, { "MacBookAir2,1", "MacBook Air (Late 2008 / Mid 2009)" },
    { "MacBookAir3,1", "MacBook Air (11-inch, Late 2010)" }, { "MacBookAir3,2", "MacBook Air (13-inch, Late 2010)" },
    { "MacBookAir4,1", "MacBook Air (11-inch, Mid 2011)" }, { "MacBookAir4,2", "MacBook Air (13-inch, Mid 2011)" },
    { "MacBookAir5,1", "MacBook Air (11-inch, Mid 2012)" }, { "MacBookAir5,2", "MacBook Air (13-inch, Mid 2012)" },
    { "MacBookAir6,1", "MacBook Air (11-inch, Mid 2013 / Early 2014)" },
    { "MacBookAir6,2", "MacBook Air (13-inch, Mid 2013 / Early 2014)" },
    { "MacBookAir7,1", "MacBook Air (11-inch, Early 2015)" },
    { "MacBookAir7,2", "MacBook Air (13-inch, Early 2015 / 2017)" },
    { "MacBookAir8,1", "MacBook Air (Retina, 13-inch, 2018)" }, { "MacBookAir8,2", "MacBook Air (Retina, 13-inch, 2019)" },
    { "MacBookAir9,1", "MacBook Air (Retina, 13-inch, 2020)" },
    { "MacBook5,1", "MacBook (13-inch, Aluminum, Late 2008)" }, { "MacBook5,2", "MacBook (13-inch, 2009)" },
    { "MacBook6,1", "MacBook (13-inch, Late 2009)" }, { "MacBook7,1", "MacBook (13-inch, Mid 2010)" },
    { "MacBook8,1", "MacBook (Retina, 12-inch, Early 2015)" }, { "MacBook9,1", "MacBook (Retina, 12-inch, Early 2016)" },
    { "MacBook10,1", "MacBook (Retina, 12-inch, 2017)" },
    { "MacBookPro5,5", "MacBook Pro (13-inch, Mid 2009)" }, { "MacBookPro7,1", "MacBook Pro (13-inch, Mid 2010)" },
    { "MacBookPro6,2", "MacBook Pro (15-inch, Mid 2010)" }, { "MacBookPro6,1", "MacBook Pro (17-inch, Mid 2010)" },
    { "MacBookPro8,1", "MacBook Pro (13-inch, 2011)" }, { "MacBookPro8,2", "MacBook Pro (15-inch, 2011)" },
    { "MacBookPro8,3", "MacBook Pro (17-inch, 2011)" }, { "MacBookPro9,2", "MacBook Pro (13-inch, Mid 2012)" },
    { "MacBookPro9,1", "MacBook Pro (15-inch, Mid 2012)" },
    { "MacBookPro10,1", "MacBook Pro (Retina, 15-inch, Mid 2012 / Early 2013)" },
    { "MacBookPro10,2", "MacBook Pro (Retina, 13-inch, Late 2012 / Early 2013)" },
    { "MacBookPro11,1", "MacBook Pro (Retina, 13-inch, Late 2013 / Mid 2014)" },
    { "MacBookPro11,2", "MacBook Pro (Retina, 15-inch, Late 2013 / Mid 2014)" },
    { "MacBookPro11,3", "MacBook Pro (Retina, 15-inch, Late 2013 / Mid 2014)" },
    { "MacBookPro11,4", "MacBook Pro (Retina, 15-inch, Mid 2015)" },
    { "MacBookPro11,5", "MacBook Pro (Retina, 15-inch, Mid 2015)" },
    { "MacBookPro12,1", "MacBook Pro (Retina, 13-inch, Early 2015)" },
    { "MacBookPro13,1", "MacBook Pro (13-inch, 2016, Two Thunderbolt 3 ports)" },
    { "MacBookPro13,2", "MacBook Pro (13-inch, 2016, Four Thunderbolt 3 ports)" },
    { "MacBookPro13,3", "MacBook Pro (15-inch, 2016)" },
    { "MacBookPro14,1", "MacBook Pro (13-inch, 2017, Two Thunderbolt 3 ports)" },
    { "MacBookPro14,2", "MacBook Pro (13-inch, 2017, Four Thunderbolt 3 ports)" },
    { "MacBookPro14,3", "MacBook Pro (15-inch, 2017)" }, { "MacBookPro15,1", "MacBook Pro (15-inch, 2018 / 2019)" },
    { "MacBookPro15,2", "MacBook Pro (13-inch, 2018 / 2019, Four Thunderbolt 3 ports)" },
    { "MacBookPro15,3", "MacBook Pro (15-inch, 2019)" },
    { "MacBookPro15,4", "MacBook Pro (13-inch, 2019, Two Thunderbolt 3 ports)" },
    { "MacBookPro16,1", "MacBook Pro (16-inch, 2019)" }, { "MacBookPro16,4", "MacBook Pro (16-inch, 2019)" },
    { "MacBookPro16,2", "MacBook Pro (13-inch, 2020, Four Thunderbolt 3 ports)" },
    { "MacBookPro16,3", "MacBook Pro (13-inch, 2020, Two Thunderbolt 3 ports)" },
    { "iMac7,1", "iMac (Mid 2007)" }, { "iMac8,1", "iMac (Early 2008)" }, { "iMac9,1", "iMac (Early 2009)" },
    { "iMac10,1", "iMac (Late 2009)" }, { "iMac11,1", "iMac (27-inch, Late 2009)" },
    { "iMac11,2", "iMac (21.5-inch, Mid 2010)" }, { "iMac11,3", "iMac (27-inch, Mid 2010)" },
    { "iMac12,1", "iMac (21.5-inch, Mid 2011)" }, { "iMac12,2", "iMac (27-inch, Mid 2011)" },
    { "iMac13,1", "iMac (21.5-inch, Late 2012)" }, { "iMac13,2", "iMac (27-inch, Late 2012)" },
    { "iMac14,1", "iMac (21.5-inch, Late 2013)" }, { "iMac14,3", "iMac (21.5-inch, Late 2013)" },
    { "iMac14,2", "iMac (27-inch, Late 2013)" }, { "iMac14,4", "iMac (21.5-inch, Mid 2014)" },
    { "iMac15,1", "iMac (Retina 5K, 27-inch, Late 2014 / Mid 2015)" },
    { "iMac16,1", "iMac (21.5-inch, Late 2015)" }, { "iMac16,2", "iMac (Retina 4K, 21.5-inch, Late 2015)" },
    { "iMac17,1", "iMac (Retina 5K, 27-inch, Late 2015)" }, { "iMac18,1", "iMac (21.5-inch, 2017)" },
    { "iMac18,2", "iMac (Retina 4K, 21.5-inch, 2017)" }, { "iMac18,3", "iMac (Retina 5K, 27-inch, 2017)" },
    { "iMac19,1", "iMac (Retina 5K, 27-inch, 2019)" }, { "iMac19,2", "iMac (Retina 4K, 21.5-inch, 2019)" },
    { "iMac20,1", "iMac (Retina 5K, 27-inch, 2020)" }, { "iMac20,2", "iMac (Retina 5K, 27-inch, 2020)" },
    { "iMacPro1,1", "iMac Pro (2017)" },
    { "MacPro3,1", "Mac Pro (Early 2008)" }, { "MacPro4,1", "Mac Pro (Early 2009)" },
    { "MacPro5,1", "Mac Pro (Mid 2010 / Mid 2012)" }, { "MacPro6,1", "Mac Pro (Late 2013)" },
    { "MacPro7,1", "Mac Pro (2019)" },
};
/* the others: their family's name from the identifier (the longer first) */
static const struct { const char *prefix, *name; } mac_family[] = {
    { "MacBookAir", "MacBook Air" }, { "MacBookPro", "MacBook Pro" }, { "MacBook", "MacBook" },
    { "Macmini", "Mac mini" }, { "iMacPro", "iMac Pro" }, { "iMac", "iMac" }, { "MacPro", "Mac Pro" },
    { "Xserve", "Xserve" } };

static int mac_name(const char *id, char *out, size_t n)
{
    for (size_t k = 0; k < sizeof(macs) / sizeof(macs[0]); k++)
        if (!strcmp(id, macs[k].id)) {
            snprintf(out, n, "%s", macs[k].name);
            return 1;
        }
    for (size_t k = 0; k < sizeof(mac_family) / sizeof(mac_family[0]); k++) {
        size_t l = strlen(mac_family[k].prefix);
        if (!strncmp(id, mac_family[k].prefix, l) && isdigit((unsigned char)id[l])) {
            snprintf(out, n, "%s", mac_family[k].name);
            return 1;
        }
    }
    return 0;
}

struct cpu {
    char name[160], flags_level[16], cache[96];
    int threads, cores, packages, vm;
    long long max_khz;
};

static void cpu_info(struct cpu *c);

struct computer { char maker[96], name[160], model[96]; const char *kind; };

static const char *chassis_kind(long long t)
{
    switch (t) {
    case 3: case 4: case 5: case 6: case 7: case 15: case 16: case 24: return N_("desktop");
    case 8: case 9: case 10: case 14: case 31: case 32: return N_("laptop");
    case 13: return N_("all-in-one");
    case 35: case 36: return N_("mini PC");
    case 11: case 30: return N_("tablet");
    case 17: case 23: case 28: case 29: return N_("server");
    }
    return NULL;
}

static void computer(struct computer *c)
{
    char v[128], p[128], ver[128];
    memset(c, 0, sizeof(*c));
    rd(DMI "sys_vendor", v, sizeof(v));
    rd(DMI "product_name", p, sizeof(p));
    rd(DMI "product_version", ver, sizeof(ver));
    if (junk(v))
        rd(DMI "board_vendor", v, sizeof(v));
    if (junk(p))
        rd(DMI "board_name", p, sizeof(p));
    if (junk(v))
        v[0] = 0;
    if (junk(p))
        p[0] = 0;
    if (junk(ver))
        ver[0] = 0;
    maker(c->maker, sizeof(c->maker), v);
    if (!*v && !*p) {                       /* no DMI: a board's device tree (a Raspberry Pi's) */
        rd("/proc/device-tree/model", c->name, sizeof(c->name));
        return;
    }
    if (!strncasecmp(v, "Apple", 5) && mac_name(p, c->name, sizeof(c->name)))
        snprintf(c->model, sizeof(c->model), "%s", p);
    else if (*ver && strchr(ver, ' ') && !strchr(p, ' ')) {     /* the name in the version, the product a code */
        snprintf(c->name, sizeof(c->name), "%s", ver);
        snprintf(c->model, sizeof(c->model), "%s", p);
    } else
        snprintf(c->name, sizeof(c->name), "%s", p);
    struct cpu u;
    cpu_info(&u);
    c->kind = u.vm || !strcasecmp(v, "QEMU") || strcasestr(p, "VirtualBox") || strcasestr(v, "VMware") ?
              N_("virtual machine") : chassis_kind(rdnum(DMI "chassis_type"));
}

/* "Apple Mac mini (Late 2014), a desktop" */
static void computer_line(char *out, size_t n, const struct computer *c)
{
    out[0] = 0;
    if (*c->maker && strncasecmp(c->name, c->maker, strlen(c->maker)))
        add(out, n, NULL, "%s", c->maker);
    add(out, n, " ", "%s", c->name);
    if (c->kind)
        add(out, n, ", ", "%s", _(c->kind));
}

/* ---- the firmware, the system ------------------------------------------------------------------------- */

/* DMI's date, mm/dd/yyyy, as yyyy-mm-dd */
static void dmi_date(char *out, size_t n, const char *d)
{
    int m, day, y;
    if (sscanf(d, "%d/%d/%d", &m, &day, &y) == 3)
        snprintf(out, n, "%04d-%02d-%02d", y, m, day);
    else
        snprintf(out, n, "%s", d);
}

static void firmware_line(char *out, size_t n)
{
    char v[96], m[96], ver[96], d[32], date[32], bits[8];
    out[0] = 0;
    if (exists("/sys/firmware/efi")) {
        rd("/sys/firmware/efi/fw_platform_size", bits, sizeof(bits));
        add(out, n, NULL, *bits ? "UEFI, %s-bit" : "UEFI", bits);
    } else
        add(out, n, NULL, "%s", _("BIOS (no UEFI)"));
    rd(DMI "bios_vendor", v, sizeof(v));
    rd(DMI "bios_version", ver, sizeof(ver));
    rd(DMI "bios_date", d, sizeof(d));
    maker(m, sizeof(m), junk(v) ? "" : v);
    if (*m || *ver) {
        add(out, n, "; ", "%s", m);
        if (!junk(ver))
            add(out, n, *m ? " " : NULL, "%s", ver);
    }
    if (*d) {
        dmi_date(date, sizeof(date), d);
        add(out, n, ", ", "%s", date);
    }
}

/* the slot started: the kernel's command line names it */
static void started(char *out, size_t n)
{
    char cmd[4096];
    rd("/proc/cmdline", cmd, sizeof(cmd));
    const char *p = strstr(cmd, "PARTLABEL=GemX-");
    if (strstr(cmd, "gemx-live") || (p && !strncmp(p + 15, "Live", 4)))
        snprintf(out, n, "%s", _("the live system"));
    else if (p && (p[15] == 'A' || p[15] == 'B'))
        snprintf(out, n, _("slot %c"), p[15]);
    else
        out[0] = 0;
}

static void system_line(char *out, size_t n)
{
    char v[32], s[48];
    struct utsname u;
    out[0] = 0;
    if (rd(VERSION_FILE, v, sizeof(v)) > 0) {
        char *nl = strchr(v, '\n');
        if (nl)
            *nl = 0;
        add(out, n, NULL, "GemX %s", v);
    } else
        add(out, n, NULL, "GemX");
    started(s, sizeof(s));
    if (*s)
        add(out, n, ", ", "%s", s);
    if (!uname(&u))
        add(out, n, "; ", "Linux %s (%s)", u.release, u.machine);
}

/* ---- the processor, memory -------------------------------------------------------------------------- */

static int has_flag(const char *flags, const char *f)
{
    size_t l = strlen(f);
    for (const char *p = flags; (p = strstr(p, f)); p += l)
        if ((p == flags || p[-1] == ' ') && (p[l] == ' ' || !p[l]))
            return 1;
    return 0;
}

/* x86-64's micro-architecture levels (the psABI's): what the processor can run */
static const char *x86_level(const char *f)
{
    static const char *const v2[] = { "cx16", "lahf_lm", "popcnt", "pni", "sse4_1", "sse4_2", "ssse3" },
                             *const v3[] = { "avx", "avx2", "bmi1", "bmi2", "f16c", "fma", "abm", "movbe", "xsave" },
                             *const v4[] = { "avx512f", "avx512bw", "avx512cd", "avx512dq", "avx512vl" };
    if (!has_flag(f, "lm"))
        return "";
    const char *lv = "x86-64";
    for (size_t k = 0; k < 7; k++)
        if (!has_flag(f, v2[k]))
            return lv;
    lv = "x86-64-v2";
    for (size_t k = 0; k < 9; k++)
        if (!has_flag(f, v3[k]))
            return lv;
    lv = "x86-64-v3";
    for (size_t k = 0; k < 5; k++)
        if (!has_flag(f, v4[k]))
            return lv;
    return "x86-64-v4";
}

/* "Intel(R) Core(TM) i5-4278U CPU @ 2.60GHz": Intel Core i5-4278U @ 2.60GHz */
static void cpu_tidy(char *s)
{
    static const char *const marks[] = { "(R)", "(r)", "(TM)", "(tm)", " CPU @", " Processor @" };
    for (size_t k = 0; k < sizeof(marks) / sizeof(marks[0]); k++)
        for (char *p; (p = strstr(s, marks[k])); ) {
            size_t l = strlen(marks[k]);
            if (marks[k][strlen(marks[k]) - 1] == '@')
                memmove(p, p + l - 2, strlen(p + l - 2) + 1);       /* (" @" kept) */
            else
                memmove(p, p + l, strlen(p + l) + 1);
        }
    char *d = s;
    for (char *p = s; *p; p++)                  /* the spaces made one */
        if (!(*p == ' ' && (d == s || d[-1] == ' ')))
            *d++ = *p;
    while (d > s && d[-1] == ' ')
        d--;
    *d = 0;
}

static void cpu_info(struct cpu *c)
{
    static struct cpu cached;
    static int done;
    if (done) {
        *c = cached;
        return;
    }
    memset(c, 0, sizeof(*c));
    FILE *f = fopen("/proc/cpuinfo", "r");
    char *line = NULL, *flags = NULL;
    size_t cap = 0;
    static unsigned long long pairs[1024];
    static int packs[256];
    int np = 0, npk = 0, phys = 0;
    while (f && getline(&line, &cap, f) > 0) {
        char *colon = strchr(line, ':');
        if (!colon)
            continue;
        char *val = colon + 1;
        while (*val == ' ')
            val++;
        val[strcspn(val, "\n")] = 0;
        char *k = line;
        *colon = 0;
        for (char *e = colon; e > k && (e[-1] == ' ' || e[-1] == '\t'); )
            *--e = 0;
        if (!strcmp(k, "processor"))
            c->threads++;
        else if ((!strcmp(k, "model name") || !strcmp(k, "Hardware") || !strcmp(k, "Model")) && !c->name[0])
            snprintf(c->name, sizeof(c->name), "%s", val);
        else if (!strcmp(k, "physical id")) {
            phys = atoi(val);
            int seen = 0;
            for (int j = 0; j < npk; j++)
                seen |= packs[j] == phys;
            if (!seen && npk < 256)
                packs[npk++] = phys;
        } else if (!strcmp(k, "core id")) {
            unsigned long long id = ((unsigned long long)phys << 32) | (unsigned)atoi(val);
            int seen = 0;
            for (int j = 0; j < np; j++)
                seen |= pairs[j] == id;
            if (!seen && np < 1024)
                pairs[np++] = id;
        } else if (!strcmp(k, "flags") && !flags)
            flags = strdup(val);
        else if (!strcmp(k, "cache size") && !c->cache[0])
            snprintf(c->cache, sizeof(c->cache), "%s", val);
    }
    if (f)
        fclose(f);
    free(line);
    c->cores = np ? np : c->threads;
    c->packages = npk ? npk : 1;
    if (flags) {
        c->vm = has_flag(flags, "hypervisor");
        snprintf(c->flags_level, sizeof(c->flags_level), "%s", x86_level(flags));
        free(flags);
    }
    if (!c->name[0]) {
        struct utsname u;
        if (!uname(&u))
            snprintf(c->name, sizeof(c->name), "%s", u.machine);
    }
    cpu_tidy(c->name);
    c->max_khz = rdnum("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq");
    cached = *c;
    done = 1;
}

static void cpu_line(char *out, size_t n, const struct cpu *c)
{
    out[0] = 0;
    add(out, n, NULL, "%s", c->name);
    if (c->packages > 1)
        add(out, n, ", ", _("%d processors"), c->packages);
    add(out, n, ": ", c->cores == 1 ? _("%d core") : _("%d cores"), c->cores);
    if (c->threads != c->cores)
        add(out, n, ", ", _("%d threads"), c->threads);
    if (c->max_khz > 0)
        add(out, n, ", ", _("up to %.2f GHz"), (double)c->max_khz / 1e6);
}

/* the memory: the firmware's map's RAM, as the modules' sum (rounded up: a whole GB from 3 GB, else 256 MB, the
 * firmware keeping a little for itself), and what Linux has of it */
static unsigned long long installed_memory(void)
{
    unsigned long long sum = 0;
    DIR *d = opendir("/sys/firmware/memmap");
    struct dirent *e;
    while (d && (e = readdir(d))) {
        char t[64];
        if (e->d_name[0] == '.' || rdf(t, sizeof(t), "/sys/firmware/memmap/%s/type", e->d_name) <= 0 ||
            strcmp(t, "System RAM"))
            continue;
        long long s = rdnum("/sys/firmware/memmap/%s/start", e->d_name), en = rdnum("/sys/firmware/memmap/%s/end", e->d_name);
        if (s >= 0 && en > s)
            sum += (unsigned long long)(en - s + 1);
    }
    if (d)
        closedir(d);
    if (!sum)
        return 0;
    unsigned long long step = sum > (3ULL << 30) - (256ULL << 20) ? 1ULL << 30 : 256ULL << 20;
    return (sum + step - 1) / step * step;
}

static unsigned long long meminfo(const char *key)
{
    FILE *f = fopen("/proc/meminfo", "r");
    char l[128];
    unsigned long long v = 0;
    size_t kl = strlen(key);
    while (f && fgets(l, sizeof(l), f))
        if (!strncmp(l, key, kl) && l[kl] == ':') {
            v = strtoull(l + kl + 1, NULL, 10) * 1024;
            break;
        }
    if (f)
        fclose(f);
    return v;
}

static void memory_line(char *out, size_t n)
{
    char a[32], b[32];
    unsigned long long inst = installed_memory(), total = meminfo("MemTotal"), swap = meminfo("SwapTotal");
    out[0] = 0;
    size_of(b, sizeof(b), total, 1);
    if (inst) {
        size_of(a, sizeof(a), inst, 1);
        add(out, n, NULL, _("%s (%s usable)"), a, b);
    } else
        add(out, n, NULL, _("%s usable"), b);
    if (swap) {
        size_of(a, sizeof(a), swap, 1);
        add(out, n, "; ", _("swap %s"), a);
    }
}

/* ---- graphics, displays ---------------------------------------------------------------------------- */

struct gpu { char name[200], driver[32], slot[32]; int boot; };

static int gpus(struct gpu *g, int max)
{
    int k = 0;
    DIR *d = opendir("/sys/class/drm");
    struct dirent *e;
    while (d && (e = readdir(d)) && k < max) {
        int no;
        char tail;
        if (sscanf(e->d_name, "card%d%c", &no, &tail) != 1)
            continue;
        char dir[PATH_MAX], ven[8], dev[8], real[PATH_MAX];
        snprintf(dir, sizeof(dir), "/sys/class/drm/%s/device", e->d_name);
        struct gpu *x = &g[k];
        memset(x, 0, sizeof(*x));
        link_name(x->driver, sizeof(x->driver), "%s/driver", dir);
        if (realpath(dir, real)) {
            const char *b = strrchr(real, '/');
            snprintf(x->slot, sizeof(x->slot), "%s", b ? b + 1 : real);
        }
        if (pci_ids_of(dir, ven, dev))
            device_name(x->name, sizeof(x->name), &pci_ids, ven, dev);
        else if (!strncmp(x->driver, "simple-framebuffer", 18) || strstr(x->slot, "simple-framebuffer"))
            snprintf(x->name, sizeof(x->name), "%s", _("the firmware's frame buffer"));
        else
            snprintf(x->name, sizeof(x->name), "%s", x->driver);
        x->boot = rdnum("%s/boot_vga", dir) == 1;
        k++;
    }
    if (d)
        closedir(d);
    return k;
}

static void gpu_line(char *out, size_t n, const struct gpu *g, int ng)
{
    out[0] = 0;
    for (int k = 0; k < ng; k++)
        if (g[k].boot || ng == 1)
            add(out, n, "; ", *g[k].driver ? "%s (%s)" : "%s", g[k].name, g[k].driver);
    for (int k = 0; k < ng && ng > 1; k++)
        if (!g[k].boot)
            add(out, n, "; ", *g[k].driver ? "%s (%s)" : "%s", g[k].name, g[k].driver);
}

static unsigned isqrt(unsigned long long v)
{
    unsigned long long r = 0, b = 1ULL << 62;
    while (b > v)
        b >>= 2;
    for (; b; b >>= 2)
        if (v >= r + b)
            v -= r + b, r = (r >> 1) + b;
        else
            r >>= 1;
    return (unsigned)r;
}

struct display { char name[128], mode[32], conn[32]; int inches, builtin; };

/* each connected output: its EDID's maker (pnp.ids) and name, its size, its best mode (the first the kernel lists) */
static int displays(struct display *ds, int max)
{
    int k = 0;
    DIR *d = opendir("/sys/class/drm");
    struct dirent *e;
    while (d && (e = readdir(d)) && k < max) {
        const char *dash = strchr(e->d_name, '-');
        char st[32];
        if (strncmp(e->d_name, "card", 4) || !dash ||
            rdf(st, sizeof(st), "/sys/class/drm/%s/status", e->d_name) <= 0 || strcmp(st, "connected"))
            continue;
        struct display *x = &ds[k++];
        memset(x, 0, sizeof(*x));
        snprintf(x->conn, sizeof(x->conn), "%s", dash + 1);
        x->builtin = !strncmp(x->conn, "eDP", 3) || !strncmp(x->conn, "LVDS", 4) || !strncmp(x->conn, "DSI", 3);
        char modes[256];
        rdf(modes, sizeof(modes), "/sys/class/drm/%s/modes", e->d_name);
        modes[strcspn(modes, "\n")] = 0;
        char *xx = strchr(modes, 'x');
        if (xx)
            snprintf(x->mode, sizeof(x->mode), "%.*s \xC3\x97 %s", (int)(xx - modes), modes, xx + 1);
        char p[PATH_MAX];
        unsigned char ed[256];
        snprintf(p, sizeof(p), "/sys/class/drm/%s/edid", e->d_name);
        FILE *f = fopen(p, "rb");
        size_t got = f ? fread(ed, 1, sizeof(ed), f) : 0;
        if (f)
            fclose(f);
        static const unsigned char head[8] = { 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0 };
        if (got < 128 || memcmp(ed, head, 8))
            continue;
        unsigned mfg = (unsigned)ed[8] << 8 | ed[9];
        char id[4] = { (char)('@' + (mfg >> 10 & 31)), (char)('@' + (mfg >> 5 & 31)), (char)('@' + (mfg & 31)), 0 };
        char who[128], m[96], name[16] = "";
        ids_find(&pnp_ids, id, NULL, who, sizeof(who), NULL, 0);
        maker(m, sizeof(m), *who ? who : id);
        for (int j = 54; j <= 108; j += 18)
            if (!ed[j] && !ed[j + 1] && ed[j + 3] == 0xFC) {
                int l = 0;
                while (l < 13 && ed[j + 5 + l] != '\n' && ed[j + 5 + l])
                    name[l] = (char)ed[j + 5 + l], l++;
                while (l && name[l - 1] == ' ')
                    l--;
                name[l] = 0;
            }
        if (*name && !strncasecmp(name, m, strlen(m)))
            snprintf(x->name, sizeof(x->name), "%s", name);
        else if (*name)
            snprintf(x->name, sizeof(x->name), "%s %s", m, name);
        else
            snprintf(x->name, sizeof(x->name), "%s %04X", m, (unsigned)(ed[11] << 8 | ed[10]));
        if (ed[21] && ed[22])                   /* its size, cm: the diagonal in inches, rounded */
            x->inches = (int)((isqrt((unsigned long long)(ed[21] * ed[21] + ed[22] * ed[22]) * 10000ULL) + 127) / 254);
    }
    if (d)
        closedir(d);
    return k;
}

static void display_text(char *out, size_t n, const struct display *x)
{
    out[0] = 0;
    add(out, n, NULL, "%s", *x->name ? x->name : (x->builtin ? _("the built-in display") : _("a display")));
    if (*x->mode)
        add(out, n, ", ", "%s", x->mode);
    if (x->inches)
        add(out, n, ", ", _("%d-inch"), x->inches);
    add(out, n, " ", x->builtin ? _("(built in, %s)") : "(%s)", x->conn);
}

/* ---- disks, network, sound, battery ------------------------------------------------------------------ */

struct disk { char text[200]; };

static int disks(struct disk *ds, int max)
{
    int k = 0;
    struct dirent **list = NULL;
    int nl = scandir("/sys/block", &list, NULL, alphasort);
    for (int i = 0; i < nl; i++) {
        const char *b = list[i]->d_name;
        static const char *const skip[] = { ".", "loop", "ram", "zram", "dm-", "md", "nbd", "fd" };
        int s = 0;
        for (size_t j = 0; j < sizeof(skip) / sizeof(skip[0]); j++)
            s |= !strncmp(b, skip[j], strlen(skip[j]));
        long long sectors = rdnum("/sys/block/%s/size", b);
        int optical = !strncmp(b, "sr", 2);
        if (s || k >= max || (sectors <= 0 && !optical))
            continue;
        char model[96], vendor[64], m[64], real[PATH_MAX] = "", p[PATH_MAX], sz[32], type[16];
        rdf(model, sizeof(model), "/sys/block/%s/device/model", b);
        rdf(vendor, sizeof(vendor), "/sys/block/%s/device/vendor", b);
        snprintf(p, sizeof(p), "/sys/block/%s", b);
        if (!realpath(p, real))
            real[0] = 0;
        char *t = ds[k].text;
        size_t n = sizeof(ds[k].text);
        t[0] = 0;
        maker(m, sizeof(m), junk(vendor) ? "" : vendor);
        if (*m && *model && strncasecmp(model, m, strlen(m)))
            add(t, n, NULL, "%s %s", m, model);
        else if (*model)
            add(t, n, NULL, "%s", model);
        if (optical) {
            add(t, n, " ", "%s", _("(CD/DVD drive)"));
            k++;
            continue;
        }
        size_of(sz, sizeof(sz), (unsigned long long)sectors * 512, 0);
        add(t, n, ", ", "%s", sz);
        int usb = strstr(real, "/usb") != NULL, rot = rdnum("/sys/block/%s/queue/rotational", b) == 1;
        if (!strncmp(b, "mmcblk", 6)) {
            rdf(type, sizeof(type), "/sys/block/%s/device/type", b);
            add(t, n, ", ", "%s", !strcmp(type, "MMC") ? "eMMC" : _("SD card"));
        } else if (!strncmp(b, "nvme", 4))
            add(t, n, ", ", "%s", _("NVMe SSD"));
        else if (!strncmp(b, "vd", 2))
            add(t, n, ", ", "%s", _("virtual disk"));
        else
            add(t, n, ", ", "%s", rot ? _("hard disk") : "SSD");
        if (usb)
            add(t, n, ", ", "USB");
        else if (strstr(real, "/ata"))
            add(t, n, ", ", "SATA");
        /* GemX's: a partition of it named GemX-A, GemX-B or GemX-Live */
        DIR *d = opendir(p);
        struct dirent *e;
        int gemx = 0;
        while (d && (e = readdir(d)))
            if (!strncmp(e->d_name, b, strlen(b))) {
                char ue[512];
                rdf(ue, sizeof(ue), "%s/%s/uevent", p, e->d_name);
                gemx |= strstr(ue, "PARTNAME=GemX-") != NULL;
            }
        if (d)
            closedir(d);
        if (gemx)
            add(t, n, " ", "%s", _("(GemX's)"));
        k++;
    }
    for (int i = 0; i < nl; i++)
        free(list[i]);
    free(list);
    return k;
}

struct net { char name[200], ifname[32], mac[24], state[16], driver[32]; int wifi; long long speed; };

static int nets(struct net *ns, int max)
{
    int k = 0;
    struct dirent **list = NULL;
    int nl = scandir("/sys/class/net", &list, NULL, alphasort);
    for (int i = 0; i < nl; i++) {
        const char *b = list[i]->d_name;
        char p[PATH_MAX], real[PATH_MAX], ven[8], dev[8], prod[128];
        snprintf(p, sizeof(p), "/sys/class/net/%s", b);
        if (b[0] == '.' || !strcmp(b, "lo") || k >= max || !realpath(p, real) || strstr(real, "/virtual/"))
            continue;
        struct net *x = &ns[k];
        memset(x, 0, sizeof(*x));
        x->wifi = exists("%s/wireless", p) || exists("%s/phy80211", p);
        if (!x->wifi && rdnum("%s/type", p) != 1)
            continue;
        snprintf(x->ifname, sizeof(x->ifname), "%s", b);
        rdf(x->mac, sizeof(x->mac), "%s/address", p);
        rdf(x->state, sizeof(x->state), "%s/operstate", p);
        link_name(x->driver, sizeof(x->driver), "%s/device/driver", p);
        char dir[PATH_MAX], bus[32];
        link_name(bus, sizeof(bus), "%s/device/subsystem", p);
        /* a virtio card's device is the virtio bus's (its vendor and device the virtio kind): the PCI card is above */
        snprintf(dir, sizeof(dir), strcmp(bus, "virtio") ? "%s/device" : "%s/device/..", p);
        if (pci_ids_of(dir, ven, dev))
            device_name(x->name, sizeof(x->name), &pci_ids, ven, dev);
        else if (rdf(prod, sizeof(prod), "%s/device/../product", p) > 0)
            snprintf(x->name, sizeof(x->name), "%s", prod);
        else
            snprintf(x->name, sizeof(x->name), "%s", *x->driver ? x->driver : b);
        x->speed = !x->wifi && !strcmp(x->state, "up") ? rdnum("%s/speed", p) : -1;
        k++;
    }
    for (int i = 0; i < nl; i++)
        free(list[i]);
    free(list);
    return k;
}

static void net_text(char *out, size_t n, const struct net *x)
{
    out[0] = 0;
    add(out, n, NULL, "%s: %s", x->wifi ? "Wi-Fi" : "Ethernet", x->name);
}

/* the sound cards: their long names (/proc/asound/cards' " - " part), and their codecs */
static int sounds(char (*out)[200], int max)
{
    FILE *f = fopen("/proc/asound/cards", "r");
    char l[256];
    int k = 0;
    while (f && fgets(l, sizeof(l), f) && k < max) {
        int no;
        char *dash = strstr(l, " - ");
        if (sscanf(l, " %d [", &no) != 1 || !dash)
            continue;
        dash[3 + strcspn(dash + 3, "\n")] = 0;
        snprintf(out[k], 200, "%s", dash + 3);
        char codecs[160] = "";
        for (int c = 0; c < 4; c++) {
            char p[64], cl[160];
            snprintf(p, sizeof(p), "/proc/asound/card%d/codec#%d", no, c);
            FILE *cf = fopen(p, "r");
            while (cf && fgets(cl, sizeof(cl), cf))
                if (!strncmp(cl, "Codec: ", 7)) {
                    cl[strcspn(cl, "\n")] = 0;
                    if (!strstr(cl, "HDMI") && !strstr(cl, "DisplayPort"))
                        add(codecs, sizeof(codecs), ", ", "%s", cl + 7);
                    break;
                }
            if (cf)
                fclose(cf);
        }
        if (*codecs)
            add(out[k], 200, " ", "(%s)", codecs);
        k++;
    }
    if (f)
        fclose(f);
    return k;
}

static int battery_line(char *out, size_t n)
{
    DIR *d = opendir("/sys/class/power_supply");
    struct dirent *e;
    int found = 0;
    out[0] = 0;
    while (d && (e = readdir(d))) {
        char t[32], scope[32], st[32];
        if (e->d_name[0] == '.' || rdf(t, sizeof(t), "/sys/class/power_supply/%s/type", e->d_name) <= 0 ||
            strcmp(t, "Battery"))
            continue;
        rdf(scope, sizeof(scope), "/sys/class/power_supply/%s/scope", e->d_name);
        if (!strcmp(scope, "Device"))           /* (a mouse's, a keyboard's) */
            continue;
        long long cap = rdnum("/sys/class/power_supply/%s/capacity", e->d_name),
                  full = rdnum("/sys/class/power_supply/%s/energy_full", e->d_name),
                  design = rdnum("/sys/class/power_supply/%s/energy_full_design", e->d_name);
        if (full <= 0 || design <= 0)
            full = rdnum("/sys/class/power_supply/%s/charge_full", e->d_name),
            design = rdnum("/sys/class/power_supply/%s/charge_full_design", e->d_name);
        rdf(st, sizeof(st), "/sys/class/power_supply/%s/status", e->d_name);
        if (cap >= 0)
            add(out, n, "; ", "%lld %%", cap);
        const char *s = !strcmp(st, "Charging") ? N_("charging") : !strcmp(st, "Discharging") ? N_("on battery") :
                        !strcmp(st, "Full") ? N_("full") : !strcmp(st, "Not charging") ? N_("not charging") : NULL;
        if (s)
            add(out, n, ", ", "%s", _(s));
        if (full > 0 && design > 0)
            add(out, n, ", ", _("%lld %% of its first capacity"), full * 100 / design);
        found = 1;
    }
    if (d)
        closedir(d);
    return found;
}

/* ---- the summary, the report ------------------------------------------------------------------------- */

static int row(struct si_row *rows, int k, int max, const char *label, const char *value)
{
    if (k >= max || !*value)
        return k;
    rows[k].label = label;
    snprintf(rows[k].value, sizeof(rows[k].value), "%s", value);
    return k + 1;
}

int si_summary(struct si_row *rows, int max)
{
    static char v[1024];
    struct computer c;
    struct cpu u;
    struct gpu g[MAXN];
    struct display ds[MAXN];
    static struct disk dk[MAXN];
    static struct net nt[MAXN];
    static char sn[MAXN][200];
    int k = 0;
    computer(&c);
    computer_line(v, sizeof(v), &c);
    k = row(rows, k, max, N_("Computer"), v);
    k = row(rows, k, max, N_("Model"), c.model);
    firmware_line(v, sizeof(v));
    k = row(rows, k, max, N_("Firmware"), v);
    cpu_info(&u);
    cpu_line(v, sizeof(v), &u);
    k = row(rows, k, max, N_("Processor"), v);
    memory_line(v, sizeof(v));
    k = row(rows, k, max, N_("Memory"), v);
    gpu_line(v, sizeof(v), g, gpus(g, MAXN));
    k = row(rows, k, max, N_("Graphics"), v);
    int n = displays(ds, MAXN);
    v[0] = 0;
    for (int j = 0; j < n; j++) {
        char t[256];
        display_text(t, sizeof(t), &ds[j]);
        add(v, sizeof(v), "; ", "%s", t);
    }
    k = row(rows, k, max, N_("Display"), v);
    n = disks(dk, MAXN);
    v[0] = 0;
    for (int j = 0; j < n; j++)
        add(v, sizeof(v), "; ", "%s", dk[j].text);
    k = row(rows, k, max, N_("Storage"), v);
    n = nets(nt, MAXN);
    v[0] = 0;
    for (int j = 0; j < n; j++) {
        char t[256];
        net_text(t, sizeof(t), &nt[j]);
        add(v, sizeof(v), "; ", "%s", t);
    }
    k = row(rows, k, max, N_("Network"), v);
    n = sounds(sn, MAXN);
    v[0] = 0;
    for (int j = 0; j < n; j++)
        add(v, sizeof(v), "; ", "%s", sn[j]);
    k = row(rows, k, max, N_("Sound"), v);
    if (battery_line(v, sizeof(v)))
        k = row(rows, k, max, N_("Battery"), v);
    system_line(v, sizeof(v));
    k = row(rows, k, max, N_("System"), v);
    return k;
}

static void head(FILE *f, const char *title)
{
    fprintf(f, "\n%s\n", _(title));
}

static void item(FILE *f, const char *label, const char *fmt, ...)
{
    char v[1024];
    va_list a;
    va_start(a, fmt);
    vsnprintf(v, sizeof(v), fmt, a);
    va_end(a);
    if (*v)
        fprintf(f, "  %-14s %s\n", label, v);
}

static void dmi_item(FILE *f, const char *label, const char *file)
{
    char v[128];
    if (rdf(v, sizeof(v), DMI "%s", file) > 0 && !junk(v))
        item(f, label, "%s", v);
}

static void pci_list(FILE *f)
{
    struct dirent **list = NULL;
    int nl = scandir("/sys/bus/pci/devices", &list, NULL, alphasort);
    for (int i = 0; i < nl; i++) {
        const char *b = list[i]->d_name;
        if (b[0] == '.')
            continue;
        char dir[PATH_MAX], ven[8], dev[8], name[256], cls[8], sub[8], cn[96], drv[32];
        snprintf(dir, sizeof(dir), "/sys/bus/pci/devices/%s", b);
        if (!pci_ids_of(dir, ven, dev))
            continue;
        long long c = rdnum("%s/class", dir);
        snprintf(cls, sizeof(cls), "C %02llx", (c >> 16) & 0xff);
        snprintf(sub, sizeof(sub), "%02llx", (c >> 8) & 0xff);
        if (ids_find(&pci_ids, cls, sub, cn, sizeof(cn), cn, sizeof(cn)) == 0)
            snprintf(cn, sizeof(cn), "%s", cls + 2);
        device_name(name, sizeof(name), &pci_ids, ven, dev);
        link_name(drv, sizeof(drv), "%s/driver", dir);
        fprintf(f, "  %s  %s: %s [%s:%s]%s%s%s\n", strncmp(b, "0000:", 5) ? b : b + 5, cn, name, ven, dev,
                *drv ? " (" : "", drv, *drv ? ")" : "");
    }
    for (int i = 0; i < nl; i++)
        free(list[i]);
    free(list);
}

static void usb_list(FILE *f)
{
    struct dirent **list = NULL;
    int nl = scandir("/sys/bus/usb/devices", &list, NULL, alphasort);
    for (int i = 0; i < nl; i++) {
        const char *b = list[i]->d_name;
        if (b[0] == '.' || strchr(b, ':') || !strncmp(b, "usb", 3))
            continue;
        char ven[16], dev[16], prod[128], manu[128], name[256];
        if (rdf(ven, sizeof(ven), "/sys/bus/usb/devices/%s/idVendor", b) <= 0 ||
            rdf(dev, sizeof(dev), "/sys/bus/usb/devices/%s/idProduct", b) <= 0)
            continue;
        rdf(prod, sizeof(prod), "/sys/bus/usb/devices/%s/product", b);
        rdf(manu, sizeof(manu), "/sys/bus/usb/devices/%s/manufacturer", b);
        if (*prod && *manu && !strstr(prod, manu))
            snprintf(name, sizeof(name), "%s %s", manu, prod);
        else if (*prod)
            snprintf(name, sizeof(name), "%s", prod);
        else
            device_name(name, sizeof(name), &usb_ids, ven, dev);
        long long sp = rdnum("/sys/bus/usb/devices/%s/speed", b);
        fprintf(f, "  %-8s %s [%s:%s]", b, name, ven, dev);
        if (sp > 0)
            fprintf(f, ", %lld Mb/s", sp);
        fputc('\n', f);
    }
    for (int i = 0; i < nl; i++)
        free(list[i]);
    free(list);
}

void si_report(FILE *f)
{
    char v[1024];
    struct computer c;
    struct cpu u;
    struct utsname un;
    computer(&c);
    fprintf(f, "%s\n", _("System Info"));
    head(f, N_("Computer"));
    computer_line(v, sizeof(v), &c);
    item(f, _("Name:"), "%s", v);
    item(f, _("Model:"), "%s", c.model);
    dmi_item(f, _("Maker:"), "sys_vendor");
    dmi_item(f, _("Product:"), "product_name");
    dmi_item(f, _("Version:"), "product_version");
    dmi_item(f, _("Family:"), "product_family");
    dmi_item(f, _("Board:"), "board_name");
    if (!uname(&un))
        item(f, _("Its name:"), "%s", un.nodename);
    head(f, N_("Firmware"));
    firmware_line(v, sizeof(v));
    item(f, _("Firmware:"), "%s", v);
    head(f, N_("Processor"));
    cpu_info(&u);
    item(f, _("Name:"), "%s", u.name);
    cpu_line(v, sizeof(v), &u);
    item(f, _("Cores:"), "%s", strchr(v, ':') ? strchr(v, ':') + 2 : "");
    item(f, _("Runs:"), "%s", u.flags_level);
    item(f, _("Cache:"), "%s", u.cache);
    if (u.vm)
        item(f, _("Note:"), "%s", _("in a virtual machine"));
    head(f, N_("Memory"));
    memory_line(v, sizeof(v));
    item(f, _("Memory:"), "%s", v);
    head(f, N_("Graphics"));
    struct gpu g[MAXN];
    int n = gpus(g, MAXN);
    for (int k = 0; k < n; k++)
        item(f, _("Card:"), "%s%s%s%s%s", g[k].name, *g[k].driver ? ", " : "", g[k].driver,
             g[k].boot ? ", " : "", g[k].boot ? _("the one the computer starts on") : "");
    struct display ds[MAXN];
    n = displays(ds, MAXN);
    for (int k = 0; k < n; k++) {
        display_text(v, sizeof(v), &ds[k]);
        item(f, _("Display:"), "%s", v);
    }
    head(f, N_("Storage"));
    static struct disk dk[MAXN];
    n = disks(dk, MAXN);
    for (int k = 0; k < n; k++)
        item(f, _("Disk:"), "%s", dk[k].text);
    head(f, N_("Network"));
    static struct net nt[MAXN];
    n = nets(nt, MAXN);
    for (int k = 0; k < n; k++) {
        item(f, nt[k].wifi ? "Wi-Fi:" : "Ethernet:", "%s (%s, %s)", nt[k].name, nt[k].ifname, nt[k].driver);
        item(f, "", "%s %s, %s", _("address"), nt[k].mac, nt[k].state);
        if (nt[k].speed > 0)
            item(f, "", _("%lld Mb/s"), nt[k].speed);
    }
    head(f, N_("Sound"));
    static char sn[MAXN][200];
    n = sounds(sn, MAXN);
    for (int k = 0; k < n; k++)
        item(f, _("Card:"), "%s", sn[k]);
    if (battery_line(v, sizeof(v))) {
        head(f, N_("Battery"));
        item(f, _("Battery:"), "%s", v);
    }
    head(f, N_("System"));
    system_line(v, sizeof(v));
    item(f, _("System:"), "%s", v);
    head(f, N_("PCI devices"));
    pci_list(f);
    head(f, N_("USB devices"));
    usb_list(f);
}

#ifdef SYSINFO_MAIN
/* /System/bin/sysinfo: the report; -s the summary, a line each */
int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-s")) {
        struct si_row rows[SI_ROWS];
        int n = si_summary(rows, SI_ROWS);
        for (int k = 0; k < n; k++)
            printf("%s: %s\n", rows[k].label, rows[k].value);
        return 0;
    }
    if (argc > 1) {
        fprintf(stderr, "usage: sysinfo [-s]\n  the computer's hardware as Linux sees it; -s: the summary, a line each\n");
        return 2;
    }
    si_report(stdout);
    return 0;
}
#endif
