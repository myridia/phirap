#include "tray.h"

#if defined(PHIRAP_HAVE_DROP)

#include "tray_icon.h"

#include <gtk/gtk.h>

#define CAL_TRAY_FOCUS_TIME 500000

G_GNUC_BEGIN_IGNORE_DEPRECATIONS

typedef struct _tray_t
{
    GtkStatusIcon *icon;
    GtkWidget *menu;
    GtkWidget *window;
    GdkPixbuf *picture;
    cal_tray_t function;
    void *data;
    int action;
    guint idle;
    gulong focus_signal;
    gint64 focus_lost;
    int online;
    unsigned int messages;
    gint size;
} Tray;

static Tray i_TRAY;

static gboolean i_OnIdle(gpointer data)
{
    Tray *tray = (Tray *)data;

    tray->idle = 0;
    tray->function(tray->data, tray->action);
    return G_SOURCE_REMOVE;
}

static void i_send(const int action)
{
    i_TRAY.action = action;
    if (i_TRAY.idle == 0)
        i_TRAY.idle = g_idle_add(i_OnIdle, &i_TRAY);
}

static void i_OnClick(GtkStatusIcon *icon, gpointer data)
{
    (void)icon;
    (void)data;
    i_send(CAL_TRAY_CLICK);
}

static void i_OnToggle(GtkMenuItem *item, gpointer data)
{
    (void)item;
    (void)data;
    i_send(CAL_TRAY_TOGGLE);
}

static void i_OnQuit(GtkMenuItem *item, gpointer data)
{
    (void)item;
    (void)data;
    i_send(CAL_TRAY_QUIT);
}

static void i_OnMenu(GtkStatusIcon *icon, guint button, guint time, gpointer data)
{
    (void)data;
    gtk_menu_popup(GTK_MENU(i_TRAY.menu), NULL, NULL, gtk_status_icon_position_menu, icon, button,
                   time);
}

static gboolean i_OnFocusLost(GtkWidget *widget, GdkEvent *event, gpointer data)
{
    (void)widget;
    (void)event;
    (void)data;
    i_TRAY.focus_lost = g_get_monotonic_time();
    return FALSE;
}

static GdkPixbuf *i_load_picture(void)
{
    GdkPixbufLoader *loader = gdk_pixbuf_loader_new();
    GdkPixbuf *picture = NULL;
    gboolean written = gdk_pixbuf_loader_write(loader, i_TRAY_PNG, sizeof(i_TRAY_PNG), NULL);

    if (gdk_pixbuf_loader_close(loader, NULL) && written)
        picture = gdk_pixbuf_loader_get_pixbuf(loader);
    if (picture != NULL)
        g_object_ref(picture);
    g_object_unref(loader);
    return picture;
}

static void i_draw_dot(GdkPixbuf **picture, const gint size)
{
    const double radius = size * 0.23;
    const double edge = size * 0.05;
    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(surface);
    GdkPixbuf *result;

    gdk_cairo_set_source_pixbuf(cr, *picture, 0, 0);
    cairo_paint(cr);
    cairo_arc(cr, size - radius - edge, size - radius - edge, radius + edge, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_fill(cr);
    cairo_arc(cr, size - radius - edge, size - radius - edge, radius, 0, 2 * G_PI);
    cairo_set_source_rgb(cr, 0.9, 0.1, 0.1);
    cairo_fill(cr);
    cairo_destroy(cr);
    cairo_surface_flush(surface);
    result = gdk_pixbuf_get_from_surface(surface, 0, 0, size, size);
    cairo_surface_destroy(surface);
    if (result != NULL)
    {
        g_object_unref(*picture);
        *picture = result;
    }
}

static void i_draw(void)
{
    const gint size = i_TRAY.size >= 8 && i_TRAY.size <= 256 ? i_TRAY.size : 24;
    GdkPixbuf *picture;
    gchar *tip;

    if (i_TRAY.icon == NULL || i_TRAY.picture == NULL)
        return;
    picture = gdk_pixbuf_scale_simple(i_TRAY.picture, size, size, GDK_INTERP_BILINEAR);
    if (picture == NULL)
        return;
    if (i_TRAY.online == 0)
        gdk_pixbuf_saturate_and_pixelate(picture, picture, 0.0f, FALSE);
    if (i_TRAY.messages > 0)
        i_draw_dot(&picture, size);
    gtk_status_icon_set_from_pixbuf(i_TRAY.icon, picture);
    g_object_unref(picture);
    if (i_TRAY.messages > 0)
        tip = g_strdup_printf("Phirap - new messages from %u %s", i_TRAY.messages,
                              i_TRAY.messages == 1 ? "contact" : "contacts");
    else
        tip = g_strdup(i_TRAY.online != 0 ? "Phirap - connected" : "Phirap - not connected");
    gtk_status_icon_set_tooltip_text(i_TRAY.icon, tip);
    g_free(tip);
}

static gboolean i_OnSize(GtkStatusIcon *icon, gint size, gpointer data)
{
    (void)icon;
    (void)data;
    if (size != i_TRAY.size)
    {
        i_TRAY.size = size;
        i_draw();
    }
    return TRUE;
}

static void i_add_item(const gchar *label, GCallback function)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);

    g_signal_connect(item, "activate", function, NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(i_TRAY.menu), item);
    gtk_widget_show(item);
}

int cal_tray_available(void)
{
    return 1;
}

void cal_tray_create(void *native_view, cal_tray_t function, void *data)
{
    if (i_TRAY.icon != NULL)
        return;
    i_TRAY.function = function;
    i_TRAY.data = data;
    i_TRAY.picture = i_load_picture();
    i_TRAY.menu = gtk_menu_new();
    g_object_ref_sink(i_TRAY.menu);
    i_add_item("Show or Hide Contacts", G_CALLBACK(i_OnToggle));
    i_add_item("Quit Phirap", G_CALLBACK(i_OnQuit));
    i_TRAY.window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));
    i_TRAY.focus_signal = g_signal_connect(i_TRAY.window, "focus-out-event",
                                           G_CALLBACK(i_OnFocusLost), NULL);
    i_TRAY.icon = gtk_status_icon_new();
    gtk_status_icon_set_name(i_TRAY.icon, "phirap");
    gtk_status_icon_set_title(i_TRAY.icon, "Phirap");
    g_signal_connect(i_TRAY.icon, "activate", G_CALLBACK(i_OnClick), NULL);
    g_signal_connect(i_TRAY.icon, "popup-menu", G_CALLBACK(i_OnMenu), NULL);
    g_signal_connect(i_TRAY.icon, "size-changed", G_CALLBACK(i_OnSize), NULL);
    i_draw();
    gtk_status_icon_set_visible(i_TRAY.icon, TRUE);
}

void cal_tray_destroy(void)
{
    if (i_TRAY.icon == NULL)
        return;
    if (i_TRAY.idle != 0)
        g_source_remove(i_TRAY.idle);
    g_signal_handler_disconnect(i_TRAY.window, i_TRAY.focus_signal);
    gtk_status_icon_set_visible(i_TRAY.icon, FALSE);
    g_object_unref(i_TRAY.icon);
    gtk_widget_destroy(i_TRAY.menu);
    g_object_unref(i_TRAY.menu);
    if (i_TRAY.picture != NULL)
        g_object_unref(i_TRAY.picture);
    i_TRAY.icon = NULL;
    i_TRAY.menu = NULL;
    i_TRAY.window = NULL;
    i_TRAY.picture = NULL;
    i_TRAY.idle = 0;
}

int cal_tray_visible(void)
{
    return i_TRAY.icon != NULL && gtk_status_icon_is_embedded(i_TRAY.icon) ? 1 : 0;
}

void cal_tray_state(int online, unsigned int messages)
{
    if (online == i_TRAY.online && messages == i_TRAY.messages)
        return;
    i_TRAY.online = online;
    i_TRAY.messages = messages;
    i_draw();
}

int cal_tray_is_active(void *native_view)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));

    return window != NULL && GTK_IS_WINDOW(window) && gtk_window_is_active(GTK_WINDOW(window)) ? 1 : 0;
}

int cal_tray_was_active(void)
{
    if (i_TRAY.window == NULL)
        return 0;
    return gtk_window_is_active(GTK_WINDOW(i_TRAY.window))
                   || g_get_monotonic_time() - i_TRAY.focus_lost < CAL_TRAY_FOCUS_TIME
               ? 1 : 0;
}

void cal_tray_raise(void *native_view)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));

    if (window != NULL && GTK_IS_WINDOW(window))
        gtk_window_present(GTK_WINDOW(window));
}

G_GNUC_END_IGNORE_DEPRECATIONS

#else

int cal_tray_available(void)
{
    return 0;
}

void cal_tray_create(void *native_view, cal_tray_t function, void *data)
{
    (void)native_view;
    (void)function;
    (void)data;
}

void cal_tray_destroy(void)
{
}

int cal_tray_visible(void)
{
    return 0;
}

void cal_tray_state(int online, unsigned int messages)
{
    (void)online;
    (void)messages;
}

int cal_tray_is_active(void *native_view)
{
    (void)native_view;
    return 0;
}

int cal_tray_was_active(void)
{
    return 0;
}

void cal_tray_raise(void *native_view)
{
    (void)native_view;
}

#endif
