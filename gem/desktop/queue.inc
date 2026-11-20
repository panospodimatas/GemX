/* GemX -- the Desktop's print queue window (C9f3; the bare-metal edition's, its D123): included by desktop.c after
 * printers.inc.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Settings, Printers, Print queue...: a window of the jobs in /var/spool/gem (the VDI queues them,
 * PRINTD.PRG sends them) -- each its number, its printer, its state (queued, printing, held, failed), its pages and its
 * document; the one chosen's error below.  Cancel takes it out of the queue, Retry sends a held or failed
 * one again now -- PRINTD told at once (its FIFO).  Read again every two seconds while the window is open.
 */

#define Q_ROWS          8

static long long now_ms_desk(void)
{
    return (long long)time(NULL) * 1000;        /* a second's steps: enough for a queue */
}

enum { Q_ROOT, Q_HEAD, Q_LIST, Q_ROW0, Q_ROWL = Q_ROW0 + Q_ROWS - 1, Q_NOTE, Q_CANCEL, Q_RETRY, Q_CLOSE, Q_COUNT };

static OBJECT qt[Q_COUNT];
static TEDINFO q_ted[Q_ROWS], q_hted;
static char q_rows[Q_ROWS][240], q_head[240], q_note[160];
static struct job q_jobs[Q_ROWS];
static int q_n, q_sel = -1;
DIALOG *q_dlg;
static short q_x = -1, q_y = -1;
static long long q_seen;                        /* when it was read last, ms */
static char q_sig[Q_ROWS * 40];                 /* what was shown: drawn again only when it changes */

/* a column of the queue appended to d: s cut and padded to w characters, not bytes -- Greek's and Russian's take
 * two each in UTF-8 -- on the left or the right, then sep */
static void q_cat(char *d, size_t size, const char *s, int w, int right, const char *sep)
{
    size_t len = strlen(d), b = 0;
    int c = 0;
    char pad[24];
    while (s[b] && c < w) {
        b++;
        while (((unsigned char)s[b] & 0xC0) == 0x80)
            b++;
        c++;
    }
    int p = w - c < (int)sizeof(pad) ? w - c : (int)sizeof(pad) - 1;
    memset(pad, ' ', (size_t)p);
    pad[p] = 0;
    if (right)
        snprintf(d + len, size - len, "%s%.*s%s", pad, (int)b, s, sep);
    else
        snprintf(d + len, size - len, "%.*s%s%s", (int)b, s, pad, sep);
}

/* a line of the queue: its columns, the heading's and each job's */
static void q_line(char *d, size_t size, const char *job, const char *prn, const char *st, const char *pages,
                   const char *doc)
{
    snprintf(d, size, " ");
    q_cat(d, size, job, 8, 0, " ");
    q_cat(d, size, prn, 14, 0, " ");
    q_cat(d, size, st, 14, 0, " ");
    q_cat(d, size, pages, 7, 1, "  ");
    q_cat(d, size, doc, 18, 0, "");
}

static void q_read(void)
{
    static struct job all[64];
    int n = job_list(DESK_SPOOL, all, 64);
    q_n = n < Q_ROWS ? n : Q_ROWS;
    memcpy(q_jobs, all, (size_t)q_n * sizeof(q_jobs[0]));
    if (q_sel >= q_n)
        q_sel = q_n - 1;
    q_line(q_head, sizeof(q_head), _("Job"), _("Printer"), _("State"), _("Pages"), _("Document"));
    for (int k = 0; k < Q_ROWS; k++) {
        if (k < q_n) {
            const struct job *j = &q_jobs[k];
            const char *st = !strcmp(j->state, "printing") ? _("printing") : !strcmp(j->state, "held") ? _("held") :
                             !strcmp(j->state, "failed") ? _("failed") : _("queued");
            char pg[16];
            snprintf(pg, sizeof(pg), "%d", j->pages);
            q_line(q_rows[k], sizeof(q_rows[k]), j->name, j->printer, st, pg, j->title);
        } else if (k == 0) {
            snprintf(q_rows[k], sizeof(q_rows[k]), " %s", _("Nothing to print."));
        } else {
            q_rows[k][0] = 0;
        }
        unsigned short st = qt[Q_ROW0 + k].ob_state & (unsigned short)~OS_SELECTED;
        qt[Q_ROW0 + k].ob_state = (unsigned short)(st | (k == q_sel && k < q_n ? OS_SELECTED : 0));
    }
    if (q_sel >= 0 && q_sel < q_n && q_jobs[q_sel].error[0])
        snprintf(q_note, sizeof(q_note), "%.150s", q_jobs[q_sel].error);
    else
        snprintf(q_note, sizeof(q_note), "%s", n > Q_ROWS ? _("More jobs wait after these.") : "");
    int on = q_sel >= 0 && q_sel < q_n;
    for (short o = Q_CANCEL; o <= Q_RETRY; o++) {
        if (on)
            qt[o].ob_state &= (unsigned short)~OS_DISABLED;
        else
            qt[o].ob_state |= OS_DISABLED;
    }
    if (T) {                                    /* the gates' (G6) */
        T->queue_rows = q_n;
        snprintf(T->queue_note, sizeof(T->queue_note), "%s", q_note);
    }
}

static void q_build(void)
{
    static char s_cancel[48], s_retry[48], s_close[48];
    snprintf(s_cancel, sizeof(s_cancel), "%s", _("Cancel job"));
    snprintf(s_retry, sizeof(s_retry), "%s", _("Retry"));
    snprintf(s_close, sizeof(s_close), "%s", _("Close"));
    const short W = 560, RH = 18, LY = 26, H = (short)(LY + Q_ROWS * RH + 2 + 60);
    qt[Q_ROOT] = (OBJECT){ -1, Q_HEAD, Q_CLOSE, G_BOX, 0, 0, { .index = 0x1100 }, 0, 0, W, H };
    ted(&q_hted, q_head, 0x1100, 0);
    q_hted.te_font = GDOS_MONO;                 /* the rows' font: the headings over their columns */
    qt[Q_HEAD] = (OBJECT){ Q_LIST, -1, -1, G_TEXT, 0, 0, { .tedinfo = &q_hted }, 9, 4, (short)(W - 18), RH };
    qt[Q_LIST] = (OBJECT){ Q_NOTE, Q_ROW0, Q_ROWL, G_BOX, 0, 0, { .index = (1L << 16) | 0x1170 }, 8, LY,
                           (short)(W - 16), (short)(Q_ROWS * RH + 2) };
    for (int k = 0; k < Q_ROWS; k++) {
        ted(&q_ted[k], q_rows[k], 0x01F0, 0);
        q_ted[k].te_font = GDOS_MONO;           /* the monospace font: the columns line up */
        qt[Q_ROW0 + k] = (OBJECT){ (short)(k + 1 < Q_ROWS ? Q_ROW0 + k + 1 : Q_LIST), -1, -1, G_BOXTEXT,
                                   OF_SELECTABLE | OF_RBUTTON | OF_TOUCHEXIT, 0, { .tedinfo = &q_ted[k] }, 1,
                                   (short)(1 + k * RH), (short)(W - 18), RH };
    }
    short by = (short)(LY + Q_ROWS * RH + 10);
    qt[Q_NOTE] = (OBJECT){ Q_CANCEL, -1, -1, G_STRING, 0, 0, { .free_string = q_note }, 8, by, (short)(W - 16), RH };
    by = (short)(by + 24);
    qt[Q_CANCEL] = (OBJECT){ Q_RETRY, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, { .free_string = s_cancel },
                             8, by, 120, 24 };
    qt[Q_RETRY] = (OBJECT){ Q_CLOSE, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT, 0, { .free_string = s_retry }, 136, by,
                            96, 24 };
    qt[Q_CLOSE] = (OBJECT){ Q_ROOT, -1, -1, G_BUTTON, OF_SELECTABLE | OF_EXIT | OF_DEFAULT | OF_LASTOB, 0,
                            { .free_string = s_close }, (short)(W - 104), by, 96, 24 };
}

/* PRINTD told: a byte in its FIFO (N9d), if one is running */
static void q_tell(void)
{
    int fd = open(PRINT_FIFO, O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0) {
        char c = 1;
        (void)!write(fd, &c, 1);
        close(fd);
    }
}

static void q_redraw(void)
{
    if (!q_dlg)
        return;
    char sig[sizeof(q_sig)];
    size_t at = 0;
    for (int k = 0; k < q_n && at + 40 < sizeof(sig); k++)
        at += (size_t)snprintf(sig + at, sizeof(sig) - at, "%s%s%d|", q_jobs[k].name, q_jobs[k].state, q_sel == k);
    sig[at] = 0;
    if (strcmp(sig, q_sig) || !at) {
        memcpy(q_sig, sig, sizeof(sig));
        wdlg_redraw(q_dlg, NULL, Q_ROOT, MAX_DEPTH);
    }
}

static short q_handler(DIALOG *d, EVNT *e, short obj, short clicks, void *data)
{
    (void)d, (void)e, (void)clicks, (void)data;
    if (obj == HNDL_CLSD || obj == Q_CLOSE)
        return 0;
    if (obj < 0)
        return 1;
    for (int k = 0; k < Q_ROWS; k++)
        if (obj == Q_ROW0 + k) {
            q_sel = k < q_n ? k : -1;
            q_read();
            q_sig[0] = 0;
            q_redraw();
            return 1;
        }
    if ((obj == Q_CANCEL || obj == Q_RETRY) && q_sel >= 0 && q_sel < q_n) {
        qt[obj].ob_state &= (unsigned short)~OS_SELECTED;
        struct job *j = &q_jobs[q_sel];
        if (obj == Q_CANCEL) {
            char p[96];
            snprintf(p, sizeof(p), DESK_SPOOL "/%s", j->data);
            remove(p);
            snprintf(p, sizeof(p), DESK_SPOOL "/%s.JOB", j->name);
            remove(p);
            printf("DESKTOP: print queue: %s canceled\n", j->name);
        } else {
            strcpy(j->state, "queued");
            j->tries = 0, j->retry = 0, j->error[0] = 0;
            job_write(DESK_SPOOL, j);
            printf("DESKTOP: print queue: %s again\n", j->name);
        }
        fflush(stdout);
        q_tell();
        q_read();
        q_sig[0] = 0;
        q_redraw();
    }
    return 1;
}

void queue_close(void)
{
    if (!q_dlg)
        return;
    wdlg_close(q_dlg, &q_x, &q_y);
    wdlg_delete(q_dlg);
    q_dlg = NULL;
}

static void queue_open(void)
{
    if (q_dlg) {
        wind_set(wdlg_get_handle(q_dlg), WF_TOP, 0, 0, 0, 0);
        return;
    }
    q_build();
    q_sel = -1;
    q_read();
    q_sig[0] = 0;
    q_dlg = wdlg_create(q_handler, qt, NULL, 0, NULL, 0);
    char title[64];
    snprintf(title, sizeof(title), " %s ", _("Print queue"));
    if (q_dlg && wdlg_open(q_dlg, title, NAME | MOVER | CLOSER, q_x, q_y, 0, NULL) <= 0) {
        wdlg_delete(q_dlg);
        q_dlg = NULL;
    }
    q_seen = now_ms_desk();
    if (q_dlg && T) {                           /* the gates' (G6): where its row and button are */
        short x, y;
        objc_offset(qt, Q_ROW0, &x, &y);
        T->queue_row0 = (struct desk_rect){ x, y, qt[Q_ROW0].ob_width, qt[Q_ROW0].ob_height };
        objc_offset(qt, Q_CANCEL, &x, &y);
        T->queue_cancel = (struct desk_rect){ x, y, qt[Q_CANCEL].ob_width, qt[Q_CANCEL].ob_height };
        T->queue_shown++;
        objc_offset(qt, Q_CLOSE, &x, &y);           /* desk64.py's (C9f3) */
        printf("DESKTOP: print queue: shown, %d jobs, Close at %d,%d\n", q_n, x + qt[Q_CLOSE].ob_width / 2,
               y + qt[Q_CLOSE].ob_height / 2);
        fflush(stdout);
    }
}

/* every two seconds while it is open: the queue read again, drawn if it changed */
void queue_tick(void)
{
    if (!q_dlg || now_ms_desk() - q_seen < 2000)
        return;
    q_seen = now_ms_desk();
    q_read();
    q_redraw();
}
