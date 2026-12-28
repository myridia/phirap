#ifndef PHIRAP_WEBP_H
#define PHIRAP_WEBP_H

#include <nappgui.h>

bool_t cal_webp_check(const byte_t *data, const uint32_t size);
Image *cal_webp_image(const byte_t *data, const uint32_t size, const uint32_t max_side);

#endif
