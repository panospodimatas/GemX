/*
 * emucon.c - EmuCon's start: OpenCon (EmuCON2's descendant) as a GemX
 * program (X3)
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 *
 * In place of the bare-metal edition's cmda64.c and EmuTOS's cmdasm.S.  EmuCon is a
 * Linux program linked with libtos: everything it does to files, folders,
 * programs and the console goes through gemdos() and bios(), so it is
 * the TOS layer's first real user.  Its environment is libtos's basepage's
 * (TOS's block of strings); its paths are GemX's, / and no drives.
 *
 *   emucon               the command line, on the terminal it was started on
 *   emucon -c COMMAND    that one command, then the end with its code, as a
 *                        Unix shell's -c (what SSH asks of a login shell)
 *
 * The screen's size: the terminal's (TIOCGWINSZ), else COLUMNS and LINES,
 * else 80 x 25.
 */
#include <sys/ioctl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <basepage.h>

#include "cmd.h"

char *environment;
char *ot_command;                       /* -c's command, or NULL (cmdmain.c) */
int cmdmain(void);

static char command[MAX_LINE_SIZE];

int main(int argc, char **argv)
{
    int i, k = 0;

    environment = _base != NULL ? _base->p_env : NULL;
    if (environment == NULL)
        environment = (char *)"\0";
    if (argc >= 3 && strcmp(argv[1], "-c") == 0) {
        for (i = 2; i < argc; i++) {    /* the words after -c, one command */
            size_t n = strlen(argv[i]);

            if (k + n + 2 >= sizeof(command))
                break;
            if (k)
                command[k++] = ' ';
            memcpy(command + k, argv[i], n);
            k += n;
        }
        command[k] = 0;
        ot_command = command;
    }
    return cmdmain();
}

/* an environment variable's number, or dflt */
static WORD env_number(const char *name, WORD dflt)
{
    const char *v = getenv(name);
    WORD n = 0;

    if (v == NULL)
        return dflt;
    for (; *v >= '0' && *v <= '9'; v++)
        n = n * 10 + (*v - '0');
    return n > 0 ? n : dflt;
}

/* the highest cell number across and down, as line-A's v_cel_mx/my */
ULONG getwh(void)
{
    struct winsize ws;
    ULONG cols, rows;

    if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        cols = ws.ws_col;
        rows = ws.ws_row;
    } else {
        cols = (ULONG)env_number("COLUMNS", 80);
        rows = (ULONG)env_number("LINES", 25);
    }
    return (cols - 1) << 16 | (rows - 1);
}

WORD getht(void)
{
    return 16;
}
