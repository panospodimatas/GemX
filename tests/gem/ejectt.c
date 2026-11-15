/* ejectt.c - the usb0 gate's: a /media volume ejected as the Desktop ejects one (N10)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   ejectt /media/NAME
 *
 * "eject /media/NAME" to MEDIAD's socket (/run/mediad.sock), its answer printed: "EJECTT: ok" or why not.
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: ejectt /media/NAME\n");
        return 2;
    }
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/run/mediad.sock");
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        printf("EJECTT: no mount server\n");
        return 1;
    }
    char req[300], ans[100] = "";
    snprintf(req, sizeof(req), "eject %s\n", argv[1]);
    (void)!write(s, req, strlen(req));
    ssize_t n = read(s, ans, sizeof(ans) - 1);
    ans[n > 0 ? n : 0] = 0;
    ans[strcspn(ans, "\r\n")] = 0;
    printf("EJECTT: %s\n", ans);
    close(s);
    return strcmp(ans, "ok") != 0;
}
