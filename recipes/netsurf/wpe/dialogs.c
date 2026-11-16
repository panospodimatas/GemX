/* dialogs.c - NetsurfWPE: what WebKit asks the person, as GTK dialogs (N12b3, D20)
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * WPE WebKit has no dialogs of its own: a page's alert, confirm and prompt, a file field's chooser, a
 * site's login, a <select>'s menu and a permission request come to the program as signals.  Each is shown
 * here as GTK shows such things (GTK's dialogs over the AES, gem/gdk), modal on the tab's window.
 * Permissions (location, notifications, media, ...) are refused: Gem-X has none of those services yet.
 */
#include <string.h>
#include "nswpe.h"
#include "gtk/toolbar_items.h"
#include "gtk/window.h"

static GtkWindow *parent_of(WebKitWebView *view)
{
    return nswpe_gtk_window(nswpe_for_view(view));
}

/* ---- alert, confirm, prompt, leaving the page ---- */

static gboolean on_script_dialog(WebKitWebView *view, WebKitScriptDialog *dialog, gpointer data)
{
    WebKitScriptDialogType type = webkit_script_dialog_get_dialog_type(dialog);
    GtkWidget *d, *entry = NULL;
    gint r;

    (void)data;
    d = gtk_message_dialog_new(parent_of(view), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                               type == WEBKIT_SCRIPT_DIALOG_ALERT ? GTK_MESSAGE_INFO : GTK_MESSAGE_QUESTION,
                               type == WEBKIT_SCRIPT_DIALOG_ALERT ? GTK_BUTTONS_OK : GTK_BUTTONS_OK_CANCEL, "%s",
                               type == WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM
                                   ? "Leave this page? What you entered may be lost."
                                   : webkit_script_dialog_get_message(dialog));
    gtk_window_set_title(GTK_WINDOW(d), webkit_web_view_get_title(view) ? webkit_web_view_get_title(view) : NSWPE_NAME);
    if (type == WEBKIT_SCRIPT_DIALOG_PROMPT) {
        entry = gtk_entry_new();
        gtk_entry_set_text(GTK_ENTRY(entry), webkit_script_dialog_prompt_get_default_text(dialog));
        gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
        gtk_box_pack_end(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), entry, FALSE, FALSE, 4);
        gtk_widget_show(entry);
        gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    }
    r = gtk_dialog_run(GTK_DIALOG(d));
    switch (type) {
    case WEBKIT_SCRIPT_DIALOG_CONFIRM:
    case WEBKIT_SCRIPT_DIALOG_BEFORE_UNLOAD_CONFIRM:
        webkit_script_dialog_confirm_set_confirmed(dialog, r == GTK_RESPONSE_OK);
        break;
    case WEBKIT_SCRIPT_DIALOG_PROMPT:
        if (r == GTK_RESPONSE_OK)
            webkit_script_dialog_prompt_set_text(dialog, gtk_entry_get_text(GTK_ENTRY(entry)));
        break;
    default:
        break;
    }
    gtk_widget_destroy(d);
    return TRUE;
}

/* ---- a file field ---- */

static gboolean on_file_chooser(WebKitWebView *view, WebKitFileChooserRequest *request, gpointer data)
{
    GtkWidget *d;
    (void)data;
    d = gtk_file_chooser_dialog_new("Choose a file", parent_of(view), GTK_FILE_CHOOSER_ACTION_OPEN, "_Cancel",
                                    GTK_RESPONSE_CANCEL, "_Open", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), webkit_file_chooser_request_get_select_multiple(request));
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        GSList *files = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
        guint n = g_slist_length(files), i = 0;
        const gchar **names = g_new0(const gchar *, n + 1);
        for (GSList *l = files; l; l = l->next)
            names[i++] = l->data;
        webkit_file_chooser_request_select_files(request, names);
        g_free(names);
        g_slist_free_full(files, g_free);
    } else
        webkit_file_chooser_request_cancel(request);
    gtk_widget_destroy(d);
    return TRUE;
}

/* ---- a site's login ---- */

static gboolean on_authenticate(WebKitWebView *view, WebKitAuthenticationRequest *request, gpointer data)
{
    GtkWidget *d, *grid, *user, *pass;
    char *text;

    (void)data;
    d = gtk_dialog_new_with_buttons("Log in", parent_of(view), GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
                                    "_Cancel", GTK_RESPONSE_CANCEL, "_Log in", GTK_RESPONSE_OK, NULL);
    grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 6);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 8);
    text = g_strdup_printf("%s asks for a name and password (%s)", webkit_authentication_request_get_host(request),
                           webkit_authentication_request_get_realm(request));
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new(text), 0, 0, 2, 1);
    g_free(text);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Name:"), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), gtk_label_new("Password:"), 0, 2, 1, 1);
    user = gtk_entry_new();
    pass = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(pass), FALSE);
    gtk_entry_set_activates_default(GTK_ENTRY(pass), TRUE);
    gtk_grid_attach(GTK_GRID(grid), user, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), pass, 1, 2, 1, 1);
    gtk_box_pack_start(GTK_BOX(gtk_dialog_get_content_area(GTK_DIALOG(d))), grid, TRUE, TRUE, 0);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_OK);
    gtk_widget_show_all(grid);
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_OK) {
        WebKitCredential *c = webkit_credential_new(gtk_entry_get_text(GTK_ENTRY(user)),
                                                    gtk_entry_get_text(GTK_ENTRY(pass)),
                                                    WEBKIT_CREDENTIAL_PERSISTENCE_FOR_SESSION);
        webkit_authentication_request_authenticate(request, c);
        webkit_credential_free(c);
    } else
        webkit_authentication_request_cancel(request);
    gtk_widget_destroy(d);
    return TRUE;
}

/* ---- permissions: refused ---- */

static gboolean on_permission(WebKitWebView *view, WebKitPermissionRequest *request, gpointer data)
{
    (void)view;
    (void)data;
    webkit_permission_request_deny(request);
    return TRUE;
}

/* ---- a <select>'s menu ---- */

static void option_chosen(GtkMenuItem *item, gpointer data)
{
    webkit_option_menu_activate_item(data, GPOINTER_TO_UINT(g_object_get_data(G_OBJECT(item), "index")));
}

static void menu_gone(GtkMenuShell *shell, gpointer data)
{
    (void)shell;
    webkit_option_menu_close(data);
}

static void page_closed_menu(WebKitOptionMenu *menu, gpointer data)
{
    (void)menu;
    gtk_menu_shell_deactivate(GTK_MENU_SHELL(data));
}

static gboolean on_option_menu(WebKitWebView *view, WebKitOptionMenu *menu, WebKitRectangle *rect, gpointer data)
{
    struct browser_window *bw = nswpe_for_view(view);
    GtkWidget *m = gtk_menu_new(), *layout;
    guint n = webkit_option_menu_get_n_items(menu);
    GdkRectangle r;
    GdkWindow *win;

    (void)data;
    if (!bw || !nswpe_gui_window(bw))
        return FALSE;
    for (guint i = 0; i < n; i++) {
        WebKitOptionMenuItem *it = webkit_option_menu_get_item(menu, i);
        GtkWidget *mi;
        if (webkit_option_menu_item_is_group_label(it)) {
            mi = gtk_menu_item_new_with_label(webkit_option_menu_item_get_label(it));
            gtk_widget_set_sensitive(mi, FALSE);
        } else {
            mi = gtk_check_menu_item_new_with_label(webkit_option_menu_item_get_label(it));
            gtk_check_menu_item_set_draw_as_radio(GTK_CHECK_MENU_ITEM(mi), TRUE);
            gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(mi), webkit_option_menu_item_is_selected(it));
            gtk_widget_set_sensitive(mi, webkit_option_menu_item_is_enabled(it));
            g_object_set_data(G_OBJECT(mi), "index", GUINT_TO_POINTER(i));
            g_signal_connect(mi, "activate", G_CALLBACK(option_chosen), menu);
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(m), mi);
    }
    gtk_widget_show_all(m);
    g_object_ref(menu);
    g_signal_connect_data(m, "deactivate", G_CALLBACK(menu_gone), menu, (GClosureNotify)(void (*)(void))g_object_unref,
                          0);
    g_signal_connect_object(menu, "close", G_CALLBACK(page_closed_menu), m, 0);
    layout = GTK_WIDGET(nsgtk_window_get_layout(nswpe_gui_window(bw)));
    win = gtk_layout_get_bin_window(GTK_LAYOUT(layout));
    r.x = rect->x;
    r.y = rect->y;
    r.width = rect->width;
    r.height = rect->height;
    gtk_menu_attach_to_widget(GTK_MENU(m), layout, NULL);
    gtk_menu_popup_at_rect(GTK_MENU(m), win, &r, GDK_GRAVITY_SOUTH_WEST, GDK_GRAVITY_NORTH_WEST, NULL);
    return TRUE;
}

void nswpe_dialogs_connect(WebKitWebView *view)
{
    g_signal_connect(view, "script-dialog", G_CALLBACK(on_script_dialog), NULL);
    g_signal_connect(view, "run-file-chooser", G_CALLBACK(on_file_chooser), NULL);
    g_signal_connect(view, "authenticate", G_CALLBACK(on_authenticate), NULL);
    g_signal_connect(view, "permission-request", G_CALLBACK(on_permission), NULL);
    g_signal_connect(view, "show-option-menu", G_CALLBACK(on_option_menu), NULL);
}
