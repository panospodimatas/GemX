/* GemX -- GEM.PRG's mouse: evdev's pointers (X5; the NetBSD edition's mouse.c, N6c, plan D16).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Every pointer (/dev/input/event* with a left button and either relative axes -- a mouse, a
 * touchpad in relative mode -- or absolute ones -- a tablet, QEMU's virtio and USB tablets;
 * $GEM_MOUSE names one), grabbed while GEM runs and read by GEM.PRG's loop: its moves and its
 * buttons -- the left GEM's bit 0, the right bit 1 -- go to the screen's VDI (vdi_mouse_moved,
 * vdi_mouse_buttons), which keeps the position, draws the cursor and calls the vectors GEM.PRG
 * set.  An absolute device's position is scaled to the screen (mouse_screen) and given as the
 * move from the last one; at its first, the cursor is first moved against the top left corner, so
 * that the moves start from a place both know, then to where the device is (both axes, EVIOCGABS:
 * evdev repeats no value that did not change).  A move before a button's change is given first, so a click lands
 * where it was made.  The wheel (REL_WHEEL, REL_HWHEEL; an old QEMU virtio mouse's BTN_GEAR_UP/DOWN): three lines a
 * notch, down and right positive, after the moves before it (the high-resolution codes beside them not counted twice).
 *
 * A touchpad (absolute axes and a finger tool, BTN_TOOL_FINGER, and not a screen's, INPUT_PROP_DIRECT: a laptop's --
 * Synaptics', Elan's, I2C HID's -- and a Mac's, bcm5974's and applespi's) is no tablet: one finger moves the pointer
 * by as much as it moved (its millimetres, ABS_X/ABS_Y's resolution, a little faster when it moves fast); two scroll
 * -- the wheel, a line each 2 mm, as the content follows the fingers (macOS's and Windows' way; GEM_TOUCHPAD_NATURAL=0
 * the wheel's own) --; a click with two fingers down is the right button's (a clickpad's, a Mac's has no other).  Each
 * change of the fingers starts afresh, so that nothing jumps; a button held, the fingers move the pointer (a drag).
 */
#include <errno.h>
#include <fcntl.h>
#ifndef __USE_TIME_BITS64
#define __USE_TIME_BITS64
#endif
#include <linux/input.h>
_Static_assert(sizeof(struct input_event) == 2 * sizeof(long) + 8, "input_event as the kernel writes it");
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "keyb.h"

#define MICE 8
static struct mouse {
	int fd;
	int abs;                    /* absolute axes */
	struct input_absinfo ax, ay;
	int x, y;                   /* an absolute device's last position, on the screen; -1: none yet */
	/* a touchpad's */
	int pad, natural;
	int fingers, frame_fingers; /* the finger tools down now; at the last frame */
	int ax_now, ay_now;         /* where its first finger is now (its units) */
	int lx, ly;                 /* ... at the last frame, -1 none: the next one starts afresh */
	double rx, ry;              /* its units a millimetre */
	double fx, fy;              /* the pixels not yet given (a slow finger's), the scroll's millimetres */
	int left_as;                /* the clickpad's press: GEM's left (1) or right (2) */
} mice[MICE];
static int nmice, btn;
static unsigned scr_w = 640, scr_h = 480;

static int has(int fd, int type, int code, int max)
{
	unsigned long bits[KEY_MAX / (8 * sizeof(long)) + 1];
	memset(bits, 0, sizeof(bits));
	if (ioctl(fd, EVIOCGBIT(type, (max + 7) / 8), bits) < 0)
		return 0;
	return (bits[code / (8 * sizeof(long))] >> (code % (8 * sizeof(long)))) & 1;
}

static int prop(int fd, int p)
{
	unsigned long bits[INPUT_PROP_CNT / (8 * sizeof(long)) + 1];
	memset(bits, 0, sizeof(bits));
	if (ioctl(fd, EVIOCGPROP(sizeof(bits)), bits) < 0)
		return 0;
	return (bits[p / (8 * sizeof(long))] >> (p % (8 * sizeof(long)))) & 1;
}

/* a touchpad's units a millimetre: its resolution, else its width taken as 100 mm */
static double per_mm(const struct input_absinfo *a)
{
	return a->resolution > 0 ? a->resolution : (a->maximum - a->minimum) / 100.0;
}

static void open_one(const char *dev, int must)
{
	int fd = open(dev, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0 || nmice == MICE)
		return;
	int rel = has(fd, EV_REL, REL_X, REL_MAX) && has(fd, EV_REL, REL_Y, REL_MAX);
	int abs = has(fd, EV_ABS, ABS_X, ABS_MAX) && has(fd, EV_ABS, ABS_Y, ABS_MAX);
	if (!must && (!has(fd, EV_KEY, BTN_LEFT, KEY_MAX) || (!rel && !abs))) {
		close(fd);
		return;
	}
	struct mouse *m = &mice[nmice];
	memset(m, 0, sizeof(*m));
	m->fd = fd;
	m->abs = !rel && abs;
	m->x = m->y = -1;
	m->pad = m->abs && has(fd, EV_KEY, BTN_TOOL_FINGER, KEY_MAX) && !prop(fd, INPUT_PROP_DIRECT);
	m->lx = m->ly = -1;
	const char *nat = getenv("GEM_TOUCHPAD_NATURAL");
	m->natural = !(nat && *nat == '0');
	if (m->abs && (ioctl(fd, EVIOCGABS(ABS_X), &m->ax) < 0 || ioctl(fd, EVIOCGABS(ABS_Y), &m->ay) < 0 ||
		       m->ax.maximum <= m->ax.minimum || m->ay.maximum <= m->ay.minimum)) {
		close(fd);
		return;
	}
	char name[64] = "?";
	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	ioctl(fd, EVIOCGRAB, 1);
	nmice++;
	if (m->pad) {
		m->rx = per_mm(&m->ax), m->ry = per_mm(&m->ay);
		if (m->rx <= 0 || m->ry <= 0)
			m->rx = m->ry = 1;
	}
	printf("GEM: mouse %s (%s, %s)\n", dev, name, m->pad ? "touchpad" : m->abs ? "absolute" : "relative");
}

int mouse_open(int *out, int max)
{
	const char *dev = getenv("GEM_MOUSE");
	if (dev && *dev)
		open_one(dev, 1);
	else
		for (int k = 0; k < 32; k++) {
			char p[32];
			snprintf(p, sizeof(p), "/dev/input/event%d", k);
			open_one(p, 0);
		}
	if (!nmice)
		printf("GEM: no mouse\n");
	for (int k = 0; k < nmice && k < max; k++)
		out[k] = mice[k].fd;
	return nmice;
}

void mouse_screen(unsigned w, unsigned h)
{
	if (w && h) {
		scr_w = w;
		scr_h = h;
	}
}

static int scale(int v, const struct input_absinfo *a, unsigned size)
{
	long long r = (long long)(v - a->minimum) * (size - 1) / (a->maximum - a->minimum);
	return r < 0 ? 0 : r >= (long long)size ? (int)size - 1 : (int)r;
}

#define PX_MM   6.0                 /* a touchpad's pointer: pixels a millimetre, slow */
#define LINE_MM 2.0                 /* its scroll: millimetres a line */

/* a touchpad's frame (SYN_REPORT): its first finger's move since the last, the pointer's or the wheel's */
static void pad_frame(struct mouse *m, int *dx, int *dy, void (*moved)(int, int), void (*wheel)(int, int))
{
	int same = m->fingers > 0 && m->fingers == m->frame_fingers && m->lx >= 0 && m->ly >= 0;
	int ux = same ? m->ax_now - m->lx : 0, uy = same ? m->ay_now - m->ly : 0;
	if (m->fingers != m->frame_fingers)
		m->fx = m->fy = 0;          /* fingers down or lifted: afresh */
	m->frame_fingers = m->fingers;
	m->lx = m->fingers ? m->ax_now : -1;
	m->ly = m->fingers ? m->ay_now : -1;
	if (!ux && !uy)
		return;
	double mx = ux / m->rx, my = uy / m->ry;    /* millimetres */
	if (m->fingers == 1 || btn) {
		double d = mx * mx + my * my, speed = d > 1 ? 1 + (d > 16 ? 1 : (d - 1) / 15) : 1;   /* to twice as fast */
		m->fx += mx * PX_MM * speed;
		m->fy += my * PX_MM * speed;
		int px = (int)m->fx, py = (int)m->fy;
		m->fx -= px, m->fy -= py;
		*dx += px, *dy += py;
	} else if (m->fingers == 2) {
		int across = (mx < 0 ? -mx : mx) > (my < 0 ? -my : my);   /* the way it moved most */
		double *acc = across ? &m->fx : &m->fy;
		*acc += across ? mx : my;
		int lines = (int)(*acc / LINE_MM);
		if (!lines)
			return;
		*acc -= lines * LINE_MM;
		if (*dx || *dy) {
			moved(*dx, *dy);
			*dx = *dy = 0;
		}
		wheel(m->natural ? -lines : lines, across);   /* natural: the content follows the fingers */
	}
}

void mouse_read(void (*moved)(int dx, int dy), void (*buttons)(int b), void (*wheel)(int lines, int across))
{
	struct input_event ev[64];
	ssize_t n;
	int dx = 0, dy = 0;
	for (int k = 0; k < nmice; k++) {
		struct mouse *m = &mice[k];
		while ((n = read(m->fd, ev, sizeof(ev))) > 0)
			for (ssize_t i = 0; i < n / (ssize_t)sizeof(ev[0]); i++) {
				int bit = 0;
				switch (ev[i].type) {
				case EV_REL:
					if (ev[i].code == REL_X)
						dx += ev[i].value;
					else if (ev[i].code == REL_Y)
						dy += ev[i].value;          /* down on the screen, as evdev's */
					else if ((ev[i].code == REL_WHEEL || ev[i].code == REL_HWHEEL) && ev[i].value) {
						if (dx || dy) {
							moved(dx, dy);
							dx = dy = 0;
						}
						if (ev[i].code == REL_WHEEL)
							wheel(-3 * ev[i].value, 0);     /* evdev's up, away from the person, positive */
						else
							wheel(3 * ev[i].value, 1);
					}
					break;
				case EV_SYN:
					if (m->pad && ev[i].code == SYN_REPORT)
						pad_frame(m, &dx, &dy, moved, wheel);
					break;
				case EV_ABS:
					if (m->pad) {               /* where its first finger is; the frame says what it did */
						if (ev[i].code == ABS_X)
							m->ax_now = ev[i].value;
						else if (ev[i].code == ABS_Y)
							m->ay_now = ev[i].value;
						break;
					}
					if (m->x < 0 && (ev[i].code == ABS_X || ev[i].code == ABS_Y)) {
						struct input_absinfo cx, cy;
						moved(dx, dy);
						moved(-2 * (int)scr_w, -2 * (int)scr_h);   /* to the corner: (0, 0) */
						dx = dy = 0;
						m->x = m->y = 0;
						/* GemX: then where the device is now, both axes -- the kernel sends only
						 * an axis that changed, so the other may never come (a GEM.PRG started
						 * after the pointer moved: after a log out, a gate's second GEM.PRG) */
						if (ioctl(m->fd, EVIOCGABS(ABS_X), &cx) == 0 && ioctl(m->fd, EVIOCGABS(ABS_Y), &cy) == 0) {
							m->x = dx = scale(cx.value, &m->ax, scr_w);
							m->y = dy = scale(cy.value, &m->ay, scr_h);
						}
					}
					if (ev[i].code == ABS_X) {
						int x = scale(ev[i].value, &m->ax, scr_w);
						dx += x - m->x;
						m->x = x;
					} else if (ev[i].code == ABS_Y) {
						int y = scale(ev[i].value, &m->ay, scr_h);
						dy += y - m->y;
						m->y = y;
					}
					break;
				case EV_KEY:
					if ((ev[i].code == BTN_GEAR_UP || ev[i].code == BTN_GEAR_DOWN) && ev[i].value == 1) {
						if (dx || dy) {
							moved(dx, dy);
							dx = dy = 0;
						}
						wheel(ev[i].code == BTN_GEAR_UP ? -3 : 3, 0);
						break;
					}
					if (m->pad) {               /* the fingers down: their tool's, one at a time */
						int c = ev[i].code == BTN_TOOL_FINGER ? 1 : ev[i].code == BTN_TOOL_DOUBLETAP ? 2
						      : ev[i].code == BTN_TOOL_TRIPLETAP ? 3 : ev[i].code == BTN_TOOL_QUADTAP ? 4
						      : ev[i].code == BTN_TOOL_QUINTTAP ? 5 : 0;
						if (c) {
							if (ev[i].value)
								m->fingers = c;
							else if (m->fingers == c)
								m->fingers = 0; /* (the next tool, if any, comes in the same frame) */
							break;
						}
					}
					bit = ev[i].code == BTN_LEFT ? 1 : ev[i].code == BTN_RIGHT ? 2 : 0;   /* the middle not GEM's */
					if (m->pad && ev[i].code == BTN_LEFT && ev[i].value != 2) {   /* a clickpad's: two fingers, the right */
						if (ev[i].value)
							m->left_as = m->fingers >= 2 ? 2 : 1;
						bit = m->left_as ? m->left_as : 1;
						if (!ev[i].value)
							m->left_as = 0;
					}
					if (!bit || ev[i].value == 2)
						break;
					if (dx || dy) {
						moved(dx, dy);
						dx = dy = 0;
					}
					btn = ev[i].value ? (btn | bit) : (btn & ~bit);
					buttons(btn);
					break;
				}
			}
	}
	if (dx || dy)
		moved(dx, dy);
}
