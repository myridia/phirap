#include "whatsapp.h"
#include "process.h"
#include "text.h"

#include <nappgui.h>
#include <core/coreall.h>
#include <osbs/osbsall.h>
#include <sewer/bstd.h>

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define CAL_WA_HELPER "phirap-whatsapp.exe"
#else
#define CAL_WA_HELPER "phirap-whatsapp"
#endif
#define CAL_WA_FIELDS 13
#define CAL_WA_READ 4096
#define CAL_WA_LINE_MAX 4194304

struct _whatsapp_backend_t
{
    Thread *thread;
    Mutex *mutex;
    CalProcess *process;
    bool_t connected;
    bool_t stopping;
    CalWhatsappEvent events[CAL_WA_MAX_EVENTS];
    uint32_t event_head;
    uint32_t event_tail;
};

static bool_t i_helper_path(char_t *path, const uint32_t size)
{
    char_t program[1024];
    char_t *name;
    char_t *other;

    memset(program, 0, sizeof(program));
    if (bfile_dir_exec(program, (uint32_t)sizeof(program) - 1) == 0)
        return FALSE;
    name = strrchr(program, '/');
    other = strrchr(program, '\\');
    if (other != NULL && (name == NULL || other > name))
        name = other;
    if (name == NULL)
        return FALSE;
    name[1] = '\0';
    if (strlen(program) + strlen(CAL_WA_HELPER) + 1 > size)
        return FALSE;
    bstd_sprintf(path, size, "%s%s", program, CAL_WA_HELPER);
    return TRUE;
}

static char_t *i_escape(const char_t *text)
{
    char_t *out = (char_t *)malloc(strlen(text) * 2 + 1);
    uint32_t n = 0;

    if (out == NULL)
        return NULL;
    for (; *text != '\0'; text += 1)
    {
        char_t c = *text;

        if (c == '\\' || c == '\t' || c == '\n' || c == '\r')
        {
            out[n++] = '\\';
            c = c == '\t' ? 't' : c == '\n' ? 'n' : c == '\r' ? 'r' : '\\';
        }
        out[n++] = c;
    }
    out[n] = '\0';
    return out;
}

static void i_unescape(char_t *text)
{
    char_t *out = text;

    for (; *text != '\0'; text += 1)
    {
        if (*text == '\\' && text[1] != '\0')
        {
            text += 1;
            *out++ = *text == 't' ? '\t' : *text == 'n' ? '\n' : *text == 'r' ? '\r' : *text;
        }
        else
        {
            *out++ = *text;
        }
    }
    *out = '\0';
}

static bool_t i_write(WhatsappBackend *backend, const char_t *text)
{
    const byte_t *data = (const byte_t *)text;
    uint32_t left = (uint32_t)strlen(text);

    if (backend->process == NULL)
        return FALSE;
    while (left > 0)
    {
        unsigned int written = 0;

        if (cal_process_write(backend->process, data, left, &written) == 0 || written == 0)
            return FALSE;
        data += written;
        left -= written;
    }
    return TRUE;
}

static bool_t i_write_line(WhatsappBackend *backend, const char_t **fields, const uint32_t count)
{
    char_t *line = cal_text_copy("");
    bool_t written = FALSE;
    uint32_t i;

    for (i = 0; i < count && line != NULL; i += 1)
    {
        char_t *field = i_escape(fields[i]);
        char_t *longer = NULL;

        if (field != NULL)
            longer = cal_text_format("%s%s%s", line, field, i + 1 < count ? "\t" : "\n");
        cal_text_free(&field);
        cal_text_free(&line);
        line = longer;
    }
    if (line != NULL)
        written = i_write(backend, line);
    cal_text_free(&line);
    return written;
}

static void i_push_event(WhatsappBackend *backend, CalWhatsappEvent *event)
{
    for (;;)
    {
        bool_t pushed = FALSE;
        bool_t stopping;

        bmutex_lock(backend->mutex);
        stopping = backend->stopping;
        if (stopping == FALSE
            && (backend->event_tail + 1) % CAL_WA_MAX_EVENTS != backend->event_head)
        {
            backend->events[backend->event_tail] = *event;
            backend->event_tail = (backend->event_tail + 1) % CAL_WA_MAX_EVENTS;
            pushed = TRUE;
        }
        bmutex_unlock(backend->mutex);
        if (pushed == TRUE)
            return;
        if (stopping == TRUE)
        {
            cal_text_free(&event->body);
            cal_text_free(&event->remote);
            return;
        }
        bthread_sleep(20);
    }
}

static void i_connection(WhatsappBackend *backend, const bool_t connected, const char_t *text)
{
    CalWhatsappEvent event;

    bmutex_lock(backend->mutex);
    backend->connected = connected;
    bmutex_unlock(backend->mutex);
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_WA_EVENT_CONNECTION;
    bstd_sprintf(event.text, sizeof(event.text), "%s", text);
    i_push_event(backend, &event);
}

static void i_copy_name(char_t *out, const uint32_t size, const char_t *text)
{
    size_t length = strlen(text);

    if (length >= size)
    {
        length = size - 1;
        while (length > 0 && ((unsigned char)text[length] & 0xC0) == 0x80)
            length -= 1;
    }
    memcpy(out, text, length);
    out[length] = '\0';
}

static void i_process_line(WhatsappBackend *backend, char_t *line)
{
    char_t *fields[CAL_WA_FIELDS];
    uint32_t count = 0;
    uint32_t i;
    char_t *p = line;
    CalWhatsappEvent event;

    while (count < CAL_WA_FIELDS)
    {
        fields[count++] = p;
        p = strchr(p, '\t');
        if (p == NULL)
            break;
        *p = '\0';
        p += 1;
    }
    for (i = 0; i < count; i += 1)
        i_unescape(fields[i]);

    memset(&event, 0, sizeof(event));
    if (strcmp(fields[0], "online") == 0)
    {
        i_connection(backend, TRUE, "WhatsApp connected");
        return;
    }
    if (strcmp(fields[0], "unlinked") == 0)
    {
        i_connection(backend, FALSE, "This computer is no longer linked to WhatsApp. Open Accounts > "
                                     "Manage Accounts, click Edit, then Link Again.");
        return;
    }
    if ((strcmp(fields[0], "offline") == 0 || strcmp(fields[0], "stopped") == 0) && count >= 2)
    {
        i_connection(backend, FALSE, fields[1]);
        return;
    }
    if (strcmp(fields[0], "state") == 0 && count >= 2)
    {
        event.type = ekCAL_WA_EVENT_CONNECTION;
        bstd_sprintf(event.text, sizeof(event.text), "%s", fields[1]);
    }
    else if (strcmp(fields[0], "failed") == 0 && count >= 2)
    {
        event.type = ekCAL_WA_EVENT_FAILED;
        bstd_sprintf(event.text, sizeof(event.text), "%s", fields[1]);
    }
    else if (strcmp(fields[0], "qr") == 0 && count >= 3)
    {
        event.type = ekCAL_WA_EVENT_CODE;
        event.side = (uint32_t)strtoul(fields[1], NULL, 10);
        if (event.side == 0 || event.side > 400
            || strlen(fields[2]) != (size_t)event.side * event.side)
            return;
        event.body = cal_text_copy(fields[2]);
    }
    else if (strcmp(fields[0], "ready") == 0 && count >= 3)
    {
        event.type = ekCAL_WA_EVENT_READY;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.name, sizeof(event.name), fields[2]);
    }
    else if (strcmp(fields[0], "contact") == 0 && count >= 3)
    {
        event.type = ekCAL_WA_EVENT_CONTACT;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.name, sizeof(event.name), fields[2]);
    }
    else if (strcmp(fields[0], "message") == 0 && count >= 6)
    {
        event.type = ekCAL_WA_EVENT_MESSAGE;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.name, sizeof(event.name), fields[2]);
        event.when = (uint64_t)strtoull(fields[3], NULL, 10);
        event.own = strcmp(fields[4], "1") == 0 ? TRUE : FALSE;
        event.body = cal_text_copy(fields[5]);
        if (event.body == NULL)
            return;
        if (count >= 12)
        {
            i_copy_name(event.id, sizeof(event.id), fields[6]);
            event.remote = cal_text_copy(fields[7]);
            event.size = (uint64_t)strtoull(fields[8], NULL, 10);
            event.width = (uint32_t)strtoul(fields[9], NULL, 10);
            event.height = (uint32_t)strtoul(fields[10], NULL, 10);
            event.progress = strcmp(fields[11], "1") == 0 ? 1 : 0;
            if (count >= 13)
                i_copy_name(event.text, sizeof(event.text), fields[12]);
        }
    }
    else if ((strcmp(fields[0], "image") == 0 || strcmp(fields[0], "file") == 0) && count >= 4)
    {
        event.type = fields[0][0] == 'i' ? ekCAL_WA_EVENT_IMAGE : ekCAL_WA_EVENT_FILE;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.id, sizeof(event.id), fields[2]);
        event.body = cal_text_copy(fields[3]);
        if (event.body == NULL)
            return;
    }
    else if (strcmp(fields[0], "progress") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_PROGRESS;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.id, sizeof(event.id), fields[2]);
        event.progress = (uint32_t)strtoul(fields[3], NULL, 10);
        if (event.progress == 0 || event.progress > 99)
            return;
    }
    else if (strcmp(fields[0], "mediafailed") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_MEDIA_FAILED;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.id, sizeof(event.id), fields[2]);
        i_copy_name(event.text, sizeof(event.text), fields[3]);
    }
    else if (strcmp(fields[0], "typing") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_TYPING;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.name, sizeof(event.name), fields[2]);
        event.progress = (uint32_t)strtoul(fields[3], NULL, 10);
    }
    else if (strcmp(fields[0], "seen") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_SEEN;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        event.own = strcmp(fields[2], "1") == 0 ? TRUE : FALSE;
        event.when = (uint64_t)strtoull(fields[3], NULL, 10);
    }
    else if (strcmp(fields[0], "avatar") == 0 && count >= 3)
    {
        event.type = ekCAL_WA_EVENT_AVATAR;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        if (strlen(fields[2]) >= sizeof(event.text))
            return;
        bstd_sprintf(event.text, sizeof(event.text), "%s", fields[2]);
    }
    else if (strcmp(fields[0], "sent") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_SENT;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.id, sizeof(event.id), fields[2]);
        i_copy_name(event.text, sizeof(event.text), fields[3]);
    }
    else if (strcmp(fields[0], "receipt") == 0 && count >= 4)
    {
        event.type = ekCAL_WA_EVENT_RECEIPT;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        event.progress = strcmp(fields[2], "3") == 0 ? PHIRAP_RECEIPT_READ : PHIRAP_RECEIPT_DELIVERED;
        i_copy_name(event.text, sizeof(event.text), fields[3]);
    }
    else if ((strcmp(fields[0], "revoked") == 0 || strcmp(fields[0], "revokefailed") == 0) && count >= 3)
    {
        event.type = strcmp(fields[0], "revoked") == 0 ? ekCAL_WA_EVENT_REVOKED
                                                       : ekCAL_WA_EVENT_REVOKE_FAILED;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
        i_copy_name(event.id, sizeof(event.id), fields[2]);
    }
    else if (strcmp(fields[0], "undelivered") == 0 && count >= 2)
    {
        event.type = ekCAL_WA_EVENT_UNDELIVERED;
        i_copy_name(event.jid, sizeof(event.jid), fields[1]);
    }
    else
    {
        return;
    }
    i_push_event(backend, &event);
}

static uint32_t i_thread_main(WhatsappBackend *backend)
{
    char_t *line = NULL;
    size_t length = 0;
    size_t size = 0;
    byte_t data[CAL_WA_READ];
    unsigned int received = 0;
    bool_t stopping;

    while (cal_process_read(backend->process, data, sizeof(data), &received) != 0)
    {
        uint32_t i;

        if (length + received + 1 > size)
        {
            const size_t wanted = (length + received + 1) * 2;
            char_t *larger = wanted <= CAL_WA_LINE_MAX ? (char_t *)realloc(line, wanted) : NULL;

            if (larger == NULL)
            {
                length = 0;
                if (size < received + 1u)
                    continue;
            }
            else
            {
                line = larger;
                size = wanted;
            }
        }
        for (i = 0; i < received; i += 1)
        {
            if (data[i] == '\n')
            {
                line[length] = '\0';
                i_process_line(backend, line);
                length = 0;
            }
            else
            {
                line[length++] = (char_t)data[i];
            }
        }
    }
    free(line);

    bmutex_lock(backend->mutex);
    stopping = backend->stopping;
    backend->connected = FALSE;
    bmutex_unlock(backend->mutex);
    if (stopping == FALSE)
    {
        CalWhatsappEvent event;

        i_connection(backend, FALSE, "The WhatsApp part of Phirap has stopped. Connect again.");
        memset(&event, 0, sizeof(event));
        event.type = ekCAL_WA_EVENT_FAILED;
        bstd_sprintf(event.text, sizeof(event.text), "%s", "The WhatsApp part of Phirap has stopped.");
        i_push_event(backend, &event);
    }
    return 0;
}

static void i_clear_events(WhatsappBackend *backend)
{
    CalWhatsappEvent event;

    while (cal_whatsapp_pop_event(backend, &event) == TRUE)
    {
        cal_text_free(&event.body);
        cal_text_free(&event.remote);
    }
}

static void i_stop(WhatsappBackend *backend, const char_t *command)
{
    if (backend->process == NULL)
        return;
    bmutex_lock(backend->mutex);
    backend->stopping = TRUE;
    bmutex_unlock(backend->mutex);
    i_write(backend, command);
    cal_process_end_input(backend->process);
    bthread_wait(backend->thread);
    bthread_close(&backend->thread);
    cal_process_finish(&backend->process);
    backend->connected = FALSE;
    i_clear_events(backend);
}

WhatsappBackend *cal_whatsapp_create(void)
{
    WhatsappBackend *backend = heap_new0(WhatsappBackend);

    backend->mutex = bmutex_create();
    return backend;
}

void cal_whatsapp_destroy(WhatsappBackend **backend)
{
    if (backend == NULL || *backend == NULL)
        return;
    cal_whatsapp_disconnect(*backend);
    i_clear_events(*backend);
    bmutex_close(&(*backend)->mutex);
    heap_delete(backend, WhatsappBackend);
}

bool_t cal_whatsapp_available(void)
{
    char_t path[1100];

    return i_helper_path(path, sizeof(path)) == TRUE ? hfile_exists(path, NULL) : FALSE;
}

bool_t cal_whatsapp_connect(WhatsappBackend *backend, const char_t *folder, const bool_t login)
{
    char_t path[1100];
    const char_t *fields[3];

    if (backend == NULL || folder == NULL || folder[0] == '\0')
        return FALSE;
    cal_whatsapp_disconnect(backend);
    if (cal_whatsapp_available() == FALSE || i_helper_path(path, sizeof(path)) == FALSE)
        return FALSE;
    backend->process = cal_process_start(path);
    if (backend->process == NULL)
        return FALSE;
    backend->stopping = FALSE;
    backend->connected = FALSE;
    backend->thread = bthread_create(i_thread_main, backend, WhatsappBackend);
    fields[0] = "start";
    fields[1] = folder;
    fields[2] = login == TRUE ? "login" : "run";
    return i_write_line(backend, fields, 3);
}

bool_t cal_whatsapp_is_connected(const WhatsappBackend *backend)
{
    bool_t connected;

    if (backend == NULL)
        return FALSE;
    bmutex_lock(backend->mutex);
    connected = backend->connected;
    bmutex_unlock(backend->mutex);
    return connected;
}

bool_t cal_whatsapp_pop_event(WhatsappBackend *backend, CalWhatsappEvent *event)
{
    bool_t popped = FALSE;

    if (backend == NULL || event == NULL)
        return FALSE;
    bmutex_lock(backend->mutex);
    if (backend->event_head != backend->event_tail)
    {
        *event = backend->events[backend->event_head];
        backend->event_head = (backend->event_head + 1) % CAL_WA_MAX_EVENTS;
        popped = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return popped;
}

bool_t cal_whatsapp_send(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                         const char_t *text)
{
    const char_t *fields[4];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "send";
    fields[1] = jid;
    fields[2] = id;
    fields[3] = text;
    return i_write_line(backend, fields, 4);
}

bool_t cal_whatsapp_revoke(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                           const char_t *server)
{
    const char_t *fields[4];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "revoke";
    fields[1] = jid;
    fields[2] = id;
    fields[3] = server;
    return i_write_line(backend, fields, 4);
}

bool_t cal_whatsapp_send_file(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                              const CalFile *file, const bool_t photo)
{
    const char_t *fields[10];
    char_t width[16];
    char_t height[16];
    char_t seconds[16];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    bstd_sprintf(width, sizeof(width), "%u", (unsigned)file->width);
    bstd_sprintf(height, sizeof(height), "%u", (unsigned)file->height);
    bstd_sprintf(seconds, sizeof(seconds), "%u", (unsigned)file->seconds);
    fields[0] = "media";
    fields[1] = jid;
    fields[2] = id;
    fields[3] = photo == TRUE ? "photo" : file->video == TRUE ? "video" : "file";
    fields[4] = file->path;
    fields[5] = width;
    fields[6] = height;
    fields[7] = seconds;
    fields[8] = file->caption;
    fields[9] = file->poster != NULL ? file->poster : "";
    return i_write_line(backend, fields, 10);
}

bool_t cal_whatsapp_fetch_file(WhatsappBackend *backend, const char_t *jid, const char_t *id,
                               const char_t *remote)
{
    const char_t *fields[4];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "fetch";
    fields[1] = jid;
    fields[2] = id;
    fields[3] = remote;
    return i_write_line(backend, fields, 4);
}

bool_t cal_whatsapp_attend(WhatsappBackend *backend, const char_t *jid)
{
    const char_t *fields[2];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "attend";
    fields[1] = jid;
    return i_write_line(backend, fields, 2);
}

bool_t cal_whatsapp_writing(WhatsappBackend *backend, const char_t *jid, const bool_t writing)
{
    const char_t *fields[3];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "writing";
    fields[1] = jid;
    fields[2] = writing == TRUE ? "1" : "0";
    return i_write_line(backend, fields, 3);
}

bool_t cal_whatsapp_want_avatar(WhatsappBackend *backend, const char_t *jid)
{
    const char_t *fields[2];

    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    fields[0] = "avatar";
    fields[1] = jid;
    return i_write_line(backend, fields, 2);
}

void cal_whatsapp_logout(WhatsappBackend *backend)
{
    if (backend != NULL)
        i_stop(backend, "logout\n");
}

void cal_whatsapp_disconnect(WhatsappBackend *backend)
{
    if (backend != NULL)
        i_stop(backend, "quit\n");
}
