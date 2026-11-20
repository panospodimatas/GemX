/* GemX -- printing's jobs: the queue's .JOB files (the bare-metal edition's progs/print, C9f3; N9d).
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * VDI.SLB writes a job's .JOB after its data (lib/vdi/vdiprint.c):
 * "key = value" lines.  PRINTD.PRG adds its own -- state (queued,
 * printing, held, failed), error, tries, retry (when to try again) --
 * writing the file again whole (a .TMP renamed over it).
 */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <gemxsys.h>
#include "print.h"

static void copy(char *d, size_t room, const char *s)
{
    size_t n = strlen(s);
    if (n >= room)
        n = room - 1;
    memcpy(d, s, n);
    d[n] = 0;
}

static int job_entry(void *c, const char *section, const char *k, const char *v, int line)
{
    struct job *j = c;

    (void)section;
    (void)line;
    if (!k)
        return 0;
    if (!strcmp(k, "printer"))
        copy(j->printer, sizeof(j->printer), v);
    else if (!strcmp(k, "uri"))
        copy(j->uri, sizeof(j->uri), v);
    else if (!strcmp(k, "title"))
        copy(j->title, sizeof(j->title), v);
    else if (!strcmp(k, "format"))
        copy(j->format, sizeof(j->format), v);
    else if (!strcmp(k, "data"))
        copy(j->data, sizeof(j->data), v);
    else if (!strcmp(k, "media"))
        copy(j->media, sizeof(j->media), v);
    else if (!strcmp(k, "sides"))
        copy(j->sides, sizeof(j->sides), v);
    else if (!strcmp(k, "orientation"))
        copy(j->orientation, sizeof(j->orientation), v);
    else if (!strcmp(k, "state"))
        copy(j->state, sizeof(j->state), v);
    else if (!strcmp(k, "error"))
        copy(j->error, sizeof(j->error), v);
    else if (!strcmp(k, "pages"))
        j->pages = atoi(v);
    else if (!strcmp(k, "copies"))
        j->copies = atoi(v) > 0 ? atoi(v) : 1;
    else if (!strcmp(k, "color"))
        j->color = atoi(v);
    else if (!strcmp(k, "dpi"))
        j->dpi = atoi(v);
    else if (!strcmp(k, "tries"))
        j->tries = atoi(v);
    else if (!strcmp(k, "time"))
        j->time = atoll(v);
    else if (!strcmp(k, "retry"))
        j->retry = atoll(v);
    return 0;
}

/* a job's .JOB (<gemxsys.h>'s .INF reader): 0, or -1 if it is not there or names no data */
int job_read(const char *dir, const char *name, struct job *j)
{
    char path[160];

    snprintf(path, sizeof(path), "%s/%s.JOB", dir, name);
    memset(j, 0, sizeof(*j));
    copy(j->name, sizeof(j->name), name);
    j->copies = 1;
    strcpy(j->state, "queued");
    if (ot_inf_load(path, job_entry, j) == -1)
        return -1;
    return j->data[0] ? 0 : -1;
}

int job_write(const char *dir, const struct job *j)
{
    char path[160], tmp[160];
    snprintf(path, sizeof(path), "%s/%s.JOB", dir, j->name);
    snprintf(tmp, sizeof(tmp), "%s/%s.JTM", dir, j->name);
    FILE *f = fopen(tmp, "w");
    if (!f)
        return -1;
    fprintf(f, "; a print job (C9f3): PRINTD.PRG sends it\n"
               "printer = %s\nuri = %s\ntitle = %s\nformat = %s\ndata = %s\npages = %d\ncopies = %d\nsides = %s\n"
               "color = %d\nmedia = %s\ndpi = %d\norientation = %s\ntime = %lld\nstate = %s\n",
            j->printer, j->uri, j->title, j->format, j->data, j->pages, j->copies, j->sides, j->color, j->media,
            j->dpi, j->orientation, j->time, j->state);
    if (j->error[0])
        fprintf(f, "error = %s\n", j->error);
    if (j->tries)
        fprintf(f, "tries = %d\nretry = %lld\n", j->tries, j->retry);
    int bad = ferror(f);
    if (fclose(f) || bad)
        return -1;
    remove(path);
    return rename(tmp, path);
}

int job_list(const char *dir, struct job *jobs, int max)
{
    DIR *d = opendir(dir);
    if (!d)
        return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) && n < max) {
        const char *nm = e->d_name;
        size_t l = strlen(nm);
        if (l != 10 || (nm[0] != 'J' && nm[0] != 'j') || strcasecmp(nm + 6, ".JOB"))
            continue;
        char base[8];
        memcpy(base, nm, 6);
        base[6] = 0;
        base[0] = 'J';
        if (!job_read(dir, base, &jobs[n]))
            n++;
    }
    closedir(d);
    /* oldest first: by the time each was queued, then its number */
    for (int i = 1; i < n; i++)
        for (int k = i; k > 0 && (jobs[k - 1].time > jobs[k].time ||
                                  (jobs[k - 1].time == jobs[k].time && strcmp(jobs[k - 1].name, jobs[k].name) > 0));
             k--) {
            struct job t = jobs[k];
            jobs[k] = jobs[k - 1];
            jobs[k - 1] = t;
        }
    return n;
}
