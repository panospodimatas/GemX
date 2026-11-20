/* GemX (the NetBSD edition's) -- appinst: installs an application in /Applications, as a bundle NAME.gbx (first written for
 * the bare-metal edition as APPINST.PRG; the NetBSD edition's paths, N9b).  /bin/appinst, a command (D10: no extension).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   appinst [-y] [-q] SOURCE   SOURCE: a bundle NAME.gbx, a folder NAME holding NAME.PRG, or a
 *                              program NAME.PRG (or a NetBSD program) (appinst.h); into
 *                              /Applications/NAME.gbx, its signature checked.  NAME may be long,
 *                              with spaces: "My big program.prg"
 *   appinst -r [-d] [-q] NAME  /Applications/NAME.gbx into the Trash (~/.local/share/Trash); -d its data,
 *                              ~/.local/share/NAME, too (else they stay)
 *
 * On a terminal it asks before replacing an installed one, and before
 * installing one that is not signed or is signed by a key not trusted; -y
 * says yes to both (else, without a terminal, both are refused).  One whose
 * files do not match its signature is refused, always.  -q says only the
 * result's line.  The exit code is 0 when it was done, else the result's
 * number (appinst.h's enum ai_result).  -s (inbound services, as the bare-metal edition
 * had them) is gone.
 *
 * N11c (D22): /Applications is root's.  Run by anyone else, appinst asks
 * for an admin's password -- -A NAME the admin (else the one running it),
 * the password from the terminal, or the input's first line -- and passes
 * the install or the removal to admind, the admin helper, which runs appinst
 * as root (the source copied as its asker first).
 */
#include <pwd.h>
#include <termios.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>
#include "appinst.h"
#include "adminreq.h"

static void usage(void)
{
    puts("usage: appinst [-y] [-q] SOURCE     install a bundle NAME.gbx, a folder NAME holding\n"
         "                                    NAME.PRG, or a program, as /Applications/NAME.gbx\n"
         "       appinst -r [-d] [-q] NAME    move /Applications/NAME.gbx into the Trash (-d: and\n"
         "                                    ~/.local/share/NAME)\n"
         "       -A ADMIN                     not root: the admin whose password allows it (asked)");
}

/* a password from the terminal, not echoed (NetBSD's getpass_r, which musl has not): buf, or NULL */
static char *read_secret(const char *prompt, char *buf, size_t n)
{
    struct termios t, quiet;
    int got = tcgetattr(0, &t) == 0;

    fputs(prompt, stdout);
    fflush(stdout);
    if (got) {
        quiet = t;
        quiet.c_lflag &= ~(tcflag_t)(ECHO | ECHONL);
        tcsetattr(0, TCSAFLUSH, &quiet);
    }
    char *r = fgets(buf, (int)n, stdin);
    if (got)
        tcsetattr(0, TCSAFLUSH, &t);
    putchar('\n');
    if (r)
        buf[strcspn(buf, "\r\n")] = 0;
    return r;
}

/* a yes from the terminal */
static int ask(const char *question)
{
    if (!isatty(0))
        return 0;
    printf("%s (y/n) ", question);
    fflush(stdout);
    char line[16];
    if (!fgets(line, sizeof(line), stdin))
        return 0;
    return line[0] == 'y' || line[0] == 'Y';
}

/* not root (N11c): the install or the removal through admind, as an admin; its exit code */
static int by_admin(const char *admin, int rm, int yes, int quiet, const char *arg)
{
    char name[64], pw[256], action[1200], out[16384], abs[PATH_MAX];
    struct passwd *me = getpwuid(getuid());
    snprintf(name, sizeof(name), "%s", admin ? admin : me ? me->pw_name : "");
    if (isatty(0)) {
        char prompt[128];
        snprintf(prompt, sizeof(prompt), "appinst: %s's password (an admin's): ", name);
        if (!read_secret(prompt, pw, sizeof(pw)))
            return AI_E_WRITE;
    } else {
        if (!fgets(pw, sizeof(pw), stdin))
            pw[0] = 0;
        pw[strcspn(pw, "\r\n")] = 0;
    }
    if (rm)
        snprintf(action, sizeof(action), "UNINSTALL %s", arg);
    else {
        if (!realpath(arg, abs)) {
            printf("appinst: %s: %s\n", arg, ai_text(AI_E_NOSRC));
            return AI_E_NOSRC;
        }
        snprintf(action, sizeof(action), "INSTALL %s%s", abs, yes ? " -y" : "");
    }
    int rc = admin_request(name, pw, action, NULL, 0, out, sizeof(out));
    explicit_bzero(pw, sizeof(pw));
    if (rc < 0) {
        printf("appinst: %s: %s\n", arg, out);
        return AI_E_WRITE;
    }
    fputs(out, stdout);
    (void)quiet;
    return rc;
}

int main(int argc, char **argv)
{
    int yes = 0, quiet = 0, rm = 0, data = 0, svc = 0, k;
    const char *admin = NULL;
    for (k = 1; k < argc && argv[k][0] == '-' && argv[k][1]; k++) {
        if (!strcmp(argv[k], "-A") && k + 1 < argc) {
            admin = argv[++k];
            continue;
        }
        for (const char *o = argv[k] + 1; *o; o++)
            switch (*o | 0x20) {
            case 'y': yes = 1; break;
            case 'q': quiet = 1; break;
            case 'r': rm = 1; break;
            case 'd': data = 1; break;
            case 's': svc = 1; break;
            default:
                usage();
                return 2;
            }
    }
    if (svc) {                              /* -s, the bare-metal edition's services: gone */
        usage();
        return 2;
    }
    if (k != argc - 1 || (data && !rm)) {
        usage();
        return 2;
    }
    const char *arg = argv[k];
    char name[NAME_MAX + 1] = "", q[NAME_MAX + 96];
    int rc;

    if (geteuid() != 0 && access(AI_APPS, W_OK) != 0)     /* N11c: root's -- an admin's, through admind */
        return by_admin(admin, rm, yes, quiet, arg);

    if (rm) {
        rc = ai_remove(arg, data);
        if (rc == AI_OK)
            printf("appinst: %s moved into the Trash%s\n", arg,
                   data ? ", its settings and data too" : "");
        else
            printf("appinst: %s: %s\n", arg, ai_text(rc));
        return rc;
    }
    if (!quiet) {
        rc = ai_check(arg, name, sizeof(name));
        if (rc == AI_OK)
            printf("appinst: installing %s as /Applications/%s\n", arg, name);
    }
    int flags = yes ? AI_REPLACE | AI_UNSIGNED_OK : 0;
    for (;;) {
        rc = ai_install(arg, flags, name, sizeof(name));
        if (quiet || yes)
            break;
        if (rc == AI_EXISTS && !(flags & AI_REPLACE)) {
            snprintf(q, sizeof(q), "/Applications/%s is installed already. Replace it?", name);
            if (!ask(q))
                break;
            flags |= AI_REPLACE;
        } else if ((rc == AI_UNSIGNED || rc == AI_UNTRUSTED) && !(flags & AI_UNSIGNED_OK)) {
            snprintf(q, sizeof(q), "Warning: %s is %s. Install it all the same?", name,
                     rc == AI_UNSIGNED ? "not signed" : "signed by a key that is not trusted");
            if (!ask(q))
                break;
            flags |= AI_UNSIGNED_OK;
        } else
            break;
    }
    if (rc == AI_OK)
        printf("appinst: /Applications/%s installed\n", name);
    else if (ai_detail()[0])
        printf("appinst: %s: %s (%s)\n", arg, ai_text(rc), ai_detail());
    else
        printf("appinst: %s: %s\n", arg, ai_text(rc));
    return rc;
}
