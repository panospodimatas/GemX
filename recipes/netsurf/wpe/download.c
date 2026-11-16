/* download.c - NetsurfWPE: WebKit's downloads through NetSurf's downloads window (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NetSurf's front end shows a download as the core hands it over: a download context (its URL, file name,
 * size), then the data as it comes, which the front end itself writes where the person chose.  WebKit's
 * network process writes a download into a file of its own; so each WebKitDownload goes into a file in
 * NetsurfWPE's cache folder and is handed to the front end from there as it grows -- the front end's own
 * save dialog, list, progress and cancel unchanged.  The download_context_* calls are the program's here,
 * as browser_window_* are (nswpe.h).
 */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>

#include "utils/errors.h"
#include "utils/nsurl.h"
#include "netsurf/download.h"
#include "desktop/gui_internal.h"
#include "desktop/download.h"

#include "nswpe.h"

struct download_context {
    WebKitDownload *download;
    struct browser_window *bw;          /* where it was started, for the front end's window */
    struct gui_download_window *window;
    nsurl *url;
    char *filename;                     /* the name suggested (the front end's dialog offers it) */
    char *mime;
    char *spool;                        /* WebKit's file, in the cache folder */
    unsigned long long total;
    int fd;
    gboolean done, gone;                /* finished or failed; the front end let go of it */
};

static void finish(download_context *ctx)
{
    if (ctx->fd >= 0)
        close(ctx->fd);
    ctx->fd = -1;
    if (ctx->spool) {
        g_unlink(ctx->spool);
        g_free(ctx->spool);
        ctx->spool = NULL;
    }
}

static void release(download_context *ctx)
{
    finish(ctx);
    if (ctx->download) {
        g_signal_handlers_disconnect_by_data(ctx->download, ctx);
        g_object_unref(ctx->download);
    }
    if (ctx->url)
        nsurl_unref(ctx->url);
    g_free(ctx->filename);
    g_free(ctx->mime);
    g_free(ctx);
}

/* what WebKit has written since last time, to the front end */
static void pass_on(download_context *ctx)
{
    char buf[65536];
    ssize_t n;

    if (ctx->fd < 0 && ctx->spool)
        ctx->fd = g_open(ctx->spool, O_RDONLY, 0);
    if (ctx->fd < 0 || !ctx->window)
        return;
    while ((n = read(ctx->fd, buf, sizeof(buf))) > 0)
        if (guit->download->data(ctx->window, buf, (unsigned int)n) != NSERROR_OK) {
            webkit_download_cancel(ctx->download);
            return;
        }
}

static void on_data(WebKitDownload *download, guint64 length, gpointer data)
{
    (void)download;
    (void)length;
    pass_on(data);
}

static void on_finished(WebKitDownload *download, gpointer data)
{
    download_context *ctx = data;
    (void)download;
    if (ctx->done)
        return;                         /* failed already */
    pass_on(ctx);
    ctx->done = TRUE;
    if (ctx->window)
        guit->download->done(ctx->window);
    finish(ctx);
    if (ctx->gone)
        release(ctx);
}

static void on_failed(WebKitDownload *download, GError *err, gpointer data)
{
    download_context *ctx = data;
    (void)download;
    ctx->done = TRUE;
    if (ctx->window && !g_error_matches(err, WEBKIT_DOWNLOAD_ERROR, WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER))
        guit->download->error(ctx->window, err ? err->message : "the download failed");
    finish(ctx);
    if (ctx->gone)
        release(ctx);
}

/* the response is in: the front end's dialog asks where to keep it; WebKit writes into the spool file */
static gboolean on_destination(WebKitDownload *download, const char *suggested, gpointer data)
{
    download_context *ctx = data;
    WebKitURIResponse *r = webkit_download_get_response(download);
    char *dir;

    ctx->filename = g_strdup(suggested && *suggested ? suggested : "download");
    if (r) {
        ctx->total = webkit_uri_response_get_content_length(r);
        ctx->mime = g_strdup(webkit_uri_response_get_mime_type(r));
    }
    ctx->window = guit->download->create(ctx, nswpe_gui_window(ctx->bw));
    if (!ctx->window) {                 /* the person said no */
        webkit_download_cancel(download);
        ctx->gone = TRUE;
        return TRUE;
    }
    dir = g_build_filename(g_get_user_cache_dir(), "netsurf-wpe", "downloads", NULL);
    g_mkdir_with_parents(dir, 0700);
    ctx->spool = g_strdup_printf("%s/%p.part", dir, (void *)ctx);
    g_free(dir);
    g_unlink(ctx->spool);
    webkit_download_set_allow_overwrite(download, TRUE);
    webkit_download_set_destination(download, ctx->spool);
    return TRUE;
}

static void on_started(WebKitNetworkSession *session, WebKitDownload *download, gpointer data)
{
    download_context *ctx = g_new0(download_context, 1);
    WebKitURIRequest *req = webkit_download_get_request(download);
    WebKitWebView *view = webkit_download_get_web_view(download);

    (void)session;
    (void)data;
    ctx->download = g_object_ref(download);
    ctx->bw = view ? nswpe_for_view(view) : NULL;
    ctx->fd = -1;
    if (!req || nsurl_create(webkit_uri_request_get_uri(req), &ctx->url) != NSERROR_OK)
        nsurl_create("about:blank", &ctx->url);         /* the front end reads its host */
    g_signal_connect(download, "decide-destination", G_CALLBACK(on_destination), ctx);
    g_signal_connect(download, "received-data", G_CALLBACK(on_data), ctx);
    g_signal_connect(download, "finished", G_CALLBACK(on_finished), ctx);
    g_signal_connect(download, "failed", G_CALLBACK(on_failed), ctx);
}

void nswpe_downloads_init(WebKitNetworkSession *session)
{
    g_signal_connect(session, "download-started", G_CALLBACK(on_started), NULL);
}

/* ---- the core's download context calls, as the front end makes them ---- */

void download_context_destroy(download_context *ctx)
{
    if (!ctx)
        return;
    ctx->window = NULL;
    ctx->gone = TRUE;
    if (ctx->done)
        release(ctx);
    else
        webkit_download_cancel(ctx->download);      /* "failed" (cancelled) comes, then it goes */
}

void download_context_abort(download_context *ctx)
{
    if (ctx && !ctx->done)
        webkit_download_cancel(ctx->download);
}

nsurl *download_context_get_url(const download_context *ctx)
{
    return ctx->url;
}

const char *download_context_get_mime_type(const download_context *ctx)
{
    return ctx->mime ? ctx->mime : "application/octet-stream";
}

unsigned long long int download_context_get_total_length(const download_context *ctx)
{
    return ctx->total;
}

const char *download_context_get_filename(const download_context *ctx)
{
    return ctx->filename ? ctx->filename : "download";
}
