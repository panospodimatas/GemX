/* pimsync.c - /System/bin/pimsync: libpim's calendar and contacts synced with their CalDAV/CardDAV accounts (X11d4)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   pimsync [calendar|contacts|reminders ...]  each named (all three when none is) synced with its account
 *                                            (reminders: the calendar's account when they have none of their own)
 *   pimsync account KIND URL USER            KIND's account: the password the first line of the input
 *   pimsync account KIND --delete            KIND's account forgotten
 *   pimsync account KIND                     KIND's account shown (its password not)
 *
 * A sync says what it did: "pimsync: calendar: got 2, sent 1, deleted here 0, there 0, conflicts 0 (URL)", or
 * why it could not; the exit status is 1 when one could not, 2 for a wrong command line.
 */
#include "pim.h"
#include <stdio.h>
#include <string.h>

static int kind_ok(const char *k)
{
    return !strcmp(k, PIM_CALENDAR) || !strcmp(k, PIM_CONTACTS) || !strcmp(k, PIM_REMINDERS);
}

static int usage(void)
{
    fprintf(stderr, "usage: pimsync [calendar|contacts|reminders ...]\n"
                    "       pimsync account calendar|contacts|reminders [URL USER | --delete]\n");
    return 2;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "account")) {
        PimAccount a;
        if (argc < 3 || !kind_ok(argv[2]))
            return usage();
        if (argc == 3) {
            if (pim_account_load(argv[2], &a) != 0) {
                printf("pimsync: no %s account\n", argv[2]);
                return 1;
            }
            printf("pimsync: %s: %s as %s\n", argv[2], a.url, a.user);
            return 0;
        }
        if (argc == 4 && !strcmp(argv[3], "--delete"))
            return pim_account_delete(argv[2]) == 0 ? 0 : 1;
        if (argc != 5)
            return usage();
        memset(&a, 0, sizeof(a));
        snprintf(a.url, sizeof(a.url), "%s", argv[3]);
        snprintf(a.user, sizeof(a.user), "%s", argv[4]);
        if (fgets(a.password, sizeof(a.password), stdin))
            a.password[strcspn(a.password, "\r\n")] = 0;
        if (pim_account_save(argv[2], &a) != 0) {
            fprintf(stderr, "pimsync: the %s account could not be written\n", argv[2]);
            return 1;
        }
        printf("pimsync: %s: %s as %s\n", argv[2], a.url, a.user);
        return 0;
    }
    const char *all[] = { PIM_CALENDAR, PIM_CONTACTS, PIM_REMINDERS };
    int n = argc > 1 ? argc - 1 : 3, bad = 0;
    for (int k = 0; k < n; k++) {
        const char *kind = argc > 1 ? argv[k + 1] : all[k];
        PimSyncResult r;
        if (!kind_ok(kind))
            return usage();
        if (pim_sync(kind, &r) != 0) {
            printf("pimsync: %s: %s\n", kind, r.error);
            bad = 1;
            continue;
        }
        printf("pimsync: %s: got %d, sent %d, deleted here %d, there %d, conflicts %d (%s)\n", kind, r.got, r.sent,
               r.deleted_here, r.deleted_there, r.conflicts, r.collection);
    }
    return bad;
}
