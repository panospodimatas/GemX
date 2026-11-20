/* GemX (the NetBSD edition's) -- a request to admind, the admin helper (adminreq.c, N11c).
 * SPDX-License-Identifier: GPL-2.0-or-later
 */
#ifndef GEMX_ADMINREQ_H
#define GEMX_ADMINREQ_H

#include <stddef.h>

#define ADMIN_SOCK "/run/admin.sock"

/* the action asked as admin name with password (data: WRITE's and ACCOUNT's): the action's exit code, -1
 * refused (out: why), -2 no helper; out the action's output */
int admin_request(const char *name, const char *pw, const char *action, const void *data, size_t len, char *out,
                  size_t outn);

#endif
