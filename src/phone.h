#ifndef PHIRAP_PHONE_H
#define PHIRAP_PHONE_H

#include <core/coreall.h>

#define CAL_NO_COUNTRY 0xFFFFFFFFu

typedef enum _cal_phone_t
{
    ekCAL_PHONE_EMPTY,
    ekCAL_PHONE_WRONG,
    ekCAL_PHONE_UNUSUAL,
    ekCAL_PHONE_GOOD
} cal_phone_t;

uint32_t cal_phone_countries(void);

const char_t *cal_phone_country(const uint32_t country);

cal_phone_t cal_phone_read(const char_t *text, uint32_t *country, char_t *number, const uint32_t size,
                           char_t *hint, const uint32_t hint_size);

#endif
