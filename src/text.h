#ifndef PHIRAP_TEXT_H
#define PHIRAP_TEXT_H

#include <nappgui.h>
#include <stdio.h>

char_t *cal_text_copy(const char_t *text);
char_t *cal_text_format(const char_t *format, ...);
void cal_text_free(char_t **text);
bool_t cal_text_line(FILE *file, char_t **line, size_t *size);

#endif
