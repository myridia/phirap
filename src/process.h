#ifndef PHIRAP_PROCESS_H
#define PHIRAP_PROCESS_H

typedef struct _cal_process_t CalProcess;

CalProcess *cal_process_start(const char *program);
CalProcess *cal_process_video_frame(const char *video);
int cal_process_read(CalProcess *process, unsigned char *data, unsigned int size, unsigned int *received);
int cal_process_write(CalProcess *process, const unsigned char *data, unsigned int size,
                      unsigned int *written);
void cal_process_end_input(CalProcess *process);
void cal_process_finish(CalProcess **process);

#endif
