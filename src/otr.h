#ifndef PHIRAP_OTR_H
#define PHIRAP_OTR_H

#define CAL_OTR_KEY_SIZE 45

typedef enum _cal_otr_state_t
{
    ekCAL_OTR_OFF = 0,
    ekCAL_OTR_ON,
    ekCAL_OTR_ENDED
} cal_otr_state_t;

typedef struct _cal_otr_calls_t
{
    void *data;
    void (*send)(void *data, const char *jid, const char *text);
    void (*note)(void *data, const char *jid, const char *text);
    void (*changed)(void *data, const char *jid, const cal_otr_state_t state);
} CalOtrCalls;

typedef struct _cal_otr_t CalOtr;

int cal_otr_available(void);
int cal_otr_init(void);
CalOtr *cal_otr_create(const char *account, const char *folder, const CalOtrCalls *calls);
void cal_otr_destroy(CalOtr **otr);
void cal_otr_own_key(CalOtr *otr, char key[CAL_OTR_KEY_SIZE]);
char *cal_otr_sending(CalOtr *otr, const char *jid, const char *text);
char *cal_otr_receiving(CalOtr *otr, const char *jid, const char *text);
cal_otr_state_t cal_otr_state(CalOtr *otr, const char *jid);
int cal_otr_is_known(CalOtr *otr, const char *jid);
void cal_otr_start(CalOtr *otr, const char *jid);
void cal_otr_stop(CalOtr *otr, const char *jid);
void cal_otr_stop_all(CalOtr *otr);
void cal_otr_poll(CalOtr *otr);
int cal_otr_is_message(const char *text);
int cal_otr_same_address(const char *left, const char *right);

#endif
