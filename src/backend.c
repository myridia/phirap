#include "backend.h"
#include "text.h"

#include "xmpp.h"
#include "telegram.h"
#include "whatsapp.h"

#include <nappgui.h>
#include <core/coreall.h>
#include <osbs/osbsall.h>
#include <sewer/bstd.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <direct.h>
#define CAL_CREATE_DIR(path) _mkdir(path)
#else
#include <sys/stat.h>
#define CAL_CREATE_DIR(path) mkdir(path, 0700)
#endif

#if defined(PHIRAP_TELEGRAM_APP_API_ID) && defined(PHIRAP_TELEGRAM_APP_API_HASH)
#define PHIRAP_HAVE_BAKED_TELEGRAM_APP 1
#endif

#define CAL_MAX_BUDDIES PHIRAP_MAX_BUDDIES
#define CAL_ONLINE_SECONDS 3600
#define CAL_FIRST_AVATARS 50
#define CAL_MAX_PENDING 512
#define CAL_LINE_MAX 2048
#define CAL_FIELD_MAX PHIRAP_MAX_TEXT
#define CAL_MAX_MOVED_FILES 64
#define CAL_DROP_MESSAGES 128
#define CAL_MAX_FILE_NAME 256
#define CAL_REVOKE_SECONDS 172800

typedef struct _account_store_t
{
    CalAccount accounts[PHIRAP_MAX_ACCOUNTS];
    uint32_t count;
    char_t active[64];
} AccountStore;

typedef struct _session_t
{
    uint32_t id;
    CalAccount account;
    XmppBackend *xmpp;
    TelegramBackend *telegram;
    WhatsappBackend *whatsapp;
    char_t attended[128];
    char_t note[256];
    bool_t wanted;
    bool_t paused;
    bool_t dirty;
} Session;

struct _backend_t
{
    CalBuddy buddies[CAL_MAX_BUDDIES];
    uint32_t count;
    Session sessions[PHIRAP_MAX_ACCOUNTS];
    uint32_t nsessions;
    uint32_t next_id;
    char_t active[64];
    cal_status_t status;
    char_t status_text[128];
    CalEvent events[CAL_MAX_PENDING];
    uint32_t event_head;
    uint32_t event_tail;
};

static bool_t i_load_account_store(AccountStore *store);
static bool_t i_save_account_store(const AccountStore *store);

static uint32_t i_next_photo_version(void)
{
    static uint32_t version = 0;

    version += 1;
    return version;
}

static void i_init_buddy(CalBuddy *buddy, const uint32_t account, const char_t *name,
                         const char_t *handle, const cal_status_t status,
                         const char_t *status_text)
{
    memset(buddy, 0, sizeof(*buddy));
    buddy->account = account;
    bstd_sprintf(buddy->name, sizeof(buddy->name), "%s", name != NULL ? name : "");
    bstd_sprintf(buddy->handle, sizeof(buddy->handle), "%s", handle != NULL ? handle : "");
    buddy->status = status;
    bstd_sprintf(buddy->status_text, sizeof(buddy->status_text), "%s",
                 status_text != NULL ? status_text : "");
    buddy->photo_version = i_next_photo_version();
}

static void i_free_message(CalMessage *message)
{
    cal_text_free(&message->text);
    cal_text_free(&message->marks);
    cal_text_free(&message->image);
    cal_text_free(&message->file);
    cal_text_free(&message->remote);
    cal_text_free(&message->server);
}

static void i_free_messages(CalBuddy *buddy)
{
    uint32_t i;

    if (buddy->messages == NULL)
        return;
    for (i = 0; i < buddy->message_count; i += 1)
        i_free_message(&buddy->messages[i]);
    heap_delete_n(&buddy->messages, buddy->message_size, CalMessage);
    buddy->message_count = 0;
    buddy->message_size = 0;
}

static void i_drop_messages(CalBuddy *buddy, const uint32_t first, const uint32_t count)
{
    const uint32_t left = buddy->message_count - first - count;
    uint32_t i;

    for (i = first; i < first + count; i += 1)
        i_free_message(&buddy->messages[i]);
    memmove(buddy->messages + first, buddy->messages + first + count, left * sizeof(CalMessage));
    memset(buddy->messages + first + left, 0, count * sizeof(CalMessage));
    buddy->message_count = first + left;
}

static CalMessage *i_new_message(CalBuddy *buddy)
{
    CalMessage *message;

    if (buddy->message_count >= PHIRAP_MAX_MESSAGES)
        i_drop_messages(buddy, 0, CAL_DROP_MESSAGES);
    if (buddy->message_count >= buddy->message_size)
    {
        uint32_t size = buddy->message_size == 0 ? 16 : buddy->message_size * 2;
        CalMessage *messages = heap_new_n0(size, CalMessage);

        if (buddy->messages != NULL)
        {
            memcpy(messages, buddy->messages, buddy->message_count * sizeof(CalMessage));
            heap_delete_n(&buddy->messages, buddy->message_size, CalMessage);
        }
        buddy->messages = messages;
        buddy->message_size = size;
    }
    message = &buddy->messages[buddy->message_count];
    buddy->message_count += 1;
    return message;
}

static void i_remove_buddies(Backend *backend, const uint32_t account)
{
    uint32_t kept = 0;
    uint32_t i;

    for (i = 0; i < backend->count; i += 1)
    {
        CalBuddy *buddy = &backend->buddies[i];

        if (buddy->account == account)
        {
            i_free_messages(buddy);
        }
        else
        {
            if (kept != i)
                backend->buddies[kept] = *buddy;
            kept += 1;
        }
    }
    for (i = kept; i < backend->count; i += 1)
        memset(&backend->buddies[i], 0, sizeof(backend->buddies[i]));
    backend->count = kept;
    backend->event_head = 0;
    backend->event_tail = 0;
}

static Session *i_session(const Backend *backend, const uint32_t id)
{
    uint32_t i;

    for (i = 0; i < backend->nsessions; i += 1)
    {
        if (backend->sessions[i].id == id)
            return (Session *)&backend->sessions[i];
    }
    return NULL;
}

static CalMessage *i_add_message(Backend *backend, const uint32_t index, const bool_t own,
                                 const char_t *text, const char_t *marks)
{
    CalBuddy *buddy;
    CalMessage *message;
    Session *session;
    char_t *copy;
    time_t now;
    struct tm *local;

    if (backend == NULL || index >= backend->count || text == NULL || text[0] == '\0')
        return NULL;

    buddy = &backend->buddies[index];
    copy = cal_text_copy(text);
    if (copy == NULL)
        return NULL;
    message = i_new_message(buddy);

    now = time(NULL);
    local = localtime(&now);
    if (local != NULL)
        bstd_sprintf(message->time, sizeof(message->time), "%02d:%02d", local->tm_hour,
                     local->tm_min);
    else
        bstd_sprintf(message->time, sizeof(message->time), "%s", "--:--");
    bstd_sprintf(message->sender, sizeof(message->sender), "%s", own ? "me" : buddy->name);
    message->text = copy;
    message->marks = cal_text_copy(marks);
    message->own = own;
    message->sent = (uint64_t)now;
    if (own == FALSE)
        buddy->writing = 0;
    buddy->last_chat = (uint64_t)now;
    session = i_session(backend, buddy->account);
    if (session != NULL)
        session->dirty = TRUE;
    return message;
}

static void i_push_event(Backend *backend, Session *session, const uint32_t buddy,
                         const cal_event_type_t type, const char_t *text)
{
    CalEvent *event;

    session->dirty = TRUE;
    if ((backend->event_tail + 1) % CAL_MAX_PENDING == backend->event_head)
        return;

    event = &backend->events[backend->event_tail];
    event->type = type;
    event->buddy = buddy;
    event->account = (uint32_t)(session - backend->sessions);
    bstd_sprintf(event->text, sizeof(event->text), "%s", text != NULL ? text : "");
    backend->event_tail = (backend->event_tail + 1) % CAL_MAX_PENDING;
}

static void i_bare_handle(char_t *out, const uint32_t size, const char_t *handle)
{
    uint32_t i = 0;

    if (out == NULL || size == 0)
        return;
    if (handle == NULL)
    {
        out[0] = '\0';
        return;
    }

    while (handle[i] != '\0' && handle[i] != '/' && i + 1 < size)
    {
        out[i] = handle[i];
        i += 1;
    }
    out[i] = '\0';
}

static bool_t i_same_handle(const char_t *left, const char_t *right)
{
    size_t i;

    if (left == NULL || right == NULL)
        return FALSE;

    for (i = 0; left[i] != '\0' && right[i] != '\0'; i += 1)
    {
        if (tolower((unsigned char)left[i]) != tolower((unsigned char)right[i]))
            return FALSE;
    }

    return left[i] == '\0' && right[i] == '\0';
}

static bool_t i_is_protocol(const char_t *protocol, const char_t *name)
{
    if (protocol == NULL)
        return FALSE;
    for (; *protocol != '\0' && *name != '\0'; protocol += 1, name += 1)
    {
        if (tolower((unsigned char)*protocol) != *name)
            return FALSE;
    }
    return *protocol == '\0' && *name == '\0' ? TRUE : FALSE;
}

static bool_t i_is_telegram(const char_t *protocol)
{
    return i_is_protocol(protocol, "telegram");
}

static bool_t i_is_whatsapp(const char_t *protocol)
{
    return i_is_protocol(protocol, "whatsapp");
}

static const char_t *i_protocol_name(const char_t *protocol)
{
    if (i_is_whatsapp(protocol) == TRUE)
        return "WhatsApp";
    return i_is_telegram(protocol) == TRUE ? "Telegram" : "XMPP";
}

static void i_normalize_account(CalAccount *account)
{
    if (account == NULL)
        return;
    bstd_sprintf(account->protocol, sizeof(account->protocol), "%s",
                 i_protocol_name(account->protocol));
}

static uint32_t i_find_buddy(const Backend *backend, const uint32_t account,
                             const char_t *handle)
{
    char_t wanted[128];
    char_t current[128];
    uint32_t i;

    if (backend == NULL || handle == NULL || handle[0] == '\0')
        return PHIRAP_MAX_BUDDIES;

    i_bare_handle(wanted, sizeof(wanted), handle);
    for (i = 0; i < backend->count; i += 1)
    {
        if (backend->buddies[i].account != account)
            continue;
        i_bare_handle(current, sizeof(current), backend->buddies[i].handle);
        if (i_same_handle(current, wanted) == TRUE)
            return i;
    }
    return PHIRAP_MAX_BUDDIES;
}

static void i_set_photo(Backend *backend, Session *session, const char_t *handle,
                        const char_t *path)
{
    uint32_t index = i_find_buddy(backend, session->id, handle);

    if (index >= PHIRAP_MAX_BUDDIES)
        return;
    bstd_sprintf(backend->buddies[index].photo, sizeof(backend->buddies[index].photo),
                 "%s", path);
    backend->buddies[index].photo_version = i_next_photo_version();
    i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static uint32_t i_contact(Backend *backend, const Session *session, const char_t *name,
                          const char_t *jid, const cal_status_t status,
                          const char_t *status_text)
{
    uint32_t index;

    if (jid == NULL || jid[0] == '\0')
        return PHIRAP_MAX_BUDDIES;
    index = i_find_buddy(backend, session->id, jid);

    if (index == PHIRAP_MAX_BUDDIES)
    {
        if (backend->count >= CAL_MAX_BUDDIES)
            return PHIRAP_MAX_BUDDIES;
        index = backend->count;
        backend->count += 1;
        i_init_buddy(&backend->buddies[index], session->id, name, jid, status, status_text);
    }
    else
    {
        if (name != NULL && name[0] != '\0' &&
            strcmp(backend->buddies[index].name, backend->buddies[index].handle) == 0)
            bstd_sprintf(backend->buddies[index].name, sizeof(backend->buddies[index].name), "%s", name);
        backend->buddies[index].status = status;
        bstd_sprintf(backend->buddies[index].status_text,
                     sizeof(backend->buddies[index].status_text), "%s",
                     status_text != NULL ? status_text : "");
    }
    return index;
}

static void i_set_writer(Backend *backend, const Session *session, const char_t *handle,
                         const char_t *name, const uint32_t kind, const uint32_t seconds)
{
    const uint32_t index = i_find_buddy(backend, session->id, handle);
    CalBuddy *buddy;

    if (index >= PHIRAP_MAX_BUDDIES)
        return;
    buddy = &backend->buddies[index];
    bstd_sprintf(buddy->writer, sizeof(buddy->writer), "%s", name);
    buddy->writing = kind;
    buddy->writing_until = kind > 0 ? (uint64_t)time(NULL) + seconds : 0;
}

static void i_connection_changed(Backend *backend, Session *session, const char_t *text)
{
    bstd_sprintf(session->note, sizeof(session->note), "%s", text);
    i_push_event(backend, session, 0, ekCAL_EVENT_CONNECTION, text);
}

static CalMessage *i_find_message(Backend *backend, const uint32_t index, const char_t *id);

static bool_t i_raise_receipt(CalMessage *message, const uint32_t receipt)
{
    if (message->own == FALSE || message->receipt >= receipt)
        return FALSE;
    message->receipt = receipt;
    return TRUE;
}

static void i_receipts_changed(Backend *backend, Session *session, const uint32_t index)
{
    session->dirty = TRUE;
    i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static void i_set_receipt(Backend *backend, Session *session, const char_t *handle,
                          const char_t *id, const uint32_t receipt)
{
    const uint32_t index = i_find_buddy(backend, session->id, handle);
    const bool_t whatsapp = i_is_whatsapp(session->account.protocol);
    bool_t changed = FALSE;
    CalBuddy *buddy;
    uint32_t i;

    if (index >= PHIRAP_MAX_BUDDIES || id[0] == '\0')
        return;
    buddy = &backend->buddies[index];
    for (i = buddy->message_count; i > 0; i -= 1)
    {
        const CalMessage *message = &buddy->messages[i - 1];
        const char_t *known = whatsapp == TRUE ? message->server : message->id;

        if (message->own == TRUE && known != NULL && strcmp(known, id) == 0)
            break;
    }
    if (i == 0)
        return;
    changed = i_raise_receipt(&buddy->messages[i - 1], receipt);
    if (whatsapp == FALSE && receipt == PHIRAP_RECEIPT_READ)
    {
        for (i -= 1; i > 0; i -= 1)
        {
            if (buddy->messages[i - 1].receipt > 0
                && i_raise_receipt(&buddy->messages[i - 1], receipt) == TRUE)
                changed = TRUE;
        }
    }
    if (changed == TRUE)
        i_receipts_changed(backend, session, index);
}

static void i_set_read_until(Backend *backend, Session *session, const char_t *handle,
                             const char_t *last)
{
    const uint32_t index = i_find_buddy(backend, session->id, handle);
    const uint64_t until = (uint64_t)strtoull(last, NULL, 10);
    bool_t changed = FALSE;
    CalBuddy *buddy;
    uint32_t i;

    if (index >= PHIRAP_MAX_BUDDIES || until == 0)
        return;
    buddy = &backend->buddies[index];
    for (i = 0; i < buddy->message_count; i += 1)
    {
        CalMessage *message = &buddy->messages[i];
        const char_t *comma = message->server != NULL ? strrchr(message->server, ',') : NULL;
        const uint64_t id = message->server != NULL
                                ? (uint64_t)strtoull(comma != NULL ? comma + 1 : message->server, NULL, 10) : 0;

        if (id > 0 && id <= until && i_raise_receipt(message, PHIRAP_RECEIPT_READ) == TRUE)
            changed = TRUE;
    }
    if (changed == TRUE)
        i_receipts_changed(backend, session, index);
}

static void i_set_xmpp_file(Backend *backend, Session *session, const CalXmppEvent *event)
{
    const uint32_t index = i_find_buddy(backend, session->id, event->jid);
    CalMessage *message = i_find_message(backend, index, event->id);

    if (message == NULL)
        return;
    if (event->type == ekCAL_XMPP_EVENT_PROGRESS)
        message->progress = event->progress;
    else
        message->progress = event->type == ekCAL_XMPP_EVENT_FILE_SENT ? 0 : PHIRAP_PROGRESS_FAILED;
    if (event->type == ekCAL_XMPP_EVENT_FILE_SENT
        && i_raise_receipt(message, PHIRAP_RECEIPT_SENT) == TRUE)
        session->dirty = TRUE;
    if (event->type == ekCAL_XMPP_EVENT_FILE_FAILED)
        i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, event->text);
    else
        i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static void i_poll_xmpp_events(Backend *backend, Session *session)
{
    CalXmppEvent event;

    while (cal_xmpp_pop_event(session->xmpp, &event) == TRUE)
    {
        if (event.type == ekCAL_XMPP_EVENT_CONTACT)
        {
            uint32_t index = i_contact(backend, session, event.name, event.jid, event.status, "");
            if (index < PHIRAP_MAX_BUDDIES)
                i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "Contact list updated");
        }
        else if (event.type == ekCAL_XMPP_EVENT_PHOTO)
        {
            i_set_photo(backend, session, event.jid, event.text);
        }
        else if (event.type == ekCAL_XMPP_EVENT_PRESENCE)
        {
            const uint32_t known = i_find_buddy(backend, session->id, event.jid);
            uint32_t index;

            if (known < PHIRAP_MAX_BUDDIES && event.status == ekCAL_OFFLINE
                && backend->buddies[known].status != ekCAL_OFFLINE)
            {
                backend->buddies[known].seen = ekCAL_SEEN_TIME;
                backend->buddies[known].last_seen = (uint64_t)time(NULL);
            }
            index = i_contact(backend, session, "", event.jid, event.status, event.text);
            if (index < PHIRAP_MAX_BUDDIES)
                i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "Presence updated");
        }
        else if (event.type == ekCAL_XMPP_EVENT_MESSAGE)
        {
            uint32_t index = i_contact(backend, session, "", event.jid, ekCAL_AVAILABLE, "");
            if (index < PHIRAP_MAX_BUDDIES)
            {
                i_add_message(backend, index, FALSE, event.body, NULL);
                i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, PHIRAP_MESSAGE_EVENT);
            }
        }
        else if (event.type == ekCAL_XMPP_EVENT_TYPING)
        {
            i_set_writer(backend, session, event.jid, "", event.status == ekCAL_AVAILABLE ? 1 : 0, 60);
        }
        else if (event.type == ekCAL_XMPP_EVENT_PROGRESS || event.type == ekCAL_XMPP_EVENT_FILE_SENT
                 || event.type == ekCAL_XMPP_EVENT_FILE_FAILED)
        {
            i_set_xmpp_file(backend, session, &event);
        }
        else if (event.type == ekCAL_XMPP_EVENT_RECEIPT)
        {
            i_set_receipt(backend, session, event.jid, event.id, event.progress);
        }
        else if (event.type == ekCAL_XMPP_EVENT_OTR)
        {
            const uint32_t index = i_find_buddy(backend, session->id, event.jid);
            CalMessage *message = i_find_message(backend, index, event.id);

            if (message != NULL)
                message->receipt = 0;
            if (index < PHIRAP_MAX_BUDDIES)
                i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, event.text);
        }
        else if (event.type == ekCAL_XMPP_EVENT_CONNECTION)
        {
            i_connection_changed(backend, session, event.text);
        }
        cal_text_free(&event.body);
    }
}

static CalMessage *i_find_message(Backend *backend, const uint32_t index, const char_t *id)
{
    CalBuddy *buddy;
    uint32_t i;

    if (index >= backend->count || id[0] == '\0' || strcmp(id, "-") == 0)
        return NULL;
    buddy = &backend->buddies[index];
    for (i = buddy->message_count; i > 0; i -= 1)
    {
        if (strcmp(buddy->messages[i - 1].id, id) == 0)
            return &buddy->messages[i - 1];
    }
    return NULL;
}

static void i_message_sent(Backend *backend, Session *session, const char_t *handle,
                           const char_t *id, const char_t *server)
{
    CalMessage *message = i_find_message(backend, i_find_buddy(backend, session->id, handle), id);
    char_t *all;

    if (message == NULL || message->own == FALSE || server[0] == '\0')
        return;
    all = message->server != NULL && message->server[0] != '\0'
              ? cal_text_format("%s,%s", message->server, server) : cal_text_copy(server);
    if (all == NULL)
        return;
    cal_text_free(&message->server);
    message->server = all;
    if (message->receipt < PHIRAP_RECEIPT_SENT)
        message->receipt = PHIRAP_RECEIPT_SENT;
    session->dirty = TRUE;
    i_push_event(backend, session, i_find_buddy(backend, session->id, handle), ekCAL_EVENT_CONTACTS, "");
}

static void i_message_revoked(Backend *backend, Session *session, const char_t *handle,
                              const char_t *id, const bool_t revoked)
{
    const uint32_t index = i_find_buddy(backend, session->id, handle);
    const CalMessage *message = i_find_message(backend, index, id);

    if (index >= backend->count)
        return;
    if (revoked == TRUE && message != NULL && message->own == TRUE)
        i_drop_messages(&backend->buddies[index],
                        (uint32_t)(message - backend->buddies[index].messages), 1);
    i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE,
                 revoked == TRUE ? "Message deleted for everyone"
                                 : "The message could not be deleted for everyone");
}

static void i_set_image(Backend *backend, Session *session, const char_t *handle, const char_t *id,
                        const char_t *path)
{
    uint32_t index = i_find_buddy(backend, session->id, handle);
    CalMessage *message = i_find_message(backend, index, id);

    if (message == NULL)
        return;
    cal_text_free(&message->image);
    message->image = cal_text_copy(path);
    backend->buddies[index].image_version += 1;
    i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static void i_set_file(Backend *backend, Session *session, const CalTelegramEvent *event)
{
    uint32_t index = i_find_buddy(backend, session->id, event->jid);
    CalMessage *message = i_find_message(backend, index, event->id);

    if (message != NULL)
    {
        if (event->type == ekCAL_TG_EVENT_FILE)
        {
            cal_text_free(&message->file);
            message->file = cal_text_copy(event->body);
            message->progress = 0;
        }
        else
        {
            message->progress = event->type == ekCAL_TG_EVENT_FAILED ? PHIRAP_PROGRESS_FAILED
                                                                     : event->width;
        }
    }
    if (index >= backend->count)
        return;
    if (event->type == ekCAL_TG_EVENT_FAILED)
        i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE,
                     "Telegram could not deliver a message or file");
    else
        i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static void i_set_activity(Backend *backend, Session *session, const CalTelegramEvent *event)
{
    const uint32_t index = i_find_buddy(backend, session->id, event->jid);
    const bool_t dirty = session->dirty;
    CalBuddy *buddy;

    if (index >= PHIRAP_MAX_BUDDIES)
        return;
    buddy = &backend->buddies[index];
    if (event->type == ekCAL_TG_EVENT_SEEN)
    {
        buddy->seen = event->seen;
        buddy->last_seen = event->when;
    }
    else if (event->when > buddy->last_chat)
    {
        buddy->last_chat = event->when;
    }
    if (backend->event_head == backend->event_tail)
    {
        i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
        session->dirty = dirty;
    }
}

static void i_poll_telegram_events(Backend *backend, Session *session)
{
    CalTelegramEvent event;

    while (cal_telegram_pop_event(session->telegram, &event) == TRUE)
    {
        if (event.type == ekCAL_TG_EVENT_CONTACT)
        {
            uint32_t index = i_contact(backend, session, event.name, event.jid, ekCAL_AVAILABLE, "");
            if (index < PHIRAP_MAX_BUDDIES)
            {
                if (event.name[0] != '\0')
                    bstd_sprintf(backend->buddies[index].name,
                                 sizeof(backend->buddies[index].name), "%s", event.name);
                i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "Contact list updated");
            }
        }
        else if (event.type == ekCAL_TG_EVENT_PHOTO)
        {
            i_set_photo(backend, session, event.jid, event.text);
        }
        else if (event.type == ekCAL_TG_EVENT_MESSAGE)
        {
            uint32_t index = i_contact(backend, session, "", event.jid, ekCAL_AVAILABLE, "");
            if (index < PHIRAP_MAX_BUDDIES)
            {
                CalMessage *message = i_add_message(backend, index, FALSE, event.body, event.marks);

                if (message != NULL)
                {
                    bstd_sprintf(message->id, sizeof(message->id), "%s", event.id);
                    message->image_width = event.width;
                    message->image_height = event.height;
                    message->remote = cal_text_copy(event.remote);
                    message->size = event.size;
                }
                i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, PHIRAP_MESSAGE_EVENT);
            }
        }
        else if (event.type == ekCAL_TG_EVENT_IMAGE)
        {
            i_set_image(backend, session, event.jid, event.id, event.body);
        }
        else if (event.type == ekCAL_TG_EVENT_FAILED || event.type == ekCAL_TG_EVENT_FILE
                 || event.type == ekCAL_TG_EVENT_PROGRESS)
        {
            i_set_file(backend, session, &event);
        }
        else if (event.type == ekCAL_TG_EVENT_SEEN || event.type == ekCAL_TG_EVENT_LAST)
        {
            i_set_activity(backend, session, &event);
        }
        else if (event.type == ekCAL_TG_EVENT_TYPING)
        {
            i_set_writer(backend, session, event.jid, event.name, event.width, 8);
        }
        else if (event.type == ekCAL_TG_EVENT_SENT)
        {
            i_message_sent(backend, session, event.jid, event.id, event.text);
        }
        else if (event.type == ekCAL_TG_EVENT_READ)
        {
            i_set_read_until(backend, session, event.jid, event.text);
        }
        else if (event.type == ekCAL_TG_EVENT_REVOKED || event.type == ekCAL_TG_EVENT_REVOKE_FAILED)
        {
            i_message_revoked(backend, session, event.jid, event.id,
                              event.type == ekCAL_TG_EVENT_REVOKED ? TRUE : FALSE);
        }
        else if (event.type == ekCAL_TG_EVENT_CONNECTION)
        {
            i_connection_changed(backend, session, event.text);
        }
        cal_text_free(&event.body);
        cal_text_free(&event.marks);
        cal_text_free(&event.remote);
    }
}

static void i_set_whatsapp_media(Backend *backend, Session *session, const CalWhatsappEvent *event)
{
    const uint32_t index = i_find_buddy(backend, session->id, event->jid);
    CalMessage *message = i_find_message(backend, index, event->id);

    if (message == NULL)
        return;
    if (event->type == ekCAL_WA_EVENT_IMAGE)
    {
        cal_text_free(&message->image);
        cal_text_free(&message->remote);
        message->image = cal_text_copy(event->body);
        message->progress = 0;
        backend->buddies[index].image_version += 1;
    }
    else if (event->type == ekCAL_WA_EVENT_FILE)
    {
        cal_text_free(&message->file);
        message->file = cal_text_copy(event->body);
        message->progress = 0;
    }
    else
    {
        message->progress = event->type == ekCAL_WA_EVENT_PROGRESS ? event->progress
                                                                   : PHIRAP_PROGRESS_FAILED;
    }
    if (event->type == ekCAL_WA_EVENT_MEDIA_FAILED)
        i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, event->text);
    else
        i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
}

static void i_set_whatsapp_state(Backend *backend, Session *session, const CalWhatsappEvent *event)
{
    const uint32_t index = i_find_buddy(backend, session->id, event->jid);
    const bool_t dirty = session->dirty;
    CalBuddy *buddy;

    if (index >= PHIRAP_MAX_BUDDIES)
        return;
    buddy = &backend->buddies[index];
    if (event->type == ekCAL_WA_EVENT_AVATAR)
    {
        bstd_sprintf(buddy->photo, sizeof(buddy->photo), "%s", event->text);
        buddy->photo_version = i_next_photo_version();
    }
    else if (event->own == TRUE)
    {
        buddy->seen = ekCAL_SEEN_ONLINE;
        buddy->last_seen = (uint64_t)time(NULL) + CAL_ONLINE_SECONDS;
    }
    else if (event->when > 0)
    {
        buddy->seen = ekCAL_SEEN_TIME;
        buddy->last_seen = event->when;
    }
    else if (buddy->seen == ekCAL_SEEN_ONLINE)
    {
        buddy->seen = ekCAL_SEEN_TIME;
        buddy->last_seen = (uint64_t)time(NULL);
    }
    if (backend->event_head == backend->event_tail)
    {
        i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
        session->dirty = dirty;
    }
}

static void i_want_avatars(const Backend *backend, const Session *session)
{
    uint32_t left = CAL_FIRST_AVATARS;
    uint32_t i;

    for (i = 0; i < backend->count && left > 0; i += 1)
    {
        const CalBuddy *buddy = &backend->buddies[i];

        if (buddy->account == session->id && buddy->message_count > 0 && buddy->photo[0] == '\0')
        {
            cal_whatsapp_want_avatar(session->whatsapp, buddy->handle);
            left -= 1;
        }
    }
}

static void i_poll_whatsapp_events(Backend *backend, Session *session)
{
    CalWhatsappEvent event;

    while (cal_whatsapp_pop_event(session->whatsapp, &event) == TRUE)
    {
        if (event.type == ekCAL_WA_EVENT_CONTACT)
        {
            const uint32_t index = i_contact(backend, session, event.name, event.jid,
                                             ekCAL_AVAILABLE, "");

            if (index < PHIRAP_MAX_BUDDIES)
            {
                CalBuddy *buddy = &backend->buddies[index];

                if (event.name[0] != '\0')
                    bstd_sprintf(buddy->name, sizeof(buddy->name), "%s", event.name);
                session->dirty = TRUE;
                if (backend->event_head == backend->event_tail)
                    i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
            }
        }
        else if (event.type == ekCAL_WA_EVENT_MESSAGE)
        {
            const uint32_t index = i_contact(backend, session, event.name, event.jid,
                                             ekCAL_AVAILABLE, "");

            if (index < PHIRAP_MAX_BUDDIES)
            {
                CalBuddy *buddy = &backend->buddies[index];
                const uint64_t last_chat = buddy->last_chat;
                CalMessage *message = i_add_message(backend, index, event.own, event.body, NULL);

                if (message != NULL && event.when > 0)
                {
                    const time_t when = (time_t)event.when;
                    const struct tm *local = localtime(&when);

                    if (local != NULL)
                        bstd_sprintf(message->time, sizeof(message->time), "%02d:%02d",
                                     local->tm_hour, local->tm_min);
                    buddy->last_chat = event.when > last_chat ? event.when : last_chat;
                }
                if (message != NULL)
                {
                    bstd_sprintf(message->id, sizeof(message->id), "%s", event.id);
                    message->remote = event.remote;
                    event.remote = NULL;
                    message->size = event.size;
                    message->image_width = event.width;
                    message->image_height = event.height;
                    message->progress = event.progress;
                    if (event.when > 0)
                        message->sent = event.when;
                    if (event.own == TRUE)
                    {
                        message->server = cal_text_copy(event.text);
                        message->receipt = PHIRAP_RECEIPT_SENT;
                    }
                }
                if (event.own == TRUE)
                    i_push_event(backend, session, index, ekCAL_EVENT_CONTACTS, "");
                else
                    i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE, PHIRAP_MESSAGE_EVENT);
            }
        }
        else if (event.type == ekCAL_WA_EVENT_SENT)
        {
            i_message_sent(backend, session, event.jid, event.id, event.text);
        }
        else if (event.type == ekCAL_WA_EVENT_RECEIPT)
        {
            i_set_receipt(backend, session, event.jid, event.text, event.progress);
        }
        else if (event.type == ekCAL_WA_EVENT_REVOKED || event.type == ekCAL_WA_EVENT_REVOKE_FAILED)
        {
            i_message_revoked(backend, session, event.jid, event.id,
                              event.type == ekCAL_WA_EVENT_REVOKED ? TRUE : FALSE);
        }
        else if (event.type == ekCAL_WA_EVENT_UNDELIVERED)
        {
            const uint32_t index = i_find_buddy(backend, session->id, event.jid);

            if (index < PHIRAP_MAX_BUDDIES)
                i_push_event(backend, session, index, ekCAL_EVENT_MESSAGE,
                             "WhatsApp could not deliver a message");
        }
        else if (event.type == ekCAL_WA_EVENT_CONNECTION || event.type == ekCAL_WA_EVENT_FAILED)
        {
            i_connection_changed(backend, session, event.text);
            if (event.type == ekCAL_WA_EVENT_CONNECTION)
                i_want_avatars(backend, session);
        }
        else if (event.type == ekCAL_WA_EVENT_TYPING)
        {
            i_set_writer(backend, session, event.jid, event.name, event.progress, 25);
        }
        else if (event.type == ekCAL_WA_EVENT_SEEN || event.type == ekCAL_WA_EVENT_AVATAR)
        {
            i_set_whatsapp_state(backend, session, &event);
        }
        else if (event.type == ekCAL_WA_EVENT_IMAGE || event.type == ekCAL_WA_EVENT_FILE
                 || event.type == ekCAL_WA_EVENT_PROGRESS || event.type == ekCAL_WA_EVENT_MEDIA_FAILED)
        {
            i_set_whatsapp_media(backend, session, &event);
        }
        cal_text_free(&event.body);
        cal_text_free(&event.remote);
    }
}

static bool_t i_config_dir(char_t *out, const uint32_t size)
{
#if defined(_WIN32)
    const char_t *base = getenv("APPDATA");
    if (base == NULL || base[0] == '\0')
        base = getenv("USERPROFILE");
    if (base == NULL || base[0] == '\0')
        return FALSE;
    bstd_sprintf(out, size, "%s\\Phirap", base);
#else
    const char_t *home = getenv("HOME");
    char_t parent[1024];
    if (home == NULL || home[0] == '\0')
        return FALSE;
    bstd_sprintf(parent, sizeof(parent), "%s/.config", home);
    CAL_CREATE_DIR(parent);
    bstd_sprintf(out, size, "%s/.config/phirap", home);
#endif
    CAL_CREATE_DIR(out);
    return TRUE;
}

static bool_t i_old_config_dir(char_t *out, const uint32_t size)
{
#if defined(_WIN32)
    const char_t *base = getenv("APPDATA");
    if (base == NULL || base[0] == '\0')
        base = getenv("USERPROFILE");
    if (base == NULL || base[0] == '\0')
        return FALSE;
    bstd_sprintf(out, size, "%s\\Calantas", base);
#else
    const char_t *home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
        return FALSE;
    bstd_sprintf(out, size, "%s/.config/calantas", home);
#endif
    return TRUE;
}

static bool_t i_file_exists(const char_t *path)
{
    return bfile_lstat(path, NULL, NULL, NULL, NULL);
}

static void i_move_entry(const char_t *from, const char_t *to, const char_t *name)
{
    static const char_t *old_prefix = "calantas-telegram";
    char_t source[1024];
    char_t target[1024];
    char_t new_name[CAL_MAX_FILE_NAME + 16];

    if (strncmp(name, old_prefix, strlen(old_prefix)) == 0)
        bstd_sprintf(new_name, sizeof(new_name), "phirap-telegram%s", name + strlen(old_prefix));
    else
        bstd_sprintf(new_name, sizeof(new_name), "%s", name);

#if defined(_WIN32)
    bstd_sprintf(source, sizeof(source), "%s\\%s", from, name);
    bstd_sprintf(target, sizeof(target), "%s\\%s", to, new_name);
#else
    bstd_sprintf(source, sizeof(source), "%s/%s", from, name);
    bstd_sprintf(target, sizeof(target), "%s/%s", to, new_name);
#endif

    if (i_file_exists(source) == TRUE && i_file_exists(target) == FALSE)
        bfile_rename(source, target, NULL);
}

static void i_move_entries(const char_t *from, const char_t *to)
{
    char_t names[CAL_MAX_MOVED_FILES][CAL_MAX_FILE_NAME];
    uint32_t count = 0;
    uint32_t i;
    Dir *dir = bfile_dir_open(from, NULL);

    if (dir == NULL)
        return;

    while (count < CAL_MAX_MOVED_FILES
           && bfile_dir_get(dir, names[count], CAL_MAX_FILE_NAME, NULL, NULL, NULL, NULL) == TRUE)
    {
        const char_t *name = names[count];

        if (strcmp(name, ".") != 0 && strcmp(name, "..") != 0 && strcmp(name, "log.txt") != 0
            && strcmp(name, "account.json") != 0 && strcmp(name, "tdlib") != 0)
            count += 1;
    }
    bfile_dir_close(&dir);

    for (i = 0; i < count; i += 1)
        i_move_entry(from, to, names[i]);
}

static void i_move_old_config(void)
{
    char_t from[1024];
    char_t to[1024];
    char_t account[1100];

    if (i_old_config_dir(from, sizeof(from)) == FALSE || i_file_exists(from) == FALSE)
        return;
    if (i_config_dir(to, sizeof(to)) == FALSE)
        return;

#if defined(_WIN32)
    bstd_sprintf(account, sizeof(account), "%s\\account.json", to);
#else
    bstd_sprintf(account, sizeof(account), "%s/account.json", to);
#endif
    if (i_file_exists(account) == TRUE)
        return;

#if defined(_WIN32)
    {
        char_t from_tdlib[1100];
        char_t to_tdlib[1100];

        bstd_sprintf(from_tdlib, sizeof(from_tdlib), "%s\\tdlib", from);
        bstd_sprintf(to_tdlib, sizeof(to_tdlib), "%s\\tdlib", to);
        if (i_file_exists(from_tdlib) == TRUE)
        {
            CAL_CREATE_DIR(to_tdlib);
            i_move_entries(from_tdlib, to_tdlib);
        }
    }
#endif

    i_move_entries(from, to);
    i_move_entry(from, to, "account.json");
}

static bool_t i_config_path(char_t *out, const uint32_t size)
{
    char_t dir[1024];

    if (i_config_dir(dir, sizeof(dir)) == FALSE)
        return FALSE;
#if defined(_WIN32)
    bstd_sprintf(out, size, "%s\\state-xmpp.txt", dir);
#else
    bstd_sprintf(out, size, "%s/state-xmpp.txt", dir);
#endif
    return TRUE;
}

static void i_otr_folder(char_t *out, const uint32_t size)
{
    char_t dir[1024];

    out[0] = '\0';
    if (i_config_dir(dir, sizeof(dir)) == FALSE)
        return;
    bstd_sprintf(out, size, "%s/otr", dir);
    CAL_CREATE_DIR(out);
}

static bool_t i_account_path(char_t *out, const uint32_t size)
{
    char_t dir[1024];

    if (i_config_dir(dir, sizeof(dir)) == FALSE)
        return FALSE;
#if defined(_WIN32)
    bstd_sprintf(out, size, "%s\\account.json", dir);
#else
    bstd_sprintf(out, size, "%s/account.json", dir);
#endif
    return TRUE;
}

static void i_safe_marker(char_t *out, const uint32_t size, const char_t *marker)
{
    uint32_t n = 0;

    if (out == NULL || size == 0)
        return;
    if (marker == NULL || marker[0] == '\0')
    {
        out[0] = '\0';
        return;
    }

    while (*marker != '\0' && n + 1 < size)
    {
        char_t c = *marker;

        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
            || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-')
            out[n++] = c;
        else
            out[n++] = '_';
        marker += 1;
    }
    out[n] = '\0';
}

static void i_account_default_name(const CalAccount *account, char_t *out, const uint32_t size)
{
    const char_t *jid;
    uint32_t n = 0;

    if (out == NULL || size == 0)
        return;
    if (account != NULL && account->name[0] != '\0')
    {
        if (out != account->name)
            bstd_sprintf(out, size, "%s", account->name);
        return;
    }

    jid = account != NULL ? account->jid : NULL;
    if (jid != NULL && jid[0] != '\0')
    {
        while (jid[n] != '\0' && jid[n] != '@' && n + 1 < size)
        {
            out[n] = jid[n];
            n += 1;
        }
        out[n] = '\0';
        if (out[0] != '\0')
            return;
    }

    bstd_sprintf(out, size, "%s", i_protocol_name(account != NULL ? account->protocol : NULL));
}

static void i_baked_credentials(char_t *api_id, const uint32_t id_size,
                                char_t *api_hash, const uint32_t hash_size)
{
    if (api_id == NULL || api_hash == NULL)
        return;
    api_id[0] = '\0';
    api_hash[0] = '\0';
#if defined(PHIRAP_HAVE_BAKED_TELEGRAM_APP)
    if (PHIRAP_TELEGRAM_APP_API_ID[0] != '\0' && PHIRAP_TELEGRAM_APP_API_HASH[0] != '\0')
    {
        bstd_sprintf(api_id, id_size, "%s", PHIRAP_TELEGRAM_APP_API_ID);
        bstd_sprintf(api_hash, hash_size, "%s", PHIRAP_TELEGRAM_APP_API_HASH);
    }
#endif
}

static bool_t i_prepare_account(CalAccount *account, bool_t *changed)
{
    bool_t modified = FALSE;

    if (account == NULL)
        return FALSE;
    i_normalize_account(account);
    if (account->api_id[0] != '\0' || account->api_hash[0] != '\0')
    {
        if (i_is_telegram(account->protocol) == FALSE)
        {
            bstd_sprintf(account->protocol, sizeof(account->protocol), "%s", "Telegram");
            modified = TRUE;
        }
        account->api_id[0] = '\0';
        account->api_hash[0] = '\0';
        modified = TRUE;
    }
    if (account->name[0] == '\0')
    {
        i_account_default_name(account, account->name, sizeof(account->name));
        modified = TRUE;
    }
    if (modified == TRUE && changed != NULL)
        *changed = TRUE;
    return modified;
}

static bool_t i_account_name_taken(const AccountStore *store, const char_t *name,
                                   const uint32_t exclude)
{
    uint32_t i;

    if (store == NULL || name == NULL)
        return FALSE;
    for (i = 0; i < store->count; i += 1)
    {
        if (i != exclude && strcmp(store->accounts[i].name, name) == 0)
            return TRUE;
    }
    return FALSE;
}

static void i_unique_account_name(const AccountStore *store, const CalAccount *account,
                                  const uint32_t exclude, char_t *out, const uint32_t size)
{
    char_t base[64];
    char_t candidate[64];
    uint32_t step;

    if (out == NULL || size == 0)
        return;
    bstd_sprintf(base, sizeof(base), "%s",
                 account != NULL && account->name[0] != '\0'
                     ? account->name
                     : i_protocol_name(account != NULL ? account->protocol : NULL));
    bstd_sprintf(out, size, "%s", base);
    for (step = 0; step <= PHIRAP_MAX_ACCOUNTS + 1; step += 1)
    {
        if (step == 0)
            bstd_sprintf(candidate, sizeof(candidate), "%s", base);
        else if (step == 1)
            bstd_sprintf(candidate, sizeof(candidate), "%s (%s)", base,
                         i_protocol_name(account != NULL ? account->protocol : NULL));
        else
            bstd_sprintf(candidate, sizeof(candidate), "%s (%u)", base, (unsigned int)step);
        if (i_account_name_taken(store, candidate, exclude) == FALSE)
        {
            bstd_sprintf(out, size, "%s", candidate);
            return;
        }
    }
}

static bool_t i_state_path(char_t *out, const uint32_t size, const char_t *marker,
                           const char_t *protocol)
{
    char_t dir[1024];
    char_t safe[64];
    const char_t *prefix;

    if (i_config_dir(dir, sizeof(dir)) == FALSE)
        return FALSE;
    i_safe_marker(safe, sizeof(safe), marker);
    prefix = i_is_whatsapp(protocol) == TRUE ? "whatsapp"
             : i_is_telegram(protocol) == TRUE ? "telegram" : "xmpp";
#if defined(_WIN32)
    if (safe[0] == '\0'
        || strcmp(safe, i_protocol_name(protocol)) == 0)
        bstd_sprintf(out, size, "%s\\state-%s.txt", dir, prefix);
    else
        bstd_sprintf(out, size, "%s\\state-%s-%s.txt", dir, prefix, safe);
#else
    if (safe[0] == '\0'
        || strcmp(safe, i_protocol_name(protocol)) == 0)
        bstd_sprintf(out, size, "%s/state-%s.txt", dir, prefix);
    else
        bstd_sprintf(out, size, "%s/state-%s-%s.txt", dir, prefix, safe);
#endif
    return TRUE;
}

static void i_write_escaped(FILE *file, const char_t *text)
{
    const char_t *p;

    if (text == NULL)
        return;

    for (p = text; *p != '\0'; p += 1)
    {
        if (*p == '\\' || *p == '|')
        {
            fputc('\\', file);
            fputc(*p, file);
        }
        else if (*p == '\n')
        {
            fputs("\\n", file);
        }
        else if (*p == '\r')
        {
            fputs("\\r", file);
        }
        else
        {
            fputc(*p, file);
        }
    }
}

static void i_unescape(const char_t *src, char_t *dst, const uint32_t size)
{
    uint32_t n = 0;

    while (*src != '\0' && n + 1 < size)
    {
        char_t c = *src;

        if (c == '\\' && src[1] != '\0')
        {
            src += 1;
            if (*src == 'n')
                c = '\n';
            else if (*src == 'r')
                c = '\r';
            else
                c = *src;
        }

        dst[n++] = c;
        src += 1;
    }

    dst[n] = '\0';
}

static uint32_t i_split_fields(const char_t *line, char_t fields[][CAL_FIELD_MAX],
                               const uint32_t max)
{
    char_t token[CAL_LINE_MAX];
    uint32_t n = 0;
    uint32_t count = 0;
    const char_t *p;

    for (p = line; *p != '\0'; p += 1)
    {
        if (*p == '\\' && p[1] != '\0' && n + 2 < sizeof(token))
        {
            token[n++] = *p;
            p += 1;
            token[n++] = *p;
        }
        else if (*p == '|')
        {
            token[n] = '\0';
            if (count < max)
                i_unescape(token, fields[count], CAL_FIELD_MAX);
            count += 1;
            n = 0;
        }
        else if (n + 1 < sizeof(token))
        {
            token[n++] = *p;
        }
    }

    token[n] = '\0';
    if (count < max)
        i_unescape(token, fields[count], CAL_FIELD_MAX);
    count += 1;
    return count;
}

static void i_strip_eol(char_t *line)
{
    size_t n = strlen(line);

    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
        n -= 1;
    line[n] = '\0';
}

static uint32_t i_json_hex4(const char_t *text)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < 4; i += 1)
    {
        char_t c = text[i];

        value <<= 4;
        if (c >= '0' && c <= '9')
            value += (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            value += (uint32_t)(c - 'a') + 10u;
        else if (c >= 'A' && c <= 'F')
            value += (uint32_t)(c - 'A') + 10u;
    }
    return value;
}

static uint32_t i_utf8_append(const uint32_t code, char_t *out, uint32_t n, const uint32_t size)
{
    if (code < 0x80u)
    {
        if (n + 1 < size)
            out[n++] = (char_t)code;
    }
    else if (code < 0x800u)
    {
        if (n + 2 < size)
        {
            out[n++] = (char_t)(0xC0u | (code >> 6));
            out[n++] = (char_t)(0x80u | (code & 0x3Fu));
        }
    }
    else if (code < 0x10000u)
    {
        if (n + 3 < size)
        {
            out[n++] = (char_t)(0xE0u | (code >> 12));
            out[n++] = (char_t)(0x80u | ((code >> 6) & 0x3Fu));
            out[n++] = (char_t)(0x80u | (code & 0x3Fu));
        }
    }
    else if (code <= 0x10FFFFu && n + 4 < size)
    {
        out[n++] = (char_t)(0xF0u | (code >> 18));
        out[n++] = (char_t)(0x80u | ((code >> 12) & 0x3Fu));
        out[n++] = (char_t)(0x80u | ((code >> 6) & 0x3Fu));
        out[n++] = (char_t)(0x80u | (code & 0x3Fu));
    }
    return n;
}

static void i_json_unescape(const char_t *src, char_t *out, const uint32_t size)
{
    uint32_t n = 0;

    while (*src != '\0' && n + 1 < size)
    {
        if (*src != '\\')
        {
            out[n++] = *src;
            src += 1;
            continue;
        }

        src += 1;
        if (*src == '\0')
            break;

        if (*src == 'b')
        {
            out[n++] = '\b';
            src += 1;
        }
        else if (*src == 'f')
        {
            out[n++] = '\f';
            src += 1;
        }
        else if (*src == 'n')
        {
            out[n++] = '\n';
            src += 1;
        }
        else if (*src == 'r')
        {
            out[n++] = '\r';
            src += 1;
        }
        else if (*src == 't')
        {
            out[n++] = '\t';
            src += 1;
        }
        else if (*src == 'u' && strlen(src) >= 5)
        {
            uint32_t code = i_json_hex4(src + 1);

            src += 5;
            if (code >= 0xD800u && code <= 0xDBFFu && src[0] == '\\' && src[1] == 'u'
                && strlen(src) >= 6)
            {
                uint32_t low = i_json_hex4(src + 2);

                if (low >= 0xDC00u && low <= 0xDFFFu)
                {
                    code = 0x10000u + ((code - 0xD800u) << 10) + (low - 0xDC00u);
                    src += 6;
                }
            }
            n = i_utf8_append(code, out, n, size);
        }
        else
        {
            out[n++] = *src;
            src += 1;
        }
    }

    out[n] = '\0';
}

static void i_json_write_string(FILE *file, const char_t *text)
{
    const char_t *p;

    fputc('"', file);
    if (text != NULL)
    {
        for (p = text; *p != '\0'; p += 1)
        {
            unsigned char c = (unsigned char)*p;

            if (c == '"')
                fputs("\\\"", file);
            else if (c == '\\')
                fputs("\\\\", file);
            else if (c == '\n')
                fputs("\\n", file);
            else if (c == '\r')
                fputs("\\r", file);
            else if (c == '\t')
                fputs("\\t", file);
            else if (c < 0x20u)
                fprintf(file, "\\u%04x", (unsigned)c);
            else
                fputc((int)c, file);
        }
    }
    fputc('"', file);
}

static const char_t *i_json_read_key(const char_t *line, const char_t *key)
{
    char_t found[64];
    uint32_t n = 0;
    const char_t *p = line;

    while (*p == ' ' || *p == '\t')
        p += 1;
    if (*p != '"')
        return NULL;
    p += 1;
    while (*p != '\0' && *p != '"' && n + 1 < sizeof(found))
    {
        found[n++] = *p;
        p += 1;
    }
    found[n] = '\0';
    if (*p != '"')
        return NULL;
    p += 1;
    while (*p == ' ' || *p == '\t')
        p += 1;
    if (*p != ':')
        return NULL;
    p += 1;
    while (*p == ' ' || *p == '\t')
        p += 1;
    return strcmp(found, key) == 0 ? p : NULL;
}

static bool_t i_json_read_string(const char_t *line, const char_t *key,
                                 char_t *out, const uint32_t size)
{
    char_t raw[CAL_LINE_MAX];
    uint32_t n = 0;
    const char_t *p = i_json_read_key(line, key);

    if (p == NULL || *p != '"')
        return FALSE;
    p += 1;
    while (*p != '\0' && *p != '"')
    {
        if (*p == '\\' && p[1] != '\0')
        {
            if (n + 2 >= sizeof(raw))
                break;
            raw[n++] = *p;
            raw[n++] = p[1];
            p += 2;
        }
        else
        {
            if (n + 1 >= sizeof(raw))
                break;
            raw[n++] = *p;
            p += 1;
        }
    }
    if (*p != '"')
        return FALSE;
    raw[n] = '\0';
    i_json_unescape(raw, out, size);
    return TRUE;
}

static bool_t i_json_read_bool(const char_t *line, const char_t *key, bool_t *value)
{
    const char_t *p = i_json_read_key(line, key);

    if (p == NULL || value == NULL)
        return FALSE;
    if (strncmp(p, "true", 4) == 0)
        *value = TRUE;
    else if (strncmp(p, "false", 5) == 0)
        *value = FALSE;
    else
        return FALSE;
    return TRUE;
}

static uint32_t i_find_account(const AccountStore *store, const char_t *name)
{
    uint32_t i;

    if (store == NULL || name == NULL)
        return PHIRAP_MAX_ACCOUNTS;
    for (i = 0; i < store->count; i += 1)
    {
        if (strcmp(store->accounts[i].name, name) == 0)
            return i;
    }
    return PHIRAP_MAX_ACCOUNTS;
}

static bool_t i_save_account_store(const AccountStore *store)
{
    char_t path[1200];
    char_t temp[1220];
    FILE *file;
    uint32_t i;

    if (store == NULL || i_account_path(path, sizeof(path)) == FALSE)
        return FALSE;
    bstd_sprintf(temp, sizeof(temp), "%s.tmp", path);
    file = fopen(temp, "wb");
    if (file == NULL)
        return FALSE;

    fputs("{\n  \"active\": ", file);
    i_json_write_string(file, store->active);
    fputs(",\n  \"accounts\": [\n", file);
    for (i = 0; i < store->count; i += 1)
    {
        const CalAccount *account = &store->accounts[i];

        fputs("    {\n      \"name\": ", file);
        i_json_write_string(file, account->name);
        fputs(",\n      \"protocol\": ", file);
        i_json_write_string(file, account->protocol);
        fputs(",\n      \"jid\": ", file);
        i_json_write_string(file, account->jid);
        fputs(",\n      \"password\": ", file);
        i_json_write_string(file, account->password);
        fputs(",\n      \"server\": ", file);
        i_json_write_string(file, account->server);
        fprintf(file, ",\n      \"auto_connect\": %s\n    }%s\n",
                account->auto_connect == TRUE ? "true" : "false",
                i + 1 < store->count ? "," : "");
    }
    fputs("  ]\n}\n", file);
    fclose(file);
#if !defined(_WIN32)
    chmod(temp, 0600);
    if (rename(temp, path) != 0)
    {
        remove(temp);
        return FALSE;
    }
#else
    remove(path);
    if (rename(temp, path) != 0)
    {
        remove(temp);
        return FALSE;
    }
#endif
    return TRUE;
}

static bool_t i_read_account_file(const char_t *path, CalAccount *account)
{
    char_t line[CAL_LINE_MAX];
    char_t fields[8][CAL_FIELD_MAX];
    FILE *file;

    if (path == NULL || account == NULL)
        return FALSE;
    file = fopen(path, "rb");
    if (file == NULL)
        return FALSE;

    memset(account, 0, sizeof(*account));
    bstd_sprintf(account->name, sizeof(account->name), "%s", "XMPP");
    bstd_sprintf(account->protocol, sizeof(account->protocol), "%s", "XMPP");
    while (fgets(line, sizeof(line), file) != NULL)
    {
        uint32_t nfields;

        i_strip_eol(line);
        nfields = i_split_fields(line, fields, 8);
        if (nfields < 2)
            continue;
        if (strcmp(fields[0], "K") == 0)
            bstd_sprintf(account->name, sizeof(account->name), "%s", fields[1]);
        else if (strcmp(fields[0], "C") == 0)
            account->auto_connect = strcmp(fields[1], "1") == 0 ? TRUE : FALSE;
        else if (strcmp(fields[0], "J") == 0)
            bstd_sprintf(account->jid, sizeof(account->jid), "%s", fields[1]);
        else if (strcmp(fields[0], "R") == 0)
            bstd_sprintf(account->server, sizeof(account->server), "%s", fields[1]);
        else if (strcmp(fields[0], "P") == 0)
            bstd_sprintf(account->password, sizeof(account->password), "%s", fields[1]);
        else if (strcmp(fields[0], "T") == 0)
            bstd_sprintf(account->protocol, sizeof(account->protocol), "%s", fields[1]);
    }
    fclose(file);
    i_prepare_account(account, NULL);
    return account->jid[0] != '\0' || account->password[0] != '\0';
}

static bool_t i_read_legacy_account(CalAccount *account)
{
    char_t path[1200];

    if (account == NULL || i_config_path(path, sizeof(path)) == FALSE)
        return FALSE;
    return i_read_account_file(path, account);
}

static bool_t i_read_marker_account(const char_t *marker, CalAccount *account)
{
    char_t path[1200];

    if (marker == NULL || marker[0] == '\0'
        || i_state_path(path, sizeof(path), marker, account->protocol) == FALSE)
        return FALSE;
    return i_read_account_file(path, account);
}

static void i_push_account(AccountStore *store, CalAccount *current, bool_t *have_current,
                           bool_t *changed)
{
    if (*have_current == TRUE && store->count < PHIRAP_MAX_ACCOUNTS)
    {
        if (current->jid[0] != '\0' || current->password[0] != '\0')
        {
            char_t old_name[64];

            i_prepare_account(current, changed);
            bstd_sprintf(old_name, sizeof(old_name), "%s", current->name);
            i_unique_account_name(store, current, store->count,
                                  current->name, sizeof(current->name));
            if (strcmp(old_name, current->name) != 0)
            {
                if (strcmp(store->active, old_name) == 0)
                    bstd_sprintf(store->active, sizeof(store->active), "%s", current->name);
                if (changed != NULL)
                    *changed = TRUE;
            }
            store->accounts[store->count++] = *current;
        }
        else if (changed != NULL)
        {
            *changed = TRUE;
        }
    }
    memset(current, 0, sizeof(*current));
    *have_current = FALSE;
}

static void i_legacy_start(CalAccount *current, bool_t *have_current, bool_t *legacy_json)
{
    if (*have_current == FALSE)
    {
        bstd_sprintf(current->name, sizeof(current->name), "%s", "XMPP");
        bstd_sprintf(current->protocol, sizeof(current->protocol), "%s", "XMPP");
        *have_current = TRUE;
        *legacy_json = TRUE;
    }
}

static bool_t i_load_account_store(AccountStore *store)
{
    char_t path[1200];
    char_t line[CAL_LINE_MAX];
    char_t next_name[64];
    CalAccount current;
    FILE *file;
    bool_t have_current = FALSE;
    bool_t legacy_json = FALSE;
    bool_t changed = FALSE;

    if (store == NULL || i_account_path(path, sizeof(path)) == FALSE)
        return FALSE;
    memset(store, 0, sizeof(*store));
    memset(&current, 0, sizeof(current));

    file = fopen(path, "rb");
    if (file == NULL)
    {
        CalAccount legacy;

        if (i_read_legacy_account(&legacy) == TRUE)
        {
            i_prepare_account(&legacy, &changed);
            store->accounts[0] = legacy;
            store->count = 1;
            bstd_sprintf(store->active, sizeof(store->active), "%s", legacy.name);
            changed = TRUE;
        }
    }
    else
    {
        while (fgets(line, sizeof(line), file) != NULL)
        {
            i_strip_eol(line);
            if (i_json_read_string(line, "active", store->active, sizeof(store->active)) == TRUE)
                continue;
            if (i_json_read_string(line, "name", next_name, sizeof(next_name)) == TRUE)
            {
                i_push_account(store, &current, &have_current, &changed);
                bstd_sprintf(current.name, sizeof(current.name), "%s", next_name);
                have_current = TRUE;
                continue;
            }
            if (i_json_read_string(line, "protocol", current.protocol,
                                   sizeof(current.protocol)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                continue;
            }
            if (i_json_read_string(line, "jid", current.jid, sizeof(current.jid)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                continue;
            }
            if (i_json_read_string(line, "password", current.password, sizeof(current.password)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                continue;
            }
            if (i_json_read_string(line, "server", current.server, sizeof(current.server)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                continue;
            }
            if (i_json_read_string(line, "api_id", current.api_id, sizeof(current.api_id)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                changed = TRUE;
                continue;
            }
            if (i_json_read_string(line, "api_hash", current.api_hash,
                                   sizeof(current.api_hash)) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                changed = TRUE;
                continue;
            }
            if (i_json_read_bool(line, "auto_connect", &current.auto_connect) == TRUE)
            {
                i_legacy_start(&current, &have_current, &legacy_json);
                continue;
            }
        }
        fclose(file);
        i_push_account(store, &current, &have_current, &changed);
    }

    if (store->count > 0 && i_find_account(store, store->active) == PHIRAP_MAX_ACCOUNTS)
    {
        bstd_sprintf(store->active, sizeof(store->active), "%s", store->accounts[0].name);
        changed = TRUE;
    }
    else if (store->count == 0 && store->active[0] != '\0')
    {
        store->active[0] = '\0';
        changed = TRUE;
    }

    if (store->count > 0 && legacy_json == TRUE
        && (store->accounts[0].jid[0] == '\0' || store->accounts[0].password[0] == '\0'))
    {
        CalAccount legacy;

        if (i_read_legacy_account(&legacy) == TRUE)
        {
            if (store->accounts[0].jid[0] == '\0')
                bstd_sprintf(store->accounts[0].jid, sizeof(store->accounts[0].jid), "%s", legacy.jid);
            if (store->accounts[0].password[0] == '\0')
                bstd_sprintf(store->accounts[0].password, sizeof(store->accounts[0].password), "%s", legacy.password);
            if (store->accounts[0].server[0] == '\0')
                bstd_sprintf(store->accounts[0].server, sizeof(store->accounts[0].server), "%s", legacy.server);
            if (store->accounts[0].name[0] == '\0')
                bstd_sprintf(store->accounts[0].name, sizeof(store->accounts[0].name), "%s", legacy.name);
        }
    }
    else if (store->count == 0 && store->active[0] != '\0')
    {
        CalAccount legacy;

        if (i_read_marker_account(store->active, &legacy) == TRUE
            || i_read_legacy_account(&legacy) == TRUE)
        {
            i_prepare_account(&legacy, &changed);
            store->accounts[0] = legacy;
            store->count = 1;
            if (i_find_account(store, store->active) == PHIRAP_MAX_ACCOUNTS)
                bstd_sprintf(store->active, sizeof(store->active), "%s", legacy.name);
            changed = TRUE;
        }
    }

    if (changed == TRUE || legacy_json == TRUE)
        i_save_account_store(store);
    return TRUE;
}

static void i_fill_store(const Backend *backend, AccountStore *store)
{
    uint32_t i;

    memset(store, 0, sizeof(*store));
    for (i = 0; i < backend->nsessions; i += 1)
        store->accounts[i] = backend->sessions[i].account;
    store->count = backend->nsessions;
    bstd_sprintf(store->active, sizeof(store->active), "%s", backend->active);
    if (i_find_account(store, store->active) == PHIRAP_MAX_ACCOUNTS)
        bstd_sprintf(store->active, sizeof(store->active), "%s",
                     store->count > 0 ? store->accounts[0].name : "");
}

static bool_t i_save_accounts(Backend *backend)
{
    AccountStore store;

    i_fill_store(backend, &store);
    bstd_sprintf(backend->active, sizeof(backend->active), "%s", store.active);
    return i_save_account_store(&store);
}

static cal_status_t i_parse_status(const char_t *text)
{
    unsigned long value = strtoul(text, NULL, 10);

    switch (value)
    {
    case 1:
        return ekCAL_AWAY;
    case 2:
        return ekCAL_BUSY;
    case 3:
        return ekCAL_OFFLINE;
    case 0:
    default:
        return ekCAL_AVAILABLE;
    }
}

static void i_write_string(FILE *file, const char_t *prefix, const char_t *text)
{
    fputs(prefix, file);
    i_write_escaped(file, text);
    fputs("|\n", file);
}

static bool_t i_store_session(const Backend *backend, const Session *session)
{
    char_t path[1200];
    FILE *file;
    uint32_t count = 0;
    uint32_t i;
    uint32_t j;

    if (i_state_path(path, (uint32_t)sizeof(path), session->account.name,
                     session->account.protocol) == FALSE)
        return FALSE;

    file = fopen(path, "wb");
    if (file == NULL)
        return FALSE;
#if !defined(_WIN32)
    chmod(path, 0600);
#endif

    for (i = 0; i < backend->count; i += 1)
    {
        if (backend->buddies[i].account == session->id)
            count += 1;
    }

    i_write_string(file, "K|", session->account.name);
    i_write_string(file, "T|", session->account.protocol);
    i_write_string(file, "J|", session->account.jid);
    fprintf(file, "S|%u|", (unsigned)backend->status);
    i_write_escaped(file, backend->status_text);
    fputs("|\n", file);
    fprintf(file, "N|%u|\n", (unsigned)count);

    for (i = 0; i < backend->count; i += 1)
    {
        const CalBuddy *buddy = &backend->buddies[i];

        if (buddy->account != session->id)
            continue;
        fputs("B|", file);
        i_write_escaped(file, buddy->name);
        fputc('|', file);
        i_write_escaped(file, buddy->handle);
        fputc('|', file);
        fprintf(file, "%u|", (unsigned)buddy->status);
        i_write_escaped(file, buddy->status_text);
        fprintf(file, "|%u|%u|%u|%llu|%u|%llu|\n", (unsigned)buddy->message_count,
                (unsigned)buddy->chat_width, (unsigned)buddy->chat_height,
                (unsigned long long)buddy->last_chat, (unsigned)buddy->seen,
                (unsigned long long)buddy->last_seen);

        for (j = 0; j < buddy->message_count; j += 1)
        {
            const CalMessage *message = &buddy->messages[j];

            fputs("M|", file);
            i_write_escaped(file, message->time);
            fputc('|', file);
            i_write_escaped(file, message->sender);
            fprintf(file, "|%u|", message->own ? 1u : 0u);
            i_write_escaped(file, message->text);
            fputc('|', file);
            i_write_escaped(file, message->marks);
            fputc('|', file);
            i_write_escaped(file, message->image);
            fprintf(file, "|%u|%u|", (unsigned)message->image_width,
                    (unsigned)message->image_height);
            i_write_escaped(file, message->file);
            fputc('|', file);
            i_write_escaped(file, message->remote);
            fputc('|', file);
            i_write_escaped(file, message->id);
            fprintf(file, "|%llu|", (unsigned long long)message->size);
            i_write_escaped(file, message->server);
            fprintf(file, "|%llu|%u|\n", (unsigned long long)message->sent,
                    (unsigned)message->receipt);
        }
    }

    return fclose(file) == 0 ? TRUE : FALSE;
}

static bool_t i_whatsapp_folder(const char_t *name, char_t *out, const uint32_t size)
{
    char_t dir[1024];
    const char_t *p;

    if (strncmp(name, "wa-", 3) != 0 || name[3] == '\0')
        return FALSE;
    for (p = name + 3; *p != '\0'; p += 1)
    {
        if (isalnum((unsigned char)*p) == 0 && *p != '-')
            return FALSE;
    }
    if (i_config_dir(dir, sizeof(dir)) == FALSE || strlen(dir) + strlen(name) + 12 > size)
        return FALSE;
#if defined(_WIN32)
    bstd_sprintf(out, size, "%s\\whatsapp", dir);
    CAL_CREATE_DIR(out);
    bstd_sprintf(out, size, "%s\\whatsapp\\%s", dir, name);
#else
    bstd_sprintf(out, size, "%s/whatsapp", dir);
    CAL_CREATE_DIR(out);
    bstd_sprintf(out, size, "%s/whatsapp/%s", dir, name);
#endif
    return TRUE;
}

static void i_remove_whatsapp_folder(const char_t *name)
{
    char_t path[1200];

    if (i_whatsapp_folder(name, path, sizeof(path)) == TRUE && hfile_dir(path) == TRUE)
        hfile_dir_destroy(path, NULL);
}

static char_t *i_message_field(const char_t *line, const uint32_t index)
{
    const char_t *p = line;
    uint32_t field = 0;
    size_t size;
    char_t *raw;
    char_t *text;

    while (*p != '\0' && field < index)
    {
        if (*p == '\\' && p[1] != '\0')
            p += 1;
        else if (*p == '|')
            field += 1;
        p += 1;
    }
    raw = cal_text_copy(p);
    if (raw == NULL)
        return NULL;
    for (size = 0; raw[size] != '\0' && raw[size] != '|'; size += 1)
    {
        if (raw[size] == '\\' && raw[size + 1] != '\0')
            size += 1;
    }
    raw[size] = '\0';
    text = (char_t *)malloc(size + 1);
    if (text != NULL)
        i_unescape(raw, text, (uint32_t)(size + 1));
    cal_text_free(&raw);
    return text;
}

static uint64_t i_number_field(const char_t *line, const uint32_t index)
{
    char_t *text = i_message_field(line, index);
    const uint64_t number = text != NULL ? (uint64_t)strtoull(text, NULL, 10) : 0;

    cal_text_free(&text);
    return number;
}

static void i_restore_session(Backend *backend, const Session *session, const bool_t with_status)
{
    char_t path[1200];
    char_t *line = NULL;
    size_t line_size = 0;
    char_t fields[8][CAL_FIELD_MAX];
    CalBuddy *buddy = NULL;
    bool_t own_file = FALSE;
    FILE *file;

    if (i_state_path(path, (uint32_t)sizeof(path), session->account.name,
                     session->account.protocol) == FALSE)
        return;

    file = fopen(path, "rb");
    if (file == NULL)
        return;

    while (cal_text_line(file, &line, &line_size) == TRUE)
    {
        uint32_t nfields;

        i_strip_eol(line);
        nfields = i_split_fields(line, fields, 8);
        if (nfields < 2)
            continue;

        if (strcmp(fields[0], "J") == 0)
        {
            own_file = i_same_handle(fields[1], session->account.jid);
        }
        else if (strcmp(fields[0], "S") == 0 && nfields >= 4)
        {
            if (with_status == TRUE)
            {
                backend->status = i_parse_status(fields[1]);
                bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s",
                             strcmp(fields[2], "Available with Calantas") == 0 ? "Available with Phirap" : fields[2]);
            }
        }
        else if (strcmp(fields[0], "B") == 0 && nfields >= 7)
        {
            buddy = NULL;
            if (own_file == FALSE || fields[2][0] == '\0' || backend->count >= CAL_MAX_BUDDIES)
                continue;
            buddy = &backend->buddies[backend->count];
            i_init_buddy(buddy, session->id, fields[1][0] != '\0' ? fields[1] : fields[2],
                         fields[2], i_parse_status(fields[3]), fields[4]);
            if (nfields >= 9)
            {
                buddy->chat_width = (uint32_t)strtoul(fields[6], NULL, 10);
                buddy->chat_height = (uint32_t)strtoul(fields[7], NULL, 10);
            }
            if (nfields >= 12)
            {
                const uint64_t seen = i_number_field(line, 9);

                buddy->last_chat = i_number_field(line, 8);
                buddy->seen = seen <= ekCAL_SEEN_MONTH ? (cal_seen_t)seen : ekCAL_SEEN_UNKNOWN;
                buddy->last_seen = i_number_field(line, 10);
            }
            backend->count += 1;
        }
        else if (strcmp(fields[0], "M") == 0 && nfields >= 6)
        {
            CalMessage *message;
            char_t *text;

            if (buddy == NULL || fields[2][0] == '\0' || fields[4][0] == '\0')
                continue;
            text = i_message_field(line, 4);
            if (text == NULL)
                continue;
            message = i_new_message(buddy);
            bstd_sprintf(message->time, sizeof(message->time), "%s", fields[1]);
            bstd_sprintf(message->sender, sizeof(message->sender), "%s", fields[2]);
            message->own = strcmp(fields[3], "1") == 0 ? TRUE : FALSE;
            message->text = text;
            message->marks = i_message_field(line, 5);
            message->image = i_message_field(line, 6);
            text = i_message_field(line, 7);
            message->image_width = text != NULL ? (uint32_t)strtoul(text, NULL, 10) : 0;
            cal_text_free(&text);
            text = i_message_field(line, 8);
            message->image_height = text != NULL ? (uint32_t)strtoul(text, NULL, 10) : 0;
            cal_text_free(&text);
            message->file = i_message_field(line, 9);
            message->remote = i_message_field(line, 10);
            text = i_message_field(line, 11);
            bstd_sprintf(message->id, sizeof(message->id), "%s", text != NULL ? text : "");
            cal_text_free(&text);
            text = i_message_field(line, 12);
            message->size = text != NULL ? (uint64_t)strtoull(text, NULL, 10) : 0;
            cal_text_free(&text);
            message->server = i_message_field(line, 13);
            text = i_message_field(line, 14);
            message->sent = text != NULL ? (uint64_t)strtoull(text, NULL, 10) : 0;
            cal_text_free(&text);
            text = i_message_field(line, 15);
            message->receipt = text != NULL ? (uint32_t)strtoul(text, NULL, 10) : 0;
            if (message->receipt > PHIRAP_RECEIPT_READ)
                message->receipt = 0;
            cal_text_free(&text);
        }
    }

    cal_text_free(&line);
    fclose(file);
}

static Session *i_add_session(Backend *backend, const CalAccount *account)
{
    Session *session;

    if (backend->nsessions >= PHIRAP_MAX_ACCOUNTS)
        return NULL;
    session = &backend->sessions[backend->nsessions];
    memset(session, 0, sizeof(*session));
    backend->next_id += 1;
    session->id = backend->next_id;
    session->account = *account;
    bstd_sprintf(session->note, sizeof(session->note), "%s", "Off");
    backend->nsessions += 1;
    return session;
}

static bool_t i_session_online(const Session *session)
{
    if (session->wanted == FALSE)
        return FALSE;
    if (i_is_telegram(session->account.protocol) == TRUE)
        return session->telegram != NULL ? cal_telegram_is_connected(session->telegram) : FALSE;
    if (i_is_whatsapp(session->account.protocol) == TRUE)
        return cal_whatsapp_is_connected(session->whatsapp);
    return session->xmpp != NULL ? cal_xmpp_is_connected(session->xmpp) : FALSE;
}

static void i_session_stop(Session *session)
{
    session->wanted = FALSE;
    if (session->xmpp != NULL)
        cal_xmpp_disconnect(session->xmpp);
    if (session->telegram != NULL)
        cal_telegram_disconnect(session->telegram);
    cal_whatsapp_disconnect(session->whatsapp);
    bstd_sprintf(session->note, sizeof(session->note), "%s", "Off");
}

static void i_session_close(Session *session)
{
    i_session_stop(session);
    if (session->xmpp != NULL)
        cal_xmpp_destroy(&session->xmpp);
    if (session->telegram != NULL)
        cal_telegram_destroy(&session->telegram);
    cal_whatsapp_destroy(&session->whatsapp);
}

static bool_t i_session_fail(Session *session, const char_t *note)
{
    session->wanted = FALSE;
    bstd_sprintf(session->note, sizeof(session->note), "%s", note);
    return FALSE;
}

static bool_t i_session_connect(const Backend *backend, Session *session)
{
    const CalAccount *account = &session->account;

    i_session_stop(session);
    session->paused = FALSE;
    if (account->jid[0] == '\0')
        return i_session_fail(session, "This account has no address yet");

    if (i_is_telegram(account->protocol) == TRUE)
    {
        char_t api_id[32];
        char_t api_hash[64];

        if (cal_telegram_available() == FALSE)
            return i_session_fail(session, "Telegram support is not available in this build");
        i_baked_credentials(api_id, sizeof(api_id), api_hash, sizeof(api_hash));
        if (api_id[0] == '\0' || api_hash[0] == '\0')
            return i_session_fail(session, "This build has no Telegram app credentials");
        if (session->telegram == NULL)
            session->telegram = cal_telegram_create();
        cal_telegram_set_status(session->telegram, backend->status, backend->status_text);
        if (cal_telegram_connect(session->telegram, account->jid, account->password,
                                 api_id, api_hash) == FALSE)
            return i_session_fail(session, "Telegram connection could not start");
    }
    else if (i_is_whatsapp(account->protocol) == TRUE)
    {
        char_t folder[1200];

        if (cal_whatsapp_available() == FALSE)
            return i_session_fail(session, "WhatsApp support is not available in this build");
        if (i_whatsapp_folder(account->server, folder, sizeof(folder)) == FALSE)
            return i_session_fail(session, "This account has to be linked again");
        if (session->whatsapp == NULL)
            session->whatsapp = cal_whatsapp_create();
        if (cal_whatsapp_connect(session->whatsapp, folder, FALSE) == FALSE)
            return i_session_fail(session, "WhatsApp connection could not start");
    }
    else
    {
        char_t otr_folder[1100];

        i_otr_folder(otr_folder, sizeof(otr_folder));
        if (cal_xmpp_available() == FALSE)
            return i_session_fail(session, "XMPP support is not available in this build");
        if (account->password[0] == '\0')
            return i_session_fail(session, "This account needs a password");
        if (session->xmpp == NULL)
            session->xmpp = cal_xmpp_create();
        cal_xmpp_set_status(session->xmpp, backend->status, backend->status_text);
        if (cal_xmpp_connect(session->xmpp, account->jid, account->password,
                             account->server, otr_folder) == FALSE)
            return i_session_fail(session, "XMPP connection could not start");
    }

    session->wanted = TRUE;
    bstd_sprintf(session->note, sizeof(session->note), "%s", "Connecting...");
    return TRUE;
}

Backend *cal_backend_create(void)
{
    Backend *backend = heap_new0(Backend);
    AccountStore store;
    uint32_t i;

    i_move_old_config();
    backend->status = ekCAL_AVAILABLE;
    bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s", "Available with Phirap");
    if (i_load_account_store(&store) == TRUE)
    {
        bstd_sprintf(backend->active, sizeof(backend->active), "%s", store.active);
        for (i = 0; i < store.count; i += 1)
        {
            Session *session = i_add_session(backend, &store.accounts[i]);

            if (session != NULL)
                i_restore_session(backend, session,
                                  strcmp(session->account.name, store.active) == 0 ? TRUE : FALSE);
        }
    }
    return backend;
}

void cal_backend_destroy(Backend **backend)
{
    uint32_t i;

    if (backend == NULL || *backend == NULL)
        return;

    for (i = 0; i < (*backend)->nsessions; i += 1)
        i_session_close(&(*backend)->sessions[i]);
    for (i = 0; i < (*backend)->count; i += 1)
        i_free_messages(&(*backend)->buddies[i]);
    heap_delete(backend, Backend);
}

bool_t cal_backend_xmpp_available(void)
{
    return cal_xmpp_available();
}

bool_t cal_backend_telegram_available(void)
{
    return cal_telegram_available();
}

bool_t cal_backend_whatsapp_available(void)
{
    return cal_whatsapp_available();
}

CalPairing *cal_backend_pairing_start(void)
{
    static uint32_t number = 0;
    CalPairing *pairing = heap_new0(CalPairing);
    char_t folder[1200];

    number += 1;
    bstd_sprintf(pairing->folder, sizeof(pairing->folder), "wa-%08x-%u",
                 (unsigned int)time(NULL), (unsigned int)number);
    pairing->state = ekCAL_LOGIN_WAITING;
    bstd_sprintf(pairing->note, sizeof(pairing->note), "%s", "Contacting WhatsApp...");
    pairing->whatsapp = cal_whatsapp_create();
    if (i_whatsapp_folder(pairing->folder, folder, sizeof(folder)) == FALSE
        || cal_whatsapp_connect(pairing->whatsapp, folder, TRUE) == FALSE)
    {
        pairing->state = ekCAL_LOGIN_FAILED;
        bstd_sprintf(pairing->note, sizeof(pairing->note), "%s", "The WhatsApp part of Phirap could not start.");
    }
    return pairing;
}

void cal_backend_pairing_poll(CalPairing *pairing)
{
    CalWhatsappEvent event;

    if (pairing == NULL)
        return;
    while (cal_whatsapp_pop_event(pairing->whatsapp, &event) == TRUE)
    {
        if (pairing->state == ekCAL_LOGIN_READY || pairing->state == ekCAL_LOGIN_FAILED)
        {
            cal_text_free(&event.body);
            continue;
        }
        if (event.type == ekCAL_WA_EVENT_CODE)
        {
            cal_text_free(&pairing->code);
            pairing->code = event.body;
            event.body = NULL;
            pairing->side = event.side;
            pairing->version += 1;
            pairing->state = ekCAL_LOGIN_CODE;
            pairing->note[0] = '\0';
        }
        else if (event.type == ekCAL_WA_EVENT_CONNECTION)
        {
            pairing->state = ekCAL_LOGIN_WAITING;
            bstd_sprintf(pairing->note, sizeof(pairing->note), "%s", event.text);
        }
        else if (event.type == ekCAL_WA_EVENT_READY)
        {
            pairing->state = ekCAL_LOGIN_READY;
            bstd_sprintf(pairing->note, sizeof(pairing->note), "%s", "Phone linked.");
            bstd_sprintf(pairing->jid, sizeof(pairing->jid), "%s", event.jid);
            bstd_sprintf(pairing->name, sizeof(pairing->name), "%s", event.name);
        }
        else if (event.type == ekCAL_WA_EVENT_FAILED)
        {
            pairing->state = ekCAL_LOGIN_FAILED;
            bstd_sprintf(pairing->note, sizeof(pairing->note), "%s", event.text);
        }
        cal_text_free(&event.body);
    }
}

void cal_backend_pairing_close(CalPairing **pairing, const bool_t keep)
{
    if (pairing == NULL || *pairing == NULL)
        return;
    if (keep == FALSE && (*pairing)->state == ekCAL_LOGIN_READY)
        cal_whatsapp_logout((*pairing)->whatsapp);
    cal_whatsapp_destroy(&(*pairing)->whatsapp);
    if (keep == FALSE)
        i_remove_whatsapp_folder((*pairing)->folder);
    cal_text_free(&(*pairing)->code);
    heap_delete(pairing, CalPairing);
}

bool_t cal_backend_test_connection(const char_t *jid, const char_t *password,
                                   const char_t *server)
{
    if (cal_backend_xmpp_available() == FALSE)
        return FALSE;
    return cal_xmpp_test_connection(jid, password, server);
}

bool_t cal_backend_photo_path(const char_t *handle, char_t *out, const uint32_t size)
{
    char_t dir[1024];
    uint32_t first = 2166136261u;
    uint32_t second = 5381u;
    const char_t *p;

    if (handle == NULL || handle[0] == '\0' || i_config_dir(dir, sizeof(dir)) == FALSE)
        return FALSE;
    for (p = handle; *p != '\0'; p += 1)
    {
        uint32_t c = (uint32_t)tolower((unsigned char)*p);

        first = (first ^ c) * 16777619u;
        second = second * 33u + c;
    }
#if defined(_WIN32)
    if (strlen(dir) + 40 > size)
        return FALSE;
    bstd_sprintf(out, size, "%s\\photos", dir);
    CAL_CREATE_DIR(out);
    bstd_sprintf(out, size, "%s\\photos\\%08x%08x", dir, first, second);
#else
    if (strlen(dir) + 40 > size)
        return FALSE;
    bstd_sprintf(out, size, "%s/photos", dir);
    CAL_CREATE_DIR(out);
    bstd_sprintf(out, size, "%s/photos/%08x%08x", dir, first, second);
#endif
    return TRUE;
}

bool_t cal_backend_telegram_configured(void)
{
    char_t api_id[32];
    char_t api_hash[64];

    i_baked_credentials(api_id, sizeof(api_id), api_hash, sizeof(api_hash));
    return api_id[0] != '\0' && api_hash[0] != '\0' ? TRUE : FALSE;
}

CalLogin *cal_backend_login_start(Backend *backend, const char_t *identity)
{
    char_t api_id[32];
    char_t api_hash[64];
    uint32_t i;

    if (backend == NULL || identity == NULL || identity[0] == '\0')
        return NULL;
    for (i = 0; i < backend->nsessions; i += 1)
    {
        Session *session = &backend->sessions[i];

        if (i_is_telegram(session->account.protocol) == TRUE
            && strcmp(session->account.jid, identity) == 0)
        {
            bool_t resume = session->wanted == TRUE || session->paused == TRUE ? TRUE : FALSE;

            i_session_stop(session);
            session->paused = resume;
        }
    }
    i_baked_credentials(api_id, sizeof(api_id), api_hash, sizeof(api_hash));
    return cal_telegram_login_start(identity, api_id, api_hash);
}

void cal_backend_login_resume(Backend *backend)
{
    uint32_t i;

    if (backend == NULL)
        return;
    for (i = 0; i < backend->nsessions; i += 1)
    {
        if (backend->sessions[i].paused == TRUE)
            i_session_connect(backend, &backend->sessions[i]);
    }
}

cal_login_state_t cal_backend_login_state(CalLogin *login, char_t *note, const uint32_t size)
{
    return cal_telegram_login_state(login, note, size);
}

bool_t cal_backend_login_send(CalLogin *login, const char_t *secret)
{
    return cal_telegram_login_send(login, secret);
}

void cal_backend_login_close(CalLogin **login)
{
    if (login != NULL && *login != NULL)
        cal_telegram_destroy(login);
}

uint32_t cal_backend_buddy_count(const Backend *backend)
{
    return backend != NULL ? backend->count : 0;
}

const CalBuddy *cal_backend_buddy(const Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->count)
        return NULL;
    return &backend->buddies[index];
}

cal_status_t cal_backend_buddy_status(const Backend *backend, const uint32_t index)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    const Session *session = buddy != NULL ? i_session(backend, buddy->account) : NULL;

    if (session == NULL || i_session_online(session) == FALSE)
        return ekCAL_OFFLINE;
    return buddy->status;
}

uint32_t cal_backend_buddy_account(const Backend *backend, const uint32_t index)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    const Session *session = buddy != NULL ? i_session(backend, buddy->account) : NULL;

    return session != NULL ? (uint32_t)(session - backend->sessions) : PHIRAP_MAX_ACCOUNTS;
}

bool_t cal_backend_add_buddy(Backend *backend, const uint32_t account, const char_t *name,
                             const char_t *handle)
{
    Session *session;
    bool_t telegram;
    bool_t whatsapp;
    char_t address[128];

    if (backend == NULL || account >= backend->nsessions || name == NULL || name[0] == '\0')
        return FALSE;
    if (handle == NULL || handle[0] == '\0')
        return FALSE;
    if (backend->count >= CAL_MAX_BUDDIES)
        return FALSE;
    session = &backend->sessions[account];
    whatsapp = i_is_whatsapp(session->account.protocol);
    if (whatsapp == TRUE && strchr(handle, '@') == NULL)
    {
        uint32_t n = 0;

        for (; *handle != '\0' && n < 20; handle += 1)
        {
            if (*handle >= '0' && *handle <= '9')
                address[n++] = *handle;
        }
        if (n < 7)
            return FALSE;
        bstd_sprintf(address + n, sizeof(address) - n, "%s", "@s.whatsapp.net");
        handle = address;
    }
    if (i_session_online(session) == FALSE
        || i_find_buddy(backend, session->id, handle) != PHIRAP_MAX_BUDDIES)
        return FALSE;

    telegram = i_is_telegram(session->account.protocol);
    if (telegram == TRUE)
    {
        if (cal_telegram_add_buddy(session->telegram, handle, name) == FALSE)
            return FALSE;
    }
    else if (whatsapp == FALSE && cal_xmpp_add_buddy(session->xmpp, handle, name) == FALSE)
    {
        return FALSE;
    }
    i_init_buddy(&backend->buddies[backend->count], session->id, name, handle, ekCAL_AVAILABLE,
                 whatsapp == TRUE ? "" : telegram == TRUE ? "Telegram chat" : "XMPP buddy");
    backend->count += 1;
    session->dirty = TRUE;
    return TRUE;
}

static void i_own_id(char_t *id, const uint32_t size)
{
    static uint32_t number = 0;

    number += 1;
    bstd_sprintf(id, size, "own-%lu-%u", (unsigned long)time(NULL), (unsigned)number);
}

bool_t cal_backend_send(Backend *backend, const uint32_t index, const char_t *text)
{
    const CalBuddy *buddy;
    const Session *session;
    CalMessage *message;
    char_t id[32];

    if (backend == NULL || index >= backend->count || text == NULL || text[0] == '\0')
        return FALSE;

    buddy = &backend->buddies[index];
    i_own_id(id, sizeof(id));
    session = i_session(backend, buddy->account);
    if (session == NULL || i_session_online(session) == FALSE || buddy->status == ekCAL_OFFLINE)
        return FALSE;

    if (i_is_telegram(session->account.protocol) == TRUE)
    {
        if (cal_telegram_send(session->telegram, buddy->handle, id, text) == FALSE)
            return FALSE;
    }
    else if (i_is_whatsapp(session->account.protocol) == TRUE)
    {
        if (cal_whatsapp_send(session->whatsapp, buddy->handle, id, text) == FALSE)
            return FALSE;
    }
    else if (cal_xmpp_otr_state(session->xmpp, buddy->handle) == ekCAL_OTR_ENDED
             || cal_xmpp_send(session->xmpp, buddy->handle, id, text) == FALSE)
    {
        return FALSE;
    }
    message = i_add_message(backend, index, TRUE, text, NULL);
    if (message != NULL)
    {
        bstd_sprintf(message->id, sizeof(message->id), "%s", id);
        if (i_is_telegram(session->account.protocol) == FALSE
            && i_is_whatsapp(session->account.protocol) == FALSE)
            message->receipt = PHIRAP_RECEIPT_SENT;
    }
    return TRUE;
}

bool_t cal_backend_writer(const Backend *backend, const uint32_t index, char_t *out, const uint32_t size)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);

    out[0] = '\0';
    if (buddy == NULL || buddy->writing == 0 || buddy->writing_until <= (uint64_t)time(NULL))
        return FALSE;
    bstd_sprintf(out, size, "%s %s", buddy->writer[0] != '\0' ? buddy->writer : buddy->name,
                 buddy->writing == 2 ? "is recording a voice message..." : "is writing...");
    return TRUE;
}

void cal_backend_writing(Backend *backend, const uint32_t index, const bool_t writing)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    const Session *session = buddy != NULL ? i_session(backend, buddy->account) : NULL;

    if (session == NULL || i_session_online(session) == FALSE || buddy->status == ekCAL_OFFLINE)
        return;
    if (i_is_telegram(session->account.protocol) == TRUE)
        cal_telegram_writing(session->telegram, buddy->handle, writing);
    else if (i_is_whatsapp(session->account.protocol) == TRUE)
        cal_whatsapp_writing(session->whatsapp, buddy->handle, writing);
    else
        cal_xmpp_writing(session->xmpp, buddy->handle, writing);
}

void cal_backend_attend(Backend *backend, const uint32_t index)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    uint32_t i;

    if (backend == NULL)
        return;
    for (i = 0; i < backend->nsessions; i += 1)
    {
        Session *session = &backend->sessions[i];
        const char_t *handle = buddy != NULL && buddy->account == session->id ? buddy->handle : "";
        uint32_t before;

        if (session->whatsapp == NULL)
            continue;
        if (cal_whatsapp_is_connected(session->whatsapp) == FALSE)
        {
            session->attended[0] = '\0';
            continue;
        }
        if (strcmp(session->attended, handle) == 0
            || cal_whatsapp_attend(session->whatsapp, handle) == FALSE)
            continue;
        before = i_find_buddy(backend, session->id, session->attended);
        if (before < PHIRAP_MAX_BUDDIES && backend->buddies[before].seen == ekCAL_SEEN_ONLINE)
        {
            backend->buddies[before].seen = ekCAL_SEEN_TIME;
            backend->buddies[before].last_seen = (uint64_t)time(NULL);
        }
        bstd_sprintf(session->attended, sizeof(session->attended), "%s", handle);
        if (handle[0] != '\0')
            cal_whatsapp_want_avatar(session->whatsapp, handle);
    }
}

bool_t cal_backend_otr_key(const Backend *backend, const uint32_t account, char_t key[CAL_OTR_KEY_SIZE])
{
    const Session *session;

    key[0] = '\0';
    if (backend == NULL || account >= backend->nsessions || cal_otr_available() == 0
        || cal_xmpp_available() == FALSE)
        return FALSE;
    session = &backend->sessions[account];
    if (i_is_telegram(session->account.protocol) == TRUE
        || i_is_whatsapp(session->account.protocol) == TRUE)
        return FALSE;
    if (session->xmpp != NULL)
        cal_xmpp_otr_key(session->xmpp, key);
    return TRUE;
}

cal_otr_state_t cal_backend_otr_state(const Backend *backend, const uint32_t index)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    const Session *session = buddy != NULL ? i_session(backend, buddy->account) : NULL;

    return session != NULL && session->xmpp != NULL ? cal_xmpp_otr_state(session->xmpp, buddy->handle)
                                                    : ekCAL_OTR_OFF;
}

bool_t cal_backend_otr_restart(Backend *backend, const uint32_t index, const bool_t encrypted)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    const Session *session = buddy != NULL ? i_session(backend, buddy->account) : NULL;

    return session != NULL && session->xmpp != NULL
               ? cal_xmpp_otr_restart(session->xmpp, buddy->handle, encrypted) : FALSE;
}

bool_t cal_backend_can_send_photo(const Backend *backend, const uint32_t index)
{
    const Session *session;

    if (backend == NULL || index >= backend->count)
        return FALSE;
    session = i_session(backend, backend->buddies[index].account);
    if (session == NULL)
        return FALSE;
    if (i_is_telegram(session->account.protocol) == TRUE
        || i_is_whatsapp(session->account.protocol) == TRUE)
        return TRUE;
    return cal_xmpp_can_send_files();
}

bool_t cal_backend_send_photo(Backend *backend, const uint32_t index, const char_t *path,
                              const uint32_t width, const uint32_t height, const char_t *caption)
{
    const CalBuddy *buddy;
    const Session *session;
    CalMessage *message;
    char_t id[32];
    char_t *text;

    if (cal_backend_can_send_photo(backend, index) == FALSE)
        return FALSE;
    buddy = &backend->buddies[index];
    session = i_session(backend, buddy->account);
    if (i_session_online(session) == FALSE)
        return FALSE;
    i_own_id(id, sizeof(id));
    if (i_is_whatsapp(session->account.protocol) == TRUE)
    {
        CalFile file;

        memset(&file, 0, sizeof(file));
        file.path = path;
        file.caption = caption;
        file.width = width;
        file.height = height;
        if (cal_whatsapp_send_file(session->whatsapp, buddy->handle, id, &file, TRUE) == FALSE)
            return FALSE;
    }
    else if (i_is_telegram(session->account.protocol) == FALSE)
    {
        uint64_t size = 0;

        if (bfile_lstat(path, NULL, &size, NULL, NULL) == FALSE || size == 0
            || cal_xmpp_send_file(session->xmpp, buddy->handle, id, path, size, caption) == FALSE)
            return FALSE;
    }
    else if (cal_telegram_send_photo(session->telegram, buddy->handle, id, path, width, height,
                                     caption) == FALSE)
    {
        return FALSE;
    }
    text = cal_text_format("%s%s%s", PHIRAP_PHOTO_LABEL, caption[0] != '\0' ? ": " : "", caption);
    message = i_add_message(backend, index, TRUE, text, NULL);
    cal_text_free(&text);
    if (message != NULL)
    {
        bstd_sprintf(message->id, sizeof(message->id), "%s", id);
        message->image = cal_text_copy(path);
        message->image_width = width;
        message->image_height = height;
    }
    return TRUE;
}

static const char_t *i_file_name(const char_t *path)
{
    const char_t *name = path;

    for (; *path != '\0'; path += 1)
    {
        if ((*path == '/' || *path == '\\') && path[1] != '\0')
            name = path + 1;
    }
    return name;
}

bool_t cal_backend_send_file(Backend *backend, const uint32_t index, const CalFile *file)
{
    const CalBuddy *buddy;
    const Session *session;
    CalMessage *message;
    char_t id[32];
    char_t *text;

    if (cal_backend_can_send_photo(backend, index) == FALSE)
        return FALSE;
    buddy = &backend->buddies[index];
    session = i_session(backend, buddy->account);
    i_own_id(id, sizeof(id));
    if (i_session_online(session) == FALSE)
        return FALSE;
    if (i_is_whatsapp(session->account.protocol) == TRUE)
    {
        if (cal_whatsapp_send_file(session->whatsapp, buddy->handle, id, file, FALSE) == FALSE)
            return FALSE;
    }
    else if (i_is_telegram(session->account.protocol) == FALSE)
    {
        if (cal_xmpp_send_file(session->xmpp, buddy->handle, id, file->path, file->size,
                               file->caption) == FALSE)
            return FALSE;
    }
    else if (cal_telegram_send_file(session->telegram, buddy->handle, id, file) == FALSE)
    {
        return FALSE;
    }
    text = cal_text_format("%s %s%s%s", file->video == TRUE ? "🎬 Video" : "📄 File",
                           i_file_name(file->path), file->caption[0] != '\0' ? ": " : "",
                           file->caption);
    message = i_add_message(backend, index, TRUE, text, NULL);
    cal_text_free(&text);
    if (message != NULL)
    {
        bstd_sprintf(message->id, sizeof(message->id), "%s", id);
        message->file = cal_text_copy(file->path);
        message->size = file->size;
        message->progress = 1;
    }
    return TRUE;
}

bool_t cal_backend_fetch_file(Backend *backend, const uint32_t index, const uint32_t message)
{
    const Session *session;
    CalMessage *found;

    if (cal_backend_can_send_photo(backend, index) == FALSE
        || message >= backend->buddies[index].message_count)
        return FALSE;
    found = &backend->buddies[index].messages[message];
    session = i_session(backend, backend->buddies[index].account);
    if (found->remote == NULL || found->remote[0] == '\0' || found->id[0] == '\0'
        || i_session_online(session) == FALSE)
        return FALSE;
    if (i_is_whatsapp(session->account.protocol) == TRUE)
    {
        if (cal_whatsapp_fetch_file(session->whatsapp, backend->buddies[index].handle, found->id,
                                    found->remote) == FALSE)
            return FALSE;
    }
    else if (i_is_telegram(session->account.protocol) == FALSE)
    {
        return FALSE;
    }
    else if (cal_telegram_fetch_file(session->telegram, backend->buddies[index].handle, found->id,
                                     found->remote) == FALSE)
    {
        return FALSE;
    }
    found->progress = 1;
    return TRUE;
}

bool_t cal_backend_sent_photo_path(char_t *path, const uint32_t size)
{
    static uint32_t number = 0;
    char_t dir[1024];

    if (i_config_dir(dir, sizeof(dir)) == FALSE || strlen(dir) + 64 > size)
        return FALSE;
    number += 1;
#if defined(_WIN32)
    bstd_sprintf(path, size, "%s\\photos", dir);
    CAL_CREATE_DIR(path);
    bstd_sprintf(path, size, "%s\\photos\\sent-%lu-%u.jpg", dir, (unsigned long)time(NULL),
                 (unsigned)number);
#else
    bstd_sprintf(path, size, "%s/photos", dir);
    CAL_CREATE_DIR(path);
    bstd_sprintf(path, size, "%s/photos/sent-%lu-%u.jpg", dir, (unsigned long)time(NULL),
                 (unsigned)number);
#endif
    return TRUE;
}

bool_t cal_backend_set_chat_size(Backend *backend, const uint32_t index, const uint32_t width,
                                 const uint32_t height)
{
    Session *session;

    if (backend == NULL || index >= backend->count)
        return FALSE;
    backend->buddies[index].chat_width = width;
    backend->buddies[index].chat_height = height;
    session = i_session(backend, backend->buddies[index].account);
    if (session != NULL)
        session->dirty = TRUE;
    return cal_backend_store(backend);
}

uint32_t cal_backend_message_count(const Backend *backend, const uint32_t index)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);
    return buddy != NULL ? buddy->message_count : 0;
}

const CalMessage *cal_backend_message(const Backend *backend, const uint32_t index,
                                      const uint32_t message)
{
    const CalBuddy *buddy = cal_backend_buddy(backend, index);

    if (buddy == NULL || message >= buddy->message_count)
        return NULL;

    return &buddy->messages[message];
}

const char_t *cal_backend_revoke_problem(const Backend *backend, const uint32_t index,
                                         const uint32_t number)
{
    const CalMessage *message = cal_backend_message(backend, index, number);
    const Session *session;

    if (message == NULL || message->own == FALSE)
        return "Only your own messages can be deleted for everyone.";
    session = i_session(backend, backend->buddies[index].account);
    if (session == NULL || (i_is_telegram(session->account.protocol) == FALSE
                            && i_is_whatsapp(session->account.protocol) == FALSE))
        return "This works only in Telegram and WhatsApp chats.";
    if (message->server == NULL || (unsigned char)message->server[0] <= ' ')
        return "This message cannot be deleted for everyone. It was not delivered yet, or it was sent "
               "before Phirap could do this. You can still delete it on your phone.";
    if (i_is_whatsapp(session->account.protocol) == TRUE
        && (uint64_t)time(NULL) > message->sent + CAL_REVOKE_SECONDS)
        return "WhatsApp allows this only for about two days after sending.";
    if (i_session_online(session) == FALSE)
        return "This account is not connected.";
    return NULL;
}

bool_t cal_backend_revoke(Backend *backend, const uint32_t index, const uint32_t number)
{
    const CalMessage *message;
    const CalBuddy *buddy;
    const Session *session;

    if (cal_backend_revoke_problem(backend, index, number) != NULL)
        return FALSE;
    buddy = &backend->buddies[index];
    message = &buddy->messages[number];
    session = i_session(backend, buddy->account);
    if (i_is_whatsapp(session->account.protocol) == TRUE)
        return cal_whatsapp_revoke(session->whatsapp, buddy->handle, message->id, message->server);
    return cal_telegram_revoke(session->telegram, buddy->handle, message->id, message->server);
}

bool_t cal_backend_delete_messages(Backend *backend, const uint32_t index, const uint32_t first,
                                   const uint32_t count)
{
    CalBuddy *buddy;
    Session *session;

    if (backend == NULL || index >= backend->count)
        return FALSE;
    buddy = &backend->buddies[index];
    if (count == 0 || first >= buddy->message_count || count > buddy->message_count - first)
        return FALSE;
    i_drop_messages(buddy, first, count);
    session = i_session(backend, buddy->account);
    if (session != NULL)
        session->dirty = TRUE;
    return cal_backend_store(backend);
}

bool_t cal_backend_set_status(Backend *backend, const cal_status_t status, const char_t *text)
{
    uint32_t i;

    if (backend == NULL)
        return FALSE;

    backend->status = status;
    if (text == NULL || text[0] == '\0')
        text = "No status message";
    if (text != backend->status_text)
        bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s", text);

    for (i = 0; i < backend->nsessions; i += 1)
    {
        Session *session = &backend->sessions[i];

        if (session->telegram != NULL)
            cal_telegram_set_status(session->telegram, status, backend->status_text);
        if (session->xmpp != NULL)
            cal_xmpp_set_status(session->xmpp, status, backend->status_text);
        session->dirty = TRUE;
    }
    return TRUE;
}

cal_status_t cal_backend_status(const Backend *backend)
{
    return backend != NULL ? backend->status : ekCAL_OFFLINE;
}

const char_t *cal_backend_status_text(const Backend *backend)
{
    return backend != NULL ? backend->status_text : "";
}

uint32_t cal_backend_account_count(const Backend *backend)
{
    return backend != NULL ? backend->nsessions : 0;
}

const CalAccount *cal_backend_account(const Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->nsessions)
        return NULL;
    return &backend->sessions[index].account;
}

cal_link_t cal_backend_account_link(const Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->nsessions || backend->sessions[index].wanted == FALSE)
        return ekCAL_LINK_OFF;
    return i_session_online(&backend->sessions[index]) == TRUE ? ekCAL_LINK_ONLINE
                                                               : ekCAL_LINK_CONNECTING;
}

const char_t *cal_backend_account_note(const Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->nsessions)
        return "";
    return backend->sessions[index].note;
}

bool_t cal_backend_account_connect(Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->nsessions)
        return FALSE;
    return i_session_connect(backend, &backend->sessions[index]);
}

void cal_backend_account_disconnect(Backend *backend, const uint32_t index)
{
    if (backend == NULL || index >= backend->nsessions)
        return;
    i_session_stop(&backend->sessions[index]);
    backend->sessions[index].paused = FALSE;
}

uint32_t cal_backend_account_add(Backend *backend, const CalAccount *account)
{
    AccountStore store;
    CalAccount copy;
    Session *session;

    if (backend == NULL || account == NULL || backend->nsessions >= PHIRAP_MAX_ACCOUNTS)
        return PHIRAP_MAX_ACCOUNTS;

    copy = *account;
    i_prepare_account(&copy, NULL);
    i_fill_store(backend, &store);
    i_unique_account_name(&store, account->name[0] != '\0' ? account : &copy,
                          PHIRAP_MAX_ACCOUNTS, copy.name, sizeof(copy.name));
    session = i_add_session(backend, &copy);
    if (session == NULL)
        return PHIRAP_MAX_ACCOUNTS;
    if (i_save_accounts(backend) == FALSE)
    {
        backend->nsessions -= 1;
        memset(session, 0, sizeof(*session));
        return PHIRAP_MAX_ACCOUNTS;
    }
    i_restore_session(backend, session, FALSE);
    session->dirty = TRUE;
    return backend->nsessions - 1;
}

bool_t cal_backend_account_update(Backend *backend, const uint32_t index,
                                  const CalAccount *account)
{
    AccountStore store;
    CalAccount before;
    CalAccount copy;
    CalAccount wanted;
    Session *session;

    if (backend == NULL || account == NULL || index >= backend->nsessions)
        return FALSE;

    session = &backend->sessions[index];
    before = session->account;
    copy = *account;
    i_prepare_account(&copy, NULL);
    wanted = copy;
    i_fill_store(backend, &store);
    i_unique_account_name(&store, &wanted, index, copy.name, sizeof(copy.name));

    session->account = copy;
    if (strcmp(backend->active, before.name) == 0)
        bstd_sprintf(backend->active, sizeof(backend->active), "%s", copy.name);
    if (i_save_accounts(backend) == FALSE)
    {
        session->account = before;
        return FALSE;
    }

    if (i_same_handle(before.jid, copy.jid) == FALSE
        || strcmp(i_protocol_name(before.protocol), i_protocol_name(copy.protocol)) != 0)
    {
        i_session_close(session);
        i_remove_buddies(backend, session->id);
    }
    else if (strcmp(before.name, copy.name) != 0)
    {
        char_t from[1200];
        char_t to[1200];

        if (i_state_path(from, sizeof(from), before.name, before.protocol) == TRUE
            && i_state_path(to, sizeof(to), copy.name, copy.protocol) == TRUE
            && i_file_exists(from) == TRUE && i_file_exists(to) == FALSE)
            bfile_rename(from, to, NULL);
    }
    if (i_is_whatsapp(before.protocol) == TRUE && strcmp(before.server, copy.server) != 0)
    {
        i_session_close(session);
        i_remove_whatsapp_folder(before.server);
    }
    session->dirty = TRUE;
    return TRUE;
}

bool_t cal_backend_account_delete(Backend *backend, const uint32_t index)
{
    AccountStore store;
    Session *session;
    uint32_t i;

    if (backend == NULL || index >= backend->nsessions)
        return FALSE;

    i_fill_store(backend, &store);
    for (i = index; i + 1 < store.count; i += 1)
        store.accounts[i] = store.accounts[i + 1];
    store.count -= 1;
    if (i_find_account(&store, store.active) == PHIRAP_MAX_ACCOUNTS)
        bstd_sprintf(store.active, sizeof(store.active), "%s",
                     store.count > 0 ? store.accounts[0].name : "");
    if (i_save_account_store(&store) == FALSE)
        return FALSE;

    session = &backend->sessions[index];
    if (session->dirty == TRUE)
        i_store_session(backend, session);
    if (i_is_whatsapp(session->account.protocol) == TRUE)
    {
        if (i_session_online(session) == TRUE)
            cal_whatsapp_logout(session->whatsapp);
        i_session_close(session);
        i_remove_whatsapp_folder(session->account.server);
    }
    i_session_close(session);
    i_remove_buddies(backend, session->id);
    for (i = index; i + 1 < backend->nsessions; i += 1)
        backend->sessions[i] = backend->sessions[i + 1];
    backend->nsessions -= 1;
    memset(&backend->sessions[backend->nsessions], 0, sizeof(Session));
    bstd_sprintf(backend->active, sizeof(backend->active), "%s", store.active);
    return TRUE;
}

bool_t cal_backend_poll(Backend *backend, CalEvent *event)
{
    uint32_t i;

    if (backend == NULL || event == NULL)
        return FALSE;

    for (i = 0; i < backend->nsessions; i += 1)
    {
        Session *session = &backend->sessions[i];

        if (session->telegram != NULL)
            i_poll_telegram_events(backend, session);
        if (session->whatsapp != NULL)
            i_poll_whatsapp_events(backend, session);
        if (session->xmpp != NULL)
            i_poll_xmpp_events(backend, session);
    }

    if (backend->event_head == backend->event_tail)
        return FALSE;

    *event = backend->events[backend->event_head];
    backend->event_head = (backend->event_head + 1) % CAL_MAX_PENDING;
    return TRUE;
}

bool_t cal_backend_store(Backend *backend)
{
    bool_t stored = TRUE;
    uint32_t i;

    if (backend == NULL)
        return FALSE;
    for (i = 0; i < backend->nsessions; i += 1)
    {
        Session *session = &backend->sessions[i];

        if (session->dirty == FALSE)
            continue;
        if (i_store_session(backend, session) == TRUE)
            session->dirty = FALSE;
        else
            stored = FALSE;
    }
    return stored;
}

static bool_t i_settings_path(char_t *out, const uint32_t size)
{
    char_t dir[1024];

    if (i_config_dir(dir, sizeof(dir)) == FALSE)
        return FALSE;
#if defined(_WIN32)
    bstd_sprintf(out, size, "%s\\settings.txt", dir);
#else
    bstd_sprintf(out, size, "%s/settings.txt", dir);
#endif
    return TRUE;
}

typedef struct _settings_t
{
    bool_t show_log;
    bool_t rich;
    uint32_t text_size;
    uint32_t theme;
    uint32_t spelling;
    bool_t tray;
    bool_t tabs;
    bool_t apps;
    bool_t writing;
    uint32_t column;
    uint32_t width[3];
    uint32_t height[3];
} Settings;

static void i_read_settings(Settings *settings)
{
    char_t path[1200];
    char_t line[128];
    FILE *file;

    memset(settings, 0, sizeof(*settings));
    settings->show_log = FALSE;
    settings->rich = TRUE;
    settings->spelling = 3;
    settings->tray = TRUE;
    settings->apps = TRUE;
    settings->tabs = TRUE;
    settings->column = ekCAL_COLUMN_CHAT;
    if (i_settings_path(path, sizeof(path)) == FALSE)
        return;
    file = fopen(path, "rb");
    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL)
    {
        unsigned int width = 0;
        unsigned int height = 0;

        if (sscanf(line, "main_window=%ux%u", &width, &height) == 2)
        {
            settings->width[ekCAL_WINDOW_MAIN] = width;
            settings->height[ekCAL_WINDOW_MAIN] = height;
        }
        else if (sscanf(line, "chat_window=%ux%u", &width, &height) == 2)
        {
            settings->width[ekCAL_WINDOW_CHAT] = width;
            settings->height[ekCAL_WINDOW_CHAT] = height;
        }
        else if (sscanf(line, "tabs_window=%ux%u", &width, &height) == 2)
        {
            settings->width[ekCAL_WINDOW_TABS] = width;
            settings->height[ekCAL_WINDOW_TABS] = height;
        }
        else if (strncmp(line, "column=", 7) == 0 && line[7] >= '0' && line[7] <= '4')
            settings->column = (uint32_t)(line[7] - '0');
        else if (strncmp(line, "tabs=", 5) == 0)
            settings->tabs = line[5] == '0' ? FALSE : TRUE;
        else if (strncmp(line, "show_log=", 9) == 0)
            settings->show_log = line[9] == '0' ? FALSE : TRUE;
        else if (strncmp(line, "apps=", 5) == 0)
            settings->apps = line[5] == '0' ? FALSE : TRUE;
        else if (strncmp(line, "writing=", 8) == 0)
            settings->writing = line[8] == '1' ? TRUE : FALSE;
        else if (strncmp(line, "tray=", 5) == 0)
            settings->tray = line[5] == '0' ? FALSE : TRUE;
        else if (strncmp(line, "rich=", 5) == 0)
            settings->rich = line[5] == '0' ? FALSE : TRUE;
        else if (strncmp(line, "text_size=", 10) == 0 && line[10] >= '0' && line[10] <= '3')
            settings->text_size = (uint32_t)(line[10] - '0');
        else if (strncmp(line, "theme=", 6) == 0 && line[6] >= '0' && line[6] <= '2')
            settings->theme = (uint32_t)(line[6] - '0');
        else if (strncmp(line, "spelling=", 9) == 0 && line[9] >= '0' && line[9] <= '7')
            settings->spelling = (uint32_t)(line[9] - '0');
    }
    fclose(file);
}

static bool_t i_write_settings(const Settings *settings)
{
    char_t path[1200];
    FILE *file;
    int written;

    if (i_settings_path(path, sizeof(path)) == FALSE)
        return FALSE;
    file = fopen(path, "wb");
    if (file == NULL)
        return FALSE;
    written = fprintf(file, "show_log=%d\ntext_size=%u\nrich=%d\ntheme=%u\nspelling=%u\ntray=%d\ntabs=%d\n"
                      "column=%u\napps=%d\nwriting=%d\n"
                      "main_window=%ux%u\nchat_window=%ux%u\ntabs_window=%ux%u\n",
                      settings->show_log == TRUE ? 1 : 0, (unsigned int)settings->text_size,
                      settings->rich == TRUE ? 1 : 0, (unsigned int)settings->theme,
                      (unsigned int)settings->spelling, settings->tray == TRUE ? 1 : 0,
                      settings->tabs == TRUE ? 1 : 0, (unsigned int)settings->column,
                      settings->apps == TRUE ? 1 : 0, settings->writing == TRUE ? 1 : 0,
                      (unsigned int)settings->width[ekCAL_WINDOW_MAIN],
                      (unsigned int)settings->height[ekCAL_WINDOW_MAIN],
                      (unsigned int)settings->width[ekCAL_WINDOW_CHAT],
                      (unsigned int)settings->height[ekCAL_WINDOW_CHAT],
                      (unsigned int)settings->width[ekCAL_WINDOW_TABS],
                      (unsigned int)settings->height[ekCAL_WINDOW_TABS]);
    if (fclose(file) != 0 || written < 0)
        return FALSE;
    return TRUE;
}

bool_t cal_settings_show_log(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.show_log;
}

bool_t cal_settings_set_show_log(const bool_t show)
{
    Settings settings;

    i_read_settings(&settings);
    settings.show_log = show;
    return i_write_settings(&settings);
}

uint32_t cal_settings_text_size(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.text_size;
}

bool_t cal_settings_set_text_size(const uint32_t size)
{
    Settings settings;

    i_read_settings(&settings);
    settings.text_size = size;
    return i_write_settings(&settings);
}

bool_t cal_settings_rich(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.rich;
}

bool_t cal_settings_set_rich(const bool_t rich)
{
    Settings settings;

    i_read_settings(&settings);
    settings.rich = rich;
    return i_write_settings(&settings);
}

bool_t cal_settings_apps(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.apps;
}

bool_t cal_settings_set_apps(const bool_t apps)
{
    Settings settings;

    i_read_settings(&settings);
    settings.apps = apps;
    return i_write_settings(&settings);
}

bool_t cal_settings_writing(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.writing;
}

bool_t cal_settings_set_writing(const bool_t writing)
{
    Settings settings;

    i_read_settings(&settings);
    settings.writing = writing;
    return i_write_settings(&settings);
}

bool_t cal_settings_tray(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.tray;
}

bool_t cal_settings_set_tray(const bool_t tray)
{
    Settings settings;

    i_read_settings(&settings);
    settings.tray = tray;
    return i_write_settings(&settings);
}

uint32_t cal_settings_column(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.column;
}

bool_t cal_settings_set_column(const uint32_t column)
{
    Settings settings;

    i_read_settings(&settings);
    settings.column = column <= ekCAL_COLUMN_ACCOUNT ? column : ekCAL_COLUMN_NONE;
    return i_write_settings(&settings);
}

bool_t cal_settings_tabs(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.tabs;
}

bool_t cal_settings_set_tabs(const bool_t tabs)
{
    Settings settings;

    i_read_settings(&settings);
    settings.tabs = tabs;
    return i_write_settings(&settings);
}

uint32_t cal_settings_spelling(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.spelling;
}

bool_t cal_settings_set_spelling(const uint32_t languages)
{
    Settings settings;

    i_read_settings(&settings);
    settings.spelling = languages & 7;
    return i_write_settings(&settings);
}

uint32_t cal_settings_theme(void)
{
    Settings settings;

    i_read_settings(&settings);
    return settings.theme;
}

bool_t cal_settings_set_theme(const uint32_t theme)
{
    Settings settings;

    i_read_settings(&settings);
    settings.theme = theme;
    return i_write_settings(&settings);
}

bool_t cal_settings_window_size(const cal_window_t window, uint32_t *width, uint32_t *height)
{
    Settings settings;

    i_read_settings(&settings);
    *width = settings.width[window];
    *height = settings.height[window];
    return *width >= 200 && *width <= 10000 && *height >= 200 && *height <= 10000 ? TRUE : FALSE;
}

bool_t cal_settings_set_window_size(const cal_window_t window, const uint32_t width, const uint32_t height)
{
    Settings settings;

    i_read_settings(&settings);
    settings.width[window] = width;
    settings.height[window] = height;
    return i_write_settings(&settings);
}
