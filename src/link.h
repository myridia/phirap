#ifndef PHIRAP_LINK_H
#define PHIRAP_LINK_H

#include <nappgui.h>

bool_t cal_link_clean(const char_t *link, const uint32_t length, char_t *out, const uint32_t size);
bool_t cal_link_open(const char_t *url);
bool_t cal_link_open_file(const char_t *path);

#endif
