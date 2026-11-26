/* floppyt.c - the atari0 gate's (X15c, D32): an Atari floppy's image put into drive A: as the Desktop puts one
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   floppyt IMAGE [OFFSET]     "floppy OFFSET" and the image, open, to MEDIAD's socket (/run/mediad.sock)
 *   floppyt -e                 "eject /Media/A"
 *
 * MEDIAD's answer printed: "FLOPPYT: ok" or why not; exit 0 for ok.
 */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: floppyt IMAGE [OFFSET] | floppyt -e\n");
        return 2;
    }
    struct sockaddr_un sa = { .sun_family = AF_UNIX };
    snprintf(sa.sun_path, sizeof(sa.sun_path), "/run/mediad.sock");
    int s = socket(AF_UNIX, SOCK_STREAM, 0);
    if (s < 0 || connect(s, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        printf("FLOPPYT: no mount server\n");
        return 1;
    }
    char req[64], ans[128] = "";
    if (!strcmp(argv[1], "-e")) {
        snprintf(req, sizeof(req), "eject /Media/A\n");
        if (write(s, req, strlen(req)) < 0)
            return 1;
    } else {
        int fd = open(argv[1], O_RDWR);
        if (fd < 0)
            fd = open(argv[1], O_RDONLY);
        if (fd < 0) {
            perror(argv[1]);
            return 1;
        }
        snprintf(req, sizeof(req), "floppy %ld\n", argc > 2 ? atol(argv[2]) : 0L);
        char cm[CMSG_SPACE(sizeof(int))];
        memset(cm, 0, sizeof(cm));
        struct iovec iov = { req, strlen(req) };
        struct msghdr mh = { .msg_iov = &iov, .msg_iovlen = 1, .msg_control = cm, .msg_controllen = sizeof(cm) };
        struct cmsghdr *h = CMSG_FIRSTHDR(&mh);
        h->cmsg_level = SOL_SOCKET, h->cmsg_type = SCM_RIGHTS, h->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(h), &fd, sizeof(int));
        if (sendmsg(s, &mh, 0) < 0)
            return 1;
        close(fd);
    }
    ssize_t n = read(s, ans, sizeof(ans) - 1);
    ans[n > 0 ? n : 0] = 0;
    ans[strcspn(ans, "\r\n")] = 0;
    printf("FLOPPYT: %s\n", ans);
    return strcmp(ans, "ok") != 0;
}
