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
 * where it was made.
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
	if (m->abs && (ioctl(fd, EVIOCGABS(ABS_X), &m->ax) < 0 || ioctl(fd, EVIOCGABS(ABS_Y), &m->ay) < 0 ||
		       m->ax.maximum <= m->ax.minimum || m->ay.maximum <= m->ay.minimum)) {
		close(fd);
		return;
	}
	char name[64] = "?";
	ioctl(fd, EVIOCGNAME(sizeof(name)), name);
	ioctl(fd, EVIOCGRAB, 1);
	nmice++;
	printf("GEM: mouse %s (%s, %s)\n", dev, name, m->abs ? "absolute" : "relative");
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

void mouse_read(void (*moved)(int dx, int dy), void (*buttons)(int b))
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
					break;
				case EV_ABS:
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
					bit = ev[i].code == BTN_LEFT ? 1 : ev[i].code == BTN_RIGHT ? 2 : 0;   /* the middle not GEM's */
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
