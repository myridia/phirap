#include "drop.h"

#if defined(PHIRAP_HAVE_DROP)

#include <gtk/gtk.h>

typedef struct _drop_t
{
    cal_drop_t function;
    void *data;
} Drop;

static void i_OnReceived(GtkWidget *widget, GdkDragContext *context, gint x, gint y,
                         GtkSelectionData *selection, guint info, guint time, gpointer data)
{
    const Drop *drop = (const Drop *)data;
    gchar **uris = gtk_selection_data_get_uris(selection);
    gchar *path = NULL;

    (void)widget;
    (void)context;
    (void)x;
    (void)y;
    (void)info;
    (void)time;
    if (uris != NULL && uris[0] != NULL)
        path = g_filename_from_uri(uris[0], NULL, NULL);
    drop->function(drop->data, path != NULL ? path : "");
    g_free(path);
    g_strfreev(uris);
}

static void i_release_text(GtkWidget *widget, gpointer data)
{
    if (GTK_IS_TEXT_VIEW(widget) || GTK_IS_ENTRY(widget))
        gtk_drag_dest_unset(widget);
    else if (GTK_IS_CONTAINER(widget))
        gtk_container_forall(GTK_CONTAINER(widget), i_release_text, data);
}

static void i_free_drop(gpointer data, GClosure *closure)
{
    (void)closure;
    g_free(data);
}

void cal_drop_enable(void *native_view, cal_drop_t function, void *data)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));
    Drop *drop = NULL;

    if (window == NULL || !GTK_IS_WINDOW(window))
        return;
    drop = g_new0(Drop, 1);
    drop->function = function;
    drop->data = data;
    i_release_text(window, NULL);
    gtk_drag_dest_set(window, GTK_DEST_DEFAULT_ALL, NULL, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(window);
    g_signal_connect_data(window, "drag-data-received", G_CALLBACK(i_OnReceived), drop,
                          i_free_drop, (GConnectFlags)0);
}

void cal_drop_refresh(void *native_view)
{
    GtkWidget *window = gtk_widget_get_toplevel(GTK_WIDGET(native_view));

    if (window != NULL && GTK_IS_WINDOW(window))
        i_release_text(window, NULL);
}

#else

void cal_drop_enable(void *native_view, cal_drop_t function, void *data)
{
    (void)native_view;
    (void)function;
    (void)data;
}

void cal_drop_refresh(void *native_view)
{
    (void)native_view;
}

#endif
