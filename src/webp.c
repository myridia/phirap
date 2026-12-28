#include "webp.h"

#include <stdlib.h>
#include <string.h>

#if defined(PHIRAP_HAVE_WEBP)
#include <webp/decode.h>
#endif

bool_t cal_webp_check(const byte_t *data, const uint32_t size)
{
    return size > 16 && memcmp(data, "RIFF", 4) == 0 && memcmp(data + 8, "WEBP", 4) == 0 ? TRUE : FALSE;
}

Image *cal_webp_image(const byte_t *data, const uint32_t size, const uint32_t max_side)
{
#if defined(PHIRAP_HAVE_WEBP)
    Image *image = NULL;
    uint8_t *pixels = NULL;
    int width = 0;
    int height = 0;
    size_t count;
    size_t i;

    if (WebPGetInfo(data, size, &width, &height) == 0 || width <= 0 || height <= 0
        || (uint32_t)width > max_side || (uint32_t)height > max_side)
        return NULL;
    pixels = WebPDecodeRGBA(data, size, &width, &height);
    if (pixels == NULL)
        return NULL;
    count = (size_t)width * (size_t)height;
    for (i = 0; i < count; i += 1)
    {
        const uint32_t alpha = pixels[i * 4 + 3];
        uint32_t j;

        for (j = 0; j < 3; j += 1)
            pixels[i * 3 + j] = (uint8_t)((pixels[i * 4 + j] * alpha + 255 * (255 - alpha)) / 255);
    }
    image = image_from_pixels((uint32_t)width, (uint32_t)height, ekRGB24, pixels, NULL, 0);
    WebPFree(pixels);
    return image;
#else
    unref(data);
    unref(size);
    unref(max_side);
    return NULL;
#endif
}
