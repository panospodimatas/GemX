/*
 * NAppGUI's osapp on GEM (G13, design.md D54, D64): the program's run.
 * The bare-metal edition's port of NAppGUI's osapp_gtk.c, MIT (as NAppGUI's).
 *
 * File: osapp_gemx.c
 *
 * GTK ran the program in GtkApplication's loop with two 10 ms timeouts --
 * one calling OnFinishLaunching once osgui was ready, one NAppGUI's timer
 * (OnTimerSignal, which drives osmain_sync's updates and the transitions)
 * and its end.  Here the loop is osgui's (evnt_multi, 10 ms at most a
 * round): OnFinishLaunching first, then the timer each round -- modal
 * windows' loops too, as osgui calls it back every round -- until the
 * program asks to finish.
 *
 * Bare-metal edition: the person's language (Settings' Locale page; LANG,
 * "el_GR.UTF-8") is NAppGUI's: gui_language("") -- the default, which
 * programs ask for as they start -- gives the resource packs' "el_gr";
 * English (or no LANG) the packs' default.  AP_LANG, the language chosen
 * again, gives it again: the windows and menus relabelled at once.
 * GemX: the packs' names the language alone ("el"); a link opened by
 * openurl, the browser the person chose (D20).
 */

#include "../osapp.h"
#include "../osapp.inl"
#include <osgui/osgui.h>
#include <osgui/gemx/osgui_gemx.inl>
#include <osgui/gemx/osmenu_gemx.inl>
#include <gui/gui.h>
#include <core/event.h>
#include <core/strings.h>
#include <osbs/bfile.h>
#include <sewer/bmem.h>
#include <sewer/cassert.h>
#include <sewer/unicode.h>
#include <ctype.h>
#include <locale.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

struct _osapp_t
{
    uint32_t argc;
    char_t **argv;
    void *listener;
    bool_t is_init;
    bool_t terminate;
    bool_t ended;
    bool_t abnormal_termination;
    bool_t with_run_loop;
    Listener *OnTheme;
    FPtr_app_call func_OnFinishLaunching;
    FPtr_app_call func_OnTimerSignal;
    FPtr_destroy func_destroy;
    FPtr_app_void func_OnExecutionEnd;
};

static OSApp i_APP;

/*---------------------------------------------------------------------------*/

OSApp *_osapp_init_imp(
    uint32_t argc,
    char_t **argv,
    void *instance,
    void *listener,
    const bool_t with_run_loop,
    FPtr_app_call func_OnFinishLaunching,
    FPtr_app_call func_OnTimerSignal)
{
    bmem_zero(&i_APP, OSApp);
    cassert_unref(instance == NULL, instance);
    cassert_no_null(listener);
    cassert_no_nullf(func_OnFinishLaunching);
    i_APP.argc = argc;
    i_APP.argv = argv;
    i_APP.listener = listener;
    i_APP.with_run_loop = with_run_loop;
    i_APP.func_OnFinishLaunching = func_OnFinishLaunching;
    i_APP.func_OnTimerSignal = func_OnTimerSignal;
    return &i_APP;
}

/*---------------------------------------------------------------------------*/

void *_osapp_init_pool(void)
{
    return NULL;
}

/*---------------------------------------------------------------------------*/

void _osapp_release_pool(void *pool)
{
    cassert_unref(pool == NULL, pool);
}

/*---------------------------------------------------------------------------*/

void *_osapp_listener_imp(void)
{
    return i_APP.listener;
}

/*---------------------------------------------------------------------------*/

static void i_terminate(OSApp *app)
{
    cassert_no_null(app);
    cassert(app == &i_APP);
    cassert(app->terminate == TRUE);
    osgui_terminate();
    if (app->abnormal_termination == FALSE)
        app->func_destroy(&app->listener);
    listener_destroy(&app->OnTheme);
    app->ended = TRUE;
    if (getenv("NAPPGUI_TRACE") != NULL)    /* Bare-metal edition (C9b6b): for a gate (tests/qemu/nap64.py) */
    {
        printf("NAPPGUI: ended\n");
        fflush(stdout);
    }
}

/*---------------------------------------------------------------------------*/

void _osapp_terminate_imp(OSApp **app, const bool_t abnormal_termination, FPtr_destroy func_destroy, FPtr_app_void func_OnExecutionEnd)
{
    cassert_no_null(app);
    cassert_no_null(*app);
    cassert(*app == &i_APP);
    cassert_no_nullf(func_destroy);
    cassert_no_nullf(func_OnExecutionEnd);
    (*app)->abnormal_termination = abnormal_termination;
    (*app)->func_destroy = func_destroy;
    (*app)->func_OnExecutionEnd = func_OnExecutionEnd;
    (*app)->terminate = TRUE;
}

/*---------------------------------------------------------------------------*/

uint32_t _osapp_argc_imp(OSApp *app)
{
    cassert_no_null(app);
    return app->argc;
}

/*---------------------------------------------------------------------------*/

uint32_t _osapp_argv_imp(OSApp *app, const uint32_t index, char_t *argv, const uint32_t max_size)
{
    cassert_no_null(app);
    cassert(index < app->argc);
    return unicode_convers(cast_const(app->argv[index], char_t), argv, ekUTF8, ekUTF8, max_size);
}

/*---------------------------------------------------------------------------*/

/* Bare-metal edition: the person's language, LANG's ("el_GR.UTF-8"), as NAppGUI's
 * packs name theirs -- GemX's (tools/msgpo.py, D19) the language alone,
 * "el"; English, "C", "POSIX" or none: "", the packs' default */
static void i_user_lang(char_t *lang, const uint32_t size)
{
    const char *v = getenv("LANG");
    uint32_t i = 0;
    lang[0] = '\0';
    if (v == NULL || v[0] == '\0' || strcmp(v, "C") == 0 || strncmp(v, "C.", 2) == 0 || strcmp(v, "POSIX") == 0)
        return;
    if (v[0] == 'e' && v[1] == 'n' && (v[2] == '\0' || v[2] == '_' || v[2] == '.' || v[2] == '@'))
        return;
    for (; v[i] != '\0' && v[i] != '.' && v[i] != '@' && v[i] != '_' && i + 1 < size; ++i)
        lang[i] = (char_t)tolower((unsigned char)v[i]);
    lang[i] = '\0';
}

/*---------------------------------------------------------------------------*/

/* Bare-metal edition: AP_LANG -- the language chosen again -- given to NAppGUI, the
 * menu bar made again once for all its items */
static void i_OnLang(void *data)
{
    char_t lang[32];
    unref(data);
    i_user_lang(lang, sizeof(lang));
    if (getenv("NAPPGUI_TRACE") != NULL)    /* for a gate (tests/qemu/note64.py) */
    {
        printf("NAPPGUI: language \"%s\"\n", lang);
        fflush(stdout);
    }
    _osmenu_hold(TRUE);
    gui_language(lang);
    _osmenu_hold(FALSE);
}

/*---------------------------------------------------------------------------*/

/* each round of osgui's loop: NAppGUI's timer, and the program's end */
static void i_OnIdle(void *data)
{
    OSApp *app = (OSApp *)data;
    cassert(app == &i_APP);
    if (app->is_init == TRUE && app->terminate == FALSE && app->func_OnTimerSignal != NULL)
        app->func_OnTimerSignal(app->listener);
}

/*---------------------------------------------------------------------------*/

void _osapp_run(OSApp *app)
{
    cassert_no_null(app);
    cassert(app->with_run_loop == TRUE);
    /* printf's decimal separator */
    setlocale(LC_NUMERIC, "C");
    osgui_initialize();
    _osgui_set_idle(i_OnIdle, app);
    _osgui_set_lang(i_OnLang, app);
    app->is_init = TRUE;
    app->func_OnFinishLaunching(app->listener);
    while (app->terminate == FALSE)
        _osgui_dispatch(10);
    _osgui_set_idle(NULL, NULL);
    _osgui_set_lang(NULL, NULL);
    i_terminate(app);
    app->func_OnExecutionEnd();
}

/*---------------------------------------------------------------------------*/

void _osapp_request_user_attention(OSApp *app)
{
    unref(app);
}

/*---------------------------------------------------------------------------*/

void _osapp_cancel_user_attention(OSApp *app)
{
    unref(app);
}

/*---------------------------------------------------------------------------*/

void *_osapp_begin_thread(OSApp *app)
{
    unref(app);
    return NULL;
}

/*---------------------------------------------------------------------------*/

void _osapp_end_thread(OSApp *app, void *data)
{
    unref(app);
    unref(data);
}

/*---------------------------------------------------------------------------*/

void osapp_open_url(const char_t *url)
{
    /* GemX (D20): the web browser the person chose in the Desktop's Settings, by openurl -- the URL one
     * argument, no shell between; started by a child that ends at once, so that none is left to reap */
    char *argv[3];
    pid_t pid, child;
    argv[0] = (char *)"/System/GEM/libexec/openurl";
    argv[1] = (char *)url;
    argv[2] = NULL;
    if (url == NULL)
        return;
    child = fork();
    if (child == 0)
        _exit(posix_spawn(&pid, argv[0], NULL, NULL, argv, environ) == 0 ? 0 : 1);
    if (child > 0)
        waitpid(child, NULL, 0);
}

/*---------------------------------------------------------------------------*/

void _osapp_set_lang(OSApp *app, const char_t *lang)
{
    unref(app);
    /* Bare-metal edition: the default is the person's language (gui_language again,
     * which comes back here with its name, not "") */
    if (lang != NULL && lang[0] == '\0')
    {
        char_t user[32];
        i_user_lang(user, sizeof(user));
        if (user[0] != '\0')
            gui_language(user);
    }
}

/*---------------------------------------------------------------------------*/

void _osapp_OnThemeChanged(OSApp *app, Listener *listener)
{
    cassert_no_null(app);
    listener_update(&app->OnTheme, listener);
}

/*---------------------------------------------------------------------------*/

void _osapp_menubar(OSApp *app, void *menu, void *window)
{
    unref(app);
    unref(menu);
    unref(window);
}
