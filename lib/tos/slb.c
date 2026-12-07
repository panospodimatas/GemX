/* slb.c - MagiC's shared libraries over musl's dlopen (X3; the NetBSD edition's plan,
 * section 3: "Slbopen and Slbclose over dlopen")
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Slbopen(name, path, min_ver, &sl, &fn): the library NAME found in the
 * folder PATH (path/name as given, then path/libSTEM.so with STEM the
 * name's lower-case stem: "META.SLB" is libmeta.so), else by the dynamic
 * loader's own search (musl's: LD_LIBRARY_PATH, then its path file's folders); the handle is
 * dlopen's.  Its version, the library's slb_version if it has one, must
 * be min_ver or more.  *fn, when asked for, is Slbexec: function n of the
 * library's slb_functions table, called with the arguments after nargs.
 * Returns the version (0 or more), or a negative GEMDOS error: EFILNF no
 * such library, ERANGE_TOS too old.
 */
#include <ctype.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <mintbind.h>

#define EFILNF  (-33)
#define ERANGE_ (-64)

static void *try_open(const char *dir, const char *file)
{
    char p[1024];
    if (dir && *dir)
        snprintf(p, sizeof(p), "%s/%s", dir, file);
    else
        snprintf(p, sizeof(p), "%s", file);
    return dlopen(p, RTLD_NOW | RTLD_LOCAL);
}

long Slbopen(const char *name, const char *path, long min_ver, SHARED_LIB *sl, SLB_EXEC *fn)
{
    char so[128];
    size_t k = 0;
    const char *b = strrchr(name, '/');
    b = b ? b + 1 : name;
    k = (size_t)snprintf(so, sizeof(so), "lib");
    for (const char *s = b; *s && *s != '.' && k + 4 < sizeof(so); s++)
        so[k++] = (char)tolower((unsigned char)*s);
    snprintf(so + k, sizeof(so) - k, ".so");
    void *h = try_open(path, name);
    if (!h)
        h = try_open(path, so);
    if (!h)
        h = try_open(NULL, so);
    if (!h)
        return EFILNF;
    const long *ver = dlsym(h, "slb_version");
    long v = ver ? *ver : 0;
    if (v < min_ver) {
        dlclose(h);
        return ERANGE_;
    }
    if (sl)
        *sl = h;
    if (fn)
        *fn = Slbexec;
    return v;
}

long Slbclose(SHARED_LIB sl)
{
    return sl && dlclose(sl) == 0 ? 0 : -36;     /* EACCDN: not open */
}

typedef long (*slb_fn)(long, long, long, long, long, long, long, long);

long Slbexec(SHARED_LIB sl, long fn, long nargs, ...)
{
    slb_fn *table = sl ? dlsym(sl, "slb_functions") : NULL;
    const long *count = sl ? dlsym(sl, "slb_nfunctions") : NULL;
    long a[8] = { 0 };
    va_list ap;

    if (!table || fn < 0 || (count && fn >= *count) || !table[fn])
        return -32;                             /* EINVFN */
    va_start(ap, nargs);
    for (int i = 0; i < nargs && i < 8; i++)
        a[i] = va_arg(ap, long);
    va_end(ap);
    return table[fn](a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
}
