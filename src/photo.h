#ifndef PHIRAP_PHOTO_H
#define PHIRAP_PHOTO_H

#include <nappgui.h>

uint32_t cal_photo_orientation(const byte_t *data, const uint32_t size);
Image *cal_photo_upright(const Image *image, const uint32_t orientation, const uint32_t max_side);

#endif
