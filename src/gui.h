#ifndef PHIRAP_GUI_H
#define PHIRAP_GUI_H

#include <core/core.hxx>

typedef struct _app_t App;

App *phirap_create(void);
void phirap_destroy(App **app);
void phirap_update(App *app, const real64_t prtime, const real64_t ctime);

#endif
