#ifndef PHIRAP_UPLOAD_H
#define PHIRAP_UPLOAD_H

#include <stddef.h>
#include <stdint.h>

#define CAL_UPLOAD_READ_FAILED ((size_t)-1)

typedef struct _cal_upload_t
{
    const char *url;
    const char *headers;
    uint64_t size;
    void *data;
    size_t (*read)(void *data, char *buffer, size_t size);
    int (*step)(void *data, unsigned int percent);
} CalUpload;

int cal_upload_available(void);

int cal_upload_run(const CalUpload *upload, char *error, size_t size);

#endif
