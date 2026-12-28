#ifndef PHIRAP_WHATSAPP_H
#define PHIRAP_WHATSAPP_H

#include "backend.h"

#define CAL_WA_MAX_EVENTS 512

typedef struct _whatsapp_backend_t WhatsappBackend;

typedef enum _cal_wa_event_type_t
{
    ekCAL_WA_EVENT_CONTACT = 0,
    ekCAL_WA_EVENT_MESSAGE,
    ekCAL_WA_EVENT_CONNECTION,
    ekCAL_WA_EVENT_UNDELIVERED,
    ekCAL_WA_EVENT_CODE,
    ekCAL_WA_EVENT_READY,
    ekCAL_WA_EVENT_FAILED
} cal_wa_event_type_t;

typedef struct _cal_wa_event_t
{
    cal_wa_event_type_t type;
    char_t jid[128];
    char_t name[64];
    char_t text[256];
    char_t *body;
    uint32_t side;
    uint64_t when;
    bool_t own;
} CalWhatsappEvent;

WhatsappBackend *cal_whatsapp_create(void);
void cal_whatsapp_destroy(WhatsappBackend **backend);
bool_t cal_whatsapp_available(void);
bool_t cal_whatsapp_connect(WhatsappBackend *backend, const char_t *folder, const bool_t login);
bool_t cal_whatsapp_is_connected(const WhatsappBackend *backend);
bool_t cal_whatsapp_pop_event(WhatsappBackend *backend, CalWhatsappEvent *event);
bool_t cal_whatsapp_send(WhatsappBackend *backend, const char_t *jid, const char_t *text);
void cal_whatsapp_logout(WhatsappBackend *backend);
void cal_whatsapp_disconnect(WhatsappBackend *backend);

#endif
