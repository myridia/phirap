#include "text.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

char_t *cal_text_copy(const char_t *text)
{
    size_t size;
    char_t *copy;

    if (text == NULL)
        return NULL;
    size = strlen(text) + 1;
    copy = (char_t *)malloc(size);
    if (copy != NULL)
        memcpy(copy, text, size);
    return copy;
}

char_t *cal_text_format(const char_t *format, ...)
{
    va_list args;
    int length;
    char_t *text;

    va_start(args, format);
    length = vsnprintf(NULL, 0, format, args);
    va_end(args);
    if (length < 0)
        return NULL;
    text = (char_t *)malloc((size_t)length + 1);
    if (text == NULL)
        return NULL;
    va_start(args, format);
    vsnprintf(text, (size_t)length + 1, format, args);
    va_end(args);
    return text;
}

void cal_text_free(char_t **text)
{
    if (text == NULL || *text == NULL)
        return;
    free(*text);
    *text = NULL;
}

bool_t cal_text_line(FILE *file, char_t **line, size_t *size)
{
    size_t length = 0;

    for (;;)
    {
        if (*line == NULL || *size - length < 2)
        {
            size_t larger = *line == NULL ? 4096 : *size * 2;
            char_t *grown = (char_t *)realloc(*line, larger);

            if (grown == NULL)
                return FALSE;
            *line = grown;
            *size = larger;
        }
        if (fgets(*line + length, (int)(*size - length), file) == NULL)
            return length > 0 ? TRUE : FALSE;
        length += strlen(*line + length);
        if (length > 0 && (*line)[length - 1] == '\n')
            return TRUE;
    }
}
