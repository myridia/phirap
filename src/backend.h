#ifndef PHIRAP_BACKEND_H
#define PHIRAP_BACKEND_H

#include <nappgui.h>

#define PHIRAP_MAX_TEXT 512
#define PHIRAP_MAX_MESSAGES 128
#define PHIRAP_MAX_BUDDIES 64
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
    char_t name[64];
    char_t handle[128];
    cal_status_t status;
    char_t status_text[128];
    CalMessage messages[PHIRAP_MAX_MESSAGES];
    uint32_t message_count;
    char_t photo[256];
    uint32_t photo_version;
} CalBuddy;

typedef struct _cal_event_t
{
    cal_event_type_t type;
    uint32_t buddy;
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
bool_t cal_backend_connect(Backend *backend, const char_t *protocol, const char_t *jid,
                           const char_t *password, const char_t *server,
                           const char_t *api_id, const char_t *api_hash);
bool_t cal_backend_test_connection(const char_t *jid, const char_t *password,
                                   const char_t *server);
bool_t cal_backend_telegram_configured(void);
bool_t cal_backend_photo_path(const char_t *handle, char_t *out, const uint32_t size);
CalLogin *cal_backend_login_start(Backend *backend, const char_t *identity);
cal_login_state_t cal_backend_login_state(CalLogin *login, char_t *note, const uint32_t size);
bool_t cal_backend_login_send(CalLogin *login, const char_t *secret);
void cal_backend_login_close(CalLogin **login);
bool_t cal_backend_is_connected(const Backend *backend);
const char_t *cal_backend_connection_text(const Backend *backend);
uint32_t cal_backend_buddy_count(const Backend *backend);
const CalBuddy *cal_backend_buddy(const Backend *backend, uint32_t index);
bool_t cal_backend_add_buddy(Backend *backend, const char_t *name, const char_t *handle);
bool_t cal_backend_send(Backend *backend, uint32_t buddy, const char_t *text);
uint32_t cal_backend_message_count(const Backend *backend, uint32_t buddy);
const CalMessage *cal_backend_message(const Backend *backend, uint32_t buddy, uint32_t index);
bool_t cal_backend_set_status(Backend *backend, cal_status_t status, const char_t *text);
cal_status_t cal_backend_status(const Backend *backend);
const char_t *cal_backend_status_text(const Backend *backend);
bool_t cal_backend_set_account_name(Backend *backend, const char_t *name);
const char_t *cal_backend_account_name(const Backend *backend);
const char_t *cal_backend_account_jid(const Backend *backend);
const char_t *cal_backend_account_server(const Backend *backend);
const char_t *cal_backend_account_password(const Backend *backend);
const char_t *cal_backend_protocol(const Backend *backend);
const char_t *cal_backend_api_id(const Backend *backend);
const char_t *cal_backend_api_hash(const Backend *backend);
bool_t cal_backend_set_auto_connect(Backend *backend, const bool_t auto_connect);
bool_t cal_backend_auto_connect(const Backend *backend);
uint32_t cal_backend_accounts(CalAccount *out, const uint32_t max);
bool_t cal_backend_account_get(const char_t *name, CalAccount *out);
bool_t cal_backend_account_save(const CalAccount *account, const bool_t activate,
                                char_t *out_name, const uint32_t out_size);
bool_t cal_backend_account_replace(const char_t *old_name, const CalAccount *account,
                                   const bool_t activate,
                                   char_t *out_name, const uint32_t out_size);
bool_t cal_backend_account_delete(const char_t *name);
const char_t *cal_backend_active_account(const Backend *backend);
bool_t cal_backend_apply_active(Backend *backend);
bool_t cal_backend_select_account(Backend *backend, const char_t *name);
bool_t cal_backend_store(const Backend *backend);
bool_t cal_backend_restore(Backend *backend);
bool_t cal_backend_poll(Backend *backend, CalEvent *event);
bool_t cal_settings_show_log(void);
bool_t cal_settings_set_show_log(const bool_t show);
uint32_t cal_settings_text_size(void);
bool_t cal_settings_set_text_size(const uint32_t size);

#endif
