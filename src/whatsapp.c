#include "whatsapp.h"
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
#define CAL_WA_FIELDS 8
#define CAL_WA_READ 4096
#define CAL_WA_LINE_MAX 4194304

struct _whatsapp_backend_t
{
    Thread *thread;
    Mutex *mutex;
    Proc *proc;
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

static bool_t i_command(char_t *command, const uint32_t size)
{
    char_t path[1100];
#if !defined(_WIN32)
    const char_t *p;
    uint32_t n;
#endif

    if (i_helper_path(path, sizeof(path)) == FALSE)
        return FALSE;
#if defined(_WIN32)
    if (strlen(path) + 3 > size)
        return FALSE;
    bstd_sprintf(command, size, "\"%s\"", path);
#else
    n = bstd_sprintf(command, size, "exec '");
    for (p = path; *p != '\0'; p += 1)
    {
        if (n + 8 > size)
            return FALSE;
        if (*p == '\'')
            n += bstd_sprintf(command + n, size - n, "'\\''");
        else
            command[n++] = *p;
    }
    command[n++] = '\'';
    command[n] = '\0';
#endif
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

    if (backend->proc == NULL)
        return FALSE;
    while (left > 0)
    {
        uint32_t written = 0;

        if (bproc_write(backend->proc, data, left, &written, NULL) == FALSE || written == 0)
            return FALSE;
        data += written;
        left -= written;
    }
    return TRUE;
}

static bool_t i_write_line(WhatsappBackend *backend, const char_t *command, const char_t *first,
                           const char_t *second)
{
    char_t *one = i_escape(first);
    char_t *two = i_escape(second);
    char_t *line = NULL;
    bool_t written = FALSE;

    if (one != NULL && two != NULL)
        line = cal_text_format("%s\t%s\t%s\n", command, one, two);
    if (line != NULL)
        written = i_write(backend, line);
    cal_text_free(&one);
    cal_text_free(&two);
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
    uint32_t received = 0;
    bool_t stopping;

    while (bproc_read(backend->proc, data, sizeof(data), &received, NULL) == TRUE)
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
        cal_text_free(&event.body);
}

static void i_stop(WhatsappBackend *backend, const char_t *command)
{
    if (backend->proc == NULL)
        return;
    bmutex_lock(backend->mutex);
    backend->stopping = TRUE;
    bmutex_unlock(backend->mutex);
    i_write(backend, command);
    bproc_write_close(backend->proc);
    bthread_wait(backend->thread);
    bthread_close(&backend->thread);
    bproc_wait(backend->proc);
    bproc_close(&backend->proc);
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
    char_t command[2400];

    if (backend == NULL || folder == NULL || folder[0] == '\0')
        return FALSE;
    cal_whatsapp_disconnect(backend);
    if (cal_whatsapp_available() == FALSE || i_command(command, sizeof(command)) == FALSE)
        return FALSE;
    backend->proc = bproc_exec(command, NULL);
    if (backend->proc == NULL)
        return FALSE;
    backend->stopping = FALSE;
    backend->connected = FALSE;
    backend->thread = bthread_create(i_thread_main, backend, WhatsappBackend);
    return i_write_line(backend, "start", folder, login == TRUE ? "login" : "run");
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

bool_t cal_whatsapp_send(WhatsappBackend *backend, const char_t *jid, const char_t *text)
{
    if (cal_whatsapp_is_connected(backend) == FALSE)
        return FALSE;
    return i_write_line(backend, "send", jid, text);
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
