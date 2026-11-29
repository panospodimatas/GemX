/* glibt.c - GLib on GemX (X4; the NetBSD edition's N7a test): the lib0 gate's checks of GLib 2.90
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Each check prints "GLIBT ok: ..." or "GLIBT FAIL: ..."; it ends with
 * "GLIBT done, N failed" and that count as its status:
 *   - the version linked and the version the headers named;
 *   - GRegex (PCRE2): a pattern with a group, matched and taken apart;
 *   - a GObject signal with a double and a string, its handler called
 *     through the generic marshaller (libffi's call);
 *   - the main loop: a timeout and an idle, in order, then quit;
 *   - GIO: a file written and read back through GFile, its size by
 *     GFileInfo; GKeyFile; a GThread pool counting;
 *   - UTF-8 and the case folding of a Greek word.
 */
#include <glib.h>
#include <glib-object.h>
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>

static int failed;

static void check(int ok, const char *what)
{
    printf("GLIBT %s: %s\n", ok ? "ok" : "FAIL", what);
    fflush(stdout);
    if (!ok)
        failed++;
}

/* a GObject of our own with one signal, "said" (double, string) */
typedef struct { GObject parent; } Speaker;
typedef struct { GObjectClass parent; } SpeakerClass;
G_DEFINE_TYPE(Speaker, speaker, G_TYPE_OBJECT)
static guint said_signal;

static void speaker_class_init(SpeakerClass *k)
{
    said_signal = g_signal_new("said", G_TYPE_FROM_CLASS(k), G_SIGNAL_RUN_LAST, 0, NULL, NULL,
                               NULL /* the generic marshaller: libffi */, G_TYPE_NONE, 2, G_TYPE_DOUBLE, G_TYPE_STRING);
}

static void speaker_init(Speaker *s)
{
    (void)s;
}

static double heard_d;
static char heard_s[32];

static void on_said(Speaker *s, double d, const char *str, gpointer data)
{
    (void)s;
    heard_d = d + *(int *)data;
    g_strlcpy(heard_s, str, sizeof(heard_s));
}

static GString *order;

static gboolean on_timeout(gpointer loop)
{
    g_string_append(order, "T");
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static gboolean on_idle(gpointer data)
{
    (void)data;
    g_string_append(order, "I");
    return G_SOURCE_REMOVE;
}

static void count(gpointer item, gpointer total)
{
    g_atomic_int_add((gint *)total, GPOINTER_TO_INT(item));
}

int main(void)
{
    char what[160];
    snprintf(what, sizeof(what), "GLib %u.%u.%u linked, %d.%d.%d in the headers", glib_major_version,
             glib_minor_version, glib_micro_version, GLIB_MAJOR_VERSION, GLIB_MINOR_VERSION, GLIB_MICRO_VERSION);
    check(glib_major_version == 2 && glib_minor_version == 90 && !glib_check_version(2, 90, 0), what);

    GError *err = NULL;
    GRegex *re = g_regex_new("^(\\w+)-(\\d+)$", G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT, &err);
    GMatchInfo *mi = NULL;
    gboolean m = re && g_regex_match(re, "gemx-2026", 0, &mi);
    char *g1 = m ? g_match_info_fetch(mi, 1) : NULL, *g2 = m ? g_match_info_fetch(mi, 2) : NULL;
    check(m && g1 && g2 && !strcmp(g1, "gemx") && !strcmp(g2, "2026"), "GRegex (PCRE2): a match and its two groups");
    g_free(g1), g_free(g2);
    if (mi)
        g_match_info_free(mi);
    if (re)
        g_regex_unref(re);

    Speaker *sp = g_object_new(speaker_get_type(), NULL);
    int extra = 1;
    g_signal_connect(sp, "said", G_CALLBACK(on_said), &extra);
    g_signal_emit(sp, said_signal, 0, 41.5, "hello");
    check(heard_d == 42.5 && !strcmp(heard_s, "hello"), "a GObject signal through the generic marshaller (libffi)");
    g_object_unref(sp);

    order = g_string_new("");
    GMainLoop *loop = g_main_loop_new(NULL, FALSE);
    /* 300 ms: the loop's first pass must come before the timeout is due, or the timeout (the higher priority)
     * runs first -- under TCG emulating 32-bit ARM that pass alone took over 100 ms (X18) */
    g_timeout_add(300, on_timeout, loop);
    g_idle_add(on_idle, NULL);
    gint64 t0 = g_get_monotonic_time();
    g_main_loop_run(loop);
    gint64 ms = (g_get_monotonic_time() - t0) / 1000;
    snprintf(what, sizeof(what), "the main loop: the idle, then the 300 ms timeout (%s, %lld ms)", order->str,
             (long long)ms);
    check(!strcmp(order->str, "IT") && ms >= 290 && ms < 3000, what);
    g_main_loop_unref(loop);

    char *path = g_build_filename(g_get_tmp_dir(), "glibt.txt", NULL);
    GFile *f = g_file_new_for_path(path);
    const char text[] = "GemX's GLib\n";
    gboolean wrote = g_file_replace_contents(f, text, strlen(text), NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL, &err);
    char *back = NULL;
    gsize n = 0;
    gboolean read = wrote && g_file_load_contents(f, NULL, &back, &n, NULL, &err);
    GFileInfo *info = read ? g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_SIZE, G_FILE_QUERY_INFO_NONE, NULL, &err)
                           : NULL;
    check(read && n == strlen(text) && !memcmp(back, text, n) && info && g_file_info_get_size(info) == (goffset)n,
          "GIO: a file written and read back through GFile, its size by GFileInfo");
    g_free(back);
    if (info)
        g_object_unref(info);
    g_file_delete(f, NULL, NULL);
    g_object_unref(f);
    g_free(path);

    GKeyFile *kf = g_key_file_new();
    gboolean kl = g_key_file_load_from_data(kf, "[Desktop]\ntheme=TOS4\nicons=3\n", -1, G_KEY_FILE_NONE, NULL);
    char *theme = kl ? g_key_file_get_string(kf, "Desktop", "theme", NULL) : NULL;
    check(kl && theme && !strcmp(theme, "TOS4") && g_key_file_get_integer(kf, "Desktop", "icons", NULL) == 3,
          "GKeyFile: a group's string and number");
    g_free(theme);
    g_key_file_free(kf);

    gint total = 0;
    GThreadPool *pool = g_thread_pool_new(count, &total, 4, FALSE, NULL);
    for (int k = 1; k <= 100; k++)
        g_thread_pool_push(pool, GINT_TO_POINTER(k), NULL);
    g_thread_pool_free(pool, FALSE, TRUE);
    check(total == 5050, "a GThread pool of four: 1 to 100 counted (5050)");

    const char *word = "\xce\x93\xce\xb5\xce\xb9\xce\xb1";      /* "Γεια" */
    char *low = g_utf8_strdown(word, -1);
    check(g_utf8_validate(word, -1, NULL) && g_utf8_strlen(word, -1) == 4 &&
          !strcmp(low, "\xce\xb3\xce\xb5\xce\xb9\xce\xb1"), "UTF-8: a Greek word's length and its lower case");
    g_free(low);

    /* GSettings with GTK's schemas: X6, with GTK */

    printf("GLIBT done, %d failed\n", failed);
    return failed;
}
