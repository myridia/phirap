#include "mp4.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define CAL_SKIP(file, bytes) _fseeki64(file, (__int64)(bytes), SEEK_CUR)
#else
#include <sys/types.h>
#define CAL_SKIP(file, bytes) fseeko(file, (off_t)(bytes), SEEK_CUR)
#endif

#define CAL_MP4_MAX_HEADER 33554432

static uint32_t i_number(const byte_t *data)
{
    return ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) | ((uint32_t)data[2] << 8)
           | (uint32_t)data[3];
}

static void i_read_boxes(const byte_t *data, const size_t size, uint32_t *seconds, uint32_t *width,
                         uint32_t *height)
{
    size_t pos = 0;

    while (size - pos >= 8)
    {
        const size_t length = i_number(data + pos);
        const byte_t *type = data + pos + 4;
        const byte_t *body = data + pos + 8;

        if (length < 8 || length > size - pos)
            return;
        if (memcmp(type, "trak", 4) == 0)
        {
            i_read_boxes(body, length - 8, seconds, width, height);
        }
        else if (memcmp(type, "mvhd", 4) == 0 && length >= 8 + 32)
        {
            uint32_t scale = i_number(body + (body[0] == 1 ? 20 : 12));
            uint32_t duration = i_number(body + (body[0] == 1 ? 28 : 16));

            if (scale > 0)
                *seconds = duration / scale;
        }
        else if (memcmp(type, "tkhd", 4) == 0 && length >= 8 + 96)
        {
            const byte_t *matrix = body + (body[0] == 1 ? 52 : 40);
            uint32_t w = i_number(matrix + 36) >> 16;
            uint32_t h = i_number(matrix + 40) >> 16;

            if (w > *width || h > *height)
            {
                bool_t turned = i_number(matrix) == 0 && i_number(matrix + 4) != 0 ? TRUE : FALSE;

                *width = turned == TRUE ? h : w;
                *height = turned == TRUE ? w : h;
            }
        }
        pos += length;
    }
}

bool_t cal_mp4_info(const char_t *path, uint32_t *seconds, uint32_t *width, uint32_t *height)
{
    FILE *file = fopen(path, "rb");
    byte_t head[16];
    bool_t first = TRUE;

    *seconds = 0;
    *width = 0;
    *height = 0;
    if (file == NULL)
        return FALSE;
    while (fread(head, 1, 8, file) == 8)
    {
        uint64_t length = i_number(head);
        uint64_t used = 8;

        if (first == TRUE && memcmp(head + 4, "ftyp", 4) != 0)
            break;
        first = FALSE;
        if (length == 1)
        {
            if (fread(head + 8, 1, 8, file) != 8)
                break;
            length = ((uint64_t)i_number(head + 8) << 32) | i_number(head + 12);
            used = 16;
        }
        if (length < used)
            break;
        length -= used;
        if (memcmp(head + 4, "moov", 4) == 0)
        {
            byte_t *data;

            if (length == 0 || length > CAL_MP4_MAX_HEADER)
                break;
            data = (byte_t *)malloc((size_t)length);
            if (data != NULL && fread(data, 1, (size_t)length, file) == (size_t)length)
                i_read_boxes(data, (size_t)length, seconds, width, height);
            free(data);
            break;
        }
        if (length > (uint64_t)1 << 40 || CAL_SKIP(file, length) != 0)
            break;
    }
    fclose(file);
    return *width > 0 && *height > 0 ? TRUE : FALSE;
}
