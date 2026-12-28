#ifndef PHIRAP_EMOTIONS_H
#define PHIRAP_EMOTIONS_H

#include <nappgui.h>

#define CAL_EMOTIONS 1638
#define CAL_FAVOURITES 48

typedef struct _cal_emotion_t
{
    const char_t *text;
    const char_t *name;
    const char_t *meaning;
    const char_t *words;
    bool_t face;
    uint32_t group;
    uint8_t color[3];
} CalEmotion;

extern const CalEmotion cal_EMOTIONS[CAL_EMOTIONS];
extern const uint32_t cal_FAVOURITES[CAL_FAVOURITES];

#endif
