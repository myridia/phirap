#include "keys.h"

#if defined(PHIRAP_HAVE_DROP)

#include <gtk/gtk.h>

int cal_keys_shift_enter(void)
{
    GdkEvent *event = gtk_get_current_event();
    guint key = 0;
    GdkModifierType state = (GdkModifierType)0;
    int found = 0;

    if (event == NULL)
        return 0;
    if (event->type == GDK_KEY_PRESS && gdk_event_get_keyval(event, &key) != FALSE
        && gdk_event_get_state(event, &state) != FALSE)
        found = (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter) && (state & GDK_SHIFT_MASK) != 0
                    ? 1 : 0;
    gdk_event_free(event);
    return found;
}

#else

int cal_keys_shift_enter(void)
{
    return 0;
}

#endif
