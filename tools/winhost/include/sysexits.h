/* sysexits.h - the BSD exit codes, for the kernel's host programs on Windows (X16: drivers/tty/vt's
 * conmakehash with every driver)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_SYSEXITS_H
#define GEMX_SYSEXITS_H

#define EX_OK		0	/* successful termination */
#define EX__BASE	64
#define EX_USAGE	64	/* the command was used wrongly */
#define EX_DATAERR	65	/* bad input data */
#define EX_NOINPUT	66	/* an input file could not be opened */
#define EX_NOUSER	67	/* no such user */
#define EX_NOHOST	68	/* no such host */
#define EX_UNAVAILABLE	69	/* a service is unavailable */
#define EX_SOFTWARE	70	/* an internal software error */
#define EX_OSERR	71	/* a system error (fork failed ...) */
#define EX_OSFILE	72	/* a system file is missing or bad */
#define EX_CANTCREAT	73	/* an output file could not be made */
#define EX_IOERR	74	/* an input/output error */
#define EX_TEMPFAIL	75	/* a temporary failure: try again */
#define EX_PROTOCOL	76	/* a remote error in a protocol */
#define EX_NOPERM	77	/* permission denied */
#define EX_CONFIG	78	/* a configuration error */
#define EX__MAX		78

#endif
