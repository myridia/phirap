#ifndef PHIRAP_TELEGRAM_H
#define PHIRAP_TELEGRAM_H

#include "backend.h"

#ifndef PHIRAP_HAVE_TELEGRAM
#define PHIRAP_HAVE_TELEGRAM 0
#endif

#define CAL_TG_MAX_EVENTS 2048
#define CAL_TG_MAX_OUT 64

typedef struct _telegram_backend_t TelegramBackend;

typedef enum _cal_tg_event_type_t
{
    ekCAL_TG_EVENT_CONTACT = 0,
    ekCAL_TG_EVENT_MESSAGE,
    ekCAL_TG_EVENT_CONNECTION,
    ekCAL_TG_EVENT_PHOTO,
    ekCAL_TG_EVENT_IMAGE,
    ekCAL_TG_EVENT_FAILED,
    ekCAL_TG_EVENT_FILE,
    ekCAL_TG_EVENT_PROGRESS,
    ekCAL_TG_EVENT_SEEN,
    ekCAL_TG_EVENT_LAST,
    ekCAL_TG_EVENT_TYPING,
    ekCAL_TG_EVENT_SENT,
    ekCAL_TG_EVENT_READ,
    ekCAL_TG_EVENT_REVOKED,
    ekCAL_TG_EVENT_REVOKE_FAILED
} cal_tg_event_type_t;

typedef enum _cal_tg_out_type_t
{
    ekCAL_TG_OUT_MESSAGE = 0,
    ekCAL_TG_OUT_CHAT,
    ekCAL_TG_OUT_PHOTO,
    ekCAL_TG_OUT_FILE,
    ekCAL_TG_OUT_FETCH,
    ekCAL_TG_OUT_WRITING,
    ekCAL_TG_OUT_REVOKE
} cal_tg_out_type_t;

typedef struct _cal_tg_event_t
{
    cal_tg_event_type_t type;
    char_t name[64];
    char_t jid[128];
    char_t text[256];
    char_t *body;
    char_t *marks;
    char_t id[32];
    uint32_t width;
    uint32_t height;
    char_t *remote;
    uint64_t size;
    cal_seen_t seen;
    uint64_t when;
} CalTelegramEvent;

typedef struct _cal_tg_out_t
{
    cal_tg_out_type_t type;
    char_t name[64];
    char_t jid[128];
    char_t text[256];
    char_t *body;
    char_t *path;
    char_t *poster;
    char_t *thumbnail;
    uint32_t width;
    uint32_t height;
    uint32_t seconds;
    bool_t video;
    char_t id[32];
} CalTelegramOut;

TelegramBackend *cal_telegram_create(void);
void cal_telegram_destroy(TelegramBackend **backend);
bool_t cal_telegram_available(void);
bool_t cal_telegram_connect(TelegramBackend *backend, const char_t *identity,
                            const char_t *password, const char_t *api_id,
                            const char_t *api_hash);
TelegramBackend *cal_telegram_login_start(const char_t *identity, const char_t *api_id,
                                          const char_t *api_hash);
cal_login_state_t cal_telegram_login_state(TelegramBackend *backend, char_t *note,
                                           const uint32_t size);
bool_t cal_telegram_login_send(TelegramBackend *backend, const char_t *secret);
bool_t cal_telegram_is_connected(const TelegramBackend *backend);
bool_t cal_telegram_pop_event(TelegramBackend *backend, CalTelegramEvent *event);
bool_t cal_telegram_send(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                         const char_t *text);
bool_t cal_telegram_revoke(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                           const char_t *server);
bool_t cal_telegram_send_photo(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                               const char_t *path, const uint32_t width, const uint32_t height, const char_t *caption);
bool_t cal_telegram_send_file(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                              const CalFile *file);
bool_t cal_telegram_fetch_file(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                               const char_t *remote);
bool_t cal_telegram_writing(TelegramBackend *backend, const char_t *chat_id, const bool_t writing);
bool_t cal_telegram_set_status(TelegramBackend *backend, const cal_status_t status,
                               const char_t *text);
bool_t cal_telegram_add_buddy(TelegramBackend *backend, const char_t *chat_id,
                              const char_t *name);
bool_t cal_telegram_disconnect(TelegramBackend *backend);

#endif
