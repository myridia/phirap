#include "photo.h"

#include <stdlib.h>
#include <string.h>

static uint32_t i_number(const byte_t *data, const uint32_t count, const bool_t little)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < count; i += 1)
        value = (value << 8) | data[little == TRUE ? count - 1 - i : i];
    return value;
}

static uint32_t i_exif_orientation(const byte_t *data, const uint32_t size)
{
    bool_t little;
    uint32_t at;
    uint32_t count;
    uint32_t i;

    if (size < 8)
        return 1;
    little = data[0] == 'I' ? TRUE : FALSE;
    at = i_number(data + 4, 4, little);
    if (at > size - 2)
        return 1;
    count = i_number(data + at, 2, little);
    at += 2;
    for (i = 0; i < count && size - at >= 12; i += 1, at += 12)
    {
        if (i_number(data + at, 2, little) == 0x0112)
        {
            const uint32_t value = i_number(data + at + 8, 2, little);

            return value >= 1 && value <= 8 ? value : 1;
        }
    }
    return 1;
}

uint32_t cal_photo_orientation(const byte_t *data, const uint32_t size)
{
    uint32_t at = 2;

    if (size < 4 || data[0] != 0xFF || data[1] != 0xD8)
        return 1;
    while (size - at >= 4 && data[at] == 0xFF)
    {
        const uint32_t length = i_number(data + at + 2, 2, FALSE);

        if (data[at + 1] == 0xDA || length < 2 || length > size - at - 2)
            return 1;
        if (data[at + 1] == 0xE1 && length >= 8 && memcmp(data + at + 4, "Exif\0\0", 6) == 0)
            return i_exif_orientation(data + at + 10, length - 8);
        at += 2 + length;
    }
    return 1;
}

static Image *i_turned(const Image *image, const uint32_t orientation)
{
    const uint32_t width = image_width(image);
    const uint32_t height = image_height(image);
    const uint32_t new_width = orientation >= 5 ? height : width;
    const uint32_t new_height = orientation >= 5 ? width : height;
    Pixbuf *pixels = image_pixels(image, ekRGBA32);
    byte_t *turned = (byte_t *)malloc((size_t)width * (size_t)height * 3);
    Image *result = NULL;

    if (pixels != NULL && turned != NULL)
    {
        const byte_t *source = pixbuf_cdata(pixels);
        byte_t *target = turned;
        uint32_t x;
        uint32_t y;

        for (y = 0; y < new_height; y += 1)
        {
            for (x = 0; x < new_width; x += 1)
            {
                uint32_t from_x = orientation >= 5 ? y : x;
                uint32_t from_y = orientation >= 5 ? x : y;
                const byte_t *pixel;
                uint32_t alpha;
                uint32_t i;

                if (orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8)
                    from_x = width - 1 - from_x;
                if (orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7)
                    from_y = height - 1 - from_y;
                pixel = source + ((size_t)from_y * width + from_x) * 4;
                alpha = pixel[3];
                for (i = 0; i < 3; i += 1)
                    *target++ = (byte_t)((pixel[i] * alpha + 255 * (255 - alpha)) / 255);
            }
        }
        result = image_from_pixels(new_width, new_height, ekRGB24, turned, NULL, 0);
    }
    if (pixels != NULL)
        pixbuf_destroy(&pixels);
    free(turned);
    return result;
}

Image *cal_photo_upright(const Image *image, const uint32_t orientation, const uint32_t max_side)
{
    const uint32_t width = image_width(image);
    const uint32_t height = image_height(image);
    const uint32_t side = width > height ? width : height;
    Image *smaller;
    Image *result;

    if (width == 0 || height == 0)
        return NULL;
    if (side <= max_side)
        return i_turned(image, orientation);
    smaller = image_scale(image, width * max_side / side > 0 ? width * max_side / side : 1,
                          height * max_side / side > 0 ? height * max_side / side : 1);
    if (smaller == NULL)
        return NULL;
    result = i_turned(smaller, orientation);
    image_destroy(&smaller);
    return result;
}
