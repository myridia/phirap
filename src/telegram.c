#include "telegram.h"
#include "text.h"

#include <nappgui.h>
#include <core/core.h>
#include <osbs/osbsall.h>
#include <sewer/bstd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <direct.h>
#include <io.h>
#include <stdint.h>
#include <sys/stat.h>
#define CAL_CREATE_DIR(path) _mkdir(path)
#define CAL_REMOVE_DIR(path) _rmdir(path)
#define CAL_PATH_SEP "\\"
#define CAL_PATH_SEP_CH '\\'
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#define CAL_CREATE_DIR(path) mkdir(path, 0700)
#define CAL_REMOVE_DIR(path) rmdir(path)
#define CAL_PATH_SEP "/"
#define CAL_PATH_SEP_CH '/'
#endif

#if PHIRAP_HAVE_TELEGRAM
#define CAL_TG_MESSAGE_UNITS 4000
#define CAL_TG_PHOTO_SIDE 1280
#define CAL_TG_TRANSFERS 32
#define CAL_TG_SENT 128
#define CAL_TG_REVOKES 16

struct TdJson;

extern struct TdJson *td_json_client_create(void);
extern void td_json_client_destroy(struct TdJson *client);
extern const char_t *td_json_client_receive(struct TdJson *client, const double timeout);
extern void td_json_client_send(struct TdJson *client, const char_t *request);
extern const char_t *td_json_client_execute(struct TdJson *client, const char_t *request);

#endif

typedef struct _transfer_t
{
    uint32_t file;
    uint32_t percent;
    char_t jid[64];
    char_t id[32];
} Transfer;

typedef struct _sent_t
{
    char_t jid[64];
    char_t id[32];
    char_t old[32];
} Sent;

typedef struct _revoke_t
{
    char_t jid[64];
    char_t id[32];
    char_t *server;
} Revoke;

struct _telegram_backend_t
{
    Mutex *mutex;
    CalTelegramEvent events[CAL_TG_MAX_EVENTS];
    uint32_t event_head;
    uint32_t event_tail;
    CalTelegramOut outgoing[CAL_TG_MAX_OUT];
    uint32_t out_head;
    uint32_t out_tail;
    char_t identity[128];
    char_t password[128];
    char_t api_id[32];
    char_t api_hash[64];
    char_t status_text[128];
    cal_status_t status;
    bool_t login;
    cal_login_state_t login_state;
    cal_login_state_t login_step;
    char_t login_note[256];
#if PHIRAP_HAVE_TELEGRAM
    char_t secret[128];
    bool_t secret_ready;
    bool_t phone_sent;
    char_t database[512];
    Thread *thread;
    struct TdJson *client;
    bool_t running;
    bool_t connected;
    bool_t ready_sent;
    bool_t parameters_sent;
    Transfer transfers[CAL_TG_TRANSFERS];
    uint32_t next_transfer;
    Sent sent[CAL_TG_SENT];
    uint32_t next_sent;
    Revoke revokes[CAL_TG_REVOKES];
    uint32_t next_revoke;
#endif
};

static void i_clear_queues(TelegramBackend *backend)
{
    bmutex_lock(backend->mutex);
    while (backend->event_head != backend->event_tail)
    {
        cal_text_free(&backend->events[backend->event_head].body);
        cal_text_free(&backend->events[backend->event_head].marks);
        cal_text_free(&backend->events[backend->event_head].remote);
        backend->event_head = (backend->event_head + 1) % CAL_TG_MAX_EVENTS;
    }
    while (backend->out_head != backend->out_tail)
    {
        cal_text_free(&backend->outgoing[backend->out_head].body);
        cal_text_free(&backend->outgoing[backend->out_head].path);
        cal_text_free(&backend->outgoing[backend->out_head].poster);
        cal_text_free(&backend->outgoing[backend->out_head].thumbnail);
        backend->out_head = (backend->out_head + 1) % CAL_TG_MAX_OUT;
    }
    backend->event_head = 0;
    backend->event_tail = 0;
    backend->out_head = 0;
    backend->out_tail = 0;
    bmutex_unlock(backend->mutex);
}

static bool_t i_push_event(TelegramBackend *backend, const CalTelegramEvent *event)
{
    bool_t pushed = FALSE;

    bmutex_lock(backend->mutex);
    if ((backend->event_tail + 1) % CAL_TG_MAX_EVENTS != backend->event_head)
    {
        backend->events[backend->event_tail] = *event;
        backend->event_tail = (backend->event_tail + 1) % CAL_TG_MAX_EVENTS;
        pushed = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return pushed;
}

bool_t cal_telegram_pop_event(TelegramBackend *backend, CalTelegramEvent *event)
{
    bool_t popped = FALSE;

    if (backend == NULL || event == NULL)
        return FALSE;

    bmutex_lock(backend->mutex);
    if (backend->event_head != backend->event_tail)
    {
        *event = backend->events[backend->event_head];
        backend->event_head = (backend->event_head + 1) % CAL_TG_MAX_EVENTS;
        popped = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return popped;
}

static bool_t i_push_out(TelegramBackend *backend, const CalTelegramOut *item)
{
    bool_t pushed = FALSE;

    bmutex_lock(backend->mutex);
    if ((backend->out_tail + 1) % CAL_TG_MAX_OUT != backend->out_head)
    {
        backend->outgoing[backend->out_tail] = *item;
        backend->out_tail = (backend->out_tail + 1) % CAL_TG_MAX_OUT;
        pushed = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return pushed;
}

static bool_t i_pop_out(TelegramBackend *backend, CalTelegramOut *item)
{
    bool_t popped = FALSE;

    bmutex_lock(backend->mutex);
    if (backend->out_head != backend->out_tail)
    {
        *item = backend->outgoing[backend->out_head];
        backend->out_head = (backend->out_head + 1) % CAL_TG_MAX_OUT;
        popped = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return popped;
}

static void i_connection_event(TelegramBackend *backend, const char_t *text)
{
    CalTelegramEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_CONNECTION;
    bstd_sprintf(event.text, sizeof(event.text), "%s",
                 text != NULL ? text : "Telegram connection changed");
    i_push_event(backend, &event);
}

static const char_t *i_find_key(const char_t *json, const char_t *key)
{
    char_t quoted[96];
    const char_t *p;
    size_t n;

    if (json == NULL || key == NULL)
        return NULL;
    bstd_sprintf(quoted, sizeof(quoted), "\"%s\"", key);
    n = strlen(quoted);
    p = json;
    while ((p = strstr(p, quoted)) != NULL)
    {
        const char_t *value = p + n;

        while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
            value += 1;
        if (*value == ':')
            return p;
        p += n;
    }
    return NULL;
}

static bool_t i_hex4(const char_t *text, uint32_t *code)
{
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i < 4; i += 1)
    {
        char_t c = text[i];

        value *= 16;
        if (c >= '0' && c <= '9')
            value += (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            value += (uint32_t)(c - 'a') + 10;
        else if (c >= 'A' && c <= 'F')
            value += (uint32_t)(c - 'A') + 10;
        else
            return FALSE;
    }
    *code = value;
    return TRUE;
}

static uint32_t i_utf8_encode(const uint32_t code, char_t *out)
{
    if (code < 0x80)
    {
        out[0] = (char_t)code;
        return 1;
    }
    if (code < 0x800)
    {
        out[0] = (char_t)(0xC0 | (code >> 6));
        out[1] = (char_t)(0x80 | (code & 0x3F));
        return 2;
    }
    if (code < 0x10000)
    {
        out[0] = (char_t)(0xE0 | (code >> 12));
        out[1] = (char_t)(0x80 | ((code >> 6) & 0x3F));
        out[2] = (char_t)(0x80 | (code & 0x3F));
        return 3;
    }
    out[0] = (char_t)(0xF0 | (code >> 18));
    out[1] = (char_t)(0x80 | ((code >> 12) & 0x3F));
    out[2] = (char_t)(0x80 | ((code >> 6) & 0x3F));
    out[3] = (char_t)(0x80 | (code & 0x3F));
    return 4;
}

static uint32_t i_utf8_trim(const char_t *text, const uint32_t size)
{
    uint32_t start = size;
    uint32_t need = 1;
    unsigned char lead;

    while (start > 0 && ((unsigned char)text[start - 1] & 0xC0) == 0x80)
        start -= 1;
    if (start == 0)
        return size;
    lead = (unsigned char)text[start - 1];
    if (lead >= 0xF0)
        need = 4;
    else if (lead >= 0xE0)
        need = 3;
    else if (lead >= 0xC0)
        need = 2;
    return size - (start - 1) < need ? start - 1 : size;
}

static bool_t i_json_string(const char_t *json, const char_t *key, char_t *out,
                            const uint32_t size)
{
    char_t quoted[96];
    const char_t *search;
    size_t keylen;

    if (json == NULL || key == NULL || out == NULL || size == 0)
        return FALSE;
    bstd_sprintf(quoted, sizeof(quoted), "\"%s\"", key);
    keylen = strlen(quoted);
    search = json;

    for (;;)
    {
        const char_t *p = i_find_key(search, key);
        const char_t *value;
        uint32_t n = 0;

        if (p == NULL)
            return FALSE;
        value = p + keylen;
        while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
            value += 1;
        if (*value == ':')
        {
            value += 1;
            while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
                value += 1;
        }
        if (*value == '"')
        {
            value += 1;
            while (*value != '\0' && *value != '"' && n + 1 < size)
            {
                if (*value == '\\' && value[1] != '\0')
                {
                    value += 1;
                    if (*value == 'n')
                        out[n++] = '\n';
                    else if (*value == 'r')
                        out[n++] = '\r';
                    else if (*value == 't')
                        out[n++] = '\t';
                    else if (*value == 'u')
                    {
                        uint32_t code = 0;
                        uint32_t low = 0;
                        uint32_t length;
                        char_t bytes[4];

                        if (i_hex4(value + 1, &code) == TRUE)
                        {
                            value += 4;
                            if (code >= 0xD800 && code <= 0xDBFF && value[1] == '\\'
                                && value[2] == 'u' && i_hex4(value + 3, &low) == TRUE
                                && low >= 0xDC00 && low <= 0xDFFF)
                            {
                                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                                value += 6;
                            }
                            if (code == 0 || (code >= 0xD800 && code <= 0xDFFF))
                                code = 0xFFFD;
                        }
                        else
                        {
                            code = 'u';
                        }
                        length = i_utf8_encode(code, bytes);
                        if (n + length >= size)
                            break;
                        memcpy(out + n, bytes, length);
                        n += length;
                    }
                    else
                        out[n++] = *value;
                }
                else
                {
                    out[n++] = *value;
                }
                value += 1;
            }
            if (*value != '"')
                n = i_utf8_trim(out, n);
            out[n] = '\0';
            return TRUE;
        }
        if ((*value >= '0' && *value <= '9') || *value == '-')
        {
            while (*value != '\0' && *value != ',' && *value != '}' && *value != ']'
                   && *value != ' ' && *value != '\t' && *value != '\r' && *value != '\n'
                   && n + 1 < size)
            {
                out[n++] = *value;
                value += 1;
            }
            out[n] = '\0';
            if (n > 0)
                return TRUE;
        }
        search = p + keylen;
    }
}

static bool_t i_json_bool(const char_t *json, const char_t *key)
{
    const char_t *p = i_find_key(json, key);
    char_t quoted[96];
    const char_t *value;

    if (p == NULL)
        return FALSE;
    bstd_sprintf(quoted, sizeof(quoted), "\"%s\"", key);
    value = p + strlen(quoted);
    while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
        value += 1;
    if (*value == ':')
    {
        value += 1;
        while (*value == ' ' || *value == '\t' || *value == '\r' || *value == '\n')
            value += 1;
    }
    return strncmp(value, "true", 4) == 0 ? TRUE : FALSE;
}

static bool_t i_has(const char_t *json, const char_t *text)
{
    return json != NULL && text != NULL && strstr(json, text) != NULL ? TRUE : FALSE;
}

static void i_json_escape(char_t *dst, const uint32_t size, const char_t *src)
{
    uint32_t n = 0;
    const char_t *p;

    if (dst == NULL || size == 0)
        return;
    dst[0] = '\0';
    if (src == NULL)
        return;

    for (p = src; *p != '\0' && n + 7 < size; p += 1)
    {
        if (*p == '"')
        {
            dst[n++] = '\\';
            dst[n++] = '"';
        }
        else if (*p == '\\')
        {
            dst[n++] = '\\';
            dst[n++] = '\\';
        }
        else if (*p == '\n')
        {
            dst[n++] = '\\';
            dst[n++] = 'n';
        }
        else if (*p == '\r')
        {
            dst[n++] = '\\';
            dst[n++] = 'r';
        }
        else if (*p == '\t')
        {
            dst[n++] = '\\';
            dst[n++] = 't';
        }
        else if ((unsigned char)*p >= 0x20)
        {
            dst[n++] = *p;
        }
    }
    dst[n] = '\0';
}

static bool_t i_is_bot_token(const char_t *text)
{
    const char_t *p;

    if (text == NULL || text[0] == '\0')
        return FALSE;
    p = text;
    while (*p >= '0' && *p <= '9')
        p += 1;
    return p > text && *p == ':' && p[1] != '\0' ? TRUE : FALSE;
}

static uint32_t i_hash_text(const char_t *text, uint32_t hash)
{
    const unsigned char *p;

    if (text == NULL)
        return hash;
    for (p = (const unsigned char *)text; *p != '\0'; p += 1)
    {
        hash ^= *p;
        hash *= 16777619u;
    }
    return hash;
}

static bool_t i_path_exists(const char_t *path)
{
#if defined(_WIN32)
    struct _stat info;
    return path != NULL && _stat(path, &info) == 0 ? TRUE : FALSE;
#else
    struct stat info;
    return path != NULL && stat(path, &info) == 0 ? TRUE : FALSE;
#endif
}

static void i_join_path(char_t *out, const uint32_t size, const char_t *base, const char_t *name)
{
    bstd_sprintf(out, size, "%s%s%s", base, CAL_PATH_SEP, name);
}

static bool_t i_copy_file(const char_t *src, const char_t *dst)
{
    char_t buffer[8192];
    FILE *input;
    FILE *output;
    size_t count;
    bool_t ok = TRUE;

    input = fopen(src, "rb");
    if (input == NULL)
        return FALSE;
    output = fopen(dst, "wb");
    if (output == NULL)
    {
        fclose(input);
        return FALSE;
    }
    while ((count = fread(buffer, 1, sizeof(buffer), input)) > 0)
    {
        if (fwrite(buffer, 1, count, output) != count)
        {
            ok = FALSE;
            break;
        }
    }
    fclose(input);
    fclose(output);
    return ok;
}

static bool_t i_copy_tree(const char_t *src, const char_t *dst)
{
    char_t child_src[512];
    char_t child_dst[512];

    if (rename(src, dst) == 0)
        return TRUE;

#if defined(_WIN32)
    struct _finddata_t info;
    intptr_t handle;
    char_t pattern[600];

    bstd_sprintf(pattern, sizeof(pattern), "%s%s*", src, CAL_PATH_SEP);
    handle = _findfirst(pattern, &info);
    if (handle == -1)
        return FALSE;
    CAL_CREATE_DIR(dst);
    do
    {
        if (strcmp(info.name, ".") == 0 || strcmp(info.name, "..") == 0)
            continue;
        i_join_path(child_src, sizeof(child_src), src, info.name);
        i_join_path(child_dst, sizeof(child_dst), dst, info.name);
        if ((info.attrib & _A_SUBDIR) != 0)
            i_copy_tree(child_src, child_dst);
        else
            i_copy_file(child_src, child_dst);
    } while (_findnext(handle, &info) == 0);
    _findclose(handle);
#else
    DIR *dir;
    struct dirent *entry;

    dir = opendir(src);
    if (dir == NULL)
        return FALSE;
    CAL_CREATE_DIR(dst);
    while ((entry = readdir(dir)) != NULL)
    {
        struct stat info;

        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        i_join_path(child_src, sizeof(child_src), src, entry->d_name);
        i_join_path(child_dst, sizeof(child_dst), dst, entry->d_name);
        if (stat(child_src, &info) == 0 && S_ISDIR(info.st_mode) != 0)
            i_copy_tree(child_src, child_dst);
        else
            i_copy_file(child_src, child_dst);
    }
    closedir(dir);
#endif

    return TRUE;
}

static void i_remove_tree(const char_t *path)
{
    char_t child[512];

#if defined(_WIN32)
    struct _finddata_t info;
    intptr_t handle;
    char_t pattern[600];

    bstd_sprintf(pattern, sizeof(pattern), "%s%s*", path, CAL_PATH_SEP);
    handle = _findfirst(pattern, &info);
    if (handle != -1)
    {
        do
        {
            if (strcmp(info.name, ".") == 0 || strcmp(info.name, "..") == 0)
                continue;
            i_join_path(child, sizeof(child), path, info.name);
            if ((info.attrib & _A_SUBDIR) != 0)
                i_remove_tree(child);
            else
                remove(child);
        } while (_findnext(handle, &info) == 0);
        _findclose(handle);
    }
#else
    DIR *dir;
    struct dirent *entry;

    dir = opendir(path);
    if (dir != NULL)
    {
        while ((entry = readdir(dir)) != NULL)
        {
            struct stat info;

            if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
                continue;
            i_join_path(child, sizeof(child), path, entry->d_name);
            if (stat(child, &info) == 0 && S_ISDIR(info.st_mode) != 0)
                i_remove_tree(child);
            else
                remove(child);
        }
        closedir(dir);
    }
#endif

    CAL_REMOVE_DIR(path);
}

static void i_move_tree(const char_t *src, const char_t *dst)
{
    if (i_copy_tree(src, dst) == TRUE && i_path_exists(src) == TRUE)
        i_remove_tree(src);
}

static void i_migrate_database(const char_t *target)
{
    const char_t *leaf;
    char_t legacy[512];

    if (target == NULL || i_path_exists(target) == TRUE)
        return;
    leaf = strrchr(target, CAL_PATH_SEP_CH);
    leaf = leaf != NULL ? leaf + 1 : target;
    bstd_sprintf(legacy, sizeof(legacy), "calantas%s", leaf + strlen("phirap"));
    if (strcmp(legacy, target) != 0 && i_path_exists(legacy) == TRUE)
        i_move_tree(legacy, target);
    bstd_sprintf(legacy, sizeof(legacy), "%s", "calantas-telegram");
    if (strcmp(legacy, target) != 0 && i_path_exists(legacy) == TRUE)
        i_move_tree(legacy, target);
}

static void i_test_database(char_t *out, const uint32_t size, const char_t *identity,
                            const char_t *api_id, const char_t *api_hash)
{
    char_t parent[512];
    char_t base[512];
    char_t name[128];
    uint32_t hash = 2166136261u;
    const char_t *root;

#if defined(_WIN32)
    root = getenv("APPDATA");
    if (root == NULL || root[0] == '\0')
        root = getenv("USERPROFILE");
    if (root == NULL || root[0] == '\0')
        root = ".";
    bstd_sprintf(parent, sizeof(parent), "%s\\Phirap", root);
#else
    root = getenv("HOME");
    if (root == NULL || root[0] == '\0')
        root = ".";
    bstd_sprintf(parent, sizeof(parent), "%s/.config", root);
#endif

    CAL_CREATE_DIR(parent);
    bstd_sprintf(base, sizeof(base), "%s%s%s", parent, CAL_PATH_SEP,
#if defined(_WIN32)
                 "tdlib");
#else
                 "phirap");
#endif
    CAL_CREATE_DIR(base);

    hash = i_hash_text(identity, hash);
    hash = i_hash_text(api_id, hash);
    hash = i_hash_text(api_hash, hash);
    bstd_sprintf(name, sizeof(name), "phirap-telegram-test-%08x", (unsigned int)hash);
    bstd_sprintf(out, size, "%s%s%s", base, CAL_PATH_SEP, name);
    i_migrate_database(out);
}

static bool_t i_valid_api_id_text(const char_t *text)
{
    bool_t nonzero;
    size_t i;
    size_t length;

    if (text == NULL)
        return FALSE;
    length = strlen(text);
    if (length == 0 || length > 10)
        return FALSE;
    nonzero = FALSE;
    for (i = 0; i < length; i += 1)
    {
        if (text[i] < '0' || text[i] > '9')
            return FALSE;
        if (text[i] != '0')
            nonzero = TRUE;
    }
    return nonzero;
}

static int i_parse_api_id(const char_t *text)
{
    int value;
    const char_t *p;

    value = 0;
    if (text == NULL)
        return 0;
    for (p = text; *p >= '0' && *p <= '9'; p += 1)
    {
        value = value * 10 + (int)(*p - '0');
    }
    return value;
}

#if PHIRAP_HAVE_TELEGRAM

static void i_set_parameters(struct TdJson *client, const char_t *api_id,
                             const char_t *api_hash, const char_t *database_directory)
{
    char_t hash[256];
    char_t request[2048];

    i_json_escape(hash, sizeof(hash), api_hash);
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"setTdlibParameters\","
                 "\"use_test_dc\":false,"
                 "\"database_directory\":\"%s\","
                 "\"files_directory\":\"\","
                 "\"database_encryption_key\":\"\","
                 "\"use_file_database\":true,\"use_chat_info_database\":true,"
                 "\"use_message_database\":true,\"use_secret_chats\":false,"
                 "\"api_id\":%d,\"api_hash\":\"%s\","
                 "\"system_language_code\":\"en\",\"device_model\":\"Desktop\","
                 "\"system_version\":\"Phirap\",\"application_version\":\"1.0\","
                 "\"enable_storage_optimizer\":true,\"ignore_file_names\":false}",
                 database_directory, i_parse_api_id(api_id), hash);
    td_json_client_send(client, request);
}

static bool_t i_send_auth_request(struct TdJson *client, const char_t *state,
                                  const char_t *identity,
                                  const char_t *api_id, const char_t *api_hash,
                                  const char_t *database_directory)
{
    char_t request[1024];
    char_t value[256];

    if (client == NULL || state == NULL)
        return FALSE;

    if (strcmp(state, "authorizationStateWaitTdlibParameters") == 0)
    {
        i_set_parameters(client, api_id, api_hash, database_directory);
        return TRUE;
    }
    if (strcmp(state, "authorizationStateWaitEncryptionKey") == 0)
    {
        td_json_client_send(client,
                            "{\"@type\":\"setDatabaseEncryptionKey\",\"new_encryption_key\":\"\"}");
        return TRUE;
    }
    if (strcmp(state, "authorizationStateWaitPhoneNumber") == 0
        || strcmp(state, "authorizationStateWaitBotToken") == 0)
    {
        i_json_escape(value, sizeof(value), identity);
        if (i_is_bot_token(identity) == TRUE)
            bstd_sprintf(request, sizeof(request),
                         "{\"@type\":\"setAuthenticationBotToken\",\"token\":\"%s\"}", value);
        else
            bstd_sprintf(request, sizeof(request),
                         "{\"@type\":\"setAuthenticationPhoneNumber\","
                         "\"phone_number\":\"%s\"}", value);
        td_json_client_send(client, request);
        return TRUE;
    }
    return FALSE;
}

static bool_t i_auth_state(const char_t *json, char_t *state, const uint32_t size)
{
    const char_t *anchor;

    if (json == NULL || state == NULL || size == 0)
        return FALSE;
    state[0] = '\0';
    anchor = strstr(json, "\"authorization_state\"");
    if (anchor != NULL && i_json_string(anchor, "@type", state, size) == TRUE)
        return TRUE;
    if (i_json_string(json, "@type", state, size) == TRUE
        && strncmp(state, "authorizationState", 18) == 0)
        return TRUE;
    state[0] = '\0';
    return FALSE;
}

static void i_send_ready_requests(TelegramBackend *backend, struct TdJson *client)
{
    if (backend->ready_sent == TRUE)
        return;
    backend->ready_sent = TRUE;
    td_json_client_send(client, "{\"@type\":\"getContacts\"}");
    td_json_client_send(client,
                        "{\"@type\":\"getChats\",\"offset_chat_id\":\"0\",\"limit\":100}");
}

static void i_photo_event(TelegramBackend *backend, const char_t *chat_id, const char_t *path)
{
    CalTelegramEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_PHOTO;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", chat_id);
    bstd_sprintf(event.text, sizeof(event.text), "%s", path);
    i_push_event(backend, &event);
}

static bool_t i_photo_file(TelegramBackend *backend, const char_t *chat_id, const char_t *file)
{
    char_t path[256];

    if (i_json_bool(file, "is_downloading_completed") == FALSE
        || i_json_string(file, "path", path, sizeof(path)) == FALSE || path[0] == '\0')
        return FALSE;
    i_photo_event(backend, chat_id, path);
    return TRUE;
}

static bool_t i_process_photo(TelegramBackend *backend, struct TdJson *client,
                              const char_t *chat_id, const char_t *json)
{
    const char_t *info = strstr(json, "\"chatPhotoInfo\"");
    const char_t *last = strstr(json, "\"last_message\"");
    const char_t *small_file;
    char_t file_id[32];
    char_t request[320];

    if (info == NULL || (last != NULL && info > last))
        return FALSE;
    small_file = strstr(info, "\"small\"");
    if (small_file == NULL)
        return FALSE;
    if (i_photo_file(backend, chat_id, small_file) == TRUE)
        return TRUE;
    if (i_json_string(small_file, "id", file_id, sizeof(file_id)) == FALSE)
        return FALSE;
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"downloadFile\",\"file_id\":%s,\"priority\":1,"
                 "\"offset\":0,\"limit\":0,\"synchronous\":true,\"@extra\":\"photo:%s\"}",
                 file_id, chat_id);
    td_json_client_send(client, request);
    return TRUE;
}

static void i_process_photo_update(TelegramBackend *backend, struct TdJson *client,
                                   const char_t *json)
{
    char_t chat_id[64];

    if (i_json_string(json, "chat_id", chat_id, sizeof(chat_id)) == FALSE)
        return;
    if (i_process_photo(backend, client, chat_id, json) == FALSE)
        i_photo_event(backend, chat_id, "");
}

static void i_process_file(TelegramBackend *backend, const char_t *json)
{
    char_t extra[96];

    if (i_json_string(json, "@extra", extra, sizeof(extra)) == TRUE
        && strncmp(extra, "photo:", 6) == 0)
        i_photo_file(backend, extra + 6, json);
}

static void i_read_event(TelegramBackend *backend, const char_t *chat, const char_t *last)
{
    CalTelegramEvent event;

    if (last[0] == '\0' || strcmp(last, "0") == 0)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_READ;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", chat);
    bstd_sprintf(event.text, sizeof(event.text), "%s", last);
    i_push_event(backend, &event);
}

static void i_process_read(TelegramBackend *backend, const char_t *json)
{
    char_t chat[128];
    char_t last[32];

    if (i_json_string(json, "chat_id", chat, sizeof(chat)) == TRUE
        && i_json_string(json, "last_read_outbox_message_id", last, sizeof(last)) == TRUE)
        i_read_event(backend, chat, last);
}

static void i_process_chat(TelegramBackend *backend, struct TdJson *client, const char_t *json)
{
    char_t last[32];
    const char_t *chat;
    char_t id[128];
    char_t title[64];
    char_t name[96];
    CalTelegramEvent event;

    chat = strstr(json, "\"chat\"");
    if (chat == NULL)
        chat = json;
    if (i_has(chat, "chatTypeSecret") == TRUE)
        return;
    if (i_json_string(chat, "id", id, sizeof(id)) == FALSE || id[0] == '\0')
        return;
    if (i_json_string(chat, "title", title, sizeof(title)) == FALSE || title[0] == '\0')
        bstd_sprintf(title, sizeof(title), "Telegram %s", id);

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_CONTACT;
    bstd_sprintf(name, sizeof(name), "%s", title);
    bstd_sprintf(event.name, sizeof(event.name), "%s", name);
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", id);
    i_push_event(backend, &event);
    if (i_json_string(chat, "last_read_outbox_message_id", last, sizeof(last)) == TRUE)
        i_read_event(backend, id, last);
    i_process_photo(backend, client, id, chat);
}

static const char_t *i_json_space(const char_t *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
        p += 1;
    return p;
}

static const char_t *i_json_skip(const char_t *p)
{
    uint32_t depth = 0;

    p = i_json_space(p);
    while (*p != '\0')
    {
        if (*p == '"')
        {
            p += 1;
            while (*p != '\0' && *p != '"')
            {
                if (*p == '\\' && p[1] != '\0')
                    p += 1;
                p += 1;
            }
            if (*p == '"')
                p += 1;
            if (depth == 0)
                return p;
        }
        else if (*p == '{' || *p == '[')
        {
            depth += 1;
            p += 1;
        }
        else if (*p == '}' || *p == ']')
        {
            if (depth == 0)
                return p;
            depth -= 1;
            p += 1;
            if (depth == 0)
                return p;
        }
        else if (*p == ',' && depth == 0)
        {
            return p;
        }
        else
        {
            p += 1;
        }
    }
    return p;
}

static const char_t *i_json_member(const char_t *object, const char_t *key, const char_t **value)
{
    const size_t length = strlen(key);
    const char_t *p;

    if (object == NULL || *object != '{')
        return NULL;
    p = i_json_space(object + 1);
    while (*p == '"')
    {
        const char_t *name = p;
        const char_t *end = i_json_skip(p);

        p = i_json_space(end);
        if (*p != ':')
            return NULL;
        p = i_json_space(p + 1);
        if ((size_t)(end - name) == length + 2 && strncmp(name + 1, key, length) == 0)
        {
            *value = p;
            return name;
        }
        p = i_json_space(i_json_skip(p));
        if (*p != ',')
            return NULL;
        p = i_json_space(p + 1);
    }
    return NULL;
}

static const char_t *i_member_object(const char_t *object, const char_t *key)
{
    const char_t *value = NULL;

    if (i_json_member(object, key, &value) == NULL || *value != '{')
        return NULL;
    return value;
}

static bool_t i_member_string(const char_t *object, const char_t *key, char_t *out,
                              const uint32_t size)
{
    const char_t *value = NULL;
    const char_t *name = i_json_member(object, key, &value);

    out[0] = '\0';
    if (name == NULL || (*value != '"' && *value != '-' && (*value < '0' || *value > '9')))
        return FALSE;
    return i_json_string(name, key, out, size) == TRUE && out[0] != '\0' ? TRUE : FALSE;
}

static bool_t i_member_bool(const char_t *object, const char_t *key)
{
    const char_t *value = NULL;

    if (i_json_member(object, key, &value) == NULL)
        return FALSE;
    return strncmp(value, "true", 4) == 0 ? TRUE : FALSE;
}

static char_t *i_member_text(const char_t *object, const char_t *key)
{
    const char_t *value = NULL;
    const char_t *name = i_json_member(object, key, &value);
    size_t size;
    char_t *text;

    if (name != NULL && *value == '{')
    {
        object = value;
        key = "text";
        name = i_json_member(object, key, &value);
    }
    if (name == NULL || *value != '"')
        return NULL;
    size = (size_t)(i_json_skip(value) - value) + 1;
    text = (char_t *)malloc(size);
    if (text == NULL)
        return NULL;
    if (i_json_string(name, key, text, (uint32_t)size) == FALSE || text[0] == '\0')
        cal_text_free(&text);
    return text;
}

static char_t *i_media_text(const char_t *content, const char_t *label, const char_t *detail)
{
    char_t *caption = i_member_text(content, "caption");
    char_t *text = cal_text_format("%s%s%s%s%s", label, detail[0] != '\0' ? " " : "", detail,
                                   caption != NULL ? ": " : "", caption != NULL ? caption : "");

    cal_text_free(&caption);
    return text;
}

static void i_duration(const char_t *object, char_t *out, const uint32_t size)
{
    char_t text[32];
    int seconds;

    out[0] = '\0';
    if (i_member_string(object, "duration", text, sizeof(text)) == FALSE)
        return;
    seconds = atoi(text);
    if (seconds > 0)
        bstd_sprintf(out, size, "(%d:%02d)", seconds / 60, seconds % 60);
}

static bool_t i_is_service(const char_t *type)
{
    static const char_t *names[] = {"messageChat", "messagePinMessage", "messageBasicGroup",
                                    "messageSupergroup", "messageForum", "messageVideoChat",
                                    "messageInviteVideoChat", "messageContactRegistered",
                                    "messageCustomServiceAction", "messageScreenshotTaken"};
    uint32_t i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); i += 1)
    {
        if (strncmp(type, names[i], strlen(names[i])) == 0)
            return TRUE;
    }
    return FALSE;
}

static char_t *i_content_text(const char_t *content)
{
    char_t type[80];
    char_t detail[256];
    char_t other[256];
    const char_t *object;

    detail[0] = '\0';
    if (i_member_string(content, "@type", type, sizeof(type)) == FALSE || i_is_service(type) == TRUE)
        return NULL;
    if (strcmp(type, "messageText") == 0)
        return i_member_text(content, "text");
    if (strcmp(type, "messageAnimatedEmoji") == 0)
        return i_member_text(content, "emoji");
    if (strcmp(type, "messagePhoto") == 0)
        return i_media_text(content, PHIRAP_PHOTO_LABEL, "");
    if (strcmp(type, "messageAnimation") == 0)
        return i_media_text(content, "🎬 Animation", "");
    if (strcmp(type, "messageVideo") == 0)
    {
        i_duration(i_member_object(content, "video"), detail, sizeof(detail));
        return i_media_text(content, "🎬 Video", detail);
    }
    if (strcmp(type, "messageVideoNote") == 0)
    {
        i_duration(i_member_object(content, "video_note"), detail, sizeof(detail));
        return i_media_text(content, "🎬 Video message", detail);
    }
    if (strcmp(type, "messageVoiceNote") == 0)
    {
        i_duration(i_member_object(content, "voice_note"), detail, sizeof(detail));
        return i_media_text(content, "🎤 Voice message", detail);
    }
    if (strcmp(type, "messageAudio") == 0)
    {
        object = i_member_object(content, "audio");
        if (i_member_string(object, "title", detail, sizeof(detail)) == FALSE)
            i_member_string(object, "file_name", detail, sizeof(detail));
        return i_media_text(content, "🎵 Music", detail);
    }
    if (strcmp(type, "messageDocument") == 0)
    {
        i_member_string(i_member_object(content, "document"), "file_name", detail, sizeof(detail));
        return i_media_text(content, "📄 File", detail);
    }
    if (strcmp(type, "messageSticker") == 0)
    {
        i_member_string(i_member_object(content, "sticker"), "emoji", detail, sizeof(detail));
        return i_media_text(content, "Sticker", detail);
    }
    if (strcmp(type, "messageDice") == 0)
    {
        i_member_string(content, "emoji", detail, sizeof(detail));
        i_member_string(content, "value", other, sizeof(other));
        return cal_text_format("%s %s", detail, other);
    }
    if (strcmp(type, "messageLocation") == 0)
    {
        object = i_member_object(content, "location");
        i_member_string(object, "latitude", detail, sizeof(detail));
        i_member_string(object, "longitude", other, sizeof(other));
        return cal_text_format("📍 Location: %s, %s", detail, other);
    }
    if (strcmp(type, "messageVenue") == 0)
    {
        object = i_member_object(content, "venue");
        i_member_string(object, "title", detail, sizeof(detail));
        i_member_string(object, "address", other, sizeof(other));
        return cal_text_format("📍 Place: %s, %s", detail, other);
    }
    if (strcmp(type, "messageContact") == 0)
    {
        object = i_member_object(content, "contact");
        i_member_string(object, "first_name", detail, sizeof(detail));
        i_member_string(object, "phone_number", other, sizeof(other));
        return cal_text_format("👤 Contact: %s, %s", detail, other);
    }
    if (strcmp(type, "messagePoll") == 0)
    {
        char_t *question = i_member_text(i_member_object(content, "poll"), "question");
        char_t *text = cal_text_format("📊 Poll: %s", question != NULL ? question : "");

        cal_text_free(&question);
        return text;
    }
    if (strcmp(type, "messageCall") == 0)
    {
        i_duration(content, detail, sizeof(detail));
        return cal_text_format("📞 %s %s", detail[0] != '\0' ? "Call" : "Missed call", detail);
    }
    return cal_text_copy("📎 Phirap cannot show this message yet. Open it in Telegram.");
}

static uint32_t i_utf16_bytes(const char_t *text, const uint32_t units)
{
    uint32_t count = 0;
    uint32_t i = 0;

    while (text[i] != '\0' && count < units)
    {
        count += (unsigned char)text[i] >= 0xF0 ? 2 : 1;
        i += 1;
        while (((unsigned char)text[i] & 0xC0) == 0x80)
            i += 1;
    }
    return i;
}

static void i_add_mark(char_t **marks, const char_t kind, const uint32_t start,
                       const uint32_t length, const char_t *url)
{
    char_t *longer = cal_text_format("%s%c %u %u %s\n", *marks != NULL ? *marks : "", kind,
                                     (unsigned)start, (unsigned)length, url);

    if (longer == NULL)
        return;
    cal_text_free(marks);
    *marks = longer;
}

static char_t *i_content_marks(const char_t *content, const char_t *body)
{
    const char_t *object = i_member_object(content, "text");
    const char_t *p = NULL;
    char_t *text;
    char_t *marks = NULL;
    uint32_t base;
    uint32_t count = 0;

    if (object == NULL)
        object = i_member_object(content, "caption");
    if (object == NULL || i_json_member(object, "entities", &p) == NULL || *p != '[')
        return NULL;
    text = i_member_text(object, "text");
    if (text == NULL)
        return NULL;
    if (strlen(text) > strlen(body))
    {
        cal_text_free(&text);
        return NULL;
    }
    base = (uint32_t)(strlen(body) - strlen(text));

    p = i_json_space(p + 1);
    while (*p == '{' && count < 64)
    {
        const char_t *type = i_member_object(p, "type");
        char_t name[64];
        char_t number[32];
        uint32_t start;
        uint32_t length;

        i_member_string(p, "offset", number, sizeof(number));
        start = (uint32_t)strtoul(number, NULL, 10);
        i_member_string(p, "length", number, sizeof(number));
        length = i_utf16_bytes(text, start + (uint32_t)strtoul(number, NULL, 10));
        start = i_utf16_bytes(text, start);
        length -= start;
        i_member_string(type, "@type", name, sizeof(name));
        if (strcmp(name, "textEntityTypeBold") == 0)
        {
            i_add_mark(&marks, 'b', base + start, length, "");
        }
        else if (strcmp(name, "textEntityTypeItalic") == 0)
        {
            i_add_mark(&marks, 'i', base + start, length, "");
        }
        else if (strcmp(name, "textEntityTypeUrl") == 0 || strcmp(name, "textEntityTypeTextUrl") == 0)
        {
            char_t *url = i_member_text(type, "url");

            if (url == NULL)
            {
                url = cal_text_copy(text + start);
                if (url != NULL)
                    url[length] = '\0';
            }
            if (url != NULL && strpbrk(url, "\r\n") == NULL)
                i_add_mark(&marks, 'a', base + start, length, url);
            cal_text_free(&url);
        }
        count += 1;
        p = i_json_space(i_json_skip(p));
        if (*p != ',')
            break;
        p = i_json_space(p + 1);
    }
    cal_text_free(&text);
    return marks;
}

static void i_image_event(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                          const char_t *file)
{
    const char_t *local = i_member_object(file, "local");
    CalTelegramEvent event;

    if (i_member_bool(local, "is_downloading_completed") == FALSE)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_IMAGE;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", chat_id);
    bstd_sprintf(event.id, sizeof(event.id), "%s", id);
    event.body = i_member_text(local, "path");
    if (event.body != NULL && i_push_event(backend, &event) == FALSE)
        cal_text_free(&event.body);
}

static void i_process_image(TelegramBackend *backend, const char_t *json)
{
    char_t extra[128];
    char_t *id;

    json = i_json_space(json);
    if (i_member_string(json, "@extra", extra, sizeof(extra)) == FALSE
        || strncmp(extra, "image:", 6) != 0)
        return;
    id = strrchr(extra, ':');
    if (id < extra + 6)
        return;
    *id = '\0';
    i_image_event(backend, extra + 6, id + 1, json);
}

static uint32_t i_member_number(const char_t *object, const char_t *key)
{
    char_t text[32];

    if (i_member_string(object, key, text, sizeof(text)) == FALSE)
        return 0;
    return (uint32_t)strtoul(text, NULL, 10);
}

static uint64_t i_member_size(const char_t *object, const char_t *key)
{
    char_t text[32];

    if (i_member_string(object, key, text, sizeof(text)) == FALSE || text[0] == '-')
        return 0;
    return (uint64_t)strtoull(text, NULL, 10);
}

static const char_t *i_content_file(const char_t *content)
{
    static const char_t *kinds[][3] = {{"messageVideo", "video", "video"},
                                       {"messageAnimation", "animation", "animation"},
                                       {"messageVideoNote", "video_note", "video"},
                                       {"messageVoiceNote", "voice_note", "voice"},
                                       {"messageAudio", "audio", "audio"},
                                       {"messageDocument", "document", "document"}};
    char_t type[80];
    uint32_t i;

    if (i_member_string(content, "@type", type, sizeof(type)) == FALSE
        || i_member_bool(content, "is_secret") == TRUE)
        return NULL;
    for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i += 1)
    {
        if (strcmp(type, kinds[i][0]) == 0)
            return i_member_object(i_member_object(content, kinds[i][1]), kinds[i][2]);
    }
    return NULL;
}

static bool_t i_extra(const char_t *json, const char_t *kind, char_t *jid, const uint32_t jid_size,
                      char_t *id, const uint32_t id_size)
{
    const size_t length = strlen(kind);
    char_t extra[128];
    char_t *last;

    if (i_member_string(json, "@extra", extra, sizeof(extra)) == FALSE
        || strncmp(extra, kind, length) != 0)
        return FALSE;
    last = strrchr(extra, ':');
    if (last < extra + length)
        return FALSE;
    *last = '\0';
    bstd_sprintf(jid, jid_size, "%s", extra + length);
    bstd_sprintf(id, id_size, "%s", last + 1);
    return TRUE;
}

static void i_file_event(TelegramBackend *backend, const cal_tg_event_type_t type,
                         const char_t *jid, const char_t *id, const uint32_t percent,
                         const char_t *local)
{
    CalTelegramEvent event;

    memset(&event, 0, sizeof(event));
    event.type = type;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", jid);
    bstd_sprintf(event.id, sizeof(event.id), "%s", id);
    event.width = percent;
    if (local != NULL)
        event.body = i_member_text(local, "path");
    if (i_push_event(backend, &event) == FALSE)
        cal_text_free(&event.body);
}

static void i_add_transfer(TelegramBackend *backend, const char_t *file, const char_t *jid,
                           const char_t *id)
{
    Transfer *transfer = &backend->transfers[backend->next_transfer];

    if (file == NULL || i_member_number(file, "id") == 0)
        return;
    backend->next_transfer = (backend->next_transfer + 1) % CAL_TG_TRANSFERS;
    memset(transfer, 0, sizeof(*transfer));
    transfer->file = i_member_number(file, "id");
    bstd_sprintf(transfer->jid, sizeof(transfer->jid), "%s", jid);
    bstd_sprintf(transfer->id, sizeof(transfer->id), "%s", id);
}

static Transfer *i_find_transfer(TelegramBackend *backend, const uint32_t file)
{
    uint32_t i;

    for (i = 0; file != 0 && i < CAL_TG_TRANSFERS; i += 1)
    {
        if (backend->transfers[i].file == file)
            return &backend->transfers[i];
    }
    return NULL;
}

static void i_process_progress(TelegramBackend *backend, const char_t *json)
{
    const char_t *file = i_member_object(i_json_space(json), "file");
    const char_t *remote = i_member_object(file, "remote");
    Transfer *transfer = i_find_transfer(backend, i_member_number(file, "id"));
    uint64_t size;
    uint64_t done;
    uint32_t percent;

    if (transfer == NULL)
        return;
    if (strncmp(transfer->id, "own-", 4) == 0)
    {
        if (i_member_bool(remote, "is_uploading_completed") == TRUE)
        {
            i_file_event(backend, ekCAL_TG_EVENT_PROGRESS, transfer->jid, transfer->id, 0, NULL);
            transfer->file = 0;
            return;
        }
        done = i_member_size(remote, "uploaded_size");
    }
    else
    {
        done = i_member_size(i_member_object(file, "local"), "downloaded_size");
    }
    size = i_member_size(file, "size");
    if (size == 0)
        size = i_member_size(file, "expected_size");
    if (size == 0)
        return;
    percent = done >= size ? 100 : (uint32_t)(done * 100 / size);
    if (percent < transfer->percent + 3 || percent == 0)
        return;
    transfer->percent = percent;
    i_file_event(backend, ekCAL_TG_EVENT_PROGRESS, transfer->jid, transfer->id, percent, NULL);
}

static void i_sent_event(TelegramBackend *backend, const char_t *jid, const char_t *id,
                         const char_t *server)
{
    CalTelegramEvent event;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_SENT;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", jid);
    bstd_sprintf(event.id, sizeof(event.id), "%s", id);
    bstd_sprintf(event.text, sizeof(event.text), "%s", server);
    i_push_event(backend, &event);
}

static void i_process_delivered(TelegramBackend *backend, const char_t *json)
{
    const char_t *message;
    char_t jid[64];
    char_t old[32];
    char_t server[32];
    uint32_t i;

    json = i_json_space(json);
    message = i_member_object(json, "message");
    if (i_member_string(json, "old_message_id", old, sizeof(old)) == FALSE
        || i_member_string(message, "chat_id", jid, sizeof(jid)) == FALSE
        || i_member_string(message, "id", server, sizeof(server)) == FALSE)
        return;
    for (i = 0; i < CAL_TG_SENT; i += 1)
    {
        Sent *sent = &backend->sent[i];

        if (strcmp(sent->old, old) == 0 && strcmp(sent->jid, jid) == 0)
        {
            i_sent_event(backend, jid, sent->id, server);
            memset(sent, 0, sizeof(*sent));
            return;
        }
    }
}

static Revoke *i_find_revoke(TelegramBackend *backend, const char_t *jid, const char_t *id)
{
    uint32_t i;

    for (i = 0; i < CAL_TG_REVOKES; i += 1)
    {
        Revoke *revoke = &backend->revokes[i];

        if (revoke->server != NULL && strcmp(revoke->jid, jid) == 0 && strcmp(revoke->id, id) == 0)
            return revoke;
    }
    return NULL;
}

static void i_process_properties(TelegramBackend *backend, struct TdJson *client, const char_t *json)
{
    char_t jid[64];
    char_t id[32];
    char_t *request = NULL;
    Revoke *revoke;

    json = i_json_space(json);
    if (i_extra(json, "may:", jid, sizeof(jid), id, sizeof(id)) == FALSE)
        return;
    revoke = i_find_revoke(backend, jid, id);
    if (revoke != NULL && i_member_bool(json, "can_be_deleted_for_all_users") == TRUE)
        request = cal_text_format("{\"@type\":\"deleteMessages\",\"chat_id\":\"%s\","
                                  "\"message_ids\":[%s],\"revoke\":true,\"@extra\":\"revoke:%s:%s\"}",
                                  jid, revoke->server, jid, id);
    if (revoke != NULL)
        cal_text_free(&revoke->server);
    if (request != NULL)
        td_json_client_send(client, request);
    else
        i_file_event(backend, ekCAL_TG_EVENT_REVOKE_FAILED, jid, id, 0, NULL);
    cal_text_free(&request);
}

static void i_process_done(TelegramBackend *backend, const char_t *json)
{
    char_t jid[64];
    char_t id[32];

    if (i_extra(i_json_space(json), "revoke:", jid, sizeof(jid), id, sizeof(id)) == TRUE)
        i_file_event(backend, ekCAL_TG_EVENT_REVOKED, jid, id, 0, NULL);
}

static void i_process_sent(TelegramBackend *backend, const char_t *json)
{
    char_t jid[64];
    char_t id[32];
    char_t server[32];
    Sent *sent;

    json = i_json_space(json);
    if (i_extra(json, "send:", jid, sizeof(jid), id, sizeof(id)) == FALSE || id[0] != 'o')
        return;
    i_add_transfer(backend, i_content_file(i_member_object(json, "content")), jid, id);
    if (i_member_string(json, "id", server, sizeof(server)) == FALSE)
        return;
    if (i_member_object(json, "sending_state") == NULL)
    {
        i_sent_event(backend, jid, id, server);
        return;
    }
    sent = &backend->sent[backend->next_sent];
    backend->next_sent = (backend->next_sent + 1) % CAL_TG_SENT;
    bstd_sprintf(sent->jid, sizeof(sent->jid), "%s", jid);
    bstd_sprintf(sent->id, sizeof(sent->id), "%s", id);
    bstd_sprintf(sent->old, sizeof(sent->old), "%s", server);
}

static void i_process_fetch(TelegramBackend *backend, struct TdJson *client, const char_t *json)
{
    char_t request[320];
    char_t file_id[32];
    char_t jid[64];
    char_t id[32];

    json = i_json_space(json);
    if (i_extra(json, "file:", jid, sizeof(jid), id, sizeof(id)) == TRUE)
    {
        const char_t *local = i_member_object(json, "local");
        Transfer *transfer = i_find_transfer(backend, i_member_number(json, "id"));

        if (transfer != NULL)
            transfer->file = 0;
        if (i_member_bool(local, "is_downloading_completed") == TRUE)
            i_file_event(backend, ekCAL_TG_EVENT_FILE, jid, id, 0, local);
        else
            i_file_event(backend, ekCAL_TG_EVENT_FAILED, jid, id, 0, NULL);
        return;
    }
    if (i_extra(json, "fetch:", jid, sizeof(jid), id, sizeof(id)) == FALSE
        || i_member_string(json, "id", file_id, sizeof(file_id)) == FALSE)
        return;
    i_add_transfer(backend, json, jid, id);
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"downloadFile\",\"file_id\":%s,\"priority\":8,"
                 "\"offset\":0,\"limit\":0,\"synchronous\":true,\"@extra\":\"file:%s:%s\"}",
                 file_id, jid, id);
    td_json_client_send(client, request);
}

static const char_t *i_photo_size(const char_t *content, uint32_t *width, uint32_t *height)
{
    const char_t *photo = i_member_object(content, "photo");
    const char_t *best = NULL;
    const char_t *p = NULL;

    *width = 0;
    *height = 0;
    if (photo == NULL || i_member_bool(content, "is_secret") == TRUE
        || i_json_member(photo, "sizes", &p) == NULL || *p != '[')
        return NULL;
    p = i_json_space(p + 1);
    while (*p == '{')
    {
        uint32_t w = i_member_number(p, "width");
        uint32_t h = i_member_number(p, "height");

        if (w > *width && w <= CAL_TG_PHOTO_SIDE && h <= CAL_TG_PHOTO_SIDE)
        {
            best = i_member_object(p, "photo");
            *width = w;
            *height = h;
        }
        p = i_json_space(i_json_skip(p));
        if (*p != ',')
            break;
        p = i_json_space(p + 1);
    }
    return best;
}

static void i_process_message(TelegramBackend *backend, struct TdJson *client, const char_t *json)
{
    const char_t *message = i_member_object(i_json_space(json), "message");
    const char_t *content = i_member_object(message, "content");
    const char_t *file;
    char_t chat_id[64];
    char_t id[32];
    char_t file_id[32];
    CalTelegramEvent event;

    if (message == NULL || i_member_bool(message, "is_outgoing") == TRUE)
        return;
    if (i_member_string(message, "chat_id", chat_id, sizeof(chat_id)) == FALSE)
        return;

    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_MESSAGE;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", chat_id);
    i_member_string(message, "id", id, sizeof(id));
    bstd_sprintf(event.id, sizeof(event.id), "%s", id);
    event.body = i_content_text(content);
    if (event.body == NULL)
        return;
    event.marks = i_content_marks(content, event.body);
    file = strncmp(event.body, PHIRAP_PHOTO_LABEL, strlen(PHIRAP_PHOTO_LABEL)) == 0
               ? i_photo_size(content, &event.width, &event.height) : NULL;
    if (i_content_file(content) != NULL)
    {
        event.remote = i_member_text(i_member_object(i_content_file(content), "remote"), "id");
        event.size = i_member_size(i_content_file(content), "size");
    }
    if (i_push_event(backend, &event) == FALSE)
    {
        cal_text_free(&event.body);
        cal_text_free(&event.marks);
        cal_text_free(&event.remote);
        return;
    }
    if (file == NULL)
        return;
    if (i_member_bool(i_member_object(file, "local"), "is_downloading_completed") == TRUE)
    {
        i_image_event(backend, chat_id, id, file);
    }
    else if (i_member_string(file, "id", file_id, sizeof(file_id)) == TRUE)
    {
        char_t request[320];

        bstd_sprintf(request, sizeof(request),
                     "{\"@type\":\"downloadFile\",\"file_id\":%s,\"priority\":16,"
                     "\"offset\":0,\"limit\":0,\"synchronous\":true,\"@extra\":\"image:%s:%s\"}",
                     file_id, chat_id, id);
        td_json_client_send(client, request);
    }
}

static void i_process_failed(TelegramBackend *backend, const char_t *json)
{
    const char_t *message;
    const Transfer *transfer;
    char_t jid[64];
    char_t id[32];

    json = i_json_space(json);
    if (i_extra(json, "may:", jid, sizeof(jid), id, sizeof(id)) == TRUE
        || i_extra(json, "revoke:", jid, sizeof(jid), id, sizeof(id)) == TRUE)
    {
        Revoke *revoke = i_find_revoke(backend, jid, id);

        if (revoke != NULL)
            cal_text_free(&revoke->server);
        i_file_event(backend, ekCAL_TG_EVENT_REVOKE_FAILED, jid, id, 0, NULL);
        return;
    }
    if (i_extra(json, "send:", jid, sizeof(jid), id, sizeof(id)) == TRUE
        || i_extra(json, "file:", jid, sizeof(jid), id, sizeof(id)) == TRUE
        || i_extra(json, "fetch:", jid, sizeof(jid), id, sizeof(id)) == TRUE)
    {
        i_file_event(backend, ekCAL_TG_EVENT_FAILED, jid, id, 0, NULL);
        return;
    }
    message = i_member_object(json, "message");
    if (i_member_string(message, "chat_id", jid, sizeof(jid)) == FALSE)
        return;
    transfer = i_find_transfer(backend, i_member_number(
                                            i_content_file(i_member_object(message, "content")), "id"));
    i_file_event(backend, ekCAL_TG_EVENT_FAILED, jid, transfer != NULL ? transfer->id : "-", 0, NULL);
}

static void i_request_chats(struct TdJson *client, const char_t *json)
{
    const char_t *p;
    char_t request[512];
    char_t id[64];
    uint32_t n;

    p = i_find_key(json, "chat_ids");
    if (p == NULL)
        return;
    p = strchr(p, '[');
    if (p == NULL)
        return;

    while (*p != '\0' && *p != ']')
    {
        if (*p != '-' && (*p < '0' || *p > '9'))
        {
            p += 1;
            continue;
        }

        n = 0;
        if (*p == '-' && n + 1 < sizeof(id))
            id[n++] = *p++;
        while (*p >= '0' && *p <= '9' && n + 1 < sizeof(id))
            id[n++] = *p++;
        id[n] = '\0';
        if (id[0] != '\0')
        {
            bstd_sprintf(request, sizeof(request),
                         "{\"@type\":\"getChat\",\"chat_id\":\"%s\"}", id);
            td_json_client_send(client, request);
        }
    }
}

static void i_login_set(TelegramBackend *backend, const cal_login_state_t state,
                        const char_t *note)
{
    bmutex_lock(backend->mutex);
    backend->login_state = state;
    if (state == ekCAL_LOGIN_CODE || state == ekCAL_LOGIN_PASSWORD)
        backend->login_step = state;
    bstd_sprintf(backend->login_note, sizeof(backend->login_note), "%s", note);
    bmutex_unlock(backend->mutex);
}

static const char_t *i_login_code_note(const char_t *json)
{
    const char_t *type = i_find_key(json, "type");
    char_t name[80];

    if (type != NULL && i_json_string(type, "@type", name, sizeof(name)) == TRUE)
    {
        if (strcmp(name, "authenticationCodeTypeTelegramMessage") == 0)
            return "Telegram sent a code to the Telegram app on your phone. Look for the chat named \"Telegram\".";
        if (strncmp(name, "authenticationCodeTypeSms", 25) == 0)
            return "Telegram sent you a code by SMS.";
        if (strcmp(name, "authenticationCodeTypeCall") == 0)
            return "Telegram is calling you to tell you the code.";
    }
    return "Telegram sent you a login code.";
}

static void i_login_auth_state(TelegramBackend *backend, struct TdJson *client,
                               const char_t *state, const char_t *json)
{
    if (strcmp(state, "authorizationStateWaitCode") == 0)
    {
        i_login_set(backend, ekCAL_LOGIN_CODE, i_login_code_note(json));
    }
    else if (strcmp(state, "authorizationStateWaitPassword") == 0)
    {
        i_login_set(backend, ekCAL_LOGIN_PASSWORD,
                    "Your account is protected with a password (two-step verification). Please enter it.");
    }
    else if (strcmp(state, "authorizationStateWaitRegistration") == 0)
    {
        i_login_set(backend, ekCAL_LOGIN_FAILED,
                    "This number has no Telegram account yet. Create one in the official Telegram app first.");
    }
    else if (strcmp(state, "authorizationStateWaitPhoneNumber") == 0
             || strcmp(state, "authorizationStateWaitTdlibParameters") == 0
             || strcmp(state, "authorizationStateWaitEncryptionKey") == 0)
    {
        if (strcmp(state, "authorizationStateWaitPhoneNumber") == 0)
        {
            if (backend->phone_sent == TRUE)
                return;
            backend->phone_sent = TRUE;
        }
        i_send_auth_request(client, state, backend->identity, backend->api_id,
                            backend->api_hash, backend->database);
    }
    else if (strncmp(state, "authorizationStateWait", 22) == 0)
    {
        i_login_set(backend, ekCAL_LOGIN_FAILED,
                    "Telegram asks for a login step that Phirap does not support yet. Log in once with the official Telegram app, then try again.");
    }
    else
    {
        i_login_set(backend, ekCAL_LOGIN_FAILED, "Telegram ended the login. Please try again.");
    }
}

static void i_login_error(TelegramBackend *backend, const char_t *json)
{
    cal_login_state_t state;
    cal_login_state_t step;
    char_t message[160];
    char_t note[256];

    bmutex_lock(backend->mutex);
    state = backend->login_state;
    step = backend->login_step;
    bmutex_unlock(backend->mutex);
    if (state != ekCAL_LOGIN_WAITING)
        return;
    if (i_json_string(json, "message", message, sizeof(message)) == FALSE)
        bstd_sprintf(message, sizeof(message), "%s", "unknown error");

    if (strstr(message, "PHONE_CODE_INVALID") != NULL)
        i_login_set(backend, ekCAL_LOGIN_CODE, "That code is wrong. Please try again.");
    else if (strstr(message, "PASSWORD_HASH_INVALID") != NULL)
        i_login_set(backend, ekCAL_LOGIN_PASSWORD, "That password is wrong. Please try again.");
    else if (strstr(message, "PHONE_CODE_EXPIRED") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "The code is no longer valid. Click Next to get a new one.");
    else if (strstr(message, "PHONE_NUMBER_INVALID") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "Telegram does not accept this phone number. Please check the country and every digit.");
    else if (strstr(message, "PHONE_NUMBER_BANNED") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "Telegram has blocked this phone number.");
    else if (strstr(message, "ACCESS_TOKEN") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "This bot token is not valid.");
    else if (strstr(message, "FLOOD") != NULL || strstr(message, "Too Many Requests") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "Too many tries. Telegram asks you to wait a while before you try again.");
    else if (strstr(message, "API_ID") != NULL || strstr(message, "api_id") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "Telegram does not accept this copy of Phirap (API ID or hash).");
    else if (strstr(message, "lock") != NULL)
        i_login_set(backend, ekCAL_LOGIN_FAILED, "This account is already open. Is Phirap running twice?");
    else
    {
        bstd_sprintf(note, sizeof(note), "Telegram says: %s", message);
        i_login_set(backend, step == ekCAL_LOGIN_IDLE ? ekCAL_LOGIN_FAILED : step, note);
    }
}

static void i_login_process_secret(TelegramBackend *backend, struct TdJson *client)
{
    cal_login_state_t step;
    char_t secret[128];
    char_t value[800];
    char_t request[1024];

    bmutex_lock(backend->mutex);
    if (backend->secret_ready == FALSE)
    {
        bmutex_unlock(backend->mutex);
        return;
    }
    backend->secret_ready = FALSE;
    step = backend->login_step;
    bstd_sprintf(secret, sizeof(secret), "%s", backend->secret);
    memset(backend->secret, 0, sizeof(backend->secret));
    bmutex_unlock(backend->mutex);

    i_json_escape(value, sizeof(value), secret);
    if (step == ekCAL_LOGIN_PASSWORD)
        bstd_sprintf(request, sizeof(request),
                     "{\"@type\":\"checkAuthenticationPassword\",\"password\":\"%s\"}", value);
    else
        bstd_sprintf(request, sizeof(request),
                     "{\"@type\":\"checkAuthenticationCode\",\"code\":\"%s\"}", value);
    td_json_client_send(client, request);
    memset(secret, 0, sizeof(secret));
    memset(value, 0, sizeof(value));
    memset(request, 0, sizeof(request));
}

static bool_t i_queue_is_busy(TelegramBackend *backend)
{
    uint32_t used;

    bmutex_lock(backend->mutex);
    used = (backend->event_tail + CAL_TG_MAX_EVENTS - backend->event_head) % CAL_TG_MAX_EVENTS;
    bmutex_unlock(backend->mutex);
    return used > CAL_TG_MAX_EVENTS / 4 * 3 ? TRUE : FALSE;
}

static void i_process_seen(TelegramBackend *backend, const char_t *json, const char_t *key)
{
    const char_t *object = i_json_space(json);
    const char_t *status = i_member_object(object, "status");
    char_t type[64];
    CalTelegramEvent event;

    if (status == NULL || i_queue_is_busy(backend) == TRUE)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_SEEN;
    if (i_member_string(object, key, event.jid, sizeof(event.jid)) == FALSE)
        return;
    i_member_string(status, "@type", type, sizeof(type));
    if (strcmp(type, "userStatusOnline") == 0)
    {
        event.seen = ekCAL_SEEN_ONLINE;
        event.when = i_member_number(status, "expires");
    }
    else if (strcmp(type, "userStatusOffline") == 0)
    {
        event.when = i_member_number(status, "was_online");
        event.seen = event.when > 0 ? ekCAL_SEEN_TIME : ekCAL_SEEN_UNKNOWN;
    }
    else if (strcmp(type, "userStatusRecently") == 0)
        event.seen = ekCAL_SEEN_RECENTLY;
    else if (strcmp(type, "userStatusLastWeek") == 0)
        event.seen = ekCAL_SEEN_WEEK;
    else if (strcmp(type, "userStatusLastMonth") == 0)
        event.seen = ekCAL_SEEN_MONTH;
    i_push_event(backend, &event);
}

static void i_process_last(TelegramBackend *backend, const char_t *json, const char_t *key)
{
    const char_t *object = i_json_space(json);
    const char_t *message = i_member_object(object, "last_message");
    CalTelegramEvent event;

    if (message == NULL || i_queue_is_busy(backend) == TRUE)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_LAST;
    event.when = i_member_number(message, "date");
    if (event.when == 0 || i_member_string(object, key, event.jid, sizeof(event.jid)) == FALSE)
        return;
    i_push_event(backend, &event);
}

static void i_request_user(struct TdJson *client, const char_t *json)
{
    const char_t *type = i_member_object(i_json_space(json), "type");
    char_t name[64];
    char_t id[32];
    char_t request[128];

    if (type == NULL || i_member_string(type, "@type", name, sizeof(name)) == FALSE
        || strcmp(name, "chatTypePrivate") != 0
        || i_member_string(type, "user_id", id, sizeof(id)) == FALSE)
        return;
    bstd_sprintf(request, sizeof(request), "{\"@type\":\"getUser\",\"user_id\":%s}", id);
    td_json_client_send(client, request);
}

static void i_typing_event(TelegramBackend *backend, const char_t *chat_id, const char_t *name,
                           const uint32_t kind)
{
    CalTelegramEvent event;

    if (i_queue_is_busy(backend) == TRUE)
        return;
    memset(&event, 0, sizeof(event));
    event.type = ekCAL_TG_EVENT_TYPING;
    bstd_sprintf(event.jid, sizeof(event.jid), "%s", chat_id);
    bstd_sprintf(event.name, sizeof(event.name), "%s", name);
    event.width = kind;
    i_push_event(backend, &event);
}

static void i_process_action(TelegramBackend *backend, struct TdJson *client, const char_t *json)
{
    const char_t *object = i_json_space(json);
    const char_t *action = i_member_object(object, "action");
    const char_t *sender = i_member_object(object, "sender_id");
    char_t type[64];
    char_t chat_id[32];
    char_t user_id[32];
    char_t request[192];
    uint32_t kind = 0;

    if (action == NULL || i_member_string(action, "@type", type, sizeof(type)) == FALSE
        || i_member_string(object, "chat_id", chat_id, sizeof(chat_id)) == FALSE)
        return;
    if (strcmp(type, "chatActionTyping") == 0)
        kind = 1;
    else if (strcmp(type, "chatActionRecordingVoiceNote") == 0)
        kind = 2;
    else if (strcmp(type, "chatActionCancel") != 0)
        return;
    if (kind == 0 || chat_id[0] != '-')
    {
        i_typing_event(backend, chat_id, "", kind);
        return;
    }
    if (sender == NULL || i_member_string(sender, "user_id", user_id, sizeof(user_id)) == FALSE)
    {
        i_typing_event(backend, chat_id, "Someone", kind);
        return;
    }
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"getUser\",\"user_id\":%s,\"@extra\":\"typing%u:%s\"}", user_id,
                 (unsigned)kind, chat_id);
    td_json_client_send(client, request);
}

static bool_t i_process_writer(TelegramBackend *backend, const char_t *json)
{
    const char_t *object = i_json_space(json);
    char_t extra[64];
    char_t first[48];
    char_t *name;

    if (i_member_string(object, "@extra", extra, sizeof(extra)) == FALSE
        || strncmp(extra, "typing", 6) != 0 || (extra[6] != '1' && extra[6] != '2')
        || extra[7] != ':')
        return FALSE;
    name = i_member_text(object, "first_name");
    first[0] = '\0';
    if (name != NULL && strlen(name) < sizeof(first))
        bstd_sprintf(first, sizeof(first), "%s", name);
    cal_text_free(&name);
    i_typing_event(backend, extra + 8, first[0] != '\0' ? first : "Someone",
                   (uint32_t)(extra[6] - '0'));
    return TRUE;
}

static void i_process_response(TelegramBackend *backend, struct TdJson *client,
                               const char_t *json)
{
    char_t type[80];
    char_t state[80];

    if (json == NULL || json[0] == '\0')
        return;
    state[0] = '\0';
    if (i_auth_state(json, state, sizeof(state)) == FALSE
        && strstr(json, "authorizationStateWaitTdlibParameters") != NULL)
        bstd_sprintf(state, sizeof(state), "%s", "authorizationStateWaitTdlibParameters");
    if (state[0] != '\0')
    {
        if (strcmp(state, "authorizationStateReady") == 0)
        {
            bmutex_lock(backend->mutex);
            backend->connected = TRUE;
            bmutex_unlock(backend->mutex);
            if (backend->login == TRUE)
            {
                i_login_set(backend, ekCAL_LOGIN_READY, "Logged in.");
                return;
            }
            i_connection_event(backend, "Telegram connected");
            i_send_ready_requests(backend, client);
        }
        else
        {
            if (strcmp(state, "authorizationStateWaitTdlibParameters") == 0)
            {
                if (backend->parameters_sent == TRUE)
                    return;
                backend->parameters_sent = TRUE;
            }
            if (backend->login == TRUE)
            {
                i_login_auth_state(backend, client, state, json);
                return;
            }
            if (strcmp(state, "authorizationStateWaitPhoneNumber") == 0
                && i_is_bot_token(backend->identity) == FALSE)
            {
                i_connection_event(backend, "Not logged in to Telegram. Open Accounts > Manage Accounts, click Edit, then Log In Again.");
                return;
            }
            if (strncmp(state, "authorizationStateWait", 22) != 0)
                return;
            if (i_send_auth_request(client, state, backend->identity,
                                    backend->api_id, backend->api_hash,
                                    backend->database) == FALSE)
                i_connection_event(backend, "Not logged in to Telegram. Open Accounts > Manage Accounts, click Edit, then Log In Again.");
        }
        return;
    }

    if (i_json_string(json, "@type", type, sizeof(type)) == FALSE)
        return;
    if (backend->login == TRUE)
    {
        if (strcmp(type, "error") == 0)
            i_login_error(backend, json);
        return;
    }
    if (strcmp(type, "updateNewChat") == 0 || strcmp(type, "chat") == 0)
    {
        i_process_chat(backend, client, json);
        if (strcmp(type, "chat") == 0)
        {
            i_process_last(backend, json, "id");
            i_request_user(client, json);
        }
    }
    else if (strcmp(type, "user") == 0)
    {
        if (i_process_writer(backend, json) == FALSE)
            i_process_seen(backend, json, "id");
    }
    else if (strcmp(type, "updateChatReadOutbox") == 0)
        i_process_read(backend, json);
    else if (strcmp(type, "updateChatAction") == 0)
        i_process_action(backend, client, json);
    else if (strcmp(type, "updateUserStatus") == 0)
        i_process_seen(backend, json, "user_id");
    else if (strcmp(type, "updateChatLastMessage") == 0)
        i_process_last(backend, json, "chat_id");
    else if (strcmp(type, "updateChatPhoto") == 0)
        i_process_photo_update(backend, client, json);
    else if (strcmp(type, "file") == 0)
    {
        i_process_file(backend, json);
        i_process_image(backend, json);
        i_process_fetch(backend, client, json);
    }
    else if (strcmp(type, "chats") == 0)
        i_request_chats(client, json);
    else if (strcmp(type, "updateNewMessage") == 0)
        i_process_message(backend, client, json);
    else if (strcmp(type, "updateFile") == 0)
        i_process_progress(backend, json);
    else if (strcmp(type, "message") == 0)
        i_process_sent(backend, json);
    else if (strcmp(type, "updateMessageSendSucceeded") == 0)
        i_process_delivered(backend, json);
    else if (strcmp(type, "messageProperties") == 0)
        i_process_properties(backend, client, json);
    else if (strcmp(type, "ok") == 0)
        i_process_done(backend, json);
    else if (strcmp(type, "updateMessageSendFailed") == 0 || strcmp(type, "error") == 0)
        i_process_failed(backend, json);
}

static size_t i_message_piece(const char_t *text)
{
    size_t gap = 0;
    size_t i = 0;
    uint32_t count = 0;

    while (text[i] != '\0')
    {
        unsigned char c = (unsigned char)text[i];
        uint32_t units = c >= 0xF0 ? 2 : ((c & 0xC0) == 0x80 ? 0 : 1);

        if (count + units > CAL_TG_MESSAGE_UNITS)
            return gap > i / 2 ? gap : i;
        count += units;
        i += 1;
        if (c == '\n' || c == ' ')
            gap = i;
    }
    return i;
}

static void i_send_message(struct TdJson *client, const CalTelegramOut *item)
{
    const char_t *text = item->body;
    char_t chat_id[256];

    i_json_escape(chat_id, sizeof(chat_id), item->jid);
    while (text != NULL && text[0] != '\0')
    {
        size_t length = i_message_piece(text);
        size_t size = length * 2 + 16;
        char_t *piece = cal_text_copy(text);
        char_t *escaped = (char_t *)malloc(size);
        char_t *request = NULL;

        if (piece != NULL && escaped != NULL)
        {
            piece[length] = '\0';
            i_json_escape(escaped, (uint32_t)size, piece);
            request = cal_text_format("{\"@type\":\"sendMessage\",\"@extra\":\"send:%s:%s\",\"chat_id\":\"%s\","
                                      "\"input_message_content\":{\"@type\":\"inputMessageText\","
                                      "\"text\":{\"@type\":\"formattedText\",\"text\":\"%s\"},"
                                      "\"disable_web_page_preview\":false}}",
                                      chat_id, item->id, chat_id, escaped);
        }
        if (request != NULL)
            td_json_client_send(client, request);
        cal_text_free(&request);
        cal_text_free(&escaped);
        cal_text_free(&piece);
        text += length;
    }
}

static char_t *i_escaped_copy(const char_t *text)
{
    size_t size = strlen(text) * 2 + 16;
    char_t *escaped = (char_t *)malloc(size);

    if (escaped != NULL)
        i_json_escape(escaped, (uint32_t)size, text);
    return escaped;
}

static void i_send_photo(struct TdJson *client, const CalTelegramOut *item)
{
    char_t chat_id[256];
    char_t *path = i_escaped_copy(item->path);
    char_t *caption = i_escaped_copy(item->body);
    char_t *request = NULL;

    i_json_escape(chat_id, sizeof(chat_id), item->jid);
    if (path != NULL && caption != NULL)
        request = cal_text_format("{\"@type\":\"sendMessage\",\"@extra\":\"send:%s:%s\",\"chat_id\":\"%s\","
                                  "\"input_message_content\":{\"@type\":\"inputMessagePhoto\","
                                  "\"photo\":{\"@type\":\"inputPhoto\","
                                  "\"photo\":{\"@type\":\"inputFileLocal\",\"path\":\"%s\"},"
                                  "\"width\":%u,\"height\":%u},"
                                  "\"caption\":{\"@type\":\"formattedText\",\"text\":\"%s\"}}}",
                                  chat_id, item->id, chat_id, path, (unsigned)item->width,
                                  (unsigned)item->height,
                                  caption);
    if (request != NULL)
        td_json_client_send(client, request);
    cal_text_free(&request);
    cal_text_free(&caption);
    cal_text_free(&path);
}

static char_t *i_video_pictures(const CalTelegramOut *item)
{
    char_t *poster = item->poster != NULL ? i_escaped_copy(item->poster) : NULL;
    char_t *thumbnail = item->thumbnail != NULL ? i_escaped_copy(item->thumbnail) : NULL;
    char_t *result = NULL;

    if (poster != NULL && thumbnail != NULL)
        result = cal_text_format("\"thumbnail\":{\"@type\":\"inputThumbnail\","
                                 "\"thumbnail\":{\"@type\":\"inputFileLocal\",\"path\":\"%s\"},"
                                 "\"width\":0,\"height\":0},"
                                 "\"cover\":{\"@type\":\"inputFileLocal\",\"path\":\"%s\"},",
                                 thumbnail, poster);
    cal_text_free(&thumbnail);
    cal_text_free(&poster);
    return result;
}

static void i_send_file(struct TdJson *client, const CalTelegramOut *item)
{
    char_t chat_id[256];
    char_t *path = i_escaped_copy(item->path);
    char_t *caption = i_escaped_copy(item->body);
    char_t *pictures = item->video == TRUE ? i_video_pictures(item) : NULL;
    char_t *content = NULL;
    char_t *request = NULL;

    i_json_escape(chat_id, sizeof(chat_id), item->jid);
    if (path != NULL && item->video == TRUE)
        content = cal_text_format("\"@type\":\"inputMessageVideo\",\"video\":{\"@type\":\"inputVideo\","
                                  "\"video\":{\"@type\":\"inputFileLocal\",\"path\":\"%s\"},%s"
                                  "\"duration\":%u,\"width\":%u,\"height\":%u,"
                                  "\"supports_streaming\":true}",
                                  path, pictures != NULL ? pictures : "", (unsigned)item->seconds,
                                  (unsigned)item->width, (unsigned)item->height);
    else if (path != NULL)
        content = cal_text_format("\"@type\":\"inputMessageDocument\","
                                  "\"document\":{\"@type\":\"inputDocument\","
                                  "\"document\":{\"@type\":\"inputFileLocal\",\"path\":\"%s\"}}",
                                  path);
    if (content != NULL && caption != NULL)
        request = cal_text_format("{\"@type\":\"sendMessage\",\"@extra\":\"send:%s:%s\","
                                  "\"chat_id\":\"%s\",\"input_message_content\":{%s,"
                                  "\"caption\":{\"@type\":\"formattedText\",\"text\":\"%s\"}}}",
                                  chat_id, item->id, chat_id, content, caption);
    if (request != NULL)
        td_json_client_send(client, request);
    cal_text_free(&request);
    cal_text_free(&content);
    cal_text_free(&pictures);
    cal_text_free(&caption);
    cal_text_free(&path);
}

static void i_send_fetch(struct TdJson *client, const CalTelegramOut *item)
{
    char_t *remote = i_escaped_copy(item->path);
    char_t *request = NULL;

    if (remote != NULL)
        request = cal_text_format("{\"@type\":\"getRemoteFile\",\"remote_file_id\":\"%s\","
                                  "\"@extra\":\"fetch:%s:%s\"}", remote, item->jid, item->id);
    if (request != NULL)
        td_json_client_send(client, request);
    cal_text_free(&request);
    cal_text_free(&remote);
}

static void i_send_chat(struct TdJson *client, const CalTelegramOut *item)
{
    char_t chat_id[256];
    char_t request[512];

    i_json_escape(chat_id, sizeof(chat_id), item->jid);
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"getChat\",\"chat_id\":\"%s\"}", chat_id);
    td_json_client_send(client, request);
}

static void i_send_writing(struct TdJson *client, const CalTelegramOut *item)
{
    char_t chat_id[256];
    char_t request[400];

    i_json_escape(chat_id, sizeof(chat_id), item->jid);
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"sendChatAction\",\"@extra\":\"action\",\"chat_id\":\"%s\","
                 "\"action\":{\"@type\":\"%s\"}}",
                 chat_id, item->width == 1 ? "chatActionTyping" : "chatActionCancel");
    td_json_client_send(client, request);
}

static void i_send_revoke(TelegramBackend *backend, struct TdJson *client, const CalTelegramOut *item)
{
    Revoke *revoke = i_find_revoke(backend, item->jid, item->id);
    char_t request[400];

    if (revoke == NULL)
    {
        revoke = &backend->revokes[backend->next_revoke];
        backend->next_revoke = (backend->next_revoke + 1) % CAL_TG_REVOKES;
    }
    cal_text_free(&revoke->server);
    bstd_sprintf(revoke->jid, sizeof(revoke->jid), "%s", item->jid);
    bstd_sprintf(revoke->id, sizeof(revoke->id), "%s", item->id);
    revoke->server = cal_text_copy(item->body);
    bstd_sprintf(request, sizeof(request),
                 "{\"@type\":\"getMessageProperties\",\"chat_id\":\"%s\",\"message_id\":%.*s,"
                 "\"@extra\":\"may:%s:%s\"}",
                 item->jid, (int)strcspn(item->body, ","), item->body, item->jid, item->id);
    td_json_client_send(client, request);
}

static void i_process_outgoing(TelegramBackend *backend, struct TdJson *client)
{
    CalTelegramOut item;

    while (i_pop_out(backend, &item) == TRUE)
    {
        if (item.type == ekCAL_TG_OUT_MESSAGE)
            i_send_message(client, &item);
        else if (item.type == ekCAL_TG_OUT_CHAT)
            i_send_chat(client, &item);
        else if (item.type == ekCAL_TG_OUT_PHOTO)
            i_send_photo(client, &item);
        else if (item.type == ekCAL_TG_OUT_FILE)
            i_send_file(client, &item);
        else if (item.type == ekCAL_TG_OUT_FETCH)
            i_send_fetch(client, &item);
        else if (item.type == ekCAL_TG_OUT_WRITING)
            i_send_writing(client, &item);
        else if (item.type == ekCAL_TG_OUT_REVOKE)
            i_send_revoke(backend, client, &item);
        cal_text_free(&item.body);
        cal_text_free(&item.path);
        cal_text_free(&item.poster);
        cal_text_free(&item.thumbnail);
    }
}

static uint32_t i_thread_main(TelegramBackend *backend)
{
    struct TdJson *client;
    bool_t running = TRUE;

    td_json_client_execute(NULL,
                           "{\"@type\":\"setLogVerbosityLevel\",\"new_verbosity_level\":1}");
    client = td_json_client_create();
    if (client == NULL)
    {
        i_connection_event(backend, "Could not create Telegram client");
        return 1;
    }

    bmutex_lock(backend->mutex);
    backend->client = client;
    backend->connected = FALSE;
    backend->ready_sent = FALSE;
    backend->parameters_sent = FALSE;
    bmutex_unlock(backend->mutex);

    td_json_client_send(client, "{\"@type\":\"getAuthorizationState\"}");

    while (running == TRUE)
    {
        const char_t *response = td_json_client_receive(client, 0.25);

        if (response != NULL)
            i_process_response(backend, client, response);
        i_process_outgoing(backend, client);
        if (backend->login == TRUE)
            i_login_process_secret(backend, client);
        bmutex_lock(backend->mutex);
        running = backend->running;
        bmutex_unlock(backend->mutex);
    }

    bmutex_lock(backend->mutex);
    backend->client = NULL;
    backend->connected = FALSE;
    bmutex_unlock(backend->mutex);

    td_json_client_destroy(client);
    i_connection_event(backend, "Telegram disconnected");
    return 0;
}

static void i_stop_thread(TelegramBackend *backend)
{
    if (backend == NULL || backend->thread == NULL)
        return;

    bmutex_lock(backend->mutex);
    backend->running = FALSE;
    bmutex_unlock(backend->mutex);

    bthread_wait(backend->thread);
    bthread_close(&backend->thread);
}

#endif

TelegramBackend *cal_telegram_create(void)
{
    TelegramBackend *backend = heap_new0(TelegramBackend);

    backend->mutex = bmutex_create();
    backend->status = ekCAL_AVAILABLE;
    bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s", "Available");
    return backend;
}

void cal_telegram_destroy(TelegramBackend **backend)
{
    if (backend == NULL || *backend == NULL)
        return;

#if PHIRAP_HAVE_TELEGRAM
    i_stop_thread(*backend);
    {
        uint32_t i;

        for (i = 0; i < CAL_TG_REVOKES; i += 1)
            cal_text_free(&(*backend)->revokes[i].server);
    }
#endif
    i_clear_queues(*backend);
    bmutex_close(&(*backend)->mutex);
    heap_delete(backend, TelegramBackend);
}

bool_t cal_telegram_available(void)
{
#if PHIRAP_HAVE_TELEGRAM
    return TRUE;
#else
    return FALSE;
#endif
}

bool_t cal_telegram_connect(TelegramBackend *backend, const char_t *identity,
                            const char_t *password, const char_t *api_id,
                            const char_t *api_hash)
{
    if (backend == NULL || identity == NULL || identity[0] == '\0'
        || i_valid_api_id_text(api_id) == FALSE
        || api_hash == NULL || api_hash[0] == '\0')
        return FALSE;

#if PHIRAP_HAVE_TELEGRAM
    char_t database[512];

    i_stop_thread(backend);
    i_test_database(database, sizeof(database), identity, api_id, api_hash);

    bmutex_lock(backend->mutex);
    bstd_sprintf(backend->identity, sizeof(backend->identity), "%s", identity);
    bstd_sprintf(backend->password, sizeof(backend->password), "%s",
                 password != NULL ? password : "");
    bstd_sprintf(backend->api_id, sizeof(backend->api_id), "%s", api_id);
    bstd_sprintf(backend->api_hash, sizeof(backend->api_hash), "%s", api_hash);
    bstd_sprintf(backend->database, sizeof(backend->database), "%s", database);
    backend->connected = FALSE;
    backend->ready_sent = FALSE;
    backend->parameters_sent = FALSE;
    backend->phone_sent = FALSE;
    backend->secret_ready = FALSE;
    backend->running = TRUE;
    bmutex_unlock(backend->mutex);
    i_clear_queues(backend);

    backend->thread = bthread_create(i_thread_main, backend, TelegramBackend);
    if (backend->thread == NULL)
    {
        bmutex_lock(backend->mutex);
        backend->running = FALSE;
        bmutex_unlock(backend->mutex);
        i_connection_event(backend, "Could not start Telegram worker");
        return FALSE;
    }

    return TRUE;
#else
    i_connection_event(backend, "Telegram unavailable: build with TDLib");
    return FALSE;
#endif
}

TelegramBackend *cal_telegram_login_start(const char_t *identity, const char_t *api_id,
                                          const char_t *api_hash)
{
    TelegramBackend *backend = cal_telegram_create();

    backend->login = TRUE;
    backend->login_state = ekCAL_LOGIN_WAITING;
    backend->login_step = ekCAL_LOGIN_IDLE;
    bstd_sprintf(backend->login_note, sizeof(backend->login_note), "%s", "Contacting Telegram...");
    if (cal_telegram_connect(backend, identity, "", api_id, api_hash) == FALSE)
        cal_telegram_destroy(&backend);
    return backend;
}

cal_login_state_t cal_telegram_login_state(TelegramBackend *backend, char_t *note,
                                           const uint32_t size)
{
    cal_login_state_t state;

    if (backend == NULL)
        return ekCAL_LOGIN_IDLE;
    bmutex_lock(backend->mutex);
    state = backend->login_state;
    if (note != NULL && size > 0)
        bstd_sprintf(note, size, "%s", backend->login_note);
    bmutex_unlock(backend->mutex);
    return state;
}

bool_t cal_telegram_login_send(TelegramBackend *backend, const char_t *secret)
{
#if PHIRAP_HAVE_TELEGRAM
    bool_t accepted = FALSE;

    if (backend == NULL || secret == NULL || secret[0] == '\0'
        || strlen(secret) >= sizeof(backend->secret))
        return FALSE;
    bmutex_lock(backend->mutex);
    if (backend->login_state == ekCAL_LOGIN_CODE || backend->login_state == ekCAL_LOGIN_PASSWORD)
    {
        bstd_sprintf(backend->secret, sizeof(backend->secret), "%s", secret);
        backend->secret_ready = TRUE;
        backend->login_state = ekCAL_LOGIN_WAITING;
        bstd_sprintf(backend->login_note, sizeof(backend->login_note), "%s", "Checking...");
        accepted = TRUE;
    }
    bmutex_unlock(backend->mutex);
    return accepted;
#else
    unref(backend);
    unref(secret);
    return FALSE;
#endif
}

bool_t cal_telegram_is_connected(const TelegramBackend *backend)
{
#if PHIRAP_HAVE_TELEGRAM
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

bool_t cal_telegram_send(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                         const char_t *text)
{
    CalTelegramOut item;

    if (backend == NULL || chat_id == NULL || chat_id[0] == '\0'
        || text == NULL || text[0] == '\0')
        return FALSE;
    if (cal_telegram_available() == FALSE || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_MESSAGE;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.id, sizeof(item.id), "%s", id);
    item.body = cal_text_copy(text);
    if (item.body == NULL)
        return FALSE;
    if (i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    return FALSE;
}

bool_t cal_telegram_revoke(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                           const char_t *server)
{
    CalTelegramOut item;

    if (backend == NULL || cal_telegram_available() == FALSE
        || cal_telegram_is_connected(backend) == FALSE || server == NULL || server[0] == '\0'
        || server[strspn(server, "0123456789,")] != '\0')
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_REVOKE;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.id, sizeof(item.id), "%s", id);
    item.body = cal_text_copy(server);
    if (item.body != NULL && i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    return FALSE;
}

bool_t cal_telegram_send_photo(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                               const char_t *path, const uint32_t width, const uint32_t height, const char_t *caption)
{
    CalTelegramOut item;

    if (backend == NULL || chat_id == NULL || chat_id[0] == '\0' || path == NULL || path[0] == '\0')
        return FALSE;
    if (cal_telegram_available() == FALSE || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_PHOTO;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.id, sizeof(item.id), "%s", id);
    item.body = cal_text_copy(caption != NULL ? caption : "");
    item.path = cal_text_copy(path);
    item.width = width;
    item.height = height;
    if (item.body != NULL && item.path != NULL && i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    cal_text_free(&item.path);
    return FALSE;
}

bool_t cal_telegram_send_file(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                              const CalFile *file)
{
    CalTelegramOut item;

    if (backend == NULL || cal_telegram_available() == FALSE
        || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_FILE;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.id, sizeof(item.id), "%s", id);
    item.body = cal_text_copy(file->caption);
    item.path = cal_text_copy(file->path);
    if (file->poster != NULL && file->thumbnail != NULL)
    {
        item.poster = cal_text_copy(file->poster);
        item.thumbnail = cal_text_copy(file->thumbnail);
    }
    item.video = file->video;
    item.seconds = file->seconds;
    item.width = file->width;
    item.height = file->height;
    if (item.body != NULL && item.path != NULL && i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.body);
    cal_text_free(&item.path);
    cal_text_free(&item.poster);
    cal_text_free(&item.thumbnail);
    return FALSE;
}

bool_t cal_telegram_fetch_file(TelegramBackend *backend, const char_t *chat_id, const char_t *id,
                               const char_t *remote)
{
    CalTelegramOut item;

    if (backend == NULL || cal_telegram_available() == FALSE
        || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_FETCH;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.id, sizeof(item.id), "%s", id);
    item.path = cal_text_copy(remote);
    if (item.path != NULL && i_push_out(backend, &item) == TRUE)
        return TRUE;
    cal_text_free(&item.path);
    return FALSE;
}

bool_t cal_telegram_writing(TelegramBackend *backend, const char_t *chat_id, const bool_t writing)
{
    CalTelegramOut item;

    if (cal_telegram_available() == FALSE || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;
    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_WRITING;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    item.width = writing == TRUE ? 1 : 0;
    return i_push_out(backend, &item);
}

bool_t cal_telegram_set_status(TelegramBackend *backend, const cal_status_t status,
                               const char_t *text)
{
    if (backend == NULL)
        return FALSE;

    bmutex_lock(backend->mutex);
    backend->status = status;
    bstd_sprintf(backend->status_text, sizeof(backend->status_text), "%s",
                 text != NULL && text[0] != '\0' ? text : "No status message");
    bmutex_unlock(backend->mutex);
    return TRUE;
}

bool_t cal_telegram_add_buddy(TelegramBackend *backend, const char_t *chat_id,
                              const char_t *name)
{
    CalTelegramOut item;
    size_t i;

    if (backend == NULL || chat_id == NULL || chat_id[0] == '\0')
        return FALSE;
    i = 0;
    if (chat_id[i] == '-')
        i += 1;
    if (chat_id[i] == '\0')
        return FALSE;
    for (; chat_id[i] != '\0'; i += 1)
    {
        if (chat_id[i] < '0' || chat_id[i] > '9')
            return FALSE;
    }
    if (cal_telegram_available() == FALSE || cal_telegram_is_connected(backend) == FALSE)
        return FALSE;

    memset(&item, 0, sizeof(item));
    item.type = ekCAL_TG_OUT_CHAT;
    bstd_sprintf(item.jid, sizeof(item.jid), "%s", chat_id);
    bstd_sprintf(item.name, sizeof(item.name), "%s", name != NULL ? name : "");
    return i_push_out(backend, &item);
}

bool_t cal_telegram_disconnect(TelegramBackend *backend)
{
#if PHIRAP_HAVE_TELEGRAM
    if (backend == NULL)
        return FALSE;
    i_stop_thread(backend);
    return TRUE;
#else
    unref(backend);
    return FALSE;
#endif
}
