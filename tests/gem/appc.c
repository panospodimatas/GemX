/* appc.c - the gem0a gate's third program: it registers and waits, until
 * APPA kills it (N6a)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The server must drop it the moment it dies: its socket closes, with no
 * appl_exit.  If the server dies first, its AES ends it (exit 1, "AES: the
 * GEM server has gone"), as an X client ends when its display is lost.
 */
#include <aes.h>

int main(void)
{
    short m[8];
    if (appl_init() <= 0)
        return 1;
    for (;;)
        evnt_mesag(m);
}
