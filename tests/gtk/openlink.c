/* openlink - a link opened as a GTK program opens one (N12b3, D20): GIO's default handler for the URL's scheme
 * (gtk_show_uri's way), on Gem-X /System/GEM/libexec/openurl and the browser chosen in the Desktop's Settings.
 * The web1 gate's program.
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 *   openlink URL
 *
 * Prints "OPENLINK handler NAME" (the .desktop file GIO chose) and "OPENLINK launched URL", or why not;
 * exit 0 if launched.
 */
#include <stdio.h>
#include <gio/gio.h>

int main(int argc, char **argv)
{
    GError *err = NULL;
    GAppInfo *app;
    char *scheme;

    if (argc < 2) {
        fprintf(stderr, "usage: openlink URL\n");
        return 1;
    }
    scheme = g_uri_parse_scheme(argv[1]);
    app = scheme ? g_app_info_get_default_for_uri_scheme(scheme) : NULL;
    printf("OPENLINK handler %s\n", app ? g_app_info_get_id(app) : "(none)");
    fflush(stdout);
    if (!g_app_info_launch_default_for_uri(argv[1], NULL, &err)) {
        printf("OPENLINK failed: %s\n", err ? err->message : "?");
        return 2;
    }
    printf("OPENLINK launched %s\n", argv[1]);
    g_free(scheme);
    if (app)
        g_object_unref(app);
    return 0;
}
