#ifndef PHIRAP_DROP_H
#define PHIRAP_DROP_H

typedef void (*cal_drop_t)(void *data, const char *path);

void cal_drop_enable(void *native_view, cal_drop_t function, void *data);
void cal_drop_refresh(void *native_view);

#endif
