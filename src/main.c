#include "gui.h"

#include <nappgui.h>
#include <osapp/osmain.h>

osmain_sync(.25, phirap_create, phirap_destroy, phirap_update, "", App)
