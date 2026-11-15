/*	child.c - tos0's child: Pexec's arguments and environment arrive
 *
 *	SPDX-License-Identifier: GPL-2.0-or-later
 *
 *	calls starts it with the command line "abc" and the environment
 *	CHILD=1, by Pexec 0 and 100; it ends with 7 when both arrived, 1 if
 *	not.  With "ARGV", it checks the argv Atari's ARGV= gave instead.
 */
#include <stdlib.h>
#include <string.h>

#include <basepage.h>

int
main(int argc, char **argv)
{
	const char *e = getenv("CHILD");

	if (argc == 4 && strcmp(argv[1], "ARGV") == 0)	/* ARGV=: "child ARGV two words" "x" */
		return strcmp(argv[0], "child") == 0 && strcmp(argv[2], "two words") == 0 &&
		    strcmp(argv[3], "x") == 0 ? 9 : 1;
	if (argc != 2 || strcmp(argv[1], "abc") != 0 || e == NULL || strcmp(e, "1") != 0)
		return 1;
	if (_base == NULL || _base->p_cmdlin[0] != 4 || memcmp(_base->p_cmdlin + 1, " abc", 4) != 0)
		return 1;
	return 7;
}
