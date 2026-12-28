#include "xmpp.h"
#include "text.h"

#include <nappgui.h>
#include <core/core.h>
#include <osbs/osbsall.h>
#include <sewer/bstd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAL_XMPP_CHAT_STATES "http://jabber.org/protocol/chatstates"

#if PHIRAP_HAVE_XMPP
#include <strophe.h>
#define CAL_ROSTER_ID "phirap-roster"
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
    char_t status_text[128];
    cal_status_t status;
#if PHIRAP_HAVE_XMPP
    Thread *thread;
    xmpp_ctx_t *ctx;
    xmpp_conn_t *conn;
    CalXmppPhoto photos[CAL_XMPP_MAX_PHOTOS];
    uint32_t photo_count;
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

    if (text == NULL || text[0] == '\0')
        return NULL;

    child = xmpp_stanza_new(ctx);
    if (child == NULL)
        return NULL;
    xmpp_stanza_set_name(child, name);
    xmpp_stanza_set_text(child, text);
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

static int i_stop_handler(xmpp_ctx_t *ctx, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    bool_t stop;

    bmutex_lock(backend->mutex);
    stop = backend->running == FALSE;
    bmutex_unlock(backend->mutex);

    if (stop == TRUE)
    {
        xmpp_stop(ctx);
        return 0;
    }
    return 1;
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

static int i_out_handler(xmpp_ctx_t *ctx, void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;
    CalXmppOut item;
    bool_t connected;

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
            xmpp_stanza_t *message = xmpp_message_new(ctx, "chat", item.jid, NULL);
            if (message != NULL)
            {
                xmpp_message_set_body(message, item.body);
                i_add_chat_state(ctx, message, "active");
                xmpp_send(backend->conn, message);
                xmpp_stanza_release(message);
            }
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

static int i_iq_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);
static int i_message_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);
static int i_presence_handler(xmpp_conn_t *conn, xmpp_stanza_t *stanza, void *userdata);

static void i_conn_handler(xmpp_conn_t *conn, xmpp_conn_event_t event,
                           int error, xmpp_stream_error_t *stream_error,
                           void *userdata)
{
    XmppBackend *backend = (XmppBackend *)userdata;

    unref(conn);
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

    memset(&event, 0, sizeof(event));
    event.body = i_message_text(ctx, stanza);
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

    xmpp_conn_set_flags(conn, XMPP_CONN_FLAG_MANDATORY_TLS);
    i_set_certificates(conn);
    xmpp_conn_set_jid(conn, jid);
    xmpp_conn_set_pass(conn, password);

    xmpp_global_timed_handler_add(ctx, i_out_handler, 500, backend);
    xmpp_global_timed_handler_add(ctx, i_stop_handler, 500, backend);

    bmutex_lock(backend->mutex);
    backend->ctx = ctx;
    backend->conn = conn;
    bmutex_unlock(backend->mutex);

    xmpp_connect_client(conn, server[0] != '\0' ? server : NULL, 0, i_conn_handler, backend);
    xmpp_run(ctx);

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

bool_t cal_xmpp_connect(XmppBackend *backend, const char_t *jid, const char_t *password, const char_t *server)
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
    backend->connected = FALSE;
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

bool_t cal_xmpp_send(XmppBackend *backend, const char_t *jid, const char_t *text)
{
    CalXmppOut item;

    if (backend == NULL || jid == NULL || jid[0] == '\0' || text == NULL || text[0] == '\0')
        return FALSE;
    if (cal_xmpp_available() == FALSE || cal_xmpp_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_XMPP_OUT_MESSAGE;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", jid);
    item.body = cal_text_copy(text);
    if (item.body == NULL)
        return FALSE;
    if (i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    return FALSE;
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
