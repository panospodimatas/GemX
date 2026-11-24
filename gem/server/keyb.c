/* GemX -- GEM.PRG's keyboard: evdev's keys as the ST's, in the layout
 * in force (X5; the NetBSD edition's keyb.c, N6c, plan D16).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The keys are evdev's events, from every keyboard (/dev/input/event*
 * with letter keys; $GEM_KEYBOARD names one), each grabbed while GEM
 * runs (EVIOCGRAB: the console doesn't see them too), read by GEM.PRG's
 * loop.  Linux's key codes are a PC keyboard's set-1 scan codes for the
 * main block and the keypad, other numbers for the keys after an E0
 * prefix: each becomes the NetBSD edition's form (set 1; 0x80 + the code after E0),
 * whatever the keyboard (PS/2, USB, virtio).  That becomes the ST's scan
 * code as the bare-metal edition's USB keyboard made it (bios/rpi64_usbad.c's table): the main block and
 * F1-F10 the same, the keypad the ST's (0x63-0x72), End Undo, the Menu
 * key Help, the 102nd key 0x60; PgUp, PgDn, F11, F12 nothing.  The scan code
 * becomes a character as EmuTOS's ikbd.c's convert_scancode does: the
 * layout's tables, Shift, Caps Lock, Control, Alt's tables and Alt with
 * the keypad's digits, Shift with F1-F10 F11-F20, the dead keys, the
 * hot switch of a dual keyboard (Control+Shift let go alone).
 *
 * The layout is the _AKP cookie's (Ssystem; the Desktop's Settings set
 * it): US is built in (sys/tos/tos_keyb_us.h, EmuTOS's), the others are
 * the bare-metal edition's .KBD files in /System/GEM/share/keymaps (tools/mkkbd.py,
 * from EmuTOS's tables in gem/kbd).  The keys repeat as TOS's: 400 ms,
 * then every 33 ms.
 *
 * N7j (D19's one keyboard path): each key also carries its character's
 * Unicode, made here once -- a byte past 0x7F the layout's set's (GR's
 * Greek, RU's Cyrillic, L2's for CZ, HU, PL and RO, TR's, SA's ISO-8859-6
 * Arabic, the ST's for the others) -- so GEM's fields, the Console, GTK and
 * SDL take the same character.  The Compose key (the right-hand Windows or
 * Command key) and two characters make one (compose.h); a result outside
 * the layout's set reaches old programs as no character, new ones whole.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#ifndef __USE_TIME_BITS64
#define __USE_TIME_BITS64
#endif
#include <linux/input.h>
_Static_assert(sizeof(struct input_event) == 2 * sizeof(long) + 8, "input_event as the kernel writes it");
#include "keyb.h"
#include "../lib/sys/gemsys.h"

typedef uint8_t UBYTE;
typedef int16_t WORD;
#include "../../lib/tos/kbd.h"
#include "../../lib/tos/keyb_us.h"
#include "../lib/vdi/codepages.h"          /* the Atari character sets */
#include "compose.h"

/* Linux's key codes this file needs, named before the ST's KEY_ names below take some of them */
enum {
    LX_KPENTER = KEY_KPENTER,
    LX_RIGHTCTRL = KEY_RIGHTCTRL,
    LX_KPSLASH = KEY_KPSLASH,
    LX_SYSRQ = KEY_SYSRQ,
    LX_RIGHTALT = KEY_RIGHTALT,
    LX_HOME = KEY_HOME,
    LX_UP = KEY_UP,
    LX_PAGEUP = KEY_PAGEUP,
    LX_LEFT = KEY_LEFT,
    LX_RIGHT = KEY_RIGHT,
    LX_END = KEY_END,
    LX_DOWN = KEY_DOWN,
    LX_PAGEDOWN = KEY_PAGEDOWN,
    LX_INSERT = KEY_INSERT,
    LX_DELETE = KEY_DELETE,
    LX_LEFTMETA = KEY_LEFTMETA,
    LX_RIGHTMETA = KEY_RIGHTMETA,
    LX_COMPOSE = KEY_COMPOSE,
    LX_F12 = KEY_F12,
    LX_A = KEY_A,
    LX_SPACE = KEY_SPACE,
    LX_MAX = KEY_MAX,
};
#undef KEY_ENTER
#undef KEY_BACKSPACE
#undef KEY_TAB
#undef KEY_UNDO
#undef KEY_HELP
#undef KEY_F1
#undef KEY_F10
#undef KEY_HOME

#define LAYOUTS     "/System/GEM/share/keymaps"

#define MODE_RSHIFT 0x01
#define MODE_LSHIFT 0x02
#define MODE_SHIFT  (MODE_RSHIFT | MODE_LSHIFT)
#define MODE_CTRL   0x04
#define MODE_ALT    0x08
#define MODE_CAPS   0x10

#define KEY_RETURN      0x1c
#define KEY_ENTER       0x72
#define KEY_ESCAPE      0x01
#define KEY_BACKSPACE   0x0e
#define KEY_TAB         0x0f
#define KEY_UNDO        0x61
#define KEY_HELP        0x62
#define KEY_F1          0x3b
#define KEY_F10         0x44
#define KEY_HOME        0x47
#define KEY_LTARROW     0x4b
#define KEY_RTARROW     0x4d
#define KEY_CTRL_HOME   0x77
#define KEY_CTRL_LTARROW 0x73
#define KEY_CTRL_RTARROW 0x74
#define KEYPAD_START    0x67
#define KEYPAD_END      0x70
#define TOPROW_START    0x02
#define TOPROW_END      0x0d
#define KEY_LSHIFT      0x2a
#define KEY_RSHIFT      0x36
#define KEY_CTRL        0x1d
#define KEY_ALT         0x38
#define KEY_CAPS        0x3a

#define KEYBOARDS 8
static int fds[KEYBOARDS], nfds;    /* each keyboard's evdev fd */
static int shifty;                  /* the shift keys, Kbshift's bits */
static int kb_dead = -1, kb_altnum = -1, kb_switched, hot_armed;
static struct keytbl cur;           /* the layout in force */
static char cur_name[9];
static uint8_t *file_tables;        /* a .KBD file's, cur's tables point into it */

/* the repeat: the last key down, when it next repeats */
static int rep_code = -1;
static int16_t rep_key, rep_ks;
static uint32_t rep_uc;
static int64_t rep_at;
/* X15: the PC's own modifiers (AltGr apart from Alt, the Windows keys) and the key being given, its Linux keycode
 * with them (keyb_pc: libaes's ot_key_pc, SDL's GEM driver's) */
static uint32_t pc_mods, pc_now, rep_pc;

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* ---- the layouts ------------------------------------------------------------------- */

static const uint8_t *table(const uint8_t *b, size_t n, size_t *at, size_t want)
{
    if (*at + 2 > n)
        return NULL;
    size_t l = (size_t)(b[*at] | b[*at + 1] << 8);
    const uint8_t *t = b + *at + 2;
    if (*at + 2 + l > n || (want && l != want) || (!want && (l == 0 || t[l - 1] != 0)))
        return NULL;
    *at += 2 + l;
    return t;
}

/* a .KBD file (the bare-metal edition's O7d format, tools/mkkbd.py) into cur: 0, or -1 */
static int load_kbd(const char *name)
{
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.KBD", LAYOUTS, name);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    uint8_t *b = malloc(65536);
    size_t n = b ? fread(b, 1, 65536, f) : 0;
    fclose(f);
    if (n < 392 + 6 || memcmp(b, "OTKB", 4) || b[4] != 1 || b[5] > 7) {
        free(b);
        return -1;
    }
    unsigned ndead = b[5], features = (unsigned)(b[6] | b[7] << 8);
    static const UBYTE *dead[8];
    struct keytbl k;
    memset(&k, 0, sizeof(k));
    k.norm = b + 8;
    k.shft = b + 136;
    k.caps = b + 264;
    size_t at = 392, want = (features & DUAL_KEYBOARD) ? 128 : 0;
    k.altnorm = table(b, n, &at, want);
    k.altshft = table(b, n, &at, want);
    k.altcaps = table(b, n, &at, want);
    for (unsigned i = 0; i < ndead; i++)
        dead[i] = table(b, n, &at, 0);
    int ok = k.altnorm && k.altshft && k.altcaps;
    for (unsigned i = 0; i < ndead; i++)
        ok &= dead[i] != NULL;
    if (!ok) {
        free(b);
        return -1;
    }
    dead[ndead] = NULL;
    k.dead = ndead ? dead : NULL;
    k.features = (WORD)features;
    free(file_tables);
    file_tables = b;
    cur = k;
    return 0;
}

static void set_of_layout(const char *n);

/* the layout of the _AKP cookie's, if it changed: US built in, else its file (none: US) */
static void layout_now(void)
{
    char n[9];
    gemsys_keyb_name(n);
    if (!n[0])
        strcpy(n, "US");
    if (!strcmp(n, cur_name) && cur.norm)
        return;
    snprintf(cur_name, sizeof(cur_name), "%s", n);
    set_of_layout(n);                       /* N7j: its bytes' Unicode */
    kb_dead = -1;
    kb_switched = 0;
    if (strcmp(n, "US") && load_kbd(n) == 0) {
        printf("GEM: keyboard %s (%s/%s.KBD)\n", n, LAYOUTS, n);
        return;
    }
    if (strcmp(n, "US"))
        printf("GEM: keyboard %s: no %s/%s.KBD, US\n", n, LAYOUTS, n);
    cur = keytbl_us;
}

/* ---- the keys ---------------------------------------------------------------------- */

/* HID usage (page 7) to the ST's scan code: the bare-metal edition's bios/rpi64_usbad.c (from bios/usb_hid.c, which
 * has the reasons); 0 none */
static const uint8_t hid_to_atari[0x66] = {
    0, 0, 0, 0,
    0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23,
    0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19,
    0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d,
    0x15, 0x2c,
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b,
    0x1c, 0x01, 0x0e, 0x0f, 0x39, 0x0c, 0x0d, 0x1a, 0x1b, 0x2b,
    0x2b, 0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3a,
    0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44,
    0, 0,
    0, 0, 0, 0x52, 0x47, 0x49, 0x53, 0x61, 0x51, 0x4d, 0x4b, 0x50, 0x48,   /* Page Up/Down: the PC's 0x49/0x51 (N7e) */
    0, 0x65, 0x66, 0x4a, 0x4e, 0x72,
    0x6d, 0x6e, 0x6f, 0x6a, 0x6b, 0x6c, 0x67, 0x68, 0x69, 0x70, 0x71,
    0x60, 0x62,
};

/* a USB keyboard's keycode (its HID usage; the modifiers 0xE0-0xE7) as the ST's scan code, 0 none */
static int st_scan_usb(unsigned kc)
{
    switch (kc) {
    case 0xe0: case 0xe4: return KEY_CTRL;
    case 0xe1: return KEY_LSHIFT;
    case 0xe5: return KEY_RSHIFT;
    case 0xe2: case 0xe6: return KEY_ALT;
    }
    return kc < sizeof(hid_to_atari) ? hid_to_atari[kc] : 0;
}

/* a PC keyboard's keycode (set 1; 0x80 + the code after E0) as the ST's scan code, 0 none */
static int st_scan(unsigned kc)
{
    static const uint8_t keypad[0x54 - 0x47] = {   /* 0x47..0x53 without E0: the keypad */
        0x67, 0x68, 0x69, 0x4a, 0x6a, 0x6b, 0x6c, 0x4e, 0x6d, 0x6e, 0x6f, 0x70, 0x71 };
    if (kc < 0x80) {
        if (kc >= 0x47 && kc <= 0x53)
            return keypad[kc - 0x47];
        switch (kc) {
        case 0x37: return 0x66;             /* keypad * */
        case 0x45: case 0x46: case 0x57: case 0x58: return 0;   /* Num Lock, Scroll Lock, F11, F12 */
        case 0x56: return 0x60;             /* the 102nd key */
        }
        return kc <= 0x44 ? (int)kc : 0;
    }
    switch (kc) {
    case 0x9c: return 0x72;                 /* keypad Enter */
    case 0x9d: return KEY_CTRL;             /* right Control */
    case 0xb5: return 0x65;                 /* keypad / */
    case 0xb8: return KEY_ALT;              /* AltGr */
    case 0xc7: return KEY_HOME;
    case 0xc8: return 0x48;
    case 0xc9: return 0x49;                 /* Page Up: the PC's code (N7e), no ST key; GTK's */
    case 0xd1: return 0x51;                 /* Page Down */
    case 0xcb: return KEY_LTARROW;
    case 0xcd: return KEY_RTARROW;
    case 0xcf: return KEY_UNDO;             /* End */
    case 0xd0: return 0x50;
    case 0xd2: return 0x52;                 /* Insert */
    case 0xd3: return 0x53;                 /* Delete */
    case 0xdd: return KEY_HELP;             /* Menu */
    }
    return 0;
}

/* EmuTOS's convert_scancode (bios/ikbd.c), without the mouse keys: the character, -1 none yet
 * (a dead key, Alt and the keypad); *sc changed for some */
static int convert(int *sc)
{
    int scancode = *sc, ascii;
    const UBYTE *a;

    switch (scancode) {
    case KEY_RETURN:
    case KEY_ENTER:
        if (shifty & MODE_CTRL)
            return 0x0a;
        /* fall through */
    case KEY_ESCAPE:
    case KEY_BACKSPACE:
    case KEY_TAB:
    case KEY_UNDO:
        return cur.norm[scancode];
    }
    if (shifty & MODE_ALT) {
        if (scancode >= KEYPAD_START && scancode <= KEYPAD_END) {
            kb_altnum = (kb_altnum < 0 ? 0 : kb_altnum * 10) + "\7\10\11\4\5\6\1\2\3\0"[scancode - KEYPAD_START];
            return -1;
        }
        if (scancode >= TOPROW_START && scancode <= TOPROW_END) {
            *sc += 0x76;
            return 0;
        }
    } else if ((shifty & MODE_SHIFT) && scancode >= KEY_F1 && scancode <= KEY_F10) {
        *sc += 0x19;
        return 0;
    }
    if (shifty & MODE_ALT) {
        a = (shifty & MODE_SHIFT) ? cur.shft : (shifty & MODE_CAPS) ? cur.caps : cur.norm;
        ascii = a[scancode];
        if (!(cur.features & DUAL_KEYBOARD)) {
            a = (shifty & MODE_SHIFT) ? cur.altshft : (shifty & MODE_CAPS) ? cur.altcaps : cur.altnorm;
            while (a && *a && *a != scancode)
                a += 2;
            if (a && *a++)
                ascii = *a;
        }
        if ((ascii >= 'A' && ascii <= 'Z') || (ascii >= 'a' && ascii <= 'z'))
            ascii = 0;
    } else {
        if (shifty & MODE_SHIFT)
            a = kb_switched ? cur.altshft : cur.shft;
        else if (shifty & MODE_CAPS)
            a = kb_switched ? cur.altcaps : cur.caps;
        else
            a = kb_switched ? cur.altnorm : cur.norm;
        ascii = a[scancode];
    }
    if ((shifty & MODE_CTRL) && ascii >= 0x80) {   /* the bare-metal edition's C6: Control and the Latin letter on the key */
        UBYTE latin = cur.caps[scancode];
        if (latin && latin < 0x80)
            ascii = latin;
    }
    if (shifty & MODE_CTRL) {
        switch (ascii) {
        case '-': ascii = 0x1f; break;
        case '2': ascii = 0x00; break;
        case '6': ascii = 0x1e; break;
        }
        switch (scancode) {
        case KEY_HOME: *sc = KEY_CTRL_HOME; break;
        case KEY_LTARROW: *sc = KEY_CTRL_LTARROW; break;
        case KEY_RTARROW: *sc = KEY_CTRL_RTARROW; break;
        default: ascii &= 0x1f;
        }
    } else if (kb_dead >= 0) {
        a = cur.dead ? cur.dead[kb_dead] : NULL;
        while (a && *a && *a != ascii)
            a += 2;
        if (a && *a++)
            ascii = *a;
        kb_dead = -1;
    } else if (ascii >= DEADMIN && ascii <= DEADMAX && cur.dead) {
        kb_dead = ascii - DEADMIN;
        return -1;
    }
    return ascii;
}

/* Linux's code for a key after E0 as set 1's 0x80 + the code (the NetBSD edition's pckbd form), 0 none */
static unsigned pc_code(unsigned code)
{
    static const struct { uint16_t linux_code; uint8_t pc; } e0[] = {
        { LX_KPENTER, 0x9c }, { LX_RIGHTCTRL, 0x9d }, { LX_KPSLASH, 0xb5 }, { LX_SYSRQ, 0xb7 },
        { LX_RIGHTALT, 0xb8 }, { LX_HOME, 0xc7 }, { LX_UP, 0xc8 }, { LX_PAGEUP, 0xc9 },
        { LX_LEFT, 0xcb }, { LX_RIGHT, 0xcd }, { LX_END, 0xcf }, { LX_DOWN, 0xd0 },
        { LX_PAGEDOWN, 0xd1 }, { LX_INSERT, 0xd2 }, { LX_DELETE, 0xd3 }, { LX_LEFTMETA, 0xdb },
        { LX_RIGHTMETA, 0xdc }, { LX_COMPOSE, 0xdd },
    };
    if (code <= LX_F12 && code != 84 && code != 85)
        return code;                    /* the main block, the keypad, F1-F12, the 102nd key: set 1 */
    for (size_t i = 0; i < sizeof(e0) / sizeof(e0[0]); i++)
        if (e0[i].linux_code == code)
            return e0[i].pc;
    return 0;
}

/* a device with letter keys: a keyboard (not a power button, not a mouse's buttons) */
static int is_keyboard(int fd)
{
    unsigned long keys[LX_MAX / (8 * sizeof(long)) + 1];
    memset(keys, 0, sizeof(keys));
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0)
        return 0;
    return (keys[LX_A / (8 * sizeof(long))] >> (LX_A % (8 * sizeof(long)))) & 1 &&
           (keys[LX_SPACE / (8 * sizeof(long))] >> (LX_SPACE % (8 * sizeof(long)))) & 1;
}

static void open_one(const char *dev, int must)
{
    int fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0 || nfds == KEYBOARDS)
        return;
    if (!must && !is_keyboard(fd)) {
        close(fd);
        return;
    }
    char name[64] = "?";
    ioctl(fd, EVIOCGNAME(sizeof(name)), name);
    ioctl(fd, EVIOCGRAB, 1);            /* GEM's alone while it runs */
    fds[nfds++] = fd;
    printf("GEM: keyboard %s (%s)\n", dev, name);
}

int keyb_open(int *out, int max)
{
    const char *dev = getenv("GEM_KEYBOARD");
    if (dev && *dev)
        open_one(dev, 1);
    else
        for (int k = 0; k < 32; k++) {
            char p[32];
            snprintf(p, sizeof(p), "/dev/input/event%d", k);
            open_one(p, 0);
        }
    if (!nfds)
        printf("GEM: no keyboard\n");
    layout_now();
    for (int k = 0; k < nfds && k < max; k++)
        out[k] = fds[k];
    return nfds;
}

uint32_t keyb_pc(void)
{
    return pc_now;
}

/* a modifier's PCK_ bit (libaes's aes.h), 0 another key */
static uint32_t pc_mod_bit(unsigned code)
{
    switch (code) {
    case KEY_LEFTSHIFT: return 0x00010000;
    case KEY_RIGHTSHIFT: return 0x00020000;
    case KEY_LEFTCTRL: return 0x00040000;
    case KEY_RIGHTCTRL: return 0x00080000;
    case KEY_LEFTALT: return 0x00100000;
    case KEY_RIGHTALT: return 0x00200000;
    case KEY_LEFTMETA: return 0x00400000;
    case KEY_RIGHTMETA: return 0x00800000;
    }
    return 0;
}

int16_t keyb_shift(void)
{
    return (int16_t)shifty;
}

/* ---- a key's character as Unicode (N7j) ------------------------------------------- */

static const uint16_t *cur_set;     /* the layout's set past 0x7F; NULL: SA's ISO-8859-6 */
static int cur_arabic;

static void set_of_layout(const char *n)
{
    static const struct { const char *kbd, *set; } sets[] = {
        { "GR", "GR" }, { "RU", "RU" }, { "CZ", "L2" }, { "HU", "L2" }, { "PL", "L2" }, { "RO", "L2" },
        { "TR", "TR" },
    };
    /* GemX's own layouts (tools/genkbd.py, 2026-11-22): their bytes in a PC code page (D33) */
    static const struct { const char *kbd; unsigned pc; } pcs[] = {
        { "UA", 1125 }, { "BY", 1131 }, { "BG", 866 }, { "RS", 855 }, { "MK", 855 }, { "IL", 862 }, { "SK", 852 },
        { "HR", 852 }, { "AL", 852 }, { "EE", 775 }, { "LV", 775 }, { "LT", 775 }, { "IS", 861 }, { "BE", 858 },
        { "CF", 858 }, { "LA", 858 },
    };
    cur_arabic = !strcmp(n, "SA");
    cur_set = atari_set_high("ST");
    for (size_t k = 0; k < sizeof(sets) / sizeof(sets[0]); k++)
        if (!strcmp(n, sets[k].kbd))
            cur_set = atari_set_high(sets[k].set);
    for (size_t k = 0; k < sizeof(pcs) / sizeof(pcs[0]); k++)
        if (!strcmp(n, pcs[k].kbd))
            cur_set = codepage_high(pcs[k].pc);
}

static uint32_t unicode_of(int byte)
{
    byte &= 0xFF;
    if (byte < 0x80)
        return (uint32_t)byte;
    if (cur_arabic) {                       /* ISO-8859-6 (the bare-metal edition's C6 AR set); 0xFB its lam-alef */
        if (byte == 0xFB)
            return 0xFEFB;
        if (byte == 0xA0 || byte == 0xA4 || byte == 0xAD)
            return (uint32_t)byte;
        return byte >= 0xAC ? 0x0600u + (uint32_t)(byte - 0xA0) : 0;
    }
    return cur_set ? cur_set[byte - 0x80] : (uint32_t)byte;
}

/* the layout's byte for a character, 0 if its set has none (old programs' character) */
static int byte_of(uint32_t u)
{
    if (u < 0x80)
        return (int)u;
    for (int b = 0x80; b < 0x100; b++)
        if (unicode_of(b) == u)
            return b;
    return 0;
}

static uint32_t utf8_first(const char *s)
{
    const unsigned char *u = (const unsigned char *)s;
    if (u[0] < 0x80)
        return u[0];
    if (u[0] < 0xE0)
        return (uint32_t)(u[0] & 0x1F) << 6 | (u[1] & 0x3F);
    return (uint32_t)(u[0] & 0x0F) << 12 | (uint32_t)(u[1] & 0x3F) << 6 | (u[2] & 0x3F);
}

static int compose_state;           /* 0 none, 1 the Compose key down, 2 its first character typed */
static uint32_t compose_first;

/* a character typed while Compose is on: 1 taken (*out the result, 0 none yet or no such sequence) */
static int compose_take(uint32_t uc, uint32_t *out)
{
    *out = 0;
    if (!compose_state || uc < ' ')
        return 0;
    if (compose_state == 1) {
        compose_first = uc;
        compose_state = 2;
        return 1;
    }
    compose_state = 0;
    for (int pass = 0; pass < 2; pass++)
        for (size_t k = 0; k < sizeof(compose_table) / sizeof(compose_table[0]); k++) {
            uint32_t a = (uint8_t)compose_table[k].a, b = (uint8_t)compose_table[k].b;
            if ((pass == 0 && a == compose_first && b == uc) || (pass == 1 && b == compose_first && a == uc)) {
                *out = utf8_first(compose_table[k].out);
                return 1;
            }
        }
    return 1;                               /* no such sequence: nothing */
}

static void down(int sc, keyb_fn key)
{
    if (!sc)
        return;
    layout_now();                           /* N7j: a layout chosen since, in force before its keys -- the hot
                                             * switch (Control+Shift) too, which a new layout would undo */
    switch (sc) {
    case KEY_RSHIFT: shifty |= MODE_RSHIFT; break;
    case KEY_LSHIFT: shifty |= MODE_LSHIFT; break;
    case KEY_CTRL: shifty |= MODE_CTRL; break;
    case KEY_ALT: shifty |= MODE_ALT; break;
    case KEY_CAPS: shifty ^= MODE_CAPS; break;
    default:
        layout_now();
        hot_armed = 0;
        int scan = sc, ascii = convert(&scan);
        if (ascii < 0)
            return;
        uint32_t uc = (shifty & (MODE_CTRL | MODE_ALT)) && ascii < 0x20 ? (uint32_t)ascii : unicode_of(ascii), made;
        if (compose_take(uc, &made)) {      /* Compose's: its result typed, the keys before it not */
            if (made) {
                int b = byte_of(made);
                key((int16_t)(scan << 8 | b), (int16_t)shifty, made);
                if (getenv("GEMTRACE_INPUT")) {
                    printf("GEM: composed U+%04X\n", (unsigned)made);
                    fflush(stdout);
                }
            }
            return;
        }
        rep_code = sc;
        rep_key = (int16_t)(scan << 8 | (ascii & 0xff));
        rep_ks = (int16_t)shifty;
        rep_uc = uc;
        rep_pc = pc_now;
        rep_at = now_ms() + 400;
        key(rep_key, rep_ks, rep_uc);
        return;
    }
    rep_code = -1;
    if ((shifty & MODE_CTRL) && (shifty & MODE_SHIFT) && !(shifty & MODE_ALT))
        hot_armed = 1;                      /* the hot switch: on its release, alone */
}

static void up(int sc, keyb_fn key)
{
    if (sc == rep_code)
        rep_code = -1;
    switch (sc) {
    case KEY_RSHIFT: shifty &= ~MODE_RSHIFT; break;
    case KEY_LSHIFT: shifty &= ~MODE_LSHIFT; break;
    case KEY_CTRL: shifty &= ~MODE_CTRL; break;
    case KEY_ALT:
        shifty &= ~MODE_ALT;
        if (kb_altnum >= 0) {               /* Alt and the keypad's digits: that character */
            key((int16_t)(kb_altnum & 0xff), (int16_t)shifty, unicode_of(kb_altnum & 0xff));
            kb_altnum = -1;
        }
        break;
    }
    if (hot_armed && !((shifty & MODE_CTRL) && (shifty & MODE_SHIFT))) {
        hot_armed = 0;
        if (cur.features & DUAL_KEYBOARD)
            kb_switched ^= 1;
    }
}

void keyb_read(keyb_fn key)
{
    struct input_event ev[32];
    ssize_t n;
    for (int k = 0; k < nfds; k++)
        while ((n = read(fds[k], ev, sizeof(ev))) > 0)
            for (ssize_t i = 0; i < n / (ssize_t)sizeof(ev[0]); i++) {
                if (ev[i].type == EV_SYN && ev[i].code == SYN_DROPPED) {     /* events lost: none held */
                    shifty &= MODE_CAPS;
                    pc_mods = 0;
                    rep_code = -1;
                    continue;
                }
                if (ev[i].type != EV_KEY || ev[i].value == 2)      /* evdev's own repeat: GEM repeats itself */
                    continue;
                uint32_t mb = pc_mod_bit(ev[i].code);               /* X15: the PC's modifiers, as they are */
                if (mb)
                    pc_mods = ev[i].value ? pc_mods | mb : pc_mods & ~mb;
                pc_now = ev[i].code | pc_mods | ((shifty & MODE_CAPS) ? 0x01000000u : 0);
                unsigned kc = pc_code(ev[i].code);
                if (getenv("GEMTRACE_INPUT"))      /* each event as it is read, its time and the read's */
                    printf("GEM: key event %u %#x (%u) at %lld.%03ld, read at %lld\n", ev[i].value, kc, ev[i].code,
                           (long long)ev[i].input_event_sec, (long)ev[i].input_event_usec / 1000, (long long)now_ms());
                if (kc == 0xdc) {                   /* the right Windows/Command key */
                    if (ev[i].value == 1)
                        compose_state = 1;          /* Compose: the next two characters make one */
                    continue;
                }
                int sc = kc ? st_scan(kc) : 0;
                if (ev[i].value == 1 && !sc && !mb && ev[i].code < KEY_MAX)
                    key(0, (int16_t)shifty, 0);     /* X15: a key an ST hasn't (F11, F12...): word 0, its PC key
                                                     * for the programs that asked (ot_key_pc) */
                else if (ev[i].value == 1 && sc)
                    down(sc, key);
                else if (ev[i].value == 0 && sc)
                    up(sc, key);
                if (ev[i].value == 0 && !mb && ev[i].code < KEY_MAX) {
                    pc_now |= 0x80000000u;          /* X15: its release (PCK_UP), for the programs that asked: a
                                                     * game's key held down, not pressed again and again */
                    key(0, (int16_t)shifty, 0);
                }
            }
}

int64_t keyb_repeat(int64_t now, keyb_fn key)
{
    if (rep_code < 0)
        return -1;
    now = now_ms();                         /* its own clock: the caller's is the wall clock's ms */
    if (now >= rep_at) {
        pc_now = rep_pc;
        key(rep_key, rep_ks, rep_uc);
        rep_at = now + 33;
    }
    return rep_at - now;
}
