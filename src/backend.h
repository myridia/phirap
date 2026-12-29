#ifndef PHIRAP_BACKEND_H
#define PHIRAP_BACKEND_H

#include <nappgui.h>

#include "otr.h"

#define PHIRAP_MAX_TEXT 512
#define PHIRAP_PROGRESS_FAILED 255
#define PHIRAP_RECEIPT_SENT 1
#define PHIRAP_RECEIPT_DELIVERED 2
#define PHIRAP_RECEIPT_READ 3
#define PHIRAP_MESSAGE_EVENT "Message received"
#define PHIRAP_PHOTO_LABEL "📷 Photo"
#define PHIRAP_MAX_MESSAGES 1024
#define PHIRAP_MAX_BUDDIES 2048
#define PHIRAP_MAX_ACCOUNTS 16

typedef enum _cal_status_t
{
    ekCAL_AVAILABLE = 0,
    ekCAL_AWAY,
    ekCAL_BUSY,
    ekCAL_OFFLINE
} cal_status_t;

typedef enum _cal_window_t
{
    ekCAL_WINDOW_MAIN = 0,
    ekCAL_WINDOW_CHAT,
    ekCAL_WINDOW_TABS
} cal_window_t;

typedef enum _cal_event_type_t
{
    ekCAL_EVENT_MESSAGE = 0,
    ekCAL_EVENT_CONTACTS,
    ekCAL_EVENT_CONNECTION
} cal_event_type_t;

typedef struct _cal_file_t
{
    const char_t *path;
    const char_t *caption;
    const char_t *poster;
    const char_t *thumbnail;
    uint64_t size;
    bool_t video;
    uint32_t seconds;
    uint32_t width;
    uint32_t height;
} CalFile;

typedef struct _cal_message_t
{
    char_t time[16];
    char_t sender[64];
    char_t *text;
    char_t *marks;
    char_t *image;
    uint32_t image_width;
    uint32_t image_height;
    char_t *file;
    char_t *remote;
    uint64_t size;
    uint32_t progress;
    char_t id[32];
    char_t *server;
    uint64_t sent;
    uint32_t receipt;
    bool_t own;
} CalMessage;

typedef enum _cal_seen_t
{
    ekCAL_SEEN_UNKNOWN = 0,
    ekCAL_SEEN_ONLINE,
    ekCAL_SEEN_TIME,
    ekCAL_SEEN_RECENTLY,
    ekCAL_SEEN_WEEK,
    ekCAL_SEEN_MONTH
} cal_seen_t;

typedef enum _cal_column_t
{
    ekCAL_COLUMN_NONE = 0,
    ekCAL_COLUMN_CHAT,
    ekCAL_COLUMN_SEEN,
    ekCAL_COLUMN_MESSAGE,
    ekCAL_COLUMN_ACCOUNT
} cal_column_t;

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
    uint32_t image_version;
    uint32_t chat_width;
    uint32_t chat_height;
    uint64_t last_chat;
    cal_seen_t seen;
    uint64_t last_seen;
    char_t writer[64];
    uint32_t writing;
    uint64_t writing_until;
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

typedef struct _cal_pairing_t
{
    struct _whatsapp_backend_t *whatsapp;
    char_t folder[64];
    cal_login_state_t state;
    char_t note[256];
    char_t jid[128];
    char_t name[64];
    char_t *code;
    uint32_t side;
    uint32_t version;
} CalPairing;

Backend *cal_backend_create(void);
void cal_backend_destroy(Backend **backend);
bool_t cal_backend_xmpp_available(void);
bool_t cal_backend_telegram_available(void);
bool_t cal_backend_whatsapp_available(void);
CalPairing *cal_backend_pairing_start(void);
void cal_backend_pairing_poll(CalPairing *pairing);
void cal_backend_pairing_close(CalPairing **pairing, const bool_t keep);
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
bool_t cal_backend_otr_key(const Backend *backend, const uint32_t account, char_t key[CAL_OTR_KEY_SIZE]);
cal_otr_state_t cal_backend_otr_state(const Backend *backend, const uint32_t index);
bool_t cal_backend_otr_restart(Backend *backend, const uint32_t index, const bool_t encrypted);
bool_t cal_backend_can_send_photo(const Backend *backend, const uint32_t index);
bool_t cal_backend_send_photo(Backend *backend, const uint32_t index, const char_t *path,
                              const uint32_t width, const uint32_t height, const char_t *caption);
bool_t cal_backend_send_file(Backend *backend, const uint32_t index, const CalFile *file);
bool_t cal_backend_fetch_file(Backend *backend, const uint32_t index, const uint32_t message);
bool_t cal_backend_sent_photo_path(char_t *path, const uint32_t size);
bool_t cal_backend_set_chat_size(Backend *backend, const uint32_t index, const uint32_t width,
                                 const uint32_t height);
uint32_t cal_backend_message_count(const Backend *backend, uint32_t buddy);
const CalMessage *cal_backend_message(const Backend *backend, uint32_t buddy, uint32_t index);
const char_t *cal_backend_revoke_problem(const Backend *backend, uint32_t buddy, uint32_t message);
bool_t cal_backend_revoke(Backend *backend, uint32_t buddy, uint32_t message);
bool_t cal_backend_delete_messages(Backend *backend, uint32_t buddy, uint32_t first, uint32_t count);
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
bool_t cal_backend_writer(const Backend *backend, const uint32_t index, char_t *out, const uint32_t size);
void cal_backend_writing(Backend *backend, const uint32_t index, const bool_t writing);
void cal_backend_attend(Backend *backend, const uint32_t index);
bool_t cal_settings_apps(void);
bool_t cal_settings_set_apps(const bool_t apps);
bool_t cal_settings_writing(void);
bool_t cal_settings_set_writing(const bool_t writing);
bool_t cal_settings_show_log(void);
bool_t cal_settings_set_show_log(const bool_t show);
uint32_t cal_settings_text_size(void);
bool_t cal_settings_set_text_size(const uint32_t size);
bool_t cal_settings_rich(void);
bool_t cal_settings_set_rich(const bool_t rich);
uint32_t cal_settings_theme(void);
bool_t cal_settings_set_theme(const uint32_t theme);
bool_t cal_settings_tray(void);
bool_t cal_settings_set_tray(const bool_t tray);
uint32_t cal_settings_column(void);
bool_t cal_settings_set_column(const uint32_t column);
bool_t cal_settings_tabs(void);
bool_t cal_settings_set_tabs(const bool_t tabs);
uint32_t cal_settings_spelling(void);
bool_t cal_settings_set_spelling(const uint32_t languages);
bool_t cal_settings_window_size(const cal_window_t window, uint32_t *width, uint32_t *height);
bool_t cal_settings_set_window_size(const cal_window_t window, const uint32_t width, const uint32_t height);

#endif
