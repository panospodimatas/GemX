/* GemX -- installing applications in /Applications: application bundles, NAME.axf
 *
 * The interface, the bundles' recognition and NAME.INF's reader (appinf.c), shared by appinst (appinst.c)
 * and the Desktop.  Bundles came from the bare-metal edition (its C12); GemX's own since (the user, 2026-11-13: the type
 * .axf, the App (AES) eXecutable Folder -- .gbx before 2026-12-11 --, no packages, long names).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * An application is a bundle, a folder NAME.axf (the type in any case: NAME.AXF too) holding NAME.PRG (or
 * .TOS, .TTP, .APP, .GTP, any case), NAME.INF (what it is: appinf.c), RESOURCE/, LOCALE/, LIBS/ and SIGN/
 * (its signature).  NAME may be long, in mixed case, with spaces: "My big application.axf" holding
 * "My big application.prg".  What is installed is one of:
 *   - a bundle, a folder NAME.axf holding NAME.PRG at its top;
 *   - a folder NAME holding NAME.PRG, or a program NAME.PRG on its own: each becomes the bundle NAME.axf
 *     (unsigned); "My big program.prg" becomes "My big program.axf/My big program.prg".
 * An archive (.zip, .tar.*) is unpacked first, as any archive is; there is no package type of its own.
 * Its signature is checked (SIGN/: tools/mkaxf.py says what is in it): one signed by a trusted key
 * (/System/GEM/share/keys, the developer setting's own) is installed; an unsigned one, or one signed well by a
 * key not trusted, only when AI_UNSIGNED_OK says the user agreed; one whose files do not match its
 * signature never.  It is put together in /Applications/NAME.NEW.axf, and only when that is whole and
 * checked does it take NAME.axf's place, so a failed install leaves the old one.
 */
#ifndef APPINST_H
#define APPINST_H

#include <stddef.h>

#define AI_APPS     "/Applications"              /* GemX (D26): the overlay's upper half, /var/Applications */
#define AI_APPDATA  ".local/share"     /* in HOME; an application's own data, NAME in it */
#define AI_TYPE     ".axf"             /* a bundle's type, the App (AES) eXecutable Folder (any case
                                          when read; .gbx, "GemX bundle", until 2026-12-11, D51) */

enum ai_result {
    AI_OK = 0,          /* installed (or removed) */
    AI_EXISTS,          /* /Applications/NAME.axf is there, and replace was not asked: nothing done */
    AI_E_NOSRC,         /* the source is not there */
    AI_E_KIND,          /* neither a bundle, a folder nor a program */
    AI_E_SHAPE,         /* no NAME.PRG at its top */
    AI_E_NAME,          /* a name that cannot be an application's */
    AI_E_SAME,          /* the source is the installed bundle itself */
    AI_E_WRITE,         /* /Applications could not be written: no room, a file in use ... */
    AI_E_NOTINST,       /* (removing) no such application */
    AI_E_MEM,
    AI_UNSIGNED,        /* not signed, and AI_UNSIGNED_OK not given: nothing done */
    AI_UNTRUSTED,       /* signed, well, by a key not trusted, and AI_UNSIGNED_OK not given: nothing done */
    AI_E_SIGN,          /* its files do not match its signature (or SIGN\ is damaged): refused */
    AI_E_INF,           /* its NAME.INF has a line that is not "key = value", or a kind not known */
    AI_E_OS             /* its NAME.INF's min_os is a later GemX than this one */
};

/* ai_install's flags */
#define AI_REPLACE      1       /* an installed one replaced */
#define AI_UNSIGNED_OK  2       /* the user agreed to an unsigned (or not trusted) one */

/* What src would install as: the bundle's folder name, NAME.axf (NAME.AXF for a name in capitals), into
 * name (n bytes); AI_OK or why not. */
int ai_check(const char *src, char *name, size_t n);

/* src installed as /Applications/NAME.axf, as flags allow; the bundle's folder name into name. */
int ai_install(const char *src, int flags, char *name, size_t n);

/* /Applications/NAME.axf (name with or without .axf, any case) into the user's Trash (HOME's Trash
 * folder), as the Desktop's trash keeps things; with data, ~/.local/share/NAME after it, else that stays. */
int ai_remove(const char *name, int data);

/* the bare-metal edition's inbound services: none here (INIT's and sshd's); AI_E_NOSRC */
int ai_service(const char *name, int on);

/* the signature of the bundle in folder dir: AI_OK (signed by a trusted key), AI_UNSIGNED (no SIGN\),
 * AI_UNTRUSTED (signed well by a key not trusted), AI_E_SIGN (does not match), AI_E_MEM; the file the
 * check stopped at into why (n bytes), when it does not match */
int ai_verify(const char *dir, char *why, size_t n);

/* src's name ends with a program's type: .PRG, .TOS, .TTP, .APP or .GTP */
int ai_is_program(const char *src);

/* path is a bundle: a folder NAME.axf (any case) holding NAME.PRG (or another program type, any case);
 * its program's path into prg (n bytes), if prg */
int ai_is_bundle(const char *path, char *prg, size_t n);

/* a bundle's NAME (its folder's name without .axf; a path's last name) into stem */
void ai_bundle_stem(const char *bundle, char *stem, size_t n);

/* English words for a result, for the console */
const char *ai_text(int result);

/* after ai_install: what its last check stopped at -- the file that does not match its signature,
 * NAME.INF's line, the min_os asked for -- or "" */
const char *ai_detail(void);

/* ---- NAME.INF (appinf.c) ---------------------------------------------------------------------- */

struct ai_inf {
    char id[96];        /* reverse domain: org.gemx.notepad */
    char name[64];      /* in the language asked for (name.LL), else name, else the bundle's NAME */
    char version[32];
    char icon[64];      /* a file in RESOURCE\, an .ICO (the Desktop's format) */
    char types[160];    /* the documents it opens: *.TXT,*.MD */
    char kind[16];      /* gem | console | accessory (a desk accessory: GEM.PRG starts the system's, C:\SYSTEM\APPS) */
    char min_os[16];    /* the GemX it needs at least: 0.11 */
};

/* bundle's NAME.INF into inf, the name in language lang ("el"; NULL: name's own): 0, -1 when there is
 * none (inf has the bundle's NAME alone), else the number of the first line not understood */
int ai_inf_read(const char *bundle, const char *lang, struct ai_inf *inf);
/* the same for folder dir holding NAME.INF, NAME stem (a bundle being put together, NAME.NEW.axf) */
int ai_inf_load(const char *dir, const char *stem, const char *lang, struct ai_inf *inf);
int ai_inf_parse(const char *text, size_t len, const char *lang, struct ai_inf *inf);

/* folder dir's file stem + ext ("NAME" + ".INF"), the name and its type in any case: its path into out;
 * 0 found, -1 not */
int ai_find(const char *dir, const char *stem, const char *ext, char *out, size_t n);

/* "1.2.10" against "1.10", a number at a time: <0, 0, >0 */
int ai_version_cmp(const char *a, const char *b);

/* this GemX's version, as min_os is compared with it: "0.11" */
const char *ai_os_version(void);

#endif
