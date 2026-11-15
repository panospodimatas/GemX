/* logout - the usr0 gate's: the session ended as the Desktop's File > Log out ends it (N11c)
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * shel_write's partial shutdown: GEM.PRG ends every program and itself; sessiond shows the login form.
 */
#include <stdio.h>
#include "aes.h"

int main(void)
{
    if (appl_init() < 0) {
        printf("logout: no GEM\n");
        return 1;
    }
    printf("logout: asked\n");
    fflush(stdout);
    shel_write(SHW_SHUTDOWN, 1, 0, "", "");
    appl_exit();
    return 0;
}
