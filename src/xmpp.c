#include "xmpp.h"
#include "text.h"
#include "upload.h"

#include <nappgui.h>
#include <core/core.h>
#include <osbs/osbsall.h>
#include <sewer/bstd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAL_XMPP_CHAT_STATES "http://jabber.org/protocol/chatstates"
#define CAL_XMPP_RECEIPTS "urn:xmpp:receipts"
#define CAL_XMPP_MARKERS "urn:xmpp:chat-markers:0"
#define CAL_XMPP_CARBONS "urn:xmpp:carbons:2"
#define CAL_XMPP_HINTS "urn:xmpp:hints"
#define CAL_XMPP_DISCO_INFO "http://jabber.org/protocol/disco#info"
#define CAL_XMPP_DISCO_ITEMS "http://jabber.org/protocol/disco#items"
#define CAL_XMPP_UPLOAD "urn:xmpp:http:upload:0"
#define CAL_UPLOAD_ID "phirap-up-"
#define CAL_UPLOAD_ITEMS_ID "phirap-up-items"
#define CAL_UPLOAD_INFO_ID "phirap-up-info"
#define CAL_XMPP_UPLOADS 8
#define CAL_UPLOAD_TICK 50
#define CAL_UPLOAD_TICKS(seconds) ((seconds) * 1000 / CAL_UPLOAD_TICK)
#define CAL_XMPP_SERVICES 32

#if PHIRAP_HAVE_XMPP
#include <strophe.h>
#define CAL_ROSTER_ID "phirap-roster"
#endif

#if PHIRAP_HAVE_XMPP
typedef enum _xmpp_upload_state_t
{
    ekUPLOAD_FREE = 0,
    ekUPLOAD_NEW,
    ekUPLOAD_ASKED,
    ekUPLOAD_READY,
    ekUPLOAD_RUNNING,
    ekUPLOAD_DONE,
    ekUPLOAD_BROKEN
} xmpp_upload_state_t;

typedef struct _xmpp_upload_t
{
    xmpp_upload_state_t state;
    XmppBackend *backend;
    char_t jid[128];
    char_t id[32];
    char_t slot[32];
    char_t error[160];
    char_t *path;
    char_t *caption;
    char_t *put;
    char_t *get;
    char_t *headers;
    File *file;
    uint64_t size;
    uint64_t position;
    uint32_t waited;
    uint32_t percent;
    uint32_t shown;
} XmppUpload;

typedef struct _xmpp_secret_t
{
    char_t jid[128];
    cal_otr_state_t state;
    bool_t online;
} XmppSecret;
#endif

struct _xmpp_backend_t
{
    Mutex *mutex;
    CalXmppEvent events[CAL_XMPP_MAX_EVENTS];
    uint32_t event_head;
    uint32_t event_tail;
    CalXmppOut outgoing[CAL_XMPP_MAX_OUT];
    uint32_t out_head;
    uint32_t out_tail;
    char_t jid[128];
    char_t password[128];
    char_t server[128];
    char_t otr_folder[1100];
    char_t status_text[128];
    cal_status_t status;
#if PHIRAP_HAVE_XMPP
    Thread *thread;
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    CalXmppPhoto photos[CAL_XMPP_MAX_PHOTOS];
    uint32_t photo_count;
    XmppUpload uploads[CAL_XMPP_UPLOADS];
    uint32_t upload_number;
    Thread *upload_thread;
    bool_t upload_stop;
    char_t domain[128];
    char_t service[128];
    uint64_t service_limit;
    char_t asked[CAL_XMPP_SERVICES][128];
    uint32_t asked_count;
    CalOtr *otr;
    char_t otr_jid[128];
    bool_t otr_ending;
    char_t otr_key[CAL_OTR_KEY_SIZE];
    XmppSecret *secrets;
    uint32_t secret_count;
    bool_t running;
    bool_t connected;
#endif
};

static void i_clear_queues(XmppBackend *backend)
{
    bmutex_lock(backend->mutex);
    while (backend->event_head != backend->event_tail)
    {
        cal_text_free(&backend->events[backend->event_head].body);
        backend->event_head = (backend->event_head + 1) % CAL_XMPP_MAX_EVENTS;
    }
    while (backend->out_head != backend->out_tail)
    {
        cal_text_free(&backend->outgoing[backend->out_head].body);
        backend->out_head = (backend->out_head + 1) % CAL_XMPP_MAX_OUT;
    }
    backend->event_head = 0;
    backend->event_tail = 0;
    backend->out_head = 0;
    backend->out_tail = 0;
    bmutex_unlock(backend->mutex);
}

static bool_t i_push_event(XmppBackend *backend, const CalXmppEvent *event)
{
    bool_t pushed = FALSE;

    bmutex_lock(backend->mutex);
    if ((backend->event_tail + 1) % CAL_XMPP_MAX_EVENTS != backend->event_head)
    {
        backend->events[backend->event_tail] = *event;
        backend->event_tail = (backend->event_tail + 1) % CAL_XMPP_MAX_EVENTS;
        pushed = TRUE;
    }
    bmutex_unlock(backend->mutex);

    return pushed;
}

bool_t cal_xmpp_pop_event(XmppBackend *backend, CalXmppEvent *event)
{
    bool_t popped = FALSE;

    if (backend == NULL || event == NULL)
        return FALSE;

    bmutex_lock(backend->mutex);
    if (backend->event_head != backend->event_tail)
    {
        *event = backend->events[backend->event_head];
        backend->event_head = (backend->event_head + 1) % CAL_XMPP_MAX_EVENTS;
        popped = TRUE;
    }
    bmutex_unlock(backend->mutex);

    return popped;
}

static bool_t i_push_out(XmppBackend *backend, const CalXmppOut *item)
{
    bool_t pushed = FALSE;

    bmutex_lock(backend->mutex);
    if ((backend->out_tail + 1) % CAL_XMPP_MAX_OUT != backend->out_head)
    {
        backend->outgoing[backend->out_tail] = *item;
        backend->out_tail = (backend->out_tail + 1) % CAL_XMPP_MAX_OUT;
        pushed = TRUE;
    }
    bmutex_unlock(backend->mutex);

    return pushed;
}

static bool_t i_pop_out(XmppBackend *backend, CalXmppOut *item)
{
    bool_t popped = FALSE;

    bmutex_lock(backend->mutex);
    if (backend->out_head != backend->out_tail)
    {
        *item = backend->outgoing[backend->out_head];
        backend->out_head = (backend->out_head + 1) % CAL_XMPP_MAX_OUT;
        popped = TRUE;
    }
    bmutex_unlock(backend->mutex);

    return popped;
}

static void i_connection_event(XmppBackend *backend, const char_t *text)
{
    CalXmppEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_XMPP_EVENT_CONNECTION;
    bstd_sprintf(event.text, sizeof(event.text), "%s", text != NULL ? text : "XMPP connection changed");
    i_push_event(backend, &event);
}

#if PHIRAP_HAVE_XMPP
static Mutex *i_xmpp_lib_mutex = NULL;
static uint32_t i_xmpp_lib_users = 0;

static Mutex *i_xmpp_lib_mutex_get(void)
{
    if (i_xmpp_lib_mutex == NULL)
        i_xmpp_lib_mutex = bmutex_create();
    return i_xmpp_lib_mutex;
}

static void i_xmpp_lib_init(void)
{
    Mutex *mutex = i_xmpp_lib_mutex_get();

    bmutex_lock(mutex);
    if (i_xmpp_lib_users == 0)
        xmpp_initialize();
    cal_otr_init();
    i_xmpp_lib_users += 1;
    bmutex_unlock(mutex);
}

static void i_xmpp_lib_done(void)
{
    Mutex *mutex = i_xmpp_lib_mutex_get();

    bmutex_lock(mutex);
    if (i_xmpp_lib_users > 0)
        i_xmpp_lib_users -= 1;
    if (i_xmpp_lib_users == 0)
        xmpp_shutdown();
    bmutex_unlock(mutex);
}
#endif

XmppBackend *cal_xmpp_create(void)
{
    XmppBackend *backend = heap_new0(XmppBackend);

    backend->mutex = bmutex_create();
#if PHIRAP_HAVE_XMPP
    i_xmpp_lib_mutex_get();
#endif
    backend->status = ekCAL_AVAILABLE;
    bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s", "Available");
    return backend;
}

#if PHIRAP_HAVE_XMPP

static void i_stop_thread(XmppBackend *backend)
{
    if (backend->thread == NULL)
        return;

    bmutex_lock(backend->mutex);
    backend->running = FALSE;
    bmutex_unlock(backend->mutex);

    bthread_wait(backend->thread);
    bthread_close(&backend->thread);
}

static xmpp_stanza_t *i_text_child(xmpp_ctx_t *ctx, xmpp_stanza_t *parent,
                                   const char_t *name, const char_t *text)
{
    xmpp_stanza_t *child;
    xmpp_stanza_t *content;

    if (text == NULL || text[0] == '\0')
        return NULL;

    child = xmpp_stanza_new(ctx);
    if (child == NULL)
        return NULL;
    xmpp_stanza_set_name(child, name);
    content = xmpp_stanza_new(ctx);
    if (content != NULL)
    {
        xmpp_stanza_set_text(content, text);
        xmpp_stanza_add_child(child, content);
        xmpp_stanza_release(content);
    }
    xmpp_stanza_add_child(parent, child);
    return child;
}

static void i_send_presence(XmppBackend *backend, const cal_status_t status, const char_t *text)
{
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    xmpp_stanza_t *presence;

    bmutex_lock(backend->mutex);
    ctx = backend->ctx;
    conn = backend->conn;
    bmutex_unlock(backend->mutex);

    if (ctx == NULL || conn == NULL)
        return;

    presence = xmpp_presence_new(ctx);
    if (presence == NULL)
        return;

    if (status == ekCAL_OFFLINE)
        xmpp_stanza_set_attribute(presence, "type", "unavailable");
    else if (status == ekCAL_AWAY)
        i_text_child(ctx, presence, "show", "away");
    else if (status == ekCAL_BUSY)
        i_text_child(ctx, presence, "show", "dnd");

    i_text_child(ctx, presence, "status", text);
    xmpp_send(conn, presence);
    xmpp_stanza_release(presence);
}

static void i_request_roster(XmppBackend *backend)
{
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    xmpp_stanza_t *iq;
    xmpp_stanza_t *query;

    bmutex_lock(backend->mutex);
    ctx = backend->ctx;
    conn = backend->conn;
    bmutex_unlock(backend->mutex);

    if (ctx == NULL || conn == NULL)
        return;

    iq = xmpp_iq_new(ctx, "get", CAL_ROSTER_ID);
    if (iq == NULL)
        return;

    query = xmpp_stanza_new(ctx);
    if (query != NULL)
    {
        xmpp_stanza_set_name(query, "query");
        xmpp_stanza_set_attribute(query, "xmlns", XMPP_NS_ROSTER);
        xmpp_stanza_add_child(iq, query);
    }

    xmpp_send(conn, iq);
    xmpp_stanza_release(iq);
}

static void i_send_roster_add(XmppBackend *backend, const char_t *jid, const char_t *name)
{
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    xmpp_stanza_t *iq;
    xmpp_stanza_t *query;
    xmpp_stanza_t *item;
    xmpp_stanza_t *subscribe;

    bmutex_lock(backend->mutex);
    ctx = backend->ctx;
    conn = backend->conn;
    bmutex_unlock(backend->mutex);

    if (ctx == NULL || conn == NULL || jid == NULL || jid[0] == '\0')
        return;

    iq = xmpp_iq_new(ctx, "set", "phirap-add");
    if (iq != NULL)
    {
        query = xmpp_stanza_new(ctx);
        if (query != NULL)
        {
            xmpp_stanza_set_name(query, "query");
            xmpp_stanza_set_attribute(query, "xmlns", XMPP_NS_ROSTER);
            item = xmpp_stanza_new(ctx);
            if (item != NULL)
            {
                xmpp_stanza_set_name(item, "item");
                xmpp_stanza_set_attribute(item, "jid", jid);
                if (name != NULL && name[0] != '\0')
                    xmpp_stanza_set_attribute(item, "name", name);
                xmpp_stanza_add_child(query, item);
            }
            xmpp_stanza_add_child(iq, query);
        }
        xmpp_send(conn, iq);
        xmpp_stanza_release(iq);
    }

    subscribe = xmpp_presence_new(ctx);
    if (subscribe != NULL)
    {
        xmpp_stanza_set_attribute(subscribe, "to", jid);
        xmpp_stanza_set_attribute(subscribe, "type", "subscribe");
        xmpp_send(conn, subscribe);
        xmpp_stanza_release(subscribe);
    }
}

static int i_out_handler(xmpp_ctx_t *ctx, void *userdata);

static int i_stop_handler(xmpp_ctx_t *ctx, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    bool_t stop;
    bool_t connected;

    bmutex_lock(backend->mutex);
    stop = backend->running == FALSE;
    connected = backend->connected;
    bmutex_unlock(backend->mutex);

    if (stop == TRUE && connected == TRUE && backend->otr != NULL && backend->otr_ending == FALSE)
    {
        backend->otr_ending = TRUE;
        i_out_handler(ctx, backend);
        cal_otr_stop_all(backend->otr);
        return 1;
    }
    if (stop == TRUE)
    {
        xmpp_stop(ctx);
        return 0;
    }
    return 1;
}

static void i_add_empty(xmpp_ctx_t *ctx, xmpp_stanza_t *message, const char_t *name, const char_t *space)
{
    xmpp_stanza_t *child = xmpp_stanza_new(ctx);

    if (child == NULL)
        return;
    xmpp_stanza_set_name(child, name);
    xmpp_stanza_set_ns(child, space);
    xmpp_stanza_add_child(message, child);
    xmpp_stanza_release(child);
}

static void i_want_receipt(xmpp_ctx_t *ctx, xmpp_stanza_t *message)
{
    i_add_empty(ctx, message, "request", CAL_XMPP_RECEIPTS);
    i_add_empty(ctx, message, "markable", CAL_XMPP_MARKERS);
}

static void i_add_chat_state(xmpp_ctx_t *ctx, xmpp_stanza_t *message, const char_t *state)
{
    xmpp_stanza_t *child = xmpp_stanza_new(ctx);

    if (child == NULL)
        return;
    xmpp_stanza_set_name(child, state);
    xmpp_stanza_set_ns(child, CAL_XMPP_CHAT_STATES);
    xmpp_stanza_add_child(message, child);
    xmpp_stanza_release(child);
}

static void i_add_otr_hints(xmpp_ctx_t *ctx, xmpp_stanza_t *message)
{
    i_add_empty(ctx, message, "private", CAL_XMPP_CARBONS);
    i_add_empty(ctx, message, "no-copy", CAL_XMPP_HINTS);
    i_add_empty(ctx, message, "no-permanent-store", CAL_XMPP_HINTS);
}

static void i_otr_event(XmppBackend *backend, const char_t *jid, const char_t *id, const char_t *text)
{
    CalXmppEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_XMPP_EVENT_OTR;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", jid);
    bstd_sprintf(event.id, sizeof(event.id), "%s", id);
    bstd_sprintf(event.text, sizeof(event.text), "%s", text);
    i_push_event(backend, &event);
}

static void i_OnOtrSend(void *data, const char *jid, const char *text)
{
    XmppBackend *backend = (XmppBackend *)data;
    xmpp_stanza_t *message;
    bool_t connected;

    bmutex_lock(backend->mutex);
    connected = backend->connected;
    bmutex_unlock(backend->mutex);
    if (connected == FALSE)
        return;
    message = xmpp_message_new(backend->ctx, "chat", jid, NULL);
    if (message == NULL)
        return;
    xmpp_message_set_body(message, text);
    i_add_otr_hints(backend->ctx, message);
    xmpp_send(backend->conn, message);
    xmpp_stanza_release(message);
}

static void i_OnOtrNote(void *data, const char *jid, const char *text)
{
    i_otr_event((XmppBackend *)data, jid, "", text);
}

static XmppSecret *i_secret(XmppBackend *backend, const char *jid)
{
    uint32_t i;

    for (i = 0; i < backend->secret_count; i += 1)
    {
        if (cal_otr_same_address(backend->secrets[i].jid, jid) != 0)
            return &backend->secrets[i];
    }
    {
        XmppSecret *larger = (XmppSecret *)realloc(backend->secrets, (i + 1) * sizeof(XmppSecret));

        if (larger == NULL)
            return NULL;
        backend->secrets = larger;
        backend->secret_count += 1;
        memset(&larger[i], 0, sizeof(XmppSecret));
        bstd_sprintf(larger[i].jid, sizeof(larger[i].jid), "%s", jid);
        return &larger[i];
    }
}

static void i_otr_presence(XmppBackend *backend, const char_t *jid, const bool_t online)
{
    XmppSecret *secret;
    bool_t arrived = FALSE;

    if (backend->otr == NULL || cal_otr_is_known(backend->otr, jid) == 0)
        return;
    bmutex_lock(backend->mutex);
    secret = i_secret(backend, jid);
    if (secret != NULL)
    {
        arrived = online == TRUE && secret->online == FALSE ? TRUE : FALSE;
        secret->online = online;
    }
    bmutex_unlock(backend->mutex);
    if (arrived == TRUE)
        cal_otr_start(backend->otr, jid);
}

static void i_OnOtrChanged(void *data, const char *jid, const cal_otr_state_t state)
{
    XmppBackend *backend = (XmppBackend *)data;
    XmppSecret *secret;

    bmutex_lock(backend->mutex);
    secret = i_secret(backend, jid);
    if (secret != NULL)
        secret->state = state;
    bmutex_unlock(backend->mutex);
    i_otr_event(backend, jid, "",
                state == ekCAL_OTR_ON ? "Messages are now encrypted (OTR)"
                : state == ekCAL_OTR_ENDED ? "The contact has ended the encryption"
                                           : "Messages are no longer encrypted");
}

static void i_close_otr(XmppBackend *backend)
{
    cal_otr_destroy(&backend->otr);
    bmutex_lock(backend->mutex);
    free(backend->secrets);
    backend->secrets = NULL;
    backend->secret_count = 0;
    backend->otr_key[0] = '\0';
    bmutex_unlock(backend->mutex);
}

static void i_open_otr(XmppBackend *backend, const char_t *jid)
{
    CalOtrCalls calls;
    char_t key[CAL_OTR_KEY_SIZE];
    uint32_t i;

    backend->otr_ending = FALSE;
    bmutex_lock(backend->mutex);
    for (i = 0; i < backend->secret_count; i += 1)
        backend->secrets[i].online = FALSE;
    bmutex_unlock(backend->mutex);
    if (backend->otr != NULL && cal_otr_same_address(backend->otr_jid, jid) != 0)
        return;
    i_close_otr(backend);
    calls.data = backend;
    calls.send = i_OnOtrSend;
    calls.note = i_OnOtrNote;
    calls.changed = i_OnOtrChanged;
    bstd_sprintf(backend->otr_jid, sizeof(backend->otr_jid), "%s", jid);
    backend->otr = cal_otr_create(jid, backend->otr_folder, &calls);
    if (backend->otr == NULL)
        return;
    cal_otr_own_key(backend->otr, key);
    bmutex_lock(backend->mutex);
    bstd_sprintf(backend->otr_key, sizeof(backend->otr_key), "%s", key);
    bmutex_unlock(backend->mutex);
}

static void i_send_text(XmppBackend *backend, const CalXmppOut *item)
{
    xmpp_ctx_t *ctx = backend->ctx;
    char_t *wire = backend->otr != NULL ? cal_otr_sending(backend->otr, item->jid, item->body)
                                        : cal_text_copy(item->body);
    xmpp_stanza_t *message = wire != NULL ? xmpp_message_new(ctx, "chat", item->jid, item->name) : NULL;

    if (message != NULL)
    {
        xmpp_message_set_body(message, wire);
        i_want_receipt(ctx, message);
        i_add_chat_state(ctx, message, "active");
        if (backend->otr != NULL && cal_otr_is_message(wire) != 0)
            i_add_otr_hints(ctx, message);
        xmpp_send(backend->conn, message);
        xmpp_stanza_release(message);
    }
    else
    {
        i_otr_event(backend, item->jid, item->name, "Your last message could not be encrypted and was NOT sent");
    }
    cal_text_free(&wire);
}

static int i_out_handler(xmpp_ctx_t *ctx, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    CalXmppOut item;
    bool_t connected;

    if (backend->otr != NULL)
        cal_otr_poll(backend->otr);
    while (i_pop_out(backend, &item) == TRUE)
    {
        bmutex_lock(backend->mutex);
        connected = backend->connected;
        bmutex_unlock(backend->mutex);

        if (connected == FALSE)
        {
            cal_text_free(&item.body);
            continue;
        }

        if (item.type == ekCAL_XMPP_OUT_MESSAGE)
        {
            i_send_text(backend, &item);
        }
        else if (item.type == ekCAL_XMPP_OUT_OTR_START)
        {
            if (backend->otr != NULL)
                cal_otr_start(backend->otr, item.jid);
        }
        else if (item.type == ekCAL_XMPP_OUT_OTR_STOP)
        {
            if (backend->otr != NULL)
                cal_otr_stop(backend->otr, item.jid);
        }
        else if (item.type == ekCAL_XMPP_OUT_STATE)
        {
            xmpp_stanza_t *message = xmpp_message_new(ctx, "chat", item.jid, NULL);

            if (message != NULL)
            {
                i_add_chat_state(ctx, message, item.text);
                xmpp_send(backend->conn, message);
                xmpp_stanza_release(message);
            }
        }
        else if (item.type == ekCAL_XMPP_OUT_PRESENCE)
        {
            i_send_presence(backend, item.status, item.text);
        }
        else if (item.type == ekCAL_XMPP_OUT_ADD)
        {
            i_send_roster_add(backend, item.jid, item.name);
        }
        cal_text_free(&item.body);
    }

    return 1;
}

static char_t *i_child_text(xmpp_ctx_t *ctx, xmpp_stanza_t *stanza, const char_t *name);

static const char_t *i_content_type(const char_t *path)
{
    static const char_t *types[][2] = {
        {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"png", "image/png"}, {"gif", "image/gif"},
        {"webp", "image/webp"}, {"heic", "image/heic"}, {"mp4", "video/mp4"}, {"m4v", "video/mp4"},
        {"mov", "video/quicktime"}, {"webm", "video/webm"}, {"mp3", "audio/mpeg"},
        {"ogg", "audio/ogg"}, {"oga", "audio/ogg"}, {"opus", "audio/ogg"}, {"m4a", "audio/mp4"},
        {"wav", "audio/wav"}, {"pdf", "application/pdf"}, {"txt", "text/plain"},
        {"zip", "application/zip"}};
    const char_t *ending = strrchr(path, '.');
    char_t lower[8];
    uint32_t i;

    if (ending == NULL || strlen(ending + 1) >= sizeof(lower))
        return "application/octet-stream";
    for (i = 0; ending[i + 1] != '\0'; i += 1)
        lower[i] = ending[i + 1] >= 'A' && ending[i + 1] <= 'Z' ? (char_t)(ending[i + 1] + 32)
                                                                : ending[i + 1];
    lower[i] = '\0';
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i += 1)
    {
        if (strcmp(lower, types[i][0]) == 0)
            return types[i][1];
    }
    return "application/octet-stream";
}

static const char_t *i_path_name(const char_t *path)
{
    const char_t *name = path;

    for (; *path != '\0'; path += 1)
    {
        if (*path == '/' || *path == '\\')
            name = path + 1;
    }
    return name;
}

static void i_upload_event(XmppBackend *backend, const XmppUpload *upload,
                           const cal_xmpp_event_type_t type, const char_t *text)
{
    CalXmppEvent event;

    memset(&event, 0, sizeof(event));
    event.type = type;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", upload->jid);
    bstd_sprintf(event.id, sizeof(event.id), "%s", upload->id);
    bstd_sprintf(event.text, sizeof(event.text), "%s", text);
    event.progress = upload->shown;
    i_push_event(backend, &event);
}

static void i_upload_free(XmppBackend *backend, XmppUpload *upload)
{
    bmutex_lock(backend->mutex);
    cal_text_free(&upload->path);
    cal_text_free(&upload->caption);
    cal_text_free(&upload->put);
    cal_text_free(&upload->get);
    cal_text_free(&upload->headers);
    memset(upload, 0, sizeof(*upload));
    bmutex_unlock(backend->mutex);
}

static void i_upload_failed(XmppBackend *backend, XmppUpload *upload, const char_t *text)
{
    i_upload_event(backend, upload, ekCAL_XMPP_EVENT_FILE_FAILED, text);
    i_upload_free(backend, upload);
}

static void i_set_upload_state(XmppBackend *backend, XmppUpload *upload, const xmpp_upload_state_t state)
{
    bmutex_lock(backend->mutex);
    upload->state = state;
    bmutex_unlock(backend->mutex);
}

static size_t i_upload_read(void *data, char *buffer, size_t size)
{
    XmppUpload *upload = (XmppUpload *)data;
    uint32_t length = 0;
    ferror_t error = ekFOK;

    if (size > 1048576)
        size = 1048576;
    if (bfile_read(upload->file, (byte_t *)buffer, (uint32_t)size, &length, &error) == FALSE)
        return upload->position == upload->size ? 0 : CAL_UPLOAD_READ_FAILED;
    upload->position += length;
    return (size_t)length;
}

static int i_upload_step(void *data, unsigned int percent)
{
    XmppUpload *upload = (XmppUpload *)data;
    bool_t stop;

    bmutex_lock(upload->backend->mutex);
    upload->percent = percent;
    stop = upload->backend->upload_stop;
    bmutex_unlock(upload->backend->mutex);
    return stop == TRUE ? 0 : 1;
}

static uint32_t i_upload_main(XmppUpload *upload)
{
    CalUpload request;
    char error[160];
    int done = 0;

    memset(&request, 0, sizeof(request));
    error[0] = '\0';
    upload->file = bfile_open(upload->path, ekREAD, NULL);
    if (upload->file != NULL)
    {
        request.url = upload->put;
        request.headers = upload->headers;
        request.size = upload->size;
        request.data = upload;
        request.read = i_upload_read;
        request.step = i_upload_step;
        done = cal_upload_run(&request, error, sizeof(error));
        bfile_close(&upload->file);
    }
    else
    {
        bstd_sprintf(error, sizeof(error), "%s", "The file could not be read.");
    }
    bstd_sprintf(upload->error, sizeof(upload->error), "%s", error);
    i_set_upload_state(upload->backend, upload, done != 0 ? ekUPLOAD_DONE : ekUPLOAD_BROKEN);
    return 0;
}

static void i_upload_join(XmppBackend *backend)
{
    if (backend->upload_thread == NULL)
        return;
    bthread_wait(backend->upload_thread);
    bthread_close(&backend->upload_thread);
}

static void i_send_query(xmpp_conn_t *conn, const char_t *to, const char_t *id, const char_t *space)
{
    xmpp_ctx_t *ctx = xmpp_conn_get_context(conn);
    xmpp_stanza_t *iq = xmpp_iq_new(ctx, "get", id);
    xmpp_stanza_t *query;

    if (iq == NULL)
        return;
    xmpp_stanza_set_to(iq, to);
    query = xmpp_stanza_new(ctx);
    if (query != NULL)
    {
        xmpp_stanza_set_name(query, "query");
        xmpp_stanza_set_ns(query, space);
        xmpp_stanza_add_child(iq, query);
        xmpp_stanza_release(query);
        xmpp_send(conn, iq);
    }
    xmpp_stanza_release(iq);
}

static void i_ask_service(XmppBackend *backend, xmpp_conn_t *conn, const char_t *jid)
{
    if (backend->asked_count == CAL_XMPP_SERVICES || strlen(jid) >= sizeof(backend->asked[0]))
        return;
    bstd_sprintf(backend->asked[backend->asked_count], sizeof(backend->asked[0]), "%s", jid);
    backend->asked_count += 1;
    i_send_query(conn, jid, CAL_UPLOAD_INFO_ID, CAL_XMPP_DISCO_INFO);
}

static void i_find_upload_service(XmppBackend *backend, xmpp_conn_t *conn)
{
    const char_t *domain;
    size_t length;

    backend->service[0] = '\0';
    backend->service_limit = 0;
    backend->asked_count = 0;
    bmutex_lock(backend->mutex);
    domain = strchr(backend->jid, '@');
    domain = domain != NULL ? domain + 1 : backend->jid;
    length = strcspn(domain, "/");
    memcpy(backend->domain, domain, length);
    backend->domain[length] = '\0';
    bmutex_unlock(backend->mutex);
    i_ask_service(backend, conn, backend->domain);
    i_send_query(conn, backend->domain, CAL_UPLOAD_ITEMS_ID, CAL_XMPP_DISCO_ITEMS);
}

static void i_read_upload_info(XmppBackend *backend, xmpp_ctx_t *ctx, xmpp_stanza_t *query,
                               const char_t *from)
{
    xmpp_stanza_t *child;
    uint64_t limit = 0;
    bool_t found = FALSE;

    for (child = xmpp_stanza_get_children(query); child != NULL; child = xmpp_stanza_get_next(child))
    {
        const char_t *name = xmpp_stanza_get_name(child);
        xmpp_stanza_t *field;

        if (name == NULL)
            continue;
        if (strcmp(name, "feature") == 0)
        {
            const char_t *feature = xmpp_stanza_get_attribute(child, "var");

            if (feature != NULL && strcmp(feature, CAL_XMPP_UPLOAD) == 0)
                found = TRUE;
            continue;
        }
        if (strcmp(name, "x") != 0)
            continue;
        for (field = xmpp_stanza_get_children(child); field != NULL; field = xmpp_stanza_get_next(field))
        {
            const char_t *variable = xmpp_stanza_get_attribute(field, "var");
            char_t *value;

            if (variable == NULL || strcmp(variable, "max-file-size") != 0)
                continue;
            value = i_child_text(ctx, field, "value");
            if (value != NULL)
                limit = (uint64_t)strtod(value, NULL);
            cal_text_free(&value);
        }
    }
    if (found == FALSE || backend->service[0] != '\0')
        return;
    bstd_sprintf(backend->service, sizeof(backend->service), "%s", from);
    backend->service_limit = limit;
}

static char_t *i_read_headers(xmpp_ctx_t *ctx, xmpp_stanza_t *put, const char_t *type)
{
    static const char_t *allowed[] = {"Authorization", "Cookie", "Expires"};
    char_t *headers = cal_text_format("Content-Type: %s\n", type);
    xmpp_stanza_t *child;

    for (child = xmpp_stanza_get_children(put); child != NULL; child = xmpp_stanza_get_next(child))
    {
        const char_t *tag = xmpp_stanza_get_name(child);
        const char_t *name = xmpp_stanza_get_attribute(child, "name");
        char_t *value;
        uint32_t i;

        if (tag == NULL || name == NULL || strcmp(tag, "header") != 0)
            continue;
        value = xmpp_stanza_get_text(child);
        for (i = 0; value != NULL && i < sizeof(allowed) / sizeof(allowed[0]); i += 1)
        {
            if (str_equ_nocase(name, allowed[i]) == TRUE && strpbrk(value, "\r\n") == NULL
                && headers != NULL)
            {
                char_t *longer = cal_text_format("%s%s: %s\n", headers, allowed[i], value);

                cal_text_free(&headers);
                headers = longer;
            }
        }
        if (value != NULL)
            xmpp_free(ctx, value);
    }
    return headers;
}

static void i_read_slot(XmppBackend *backend, xmpp_ctx_t *ctx, xmpp_stanza_t *stanza,
                        XmppUpload *upload)
{
    xmpp_stanza_t *slot = xmpp_stanza_get_child_by_name(stanza, "slot");
    xmpp_stanza_t *put = slot != NULL ? xmpp_stanza_get_child_by_name(slot, "put") : NULL;
    xmpp_stanza_t *get = slot != NULL ? xmpp_stanza_get_child_by_name(slot, "get") : NULL;
    const char_t *put_url = put != NULL ? xmpp_stanza_get_attribute(put, "url") : NULL;
    const char_t *get_url = get != NULL ? xmpp_stanza_get_attribute(get, "url") : NULL;

    if (put_url == NULL || get_url == NULL || strncmp(put_url, "https://", 8) != 0
        || strncmp(get_url, "https://", 8) != 0)
    {
        i_upload_failed(backend, upload, "Your XMPP server gave no safe address for the file.");
        return;
    }
    upload->put = cal_text_copy(put_url);
    upload->get = cal_text_copy(get_url);
    upload->headers = i_read_headers(ctx, put, i_content_type(upload->path));
    if (upload->put == NULL || upload->get == NULL || upload->headers == NULL)
        i_upload_failed(backend, upload, "Not enough memory to send the file.");
    else
        i_set_upload_state(backend, upload, ekUPLOAD_READY);
}

static bool_t i_upload_iq(XmppBackend *backend, xmpp_conn_t *conn, xmpp_stanza_t *stanza)
{
    xmpp_ctx_t *ctx = xmpp_conn_get_context(conn);
    const char_t *id = xmpp_stanza_get_id(stanza);
    const char_t *type = xmpp_stanza_get_type(stanza);
    const char_t *from = xmpp_stanza_get_from(stanza);
    const bool_t result = type != NULL && strcmp(type, "result") == 0 ? TRUE : FALSE;
    xmpp_stanza_t *query = xmpp_stanza_get_child_by_name(stanza, "query");
    uint32_t i;

    if (id == NULL || strncmp(id, CAL_UPLOAD_ID, strlen(CAL_UPLOAD_ID)) != 0)
        return FALSE;
    if (type == NULL || from == NULL || (result == FALSE && strcmp(type, "error") != 0))
        return TRUE;
    if (strcmp(id, CAL_UPLOAD_ITEMS_ID) == 0)
    {
        xmpp_stanza_t *item;

        if (result == FALSE || query == NULL || strcmp(from, backend->domain) != 0)
            return TRUE;
        for (item = xmpp_stanza_get_children(query); item != NULL; item = xmpp_stanza_get_next(item))
        {
            const char_t *jid = xmpp_stanza_get_attribute(item, "jid");

            if (jid != NULL && jid[0] != '\0')
                i_ask_service(backend, conn, jid);
        }
        return TRUE;
    }
    if (strcmp(id, CAL_UPLOAD_INFO_ID) == 0)
    {
        for (i = 0; result == TRUE && query != NULL && i < backend->asked_count; i += 1)
        {
            if (strcmp(backend->asked[i], from) == 0)
            {
                i_read_upload_info(backend, ctx, query, from);
                break;
            }
        }
        return TRUE;
    }
    if (strcmp(from, backend->service) != 0)
        return TRUE;
    for (i = 0; i < CAL_XMPP_UPLOADS; i += 1)
    {
        XmppUpload *upload = &backend->uploads[i];

        if (upload->state != ekUPLOAD_ASKED || strcmp(upload->slot, id) != 0)
            continue;
        if (result == TRUE)
        {
            i_read_slot(backend, ctx, stanza, upload);
        }
        else
        {
            xmpp_stanza_t *error = xmpp_stanza_get_child_by_name(stanza, "error");
            const bool_t large = error != NULL
                                         && xmpp_stanza_get_child_by_name(error, "file-too-large") != NULL
                                     ? TRUE : FALSE;

            i_upload_failed(backend, upload, large == TRUE
                                                 ? "The file is too large for your XMPP server."
                                                 : "Your XMPP server refused the file.");
        }
        break;
    }
    return TRUE;
}

static void i_ask_slot(XmppBackend *backend, XmppUpload *upload)
{
    xmpp_ctx_t *ctx = backend->ctx;
    xmpp_stanza_t *iq;
    xmpp_stanza_t *request;
    char_t size[32];

    backend->upload_number += 1;
    bstd_sprintf(upload->slot, sizeof(upload->slot), "%sslot-%u", CAL_UPLOAD_ID, backend->upload_number);
    bstd_sprintf(size, sizeof(size), "%.0f", (double)upload->size);
    iq = xmpp_iq_new(ctx, "get", upload->slot);
    request = xmpp_stanza_new(ctx);
    if (iq != NULL && request != NULL)
    {
        xmpp_stanza_set_to(iq, backend->service);
        xmpp_stanza_set_name(request, "request");
        xmpp_stanza_set_ns(request, CAL_XMPP_UPLOAD);
        xmpp_stanza_set_attribute(request, "filename", i_path_name(upload->path));
        xmpp_stanza_set_attribute(request, "size", size);
        xmpp_stanza_set_attribute(request, "content-type", i_content_type(upload->path));
        xmpp_stanza_add_child(iq, request);
        upload->waited = 0;
        i_set_upload_state(backend, upload, ekUPLOAD_ASKED);
        xmpp_send(backend->conn, iq);
    }
    if (request != NULL)
        xmpp_stanza_release(request);
    if (iq != NULL)
        xmpp_stanza_release(iq);
}

static void i_send_file_message(XmppBackend *backend, const XmppUpload *upload)
{
    xmpp_ctx_t *ctx = backend->ctx;
    xmpp_stanza_t *message = xmpp_message_new(ctx, "chat", upload->jid, upload->id);
    xmpp_stanza_t *extra = xmpp_stanza_new(ctx);

    if (message != NULL && extra != NULL)
    {
        xmpp_stanza_t *url;

        xmpp_message_set_body(message, upload->get);
        xmpp_stanza_set_name(extra, "x");
        xmpp_stanza_set_ns(extra, "jabber:x:oob");
        url = xmpp_stanza_new(ctx);
        if (url != NULL)
        {
            xmpp_stanza_t *text = xmpp_stanza_new(ctx);

            xmpp_stanza_set_name(url, "url");
            if (text != NULL)
            {
                xmpp_stanza_set_text(text, upload->get);
                xmpp_stanza_add_child(url, text);
                xmpp_stanza_release(text);
            }
            xmpp_stanza_add_child(extra, url);
            xmpp_stanza_release(url);
        }
        xmpp_stanza_add_child(message, extra);
        i_want_receipt(ctx, message);
        xmpp_send(backend->conn, message);
    }
    if (extra != NULL)
        xmpp_stanza_release(extra);
    if (message != NULL)
        xmpp_stanza_release(message);
    if (upload->caption != NULL && upload->caption[0] != '\0')
    {
        message = xmpp_message_new(ctx, "chat", upload->jid, NULL);
        if (message != NULL)
        {
            xmpp_message_set_body(message, upload->caption);
            xmpp_send(backend->conn, message);
            xmpp_stanza_release(message);
        }
    }
}

static void i_start_upload(XmppBackend *backend, XmppUpload *upload)
{
    upload->backend = backend;
    i_set_upload_state(backend, upload, ekUPLOAD_RUNNING);
    backend->upload_thread = bthread_create(i_upload_main, upload, XmppUpload);
    if (backend->upload_thread == NULL)
        i_upload_failed(backend, upload, "The file could not be sent.");
}

static int i_upload_handler(xmpp_ctx_t *ctx, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    uint32_t i;

    unref(ctx);
    for (i = 0; i < CAL_XMPP_UPLOADS; i += 1)
    {
        XmppUpload *upload = &backend->uploads[i];
        xmpp_upload_state_t state;
        uint32_t percent;
        bool_t connected;

        bmutex_lock(backend->mutex);
        state = upload->state;
        percent = upload->percent;
        connected = backend->connected;
        bmutex_unlock(backend->mutex);

        if (state == ekUPLOAD_FREE)
            continue;
        if (state == ekUPLOAD_DONE || state == ekUPLOAD_BROKEN)
            i_upload_join(backend);
        if (state == ekUPLOAD_BROKEN)
        {
            i_upload_failed(backend, upload, upload->error);
        }
        else if (connected == FALSE && state != ekUPLOAD_RUNNING)
        {
            i_upload_failed(backend, upload, "The file was not sent, because the connection was lost.");
        }
        else if (state == ekUPLOAD_NEW)
        {
            upload->waited += 1;
            if (backend->otr != NULL && cal_otr_state(backend->otr, upload->jid) != ekCAL_OTR_OFF)
            {
                i_upload_failed(backend, upload, "The file was not sent: OTR encrypts only text.");
            }
            else if (backend->service[0] == '\0')
            {
                if (upload->waited > CAL_UPLOAD_TICKS(10))
                    i_upload_failed(backend, upload, "Your XMPP server does not offer sending files.");
            }
            else if (backend->service_limit > 0 && upload->size > backend->service_limit)
            {
                char_t text[128];

                bstd_sprintf(text, sizeof(text), "The file is too large. Your XMPP server allows %.1f MB.",
                             (double)backend->service_limit / 1048576.0);
                i_upload_failed(backend, upload, text);
            }
            else
            {
                i_ask_slot(backend, upload);
            }
        }
        else if (state == ekUPLOAD_ASKED)
        {
            upload->waited += 1;
            if (upload->waited > CAL_UPLOAD_TICKS(30))
                i_upload_failed(backend, upload, "Your XMPP server did not answer.");
        }
        else if (state == ekUPLOAD_READY)
        {
            if (backend->upload_thread == NULL)
                i_start_upload(backend, upload);
        }
        else if (state == ekUPLOAD_RUNNING)
        {
            if (percent > 99)
                percent = 99;
            if (percent > upload->shown)
            {
                upload->shown = percent;
                i_upload_event(backend, upload, ekCAL_XMPP_EVENT_PROGRESS, "");
            }
        }
        else
        {
            i_send_file_message(backend, upload);
            i_upload_event(backend, upload, ekCAL_XMPP_EVENT_FILE_SENT, "");
            i_upload_free(backend, upload);
        }
    }
    return 1;
}

static void i_stop_uploads(XmppBackend *backend)
{
    uint32_t i;

    bmutex_lock(backend->mutex);
    backend->connected = FALSE;
    backend->upload_stop = TRUE;
    bmutex_unlock(backend->mutex);
    i_upload_join(backend);
    for (i = 0; i < CAL_XMPP_UPLOADS; i += 1)
    {
        if (backend->uploads[i].state != ekUPLOAD_FREE)
            i_upload_failed(backend, &backend->uploads[i],
                            "The file was not sent, because the connection was closed.");
    }
}

static int i_iq_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);
static int i_message_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);
static int i_presence_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);

static void i_conn_handler(xmpp_conn_t *conn, xmpp_conn_event_t event,
                           int error, xmpp_stream_error_t *stream_error,
                           void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;

    unref(error);
    unref(stream_error);

    if (event == XMPP_CONN_CONNECT)
    {
        char_t status_text[128];
        cal_status_t status;

        bmutex_lock(backend->mutex);
        backend->connected = TRUE;
        backend->photo_count = 0;
        status = backend->status;
        bstd_sprintf(status_text, sizeof(status_text), "%s", backend->status_text);
        bmutex_unlock(backend->mutex);
        xmpp_handler_add(conn, i_message_handler, NULL, "message", NULL, backend);
        xmpp_handler_add(conn, i_presence_handler, NULL, "presence", NULL, backend);
        xmpp_handler_add(conn, i_iq_handler, NULL, "iq", NULL, backend);
        i_connection_event(backend, "XMPP connected");
        i_send_presence(backend, status, status_text);
        i_request_roster(backend);
        i_find_upload_service(backend, conn);
    }
    else if (event == XMPP_CONN_FAIL)
    {
        bmutex_lock(backend->mutex);
        backend->connected = FALSE;
        bmutex_unlock(backend->mutex);
        i_connection_event(backend, "XMPP connection failed");
    }
    else
    {
        bmutex_lock(backend->mutex);
        backend->connected = FALSE;
        bmutex_unlock(backend->mutex);
        i_connection_event(backend, "XMPP disconnected");
    }
}

static void i_request_photo(xmpp_conn_t *conn, const char_t *jid)
{
    xmpp_ctx_t *ctx = xmpp_conn_get_context(conn);
    xmpp_stanza_t *iq = xmpp_iq_new(ctx, "get", "phirap-photo");
    xmpp_stanza_t *card;

    if (iq == NULL)
        return;
    xmpp_stanza_set_to(iq, jid);
    card = xmpp_stanza_new(ctx);
    if (card != NULL)
    {
        xmpp_stanza_set_name(card, "vCard");
        xmpp_stanza_set_ns(card, "vcard-temp");
        xmpp_stanza_add_child(iq, card);
        xmpp_stanza_release(card);
        xmpp_send(conn, iq);
    }
    xmpp_stanza_release(iq);
}

static bool_t i_write_photo(const char_t *path, const unsigned char *data, const size_t size)
{
    char_t temp[300];
    FILE *file;
    bool_t written;

    bstd_sprintf(temp, sizeof(temp), "%s.tmp", path);
    file = fopen(temp, "wb");
    if (file == NULL)
        return FALSE;
    written = fwrite(data, 1, size, file) == size ? TRUE : FALSE;
    if (fclose(file) != 0)
        written = FALSE;
#if defined(_WIN32)
    if (written == TRUE)
        remove(path);
#endif
    if (written == FALSE || rename(temp, path) != 0)
    {
        remove(temp);
        return FALSE;
    }
    return TRUE;
}

static bool_t i_save_photo(xmpp_ctx_t *ctx, xmpp_stanza_t *card, const char_t *path)
{
    xmpp_stanza_t *photo = xmpp_stanza_get_child_by_name(card, "PHOTO");
    xmpp_stanza_t *binval = photo != NULL ? xmpp_stanza_get_child_by_name(photo, "BINVAL") : NULL;
    char *text = binval != NULL ? xmpp_stanza_get_text(binval) : NULL;
    unsigned char *data = NULL;
    size_t size = 0;
    size_t length = 0;
    size_t i;
    bool_t saved = FALSE;

    if (text == NULL)
        return FALSE;
    for (i = 0; text[i] != '\0'; i += 1)
    {
        if (text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n')
            text[length++] = text[i];
    }
    if (length > 0 && length <= 1400000)
        xmpp_base64_decode_bin(ctx, text, length, &data, &size);
    if (data != NULL)
    {
        if (size > 0)
            saved = i_write_photo(path, data, size);
        xmpp_free(ctx, data);
    }
    xmpp_free(ctx, text);
    return saved;
}

static void i_photo_received(XmppBackend *backend, xmpp_ctx_t *ctx, xmpp_stanza_t *stanza,
                             xmpp_stanza_t *card)
{
    const char_t *from = xmpp_stanza_get_from(stanza);
    char_t *bare = from != NULL ? xmpp_jid_bare(ctx, from) : NULL;
    char_t path[256];
    CalXmppEvent event;

    if (bare == NULL)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_XMPP_EVENT_PHOTO;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", bare);
    if (cal_backend_photo_path(bare, path, sizeof(path)) == TRUE
        && i_save_photo(ctx, card, path) == TRUE)
        bstd_sprintf(event.text, sizeof(event.text), "%s", path);
    i_push_event(backend, &event);
    xmpp_free(ctx, bare);
}

static void i_photo_presence(XmppBackend *backend, xmpp_conn_t *conn, xmpp_stanza_t *stanza,
                             const char_t *jid)
{
    xmpp_stanza_t *update = xmpp_stanza_get_child_by_ns(stanza, "vcard-temp:x:update");
    xmpp_stanza_t *photo = update != NULL ? xmpp_stanza_get_child_by_name(update, "photo") : NULL;
    const char_t *hash;
    uint32_t i;

    if (photo == NULL)
        return;
    hash = xmpp_stanza_get_text_ptr(photo);
    if (hash == NULL)
    {
        xmpp_stanza_t *child = xmpp_stanza_get_children(photo);

        hash = child != NULL ? xmpp_stanza_get_text_ptr(child) : NULL;
    }
    if (hash == NULL)
        hash = "";
    for (i = 0; i < backend->photo_count; i += 1)
    {
        if (strcmp(backend->photos[i].jid, jid) == 0)
        {
            if (strncmp(backend->photos[i].hash, hash, sizeof(backend->photos[i].hash) - 1) != 0)
            {
                bstd_sprintf(backend->photos[i].hash, sizeof(backend->photos[i].hash), "%s", hash);
                i_request_photo(conn, jid);
            }
            return;
        }
    }
    if (backend->photo_count < CAL_XMPP_MAX_PHOTOS)
    {
        CalXmppPhoto *entry = &backend->photos[backend->photo_count];

        bstd_sprintf(entry->jid, sizeof(entry->jid), "%s", jid);
        bstd_sprintf(entry->hash, sizeof(entry->hash), "%s", hash);
        backend->photo_count += 1;
    }
}

static int i_iq_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    const char_t *type = xmpp_stanza_get_type(stanza);
    xmpp_stanza_t *query;
    xmpp_stanza_t *card;
    xmpp_stanza_t *item;
    const char_t *xmlns;

    if (i_upload_iq(backend, conn, stanza) == TRUE)
        return 1;
    if (type != NULL && strcmp(type, "error") == 0)
    {
        const char_t *id = xmpp_stanza_get_id(stanza);

        if (id != NULL && strcmp(id, CAL_ROSTER_ID) == 0)
            i_connection_event(backend, "The server did not send the contact list");
        return 1;
    }

    card = xmpp_stanza_get_child_by_name(stanza, "vCard");
    if (card != NULL)
    {
        if (type != NULL && strcmp(type, "result") == 0)
            i_photo_received(backend, xmpp_conn_get_context(conn), stanza, card);
        return 1;
    }

    query = xmpp_stanza_get_child_by_name(stanza, "query");
    if (query == NULL)
        return 1;

    xmlns = xmpp_stanza_get_attribute(query, "xmlns");
    if (xmlns == NULL || strcmp(xmlns, XMPP_NS_ROSTER) != 0)
        return 1;

    for (item = xmpp_stanza_get_children(query); item != NULL; item = xmpp_stanza_get_next(item))
    {
        const char_t *jid = xmpp_stanza_get_attribute(item, "jid");
        const char_t *name = xmpp_stanza_get_attribute(item, "name");
        const char_t *subscription = xmpp_stanza_get_attribute(item, "subscription");
        CalXmppEvent event;

        if (jid == NULL || jid[0] == '\0')
            continue;

        memset(&event, 0, sizeof(event));
        event.type = ekCAL_XMPP_EVENT_CONTACT;
        event.status = (subscription != NULL && strcmp(subscription, "remove") == 0)
                           ? ekCAL_OFFLINE : ekCAL_AVAILABLE;
        bstd_sprintf(event.name, sizeof(event.name), "%s",
                     name != NULL && name[0] != '\0' ? name : jid);
        bstd_sprintf(event.jid, sizeof(event.jid), "%s", jid);
        i_push_event(backend, &event);
        if (event.status != ekCAL_OFFLINE)
            i_request_photo(conn, jid);
    }

    return 1;
}

static const char_t *i_file_label(const char_t *url)
{
    static const char_t *photos[] = {".jpg", ".jpeg", ".png", ".gif", ".webp", ".heic"};
    static const char_t *sounds[] = {".ogg", ".oga", ".opus", ".m4a", ".mp3", ".aac"};
    static const char_t *videos[] = {".mp4", ".webm", ".mov", ".3gp"};
    size_t end = strcspn(url, "?#");
    char_t ending[8];
    size_t start = end;
    size_t n;
    uint32_t i;

    while (start > 0 && url[start - 1] != '.' && url[start - 1] != '/')
        start -= 1;
    if (start == 0 || url[start - 1] != '.' || end - start + 2 > sizeof(ending))
        return "📄 File";
    start -= 1;
    for (n = 0; start + n < end; n += 1)
    {
        char_t c = url[start + n];

        ending[n] = c >= 'A' && c <= 'Z' ? (char_t)(c + 32) : c;
    }
    ending[n] = '\0';
    for (i = 0; i < sizeof(photos) / sizeof(photos[0]); i += 1)
    {
        if (strcmp(ending, photos[i]) == 0)
            return "📷 Photo";
    }
    for (i = 0; i < sizeof(sounds) / sizeof(sounds[0]); i += 1)
    {
        if (strcmp(ending, sounds[i]) == 0)
            return "🎤 Sound";
    }
    for (i = 0; i < sizeof(videos) / sizeof(videos[0]); i += 1)
    {
        if (strcmp(ending, videos[i]) == 0)
            return "🎬 Video";
    }
    return "📄 File";
}

static char_t *i_child_text(xmpp_ctx_t *ctx, xmpp_stanza_t *stanza, const char_t *name)
{
    xmpp_stanza_t *child = stanza != NULL ? xmpp_stanza_get_child_by_name(stanza, name) : NULL;
    char_t *text = child != NULL ? xmpp_stanza_get_text(child) : NULL;
    char_t *copy = NULL;

    if (text != NULL)
    {
        if (text[0] != '\0')
            copy = cal_text_copy(text);
        xmpp_free(ctx, text);
    }
    return copy;
}

static char_t *i_message_text(xmpp_ctx_t *ctx, xmpp_stanza_t *stanza)
{
    char_t *body = i_child_text(ctx, stanza, "body");
    char_t *url = i_child_text(ctx, xmpp_stanza_get_child_by_ns(stanza, "jabber:x:oob"), "url");
    xmpp_stanza_t *encrypted;

    if (url != NULL)
    {
        char_t *text;

        if (body == NULL || strcmp(body, url) == 0)
            text = cal_text_format("%s: %s", i_file_label(url), url);
        else
            text = cal_text_format("%s\n%s: %s", body, i_file_label(url), url);
        cal_text_free(&body);
        cal_text_free(&url);
        return text;
    }
    if (body != NULL)
        return body;
    encrypted = xmpp_stanza_get_child_by_name(stanza, "encrypted");
    if (encrypted != NULL && xmpp_stanza_get_child_by_name(encrypted, "payload") != NULL)
        return cal_text_copy("🔒 Encrypted message. Phirap cannot read it yet.");
    return NULL;
}

static bool_t i_read_receipt(XmppBackend *backend, xmpp_ctx_t *ctx, xmpp_stanza_t *stanza,
                             const char_t *from)
{
    static const char_t *spaces[] = {CAL_XMPP_MARKERS, CAL_XMPP_RECEIPTS};
    uint32_t i;

    for (i = 0; i < 2; i += 1)
    {
        xmpp_stanza_t *child = xmpp_stanza_get_child_by_ns(stanza, spaces[i]);
        const char_t *name = child != NULL ? xmpp_stanza_get_name(child) : NULL;
        const char_t *id = child != NULL ? xmpp_stanza_get_attribute(child, "id") : NULL;
        const bool_t read = name != NULL && strcmp(name, "displayed") == 0 ? TRUE : FALSE;
        CalXmppEvent event;
        char_t *bare;

        if (name == NULL || id == NULL || (read == FALSE && strcmp(name, "received") != 0))
            continue;
        memset(&event, 0, sizeof(event));
        event.type = ekCAL_XMPP_EVENT_RECEIPT;
        event.progress = read == TRUE ? PHIRAP_RECEIPT_READ : PHIRAP_RECEIPT_DELIVERED;
        bstd_sprintf(event.id, sizeof(event.id), "%s", id);
        bare = xmpp_jid_bare(ctx, from);
        bstd_sprintf(event.jid, sizeof(event.jid), "%s", bare != NULL ? bare : from);
        if (bare != NULL)
            xmpp_free(ctx, bare);
        i_push_event(backend, &event);
        return TRUE;
    }
    return FALSE;
}

static char_t *i_otr_text(XmppBackend *backend, xmpp_stanza_t *stanza, const char_t *from,
                          const char_t *body)
{
    if (xmpp_stanza_get_child_by_ns(stanza, "jabber:x:oob") == NULL)
        return cal_otr_receiving(backend->otr, from, body);
    if (cal_otr_state(backend->otr, from) == ekCAL_OTR_OFF)
        return cal_text_copy(body);
    return cal_text_format("⚠ Not encrypted: %s", body);
}

static int i_message_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    xmpp_ctx_t *ctx = xmpp_conn_get_context(conn);
    const char_t *from = xmpp_stanza_get_from(stanza);
    const char_t *type = xmpp_stanza_get_type(stanza);
    char_t *bare;
    CalXmppEvent event;

    if (from == NULL)
        return 1;
    if (type != NULL && strcmp(type, "error") == 0)
        return 1;

    if (i_read_receipt(backend, ctx, stanza, from) == TRUE)
        return 1;

    memset(&event, 0, sizeof(event));
    event.body = i_message_text(ctx, stanza);
    if (event.body != NULL && backend->otr != NULL
        && (type == NULL || strcmp(type, "chat") == 0 || strcmp(type, "normal") == 0))
    {
        char_t *text = i_otr_text(backend, stanza, from, event.body);

        cal_text_free(&event.body);
        if (text == NULL)
            return 1;
        event.body = text;
    }
    if (event.body == NULL)
    {
        xmpp_stanza_t *state = xmpp_stanza_get_child_by_ns(stanza, CAL_XMPP_CHAT_STATES);
        const char_t *name = state != NULL ? xmpp_stanza_get_name(state) : NULL;

        if (name == NULL || (type != NULL && strcmp(type, "groupchat") == 0))
            return 1;
        event.status = strcmp(name, "composing") == 0 ? ekCAL_AVAILABLE : ekCAL_OFFLINE;
    }

    bare = xmpp_jid_bare(ctx, from);
    event.type = event.body != NULL ? ekCAL_XMPP_EVENT_MESSAGE : ekCAL_XMPP_EVENT_TYPING;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", bare != NULL ? bare : from);
    if (i_push_event(backend, &event) == FALSE)
        cal_text_free(&event.body);
    if (bare != NULL)
        xmpp_free(ctx, bare);

    return 1;
}

static cal_status_t i_presence_status(xmpp_stanza_t *stanza)
{
    const char_t *type = xmpp_stanza_get_type(stanza);
    xmpp_stanza_t *show;
    const char_t *value;

    if (type != NULL && strcmp(type, "unavailable") == 0)
        return ekCAL_OFFLINE;

    show = xmpp_stanza_get_child_by_name(stanza, "show");
    if (show == NULL)
        return ekCAL_AVAILABLE;

    value = xmpp_stanza_get_text_ptr(show);
    if (value == NULL)
        return ekCAL_AVAILABLE;
    if (strcmp(value, "away") == 0 || strcmp(value, "xa") == 0)
        return ekCAL_AWAY;
    if (strcmp(value, "dnd") == 0)
        return ekCAL_BUSY;
    return ekCAL_AVAILABLE;
}

static int i_presence_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    xmpp_ctx_t *ctx = xmpp_conn_get_context(conn);
    const char_t *from = xmpp_stanza_get_from(stanza);
    xmpp_stanza_t *status_child;
    const char_t *status_text;
    char_t own_jid[128];
    char_t *own_bare;
    char_t *bare;
    CalXmppEvent event;

    if (from == NULL)
        return 1;

    bmutex_lock(backend->mutex);
    bstd_sprintf(own_jid, sizeof(own_jid), "%s", backend->jid);
    bmutex_unlock(backend->mutex);

    own_bare = xmpp_jid_bare(ctx, own_jid);
    bare = xmpp_jid_bare(ctx, from);
    if (own_bare != NULL && bare != NULL && strcmp(own_bare, bare) == 0)
    {
        if (own_bare != NULL)
            xmpp_free(ctx, own_bare);
        if (bare != NULL)
            xmpp_free(ctx, bare);
        return 1;
    }

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_XMPP_EVENT_PRESENCE;
    event.status = i_presence_status(stanza);
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", bare != NULL ? bare : from);

    status_child = xmpp_stanza_get_child_by_name(stanza, "status");
    status_text = status_child != NULL ? xmpp_stanza_get_text_ptr(status_child) : NULL;
    bstd_sprintf(event.text, sizeof(event.text), "%s", status_text != NULL ? status_text : "");
    i_push_event(backend, &event);
    if (xmpp_stanza_get_type(stanza) == NULL || event.status == ekCAL_OFFLINE)
        i_otr_presence(backend, event.jid, event.status != ekCAL_OFFLINE ? TRUE : FALSE);
    if (event.status != ekCAL_OFFLINE)
        i_photo_presence(backend, conn, stanza, event.jid);

    if (own_bare != NULL)
        xmpp_free(ctx, own_bare);
    if (bare != NULL)
        xmpp_free(ctx, bare);

    return 1;
}

static void i_set_certificates(xmpp_conn_t *conn)
{
#if defined(__APPLE__)
    const char_t *path = "/etc/ssl/cert.pem";

    if (bfile_lstat(path, NULL, NULL, NULL, NULL) == TRUE)
        xmpp_conn_set_cafile(conn, path);
#elif defined(_WIN32)
    char_t path[1100];
    char_t *name;

    memset(path, 0, sizeof(path));
    if (bfile_dir_exec(path, 1024) == 0)
        return;
    name = strrchr(path, '\\');
    if (name == NULL)
        return;
    bstd_sprintf(name + 1, (uint32_t)(sizeof(path) - (size_t)(name + 1 - path)), "cacert.pem");
    if (bfile_lstat(path, NULL, NULL, NULL, NULL) == TRUE)
        xmpp_conn_set_cafile(conn, path);
#else
    unref(conn);
#endif
}

static uint32_t i_thread_main(XmppBackend *backend)
{
    char_t jid[128];
    char_t password[128];
    char_t server[128];
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;

    i_xmpp_lib_init();

    ctx = xmpp_ctx_new(NULL, NULL);
    if (ctx == NULL)
    {
        i_xmpp_lib_done();
        return 1;
    }

    conn = xmpp_conn_new(ctx);
    if (conn == NULL)
    {
        xmpp_ctx_free(ctx);
        i_xmpp_lib_done();
        return 1;
    }

    bmutex_lock(backend->mutex);
    bstd_sprintf(jid, sizeof(jid), "%s", backend->jid);
    bstd_sprintf(password, sizeof(password), "%s", backend->password);
    bstd_sprintf(server, sizeof(server), "%s", backend->server);
    bmutex_unlock(backend->mutex);

    i_open_otr(backend, jid);
    xmpp_conn_set_flags(conn, XMPP_CONN_FLAG_MANDATORY_TLS);
    i_set_certificates(conn);
    xmpp_conn_set_jid(conn, jid);
    xmpp_conn_set_pass(conn, password);

    xmpp_global_timed_handler_add(ctx, i_out_handler, 500, backend);
    xmpp_global_timed_handler_add(ctx, i_stop_handler, 500, backend);
    xmpp_global_timed_handler_add(ctx, i_upload_handler, CAL_UPLOAD_TICK, backend);

    bmutex_lock(backend->mutex);
    backend->ctx = ctx;
    backend->conn = conn;
    bmutex_unlock(backend->mutex);

    xmpp_connect_client(conn, server[0] != '\0' ? server : NULL, 0, i_conn_handler, backend);
    xmpp_run(ctx);
    i_stop_uploads(backend);

    bmutex_lock(backend->mutex);
    backend->ctx = NULL;
    backend->conn = NULL;
    backend->connected = FALSE;
    bmutex_unlock(backend->mutex);

    xmpp_conn_release(conn);
    xmpp_ctx_free(ctx);
    i_xmpp_lib_done();
    return 0;
}

#endif

void cal_xmpp_destroy(XmppBackend **backend)
{
    if (backend == NULL || *backend == NULL)
        return;

#if PHIRAP_HAVE_XMPP
    i_stop_thread(*backend);
    i_close_otr(*backend);
#endif
    i_clear_queues(*backend);
    bmutex_close(&(*backend)->mutex);
    heap_delete(backend, XmppBackend);
}

bool_t cal_xmpp_available(void)
{
#if PHIRAP_HAVE_XMPP
    return TRUE;
#else
    return FALSE;
#endif
}

bool_t cal_xmpp_connect(XmppBackend *backend, const char_t *jid, const char_t *password, const char_t *server,
                        const char_t *otr_folder)
{
    if (backend == NULL || jid == NULL || jid[0] == '\0')
        return FALSE;

#if PHIRAP_HAVE_XMPP
    i_stop_thread(backend);

    bmutex_lock(backend->mutex);
    bstd_sprintf(backend->jid, sizeof(backend->jid), "%s", jid);
    bstd_sprintf(backend->password, sizeof(backend->password), "%s",
                 password != NULL ? password : "");
    bstd_sprintf(backend->server, sizeof(backend->server), "%s",
                 server != NULL ? server : "");
    bstd_sprintf(backend->otr_folder, sizeof(backend->otr_folder), "%s", otr_folder);
    backend->connected = FALSE;
    backend->upload_stop = FALSE;
    backend->running = TRUE;
    bmutex_unlock(backend->mutex);
    i_clear_queues(backend);

    backend->thread = bthread_create(i_thread_main, backend, XmppBackend);
    if (backend->thread == NULL)
    {
        bmutex_lock(backend->mutex);
        backend->running = FALSE;
        bmutex_unlock(backend->mutex);
        i_connection_event(backend, "Could not start XMPP worker");
        return FALSE;
    }

    return TRUE;
#else
    unref(otr_folder);
    i_connection_event(backend, "XMPP unavailable: build with libstrophe");
    return FALSE;
#endif
}

#if PHIRAP_HAVE_XMPP

typedef struct _test_state_t TestState;

struct _test_state_t
{
    bool_t done;
    bool_t success;
    uint32_t elapsed;
};

static void i_test_conn_handler(xmpp_conn_t *conn, xmpp_conn_event_t event,
                                int error, xmpp_stream_error_t *stream_error,
                                void *userdata)
{
    TestState *state = (TestState *)userdata;

    unref(conn);
    unref(error);
    unref(stream_error);

    if (state == NULL)
        return;
    if (event == XMPP_CONN_CONNECT)
        state->success = TRUE;
    state->done = TRUE;
}

static int i_test_timed_handler(xmpp_ctx_t *ctx, void *userdata)
{
    TestState *state = (TestState *)userdata;

    if (state == NULL)
    {
        xmpp_stop(ctx);
        return 0;
    }

    state->elapsed += 500;
    if (state->done == TRUE || state->elapsed >= 10000)
    {
        xmpp_stop(ctx);
        return 0;
    }
    return 1;
}

#endif

bool_t cal_xmpp_test_connection(const char_t *jid, const char_t *password, const char_t *server)
{
#if PHIRAP_HAVE_XMPP
    TestState state;
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    bool_t success = FALSE;

    if (jid == NULL || jid[0] == '\0')
        return FALSE;

    memset(&state, 0, sizeof(state));
    i_xmpp_lib_init();
    ctx = xmpp_ctx_new(NULL, NULL);
    if (ctx == NULL)
    {
        i_xmpp_lib_done();
        return FALSE;
    }

    conn = xmpp_conn_new(ctx);
    if (conn == NULL)
    {
        xmpp_ctx_free(ctx);
        i_xmpp_lib_done();
        return FALSE;
    }

    xmpp_conn_set_flags(conn, XMPP_CONN_FLAG_MANDATORY_TLS);
    i_set_certificates(conn);
    xmpp_conn_set_jid(conn, jid);
    xmpp_conn_set_pass(conn, password != NULL ? password : "");
    xmpp_global_timed_handler_add(ctx, i_test_timed_handler, 500, &state);

    if (xmpp_connect_client(conn, server != NULL && server[0] != '\0' ? server : NULL,
                            0, i_test_conn_handler, &state) == 0)
    {
        xmpp_run(ctx);
        success = state.success;
    }

    xmpp_conn_release(conn);
    xmpp_ctx_free(ctx);
    i_xmpp_lib_done();
    return success;
#else
    unref(jid);
    unref(password);
    unref(server);
    return FALSE;
#endif
}

bool_t cal_xmpp_is_connected(const XmppBackend *backend)
{
#if PHIRAP_HAVE_XMPP
    bool_t connected;

    if (backend == NULL)
        return FALSE;

    bmutex_lock(backend->mutex);
    connected = backend->connected;
    bmutex_unlock(backend->mutex);
    return connected;
#else
    unref(backend);
    return FALSE;
#endif
}

bool_t cal_xmpp_send(XmppBackend *backend, const char_t *jid, const char_t *id, const char_t *text)
{
    CalXmppOut item;

    if (backend == NULL || jid == NULL || jid[0] == '\0' || text == NULL || text[0] == '\0')
        return FALSE;
    if (cal_xmpp_available() == FALSE || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_XMPP_OUT_MESSAGE;
    bstd_sprintf(item.name, sizeof(item.name), "%s", id);
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", jid);
    item.body = cal_text_copy(text);
    if (item.body == NULL)
        return FALSE;
    if (i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    return FALSE;
}

bool_t cal_xmpp_can_send_files(void)
{
    return cal_xmpp_available() == TRUE && cal_upload_available() != 0 ? TRUE : FALSE;
}

bool_t cal_xmpp_send_file(XmppBackend *backend, const char_t *jid, const char_t *id, const char_t *path,
                          const uint64_t size, const char_t *caption)
{
#if PHIRAP_HAVE_XMPP
    uint32_t i;
    bool_t added = FALSE;

    if (backend == NULL || jid == NULL || jid[0] == '\0' || cal_xmpp_can_send_files() == FALSE
        || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;
    bmutex_lock(backend->mutex);
    for (i = 0; i < CAL_XMPP_UPLOADS && added == FALSE; i += 1)
    {
        XmppUpload *upload = &backend->uploads[i];

        if (upload->state != ekUPLOAD_FREE)
            continue;
        upload->path = cal_text_copy(path);
        upload->caption = cal_text_copy(caption);
        if (upload->path == NULL)
        {
            cal_text_free(&upload->caption);
            break;
        }
        bstd_sprintf(upload->jid, sizeof(upload->jid), "%s", jid);
        bstd_sprintf(upload->id, sizeof(upload->id), "%s", id);
        upload->size = size;
        upload->state = ekUPLOAD_NEW;
        added = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return added;
#else
    unref(backend);
    unref(jid);
    unref(id);
    unref(path);
    unref(size);
    unref(caption);
    return FALSE;
#endif
}

bool_t cal_xmpp_writing(XmppBackend *backend, const char_t *jid, const bool_t writing)
{
    CalXmppOut item;

    if (backend == NULL || cal_xmpp_available() == FALSE || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;
    memset(&item, 0, sizeof(item));
    item.type = ekCAL_XMPP_OUT_STATE;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", jid);
    bstd_sprintf(item.text, sizeof(item.text), "%s", writing == TRUE ? "composing" : "paused");
    return i_push_out(backend, &item);
}

bool_t cal_xmpp_set_status(XmppBackend *backend, const cal_status_t status, const char_t *text)
{
    CalXmppOut item;

    if (backend == NULL || cal_xmpp_available() == FALSE)
        return FALSE;

    bmutex_lock(backend->mutex);
    backend->status = status;
    bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s",
                 text != NULL && text[0] != '\0' ? text : "No status message");
    bmutex_unlock(backend->mutex);

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_XMPP_OUT_PRESENCE;
    item.status = status;
    bstd_sprintf(item.text, sizeof(item.text), "%s",
                 text != NULL && text[0] != '\0' ? text : "No status message");
    return i_push_out(backend, &item);
}

bool_t cal_xmpp_add_buddy(XmppBackend *backend, const char_t *jid, const char_t *name)
{
    CalXmppOut item;

    if (backend == NULL || jid == NULL || jid[0] == '\0')
        return FALSE;
    if (cal_xmpp_available() == FALSE || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_XMPP_OUT_ADD;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", jid);
    bstd_sprintf(item.name, sizeof(item.name), "%s", name != NULL ? name : "");
    return i_push_out(backend, &item);
}

void cal_xmpp_otr_key(XmppBackend *backend, char_t key[CAL_OTR_KEY_SIZE])
{
    key[0] = '\0';
#if PHIRAP_HAVE_XMPP
    if (backend == NULL)
        return;
    bmutex_lock(backend->mutex);
    bstd_sprintf(key, CAL_OTR_KEY_SIZE, "%s", backend->otr_key);
    bmutex_unlock(backend->mutex);
#else
    unref(backend);
#endif
}

cal_otr_state_t cal_xmpp_otr_state(XmppBackend *backend, const char_t *jid)
{
    cal_otr_state_t state = ekCAL_OTR_OFF;
#if PHIRAP_HAVE_XMPP
    uint32_t i;

    if (backend == NULL)
        return state;
    bmutex_lock(backend->mutex);
    for (i = 0; i < backend->secret_count; i += 1)
    {
        if (cal_otr_same_address(backend->secrets[i].jid, jid) != 0)
            state = backend->secrets[i].state;
    }
    bmutex_unlock(backend->mutex);
#else
    unref(backend);
    unref(jid);
#endif
    return state;
}

bool_t cal_xmpp_otr_restart(XmppBackend *backend, const char_t *jid, const bool_t encrypted)
{
    CalXmppOut item;

    if (backend == NULL || cal_xmpp_available() == FALSE || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;
    memset(&item, 0, sizeof(item));
    item.type = encrypted == TRUE ? ekCAL_XMPP_OUT_OTR_START : ekCAL_XMPP_OUT_OTR_STOP;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", jid);
    return i_push_out(backend, &item);
}

bool_t cal_xmpp_disconnect(XmppBackend *backend)
{
#if PHIRAP_HAVE_XMPP
    if (backend == NULL)
        return FALSE;
    i_stop_thread(backend);
    bmutex_lock(backend->mutex);
    backend->connected = FALSE;
    bmutex_unlock(backend->mutex);
    return TRUE;
#else
    unref(backend);
    return FALSE;
#endif
}
