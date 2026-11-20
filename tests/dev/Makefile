# Makefile - the dev0 gate's: GNU make on GemX's Developer component (the NetBSD edition's N9f; GemX X9e)
#
# SPDX-License-Identifier: GPL-2.0-or-later

all: hello-made

hello-made: hello.c
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f hello-made
