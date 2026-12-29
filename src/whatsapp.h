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
    ekCAL_WA_EVENT_SENT,
    ekCAL_WA_EVENT_RECEIPT,
    ekCAL_WA_EVENT_REVOKED,
    ekCAL_WA_EVENT_REVOKE_FAILED,
    ekCAL_WA_EVENT_IMAGE,
    ekCAL_WA_EVENT_FILE,
    ekCAL_WA_EVENT_PROGRESS,
    ekCAL_WA_EVENT_MEDIA_FAILED,
    ekCAL_WA_EVENT_TYPING,
    ekCAL_WA_EVENT_SEEN,
    ekCAL_WA_EVENT_AVATAR,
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
    char_t id[32];
    char_t *remote;
    uint64_t size;
    uint32_t width;
    uint32_t height;
    uint32_t progress;
} CalWhatsappEvent;

WhatsappBackend *cal_whatsapp_create(void);
void cal_whatsapp_destroy(WhatsappBackend **backend);
bool_t cal_whatsapp_available(void);
bool_t cal_whatsapp_connect(WhatsappBackend *backend, const char_t *folder, const bool_t login);
bool_t cal_whatsapp_is_connected(const WhatsappBackend *backend);
bool_t cal_whatsapp_pop_event(WhatsappBackend *backend, CalWhatsappEvent *event);
bool_t cal_whatsapp_send(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                         const char_t *text);
bool_t cal_whatsapp_revoke(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                           const char_t *server);
bool_t cal_whatsapp_send_file(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                              const CalFile *file, const bool_t photo);
bool_t cal_whatsapp_fetch_file(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                               const char_t *remote);
bool_t cal_whatsapp_attend(WhatsappBackend *backend, const char_t *jid);
bool_t cal_whatsapp_writing(WhatsappBackend *backend, const char_t *jid, const bool_t writing);
bool_t cal_whatsapp_want_avatar(WhatsappBackend *backend, const char_t *jid);
void cal_whatsapp_logout(WhatsappBackend *backend);
void cal_whatsapp_disconnect(WhatsappBackend *backend);

#endif
