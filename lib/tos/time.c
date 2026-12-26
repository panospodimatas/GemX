/* time.c - TOS's dates and times: Tgetdate, Tsetdate, Tgettime, Tsettime, and the DOS format of
 * Fsfirst's and Fdatime's stamps (X3; the NetBSD edition's sys/tos/tos_time.c)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * TOS's clock is local time: the program's time zone (TZ, or /etc/localtime) as musl reads it.
 * Linux lets only root set the clock, so setting it asks INIT (its control socket), which lets
 * root and the admins (group wheel) do it, as the NetBSD edition let its one user.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tos.h"

/* a time_t (UTC) as DOS's time and date, local */
void tos_dostime(time_t t, uint16_t *timep, uint16_t *datep)
{
	struct tm tm;

	if (t < 315532800 + 86400)		/* before 1980: DOS's first day (a day's margin for the zone) */
		t = 315532800 + 86400;
	localtime_r(&t, &tm);
	if (tm.tm_year > 2107 - 1900)
		tm.tm_year = 2107 - 1900;
	if (timep != NULL)
		*timep = (uint16_t)(tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2);
	if (datep != NULL)
		*datep = (uint16_t)((tm.tm_year + 1900 - 1980) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday);
}

/* DOS's time and date (local) as a time_t (UTC) */
time_t tos_unixtime(uint16_t time, uint16_t date)
{
	struct tm tm;

	memset(&tm, 0, sizeof(tm));
	tm.tm_year = 1980 + (date >> 9) - 1900;
	tm.tm_mon = ((date >> 5) & 15) - 1;
	tm.tm_mday = date & 31;
	tm.tm_hour = time >> 11;
	tm.tm_min = (time >> 5) & 63;
	tm.tm_sec = (time & 31) * 2;
	if (tm.tm_mon < 0)
		tm.tm_mon = 0;
	if (tm.tm_mday < 1)
		tm.tm_mday = 1;
	tm.tm_isdst = -1;
	return mktime(&tm);
}

/* the clock set to t: INIT does it for an admin */
long tos_settime(time_t t)
{
	char cmd[48];

	snprintf(cmd, sizeof(cmd), "settime %lld", (long long)t);
	return tos_init_ctl(cmd, NULL, 0);
}

/* GEMDOS's clock calls */
long tos_clock(const long *a)
{
	uint16_t tm16, date;

	/* every GEMDOS number not another part's comes here: the time worked out for the clock's own alone.  It
	 * reads TZ in the environment, which no other call may do behind the program's back (a call on a thread,
	 * the VDI's pointer's, met GEM.PRG's setenv and ended it, 2026-12-26) */
	if (a[0] < 0x2a || a[0] > 0x2d)
		return EINVFN;
	tos_dostime(time(NULL), &tm16, &date);
	switch (a[0]) {
	case 0x2a:			/* Tgetdate */
		return date;
	case 0x2c:			/* Tgettime */
		return tm16;
	case 0x2b:			/* Tsetdate(date) */
		if (((a[1] >> 5) & 15) < 1 || ((a[1] >> 5) & 15) > 12 || (a[1] & 31) < 1)
			return ERANGE_TOS;
		return tos_settime(tos_unixtime(tm16, (uint16_t)a[1]));
	case 0x2d:			/* Tsettime(time) */
		if ((a[1] >> 11) > 23 || ((a[1] >> 5) & 63) > 59 || (a[1] & 31) > 29)
			return ERANGE_TOS;
		return tos_settime(tos_unixtime((uint16_t)a[1], date));
	}
	return EINVFN;
}
