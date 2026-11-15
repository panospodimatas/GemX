/*
 * schedule.c - NetSurf on OpenTOS: the core's timers
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * NetSurf asks for a call in t ms (the misc table's schedule; t < 0
 * takes one back) -- its fetchers' polls, its reformats, its image
 * animations.  They are a list in order of their times, run by
 * ot_schedule_run(), which nsembed_poll() is: the host calls it often.
 * The clock is CLOCK_MONOTONIC (libopentos: the kernel's ticks).
 */

#include <stdbool.h>
#include <stdlib.h>
#include <time.h>

#include "utils/errors.h"
#include "ot.h"

struct job {
	struct job *next;
	unsigned long long when;	/* ms */
	void (*callback)(void *p);
	void *p;
};

static struct job *jobs;

static unsigned long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned long long)ts.tv_sec * 1000 + (unsigned long long)ts.tv_nsec / 1000000;
}

static void take_back(void (*callback)(void *p), void *p)
{
	struct job **j = &jobs;

	while (*j != NULL) {
		if ((*j)->callback == callback && (*j)->p == p) {
			struct job *gone = *j;

			*j = gone->next;
			free(gone);
		} else {
			j = &(*j)->next;
		}
	}
}

nserror ot_schedule(int t, void (*callback)(void *p), void *p)
{
	struct job *n, **j;

	take_back(callback, p);
	if (t < 0)
		return NSERROR_OK;
	n = malloc(sizeof(*n));
	if (n == NULL)
		return NSERROR_NOMEM;
	n->when = now_ms() + (unsigned long long)t;
	n->callback = callback;
	n->p = p;
	for (j = &jobs; *j != NULL && (*j)->when <= n->when; j = &(*j)->next)
		;
	n->next = *j;
	*j = n;
	return NSERROR_OK;
}

int ot_schedule_run(void)
{
	unsigned long long now = now_ms();
	int rounds = 0;

	/* those due now; a callback may ask again for 0 ms -- the next run has it then */
	while (jobs != NULL && jobs->when <= now && rounds++ < 64) {
		struct job *j = jobs;
		void (*callback)(void *p) = j->callback;
		void *p = j->p;

		jobs = j->next;
		free(j);
		callback(p);
	}
	if (jobs == NULL)
		return -1;
	return jobs->when <= now ? 0 : (int)(jobs->when - now);
}
