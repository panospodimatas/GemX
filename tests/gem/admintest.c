/* admintest - the usr0 gate's: one request to admind, the admin helper, as the Desktop sends it (N11c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   admintest NAME ACTION ...      the admin's password the input's first line; for WRITE and ACCOUNT the
 *                                  rest of the input the data.  Prints admind's answer; exits with its code
 *                                  (100 + 1 refused, 100 + 2 no helper).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "adminreq.h"

int main(int argc, char **argv)
{
    char pw[256], action[1024] = "", data[65536], out[16384];
    size_t len = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: admintest NAME ACTION ...\n");
        return 2;
    }
    for (int k = 2; k < argc; k++) {
        strncat(action, argv[k], sizeof(action) - strlen(action) - 2);
        if (k + 1 < argc)
            strcat(action, " ");
    }
    if (!fgets(pw, sizeof(pw), stdin))
        pw[0] = 0;
    pw[strcspn(pw, "\r\n")] = 0;
    int with_data = !strncmp(action, "WRITE ", 6) || !strncmp(action, "ACCOUNT ", 8);
    if (with_data)
        len = fread(data, 1, sizeof(data), stdin);
    int r = admin_request(argv[1], pw, action, with_data ? data : NULL, len, out, sizeof(out));
    printf("admintest: %s: %d\n%s", action, r, out);
    return r >= 0 ? r : 100 - r;
}
