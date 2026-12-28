#ifndef PHIRAP_TRAY_H
#define PHIRAP_TRAY_H

#define CAL_TRAY_CLICK 1
#define CAL_TRAY_TOGGLE 2
#define CAL_TRAY_QUIT 3

typedef void (*cal_tray_t)(void *data, int action);

int cal_tray_available(void);

void cal_tray_create(void *native_view, cal_tray_t function, void *data);

void cal_tray_destroy(void);

int cal_tray_visible(void);

void cal_tray_state(int online, unsigned int messages);

int cal_tray_is_active(void *native_view);

int cal_tray_was_active(void);

void cal_tray_raise(void *native_view);

#endif
