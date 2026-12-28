#ifndef PHIRAP_BACKEND_H
#define PHIRAP_BACKEND_H

#include <nappgui.h>

#define PHIRAP_MAX_TEXT 512
#define PHIRAP_MAX_MESSAGES 1024
#define PHIRAP_MAX_BUDDIES 512
#define PHIRAP_MAX_ACCOUNTS 16

typedef enum _cal_status_t
{
    ekCAL_AVAILABLE = 0,
    ekCAL_AWAY,
    ekCAL_BUSY,
    ekCAL_OFFLINE
} cal_status_t;

typedef enum _cal_event_type_t
{
    ekCAL_EVENT_MESSAGE = 0,
    ekCAL_EVENT_CONTACTS,
    ekCAL_EVENT_CONNECTION
} cal_event_type_t;

typedef struct _cal_message_t
{
    char_t time[16];
    char_t sender[64];
    char_t text[PHIRAP_MAX_TEXT];
    bool_t own;
} CalMessage;

typedef struct _cal_buddy_t
{
    uint32_t account;
    char_t name[64];
    char_t handle[128];
    cal_status_t status;
    char_t status_text[128];
    CalMessage *messages;
    uint32_t message_count;
    uint32_t message_size;
    char_t photo[256];
    uint32_t photo_version;
} CalBuddy;

typedef struct _cal_event_t
{
    cal_event_type_t type;
    uint32_t buddy;
    uint32_t account;
    char_t text[256];
} CalEvent;

typedef struct _cal_account_t
{
    char_t name[64];
    char_t protocol[16];
    char_t jid[128];
    char_t password[128];
    char_t server[128];
    char_t api_id[32];
    char_t api_hash[64];
    bool_t auto_connect;
} CalAccount;

typedef enum _cal_link_t
{
    ekCAL_LINK_OFF = 0,
    ekCAL_LINK_CONNECTING,
    ekCAL_LINK_ONLINE
} cal_link_t;

typedef enum _cal_login_state_t
{
    ekCAL_LOGIN_IDLE = 0,
    ekCAL_LOGIN_WAITING,
    ekCAL_LOGIN_CODE,
    ekCAL_LOGIN_PASSWORD,
    ekCAL_LOGIN_READY,
    ekCAL_LOGIN_FAILED
} cal_login_state_t;

typedef struct _backend_t Backend;
typedef struct _telegram_backend_t CalLogin;

Backend *cal_backend_create(void);
void cal_backend_destroy(Backend **backend);
bool_t cal_backend_xmpp_available(void);
bool_t cal_backend_telegram_available(void);
bool_t cal_backend_test_connection(const char_t *jid, const char_t *password,
                                   const char_t *server);
bool_t cal_backend_telegram_configured(void);
bool_t cal_backend_photo_path(const char_t *handle, char_t *out, const uint32_t size);
CalLogin *cal_backend_login_start(Backend *backend, const char_t *identity);
cal_login_state_t cal_backend_login_state(CalLogin *login, char_t *note, const uint32_t size);
bool_t cal_backend_login_send(CalLogin *login, const char_t *secret);
void cal_backend_login_close(CalLogin **login);
void cal_backend_login_resume(Backend *backend);
uint32_t cal_backend_buddy_count(const Backend *backend);
const CalBuddy *cal_backend_buddy(const Backend *backend, uint32_t index);
cal_status_t cal_backend_buddy_status(const Backend *backend, uint32_t index);
uint32_t cal_backend_buddy_account(const Backend *backend, uint32_t index);
bool_t cal_backend_add_buddy(Backend *backend, uint32_t account, const char_t *name,
                             const char_t *handle);
bool_t cal_backend_send(Backend *backend, uint32_t buddy, const char_t *text);
uint32_t cal_backend_message_count(const Backend *backend, uint32_t buddy);
const CalMessage *cal_backend_message(const Backend *backend, uint32_t buddy, uint32_t index);
bool_t cal_backend_set_status(Backend *backend, cal_status_t status, const char_t *text);
cal_status_t cal_backend_status(const Backend *backend);
const char_t *cal_backend_status_text(const Backend *backend);
uint32_t cal_backend_account_count(const Backend *backend);
const CalAccount *cal_backend_account(const Backend *backend, uint32_t index);
cal_link_t cal_backend_account_link(const Backend *backend, uint32_t index);
const char_t *cal_backend_account_note(const Backend *backend, uint32_t index);
bool_t cal_backend_account_connect(Backend *backend, uint32_t index);
void cal_backend_account_disconnect(Backend *backend, uint32_t index);
uint32_t cal_backend_account_add(Backend *backend, const CalAccount *account);
bool_t cal_backend_account_update(Backend *backend, uint32_t index, const CalAccount *account);
bool_t cal_backend_account_delete(Backend *backend, uint32_t index);
bool_t cal_backend_store(Backend *backend);
bool_t cal_backend_poll(Backend *backend, CalEvent *event);
bool_t cal_settings_show_log(void);
bool_t cal_settings_set_show_log(const bool_t show);
uint32_t cal_settings_text_size(void);
bool_t cal_settings_set_text_size(const uint32_t size);

#endif
