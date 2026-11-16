# Makefile - the dev0 gate's: GNU make on Gem-X's Developer component (GemBSD N9f; Gem-X X9e)
#
# SPDX-License-Identifier: GPL-2.0-or-later

all: hello-made

hello-made: hello.c
	$(CC) $(CFLAGS) -o $@ $^

clean:
	rm -f hello-made
