/* scheme.c - NetsurfWPE's netsurf: pages: NetSurf's own, for its about: and resource: ones (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * NetSurf's start page is about:welcome, which its core turns into its resource welcome.html; credits and
 * licence the same.  WebKit keeps about: to itself, so NetsurfWPE asks for netsurf:NAME (browser.c,
 * nswpe_internal_uri) and this answers from NetSurf's resources (GTK_RESPATH, /System/share/netsurf):
 * welcome, credits, licence and logo by those names, any other resource by its file name.  The pages'
 * about:logo becomes netsurf:logo.  Other about: pages are the core's own fetchers', not WebKit's: a
 * short page says so.
 */
#include <string.h>
#include "nswpe.h"

#ifndef GTK_RESPATH
#define GTK_RESPATH "/System/share/netsurf/"
#endif

static const struct { const char *name, *file; } named[] = {
    { "welcome", "welcome.html" }, { "credits", "credits.html" }, { "licence", "licence.html" },
    { "logo", "netsurf.png" }, { "favicon", "favicon.png" },
};

static const char *type_of(const char *file)
{
    const char *dot = strrchr(file, '.');
    if (!dot)
        return "application/octet-stream";
    if (!strcmp(dot, ".html"))
        return "text/html";
    if (!strcmp(dot, ".css"))
        return "text/css";
    if (!strcmp(dot, ".png"))
        return "image/png";
    if (!strcmp(dot, ".ico"))
        return "image/x-icon";
    if (!strcmp(dot, ".txt"))
        return "text/plain";
    return "application/octet-stream";
}

static void answer(WebKitURISchemeRequest *request, gchar *data, gsize len, const char *type)
{
    GInputStream *in = g_memory_input_stream_new_from_data(data, (gssize)len, g_free);
    webkit_uri_scheme_request_finish(request, in, (gint64)len, type);
    g_object_unref(in);
}

static void on_request(WebKitURISchemeRequest *request, gpointer data)
{
    const char *name = webkit_uri_scheme_request_get_path(request), *file = NULL;
    char *path, *body = NULL;
    gsize len = 0;

    (void)data;
    for (gsize i = 0; i < G_N_ELEMENTS(named); i++)
        if (!strcmp(name, named[i].name))
            file = named[i].file;
    if (!file && *name && !strchr(name, '/') && strcmp(name, "..") && name[0] != '.')
        file = name;                    /* a resource by its file name: default.css, ... */
    path = file ? g_build_filename(GTK_RESPATH, file, NULL) : NULL;
    if (path && g_file_get_contents(path, &body, &len, NULL)) {
        if (!strcmp(type_of(file), "text/html")) {   /* its links to NetSurf's own pages, as netsurf: ones */
            GString *s = g_string_new_len(body, (gssize)len);
            g_string_replace(s, "\"about:", "\"netsurf:", 0);
            g_string_replace(s, "\"resource:", "\"netsurf:", 0);
            g_free(body);
            len = s->len;
            body = g_string_free(s, FALSE);
        }
        answer(request, body, len, type_of(file));
    } else {
        char *esc = g_markup_escape_text(name, -1);
        body = g_strdup_printf("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>%s</title></head>"
                               "<body style=\"font-family: sans-serif; margin: 2em\"><h1>about:%s</h1>"
                               "<p>This page is one of NetSurf's own engine's. " NSWPE_NAME " shows pages with "
                               "WPE WebKit; open it in NetSurf.</p></body></html>", esc, esc);
        g_free(esc);
        answer(request, body, strlen(body), "text/html");
    }
    g_free(path);
}

void nswpe_scheme_init(WebKitWebContext *context)
{
    webkit_web_context_register_uri_scheme(context, "netsurf", on_request, NULL, NULL);
}
