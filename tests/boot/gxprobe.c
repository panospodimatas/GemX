/* gxprobe.c - what gate base0 runs through tools/gxrun.py (X2): prints the system's and the
 * machine's names and its arguments, exits 3
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#include <stdio.h>
#include <sys/utsname.h>

int main(int argc, char **argv)
{
	struct utsname u;

	uname(&u);
	printf("gxprobe on %s %s:", u.sysname, u.nodename);
	for (int i = 1; i < argc; i++)
		printf(" [%s]", argv[i]);
	printf("\n");
	return 3;
}
