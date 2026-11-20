/* GemX (the NetBSD edition's) -- a request to admind, the admin helper (N11c, D22): the Desktop's and appinst's way to change the
 * machine's settings and applications, which are root's.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * admin_request(name, password, action, data, len, out, outn): the request (init/admind.c's form) sent on
 * /run/admin.sock; its answer's code (OK n: n, the action's exit code), out the action's output or the
 * refusal's reason; -1 refused (out: why), -2 no helper.
 */
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "adminreq.h"

int admin_request(const char *name, const char *pw, const char *action, const void *data, size_t len, char *out,
                  size_t outn)
{
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    snprintf(sa.sun_path, sizeof(sa.sun_path), "%s", ADMIN_SOCK);
    if (out && outn)
        out[0] = 0;
    if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        if (s >= 0)
            close(s);
        if (out && outn)
            snprintf(out, outn, "the admin helper does not answer (%s)", strerror(errno));
        return -2;
    }
    char head[1400];
    int hl = snprintf(head, sizeof(head), "ADMIN %s\n%s\n%s\n", name, pw, action);
    if (data)
        hl += snprintf(head + hl, sizeof(head) - (size_t)hl, "LEN %zu\n", len);
    int ok = hl > 0 && hl < (int)sizeof(head) && write(s, head, (size_t)hl) == hl &&
             (!data || !len || write(s, data, len) == (ssize_t)len);
    explicit_bzero(head, sizeof(head));
    char buf[16384];
    size_t got = 0;
    ssize_t n;
    while (ok && got + 1 < sizeof(buf)) {
        struct pollfd p = { s, POLLIN, 0 };
        if (poll(&p, 1, 900000) <= 0 || (n = read(s, buf + got, sizeof(buf) - 1 - got)) <= 0)
            break;
        got += (size_t)n;
    }
    close(s);
    buf[got] = 0;
    char *nl = strchr(buf, '\n');
    const char *rest = nl ? nl + 1 : "";
    if (nl)
        *nl = 0;
    if (!strncmp(buf, "OK ", 3)) {
        if (out && outn)
            snprintf(out, outn, "%s", rest);
        return atoi(buf + 3);
    }
    if (out && outn)
        snprintf(out, outn, "%s", !strncmp(buf, "NO ", 3) ? buf + 3 : "no answer from the admin helper");
    return -1;
}
