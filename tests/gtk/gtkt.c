/* gtkt.c - GTK 3 on GEM (N7d, N7f): the gem0i gate's program
 *
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A GtkWindow -- a GEM window through GDK's gemx backend -- holding a
 * label (Pango: a bold word and Greek), an entry, a check button and a
 * button.  It says where each is on the screen, so that the gate can
 * click them over QMP, and what happens to them:
 *   GTKT: shown <title> window at X,Y WxH; button at X,Y; entry at X,Y; check at X,Y
 *   GTKT: clicked N               the button's click, its count
 *   GTKT: entry TEXT              the entry's text after each change
 *   GTKT: check on|off            the check button toggled
 *   GTKT: key NAME                a key pressed in the window (its keyval's name)
 *   GTKT: delete                  the window's closer: the main loop ends
 *   GTKT: copied                  Edit > Copy (^C): the entry's text (or its selection) on the clipboard
 *   GTKT: pasted TEXT             Edit > Paste (^V): the clipboard's text, put into the entry
 *   GTKT: paste: no text          ... the clipboard had none
 *   GTKT: wrap on|off             Edit > Wrap, a check item, toggled
 *   GTKT: quit                    File > Quit (^Q): the main loop ends
 *   GTKT: done                    the end
 *
 * N7f: the window has a GtkMenuBar -- File (Quit ^Q), Edit (Copy ^C,
 * Paste ^V, a line, Wrap) -- which GTK's side of GEM shows as the
 * program's GEM menu bar, hidden in the window.  With
 * GTK_GEMX_MENU_TRACE set, the bridge says where GEM shows each title
 * and item and which item was chosen ("GTKGEM: menu ...", "GTKGEM: item
 * Edit/Copy at X,Y", "GTKGEM: activated Copy").  The clipboard is GEM's
 * scrap folder too: a copy writes SCRAP.TXT (~/.local/share/gemx/clipboard/), a
 * paste with nothing copied in the program reads it.
 *
 * N7h: with --scroll, the window holds a GtkTextView of 200 lines, some
 * of them long, in a GtkScrolledWindow under the menu bar -- the window's
 * main part, which GTK's side of GEM scrolls with the AES window's
 * sliders ("GTKGEM: sliders ...", "GTKGEM: scrolled v 340 of 3400").
 */
#include <gtk/gtk.h>
#include <stdio.h>
#include <string.h>

static GtkWidget *win, *label, *entry, *check, *button;
static int clicks;

static void say(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    printf("GTKT: ");
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

/* a widget's middle on the screen */
static void where(GtkWidget *w, int *x, int *y)
{
    GtkAllocation a;
    int ox = 0, oy = 0, wx = 0, wy = 0;
    gtk_widget_get_allocation(w, &a);
    gdk_window_get_origin(gtk_widget_get_window(win), &ox, &oy);
    gtk_widget_translate_coordinates(w, win, a.width / 2, a.height / 2, &wx, &wy);
    *x = ox + wx, *y = oy + wy;
}

static gboolean report(gpointer data)
{
    int x, y, w, h, bx, by, ex, ey, cx, cy;
    gdk_window_get_origin(gtk_widget_get_window(win), &x, &y);
    w = gtk_widget_get_allocated_width(win), h = gtk_widget_get_allocated_height(win);
    where(button, &bx, &by);
    where(entry, &ex, &ey);
    where(check, &cx, &cy);
    say("shown \"%s\" window at %d,%d %dx%d; button at %d,%d; entry at %d,%d; check at %d,%d; backend %s",
        gtk_window_get_title(GTK_WINDOW(win)), x, y, w, h, bx, by, ex, ey, cx, cy,
        G_OBJECT_TYPE_NAME(gdk_display_get_default()));
    return G_SOURCE_REMOVE;
}

static void on_click(GtkButton *b, gpointer data)
{
    char t[64];
    snprintf(t, sizeof(t), "<b>Clicked</b> %d \xce\xbf\xce\xbc\xce\xac\xce\xb4\xce\xb1", ++clicks);    /* "ομάδα" */
    gtk_label_set_markup(GTK_LABEL(label), t);
    say("clicked %d", clicks);
}

static void on_changed(GtkEditable *e, gpointer data)
{
    say("entry %s", gtk_entry_get_text(GTK_ENTRY(entry)));
}

static void on_toggled(GtkToggleButton *t, gpointer data)
{
    say("check %s", gtk_toggle_button_get_active(t) ? "on" : "off");
}

static gboolean on_key(GtkWidget *w, GdkEventKey *k, gpointer data)
{
    say("key %s", gdk_keyval_name(k->keyval) ? gdk_keyval_name(k->keyval) : "?");
    return FALSE;
}

/* Edit > Copy: the entry's selection, or all of its text */
static void on_copy(GtkMenuItem *item, gpointer data)
{
    int start, end;
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    if (gtk_editable_get_selection_bounds(GTK_EDITABLE(entry), &start, &end)) {
        gchar *t = gtk_editable_get_chars(GTK_EDITABLE(entry), start, end);
        gtk_clipboard_set_text(cb, t, -1);
        g_free(t);
    } else {
        gtk_clipboard_set_text(cb, gtk_entry_get_text(GTK_ENTRY(entry)), -1);
    }
    say("copied");
}

static void pasted(GtkClipboard *cb, const gchar *text, gpointer data)
{
    if (!text) {
        say("paste: no text");
        return;
    }
    int pos = gtk_editable_get_position(GTK_EDITABLE(entry));
    gtk_editable_insert_text(GTK_EDITABLE(entry), text, -1, &pos);
    gtk_editable_set_position(GTK_EDITABLE(entry), pos);
    say("pasted %s", text);
}

/* Edit > Paste: the clipboard's text into the entry, at its cursor */
static void on_paste(GtkMenuItem *item, gpointer data)
{
    gtk_clipboard_request_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), pasted, NULL);
}

static void on_wrap(GtkCheckMenuItem *item, gpointer data)
{
    say("wrap %s", gtk_check_menu_item_get_active(item) ? "on" : "off");
}

static void on_quit(GtkMenuItem *item, gpointer data)
{
    say("quit");
    gtk_main_quit();
}

/* an item of menu, its accelerator in accel (0: none) */
static GtkWidget *menu_item(GtkWidget *menu, GtkWidget *item, GtkAccelGroup *accel, guint key, GCallback cb,
                            const char *signal)
{
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    if (key)
        gtk_widget_add_accelerator(item, "activate", accel, key, GDK_CONTROL_MASK, GTK_ACCEL_VISIBLE);
    if (cb)
        g_signal_connect(item, signal, cb, NULL);
    return item;
}

/* the menu bar: File (Quit), Edit (Copy, Paste, Wrap) */
static GtkWidget *menu_bar(void)
{
    GtkAccelGroup *accel = gtk_accel_group_new();
    GtkWidget *bar = gtk_menu_bar_new(), *file = gtk_menu_new(), *edit = gtk_menu_new();
    GtkWidget *tfile = gtk_menu_item_new_with_mnemonic("_File"), *tedit = gtk_menu_item_new_with_mnemonic("_Edit");
    gtk_window_add_accel_group(GTK_WINDOW(win), accel);
    menu_item(file, gtk_menu_item_new_with_mnemonic("_Quit"), accel, GDK_KEY_q, G_CALLBACK(on_quit), "activate");
    menu_item(edit, gtk_menu_item_new_with_mnemonic("_Copy"), accel, GDK_KEY_c, G_CALLBACK(on_copy), "activate");
    menu_item(edit, gtk_menu_item_new_with_mnemonic("_Paste"), accel, GDK_KEY_v, G_CALLBACK(on_paste), "activate");
    menu_item(edit, gtk_separator_menu_item_new(), accel, 0, NULL, NULL);
    menu_item(edit, gtk_check_menu_item_new_with_mnemonic("_Wrap"), accel, 0, G_CALLBACK(on_wrap), "toggled");
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(tfile), file);
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(tedit), edit);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), tfile);
    gtk_menu_shell_append(GTK_MENU_SHELL(bar), tedit);
    return bar;
}

static gboolean on_delete(GtkWidget *w, GdkEvent *e, gpointer data)
{
    say("delete");
    gtk_main_quit();
    return TRUE;
}

/* --scroll: a GtkTextView of 200 lines in a GtkScrolledWindow, filling the window under its menu bar */
static GtkWidget *scrolled_text(void)
{
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL), *view = gtk_text_view_new();
    GString *s = g_string_new(NULL);
    for (int i = 1; i <= 200; i++) {
        g_string_append_printf(s, "Line %d of GTK on GEM", i);
        if (i % 10 == 0)
            for (int k = 0; k < 12; k++)
                g_string_append(s, " -- a long line, wider than the window");
        g_string_append_c(s, '\n');
    }
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(view)), s->str, -1);
    g_string_free(s, TRUE);
    gtk_container_add(GTK_CONTAINER(sw), view);
    entry = gtk_entry_new();                    /* Copy and Paste's, not shown */
    return sw;
}

int main(int argc, char **argv)
{
    int scroll = argc > 1 && strcmp(argv[1], "--scroll") == 0;
    gtk_init(&argc, &argv);
    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "GTK on GEM");
    gtk_window_set_default_size(GTK_WINDOW(win), 360, 200);
    GtkWidget *outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    label = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(label), "<b>GTK 3</b> on Gem-X's GEM \xce\x93\xce\xb5\xce\xb9\xce\xb1");  /* "Γεια" */
    entry = gtk_entry_new();
    check = gtk_check_button_new_with_label("A check button");
    button = gtk_button_new_with_label("Click me");
    gtk_box_pack_start(GTK_BOX(box), label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), entry, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), check, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(outer), menu_bar(), FALSE, FALSE, 0);    /* GEM's bar shows it (N7f) */
    if (scroll) {
        gtk_window_set_default_size(GTK_WINDOW(win), 420, 300);
        gtk_box_pack_start(GTK_BOX(outer), scrolled_text(), TRUE, TRUE, 0);
        gtk_container_add(GTK_CONTAINER(win), outer);
        g_signal_connect(win, "delete-event", G_CALLBACK(on_delete), NULL);
        gtk_widget_show_all(win);
        gtk_main();
        say("done");
        return 0;
    }
    gtk_box_pack_start(GTK_BOX(outer), box, TRUE, TRUE, 0);
    gtk_container_add(GTK_CONTAINER(win), outer);
    g_signal_connect(button, "clicked", G_CALLBACK(on_click), NULL);
    g_signal_connect(entry, "changed", G_CALLBACK(on_changed), NULL);
    g_signal_connect(check, "toggled", G_CALLBACK(on_toggled), NULL);
    g_signal_connect(win, "key-press-event", G_CALLBACK(on_key), NULL);
    g_signal_connect(win, "delete-event", G_CALLBACK(on_delete), NULL);
    gtk_widget_show_all(win);
    g_timeout_add(1500, report, NULL);
    gtk_main();
    say("done");
    return 0;
}
