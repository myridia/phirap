#ifndef PHIRAP_MP4_H
#define PHIRAP_MP4_H

#include <nappgui.h>

byte_t *cal_mp4_cover(const char_t *path, uint32_t *size);
bool_t cal_mp4_info(const char_t *path, uint32_t *seconds, uint32_t *width, uint32_t *height);

#endif
