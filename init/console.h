/*
 * console.h - where the system's programs say what happens: the console, or the kernel's log when the
 * console is the screen
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * On a machine whose console is the screen (a VT: the Mac mini's console=tty0) a line written to
 * /dev/console ends fbcon's deferred takeover: the text console over the boot screen, or a black frame
 * before the Desktop.  There INIT (init.c, console_to_log), sessiond and the updater's background lines go
 * into the kernel's log (dmesg, the boot log's kernel.log; printk.devkmsg=on, tools/mkdisk.py) and stay off
 * the screen.  A serial console (QEMU's gates, console=ttyS0) is written as before.
 */
#ifndef GEMX_CONSOLE_H
#define GEMX_CONSOLE_H

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

/* 1 if the console is a VT (tty0, tty1 ...): the screen */
static inline int console_is_screen(void)
{
	char a[64];
	int fd = open("/sys/class/tty/console/active", O_RDONLY | O_CLOEXEC);
	ssize_t n;

	if (fd < 0)
		return 0;
	n = read(fd, a, sizeof(a) - 1);
	close(fd);
	return n > 3 && !strncmp(a, "tty", 3) && a[3] >= '0' && a[3] <= '9';
}

/* a descriptor for one line of the system's messages: /dev/kmsg where the console is the screen, else
 * /dev/console; -1 if neither opens */
static inline int console_open(void)
{
	int fd = console_is_screen() ? open("/dev/kmsg", O_WRONLY | O_CLOEXEC) : -1;

	return fd >= 0 ? fd : open("/dev/console", O_WRONLY | O_NOCTTY | O_CLOEXEC);
}

#endif
