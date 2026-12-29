#include "upload.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(PHIRAP_HAVE_CURL)

#include <curl/curl.h>

#if defined(__linux__)
#include <dlfcn.h>
#endif

typedef struct _curl_t
{
    CURLcode (*global_init)(long flags);
    CURL *(*easy_init)(void);
    CURLcode (*easy_setopt)(CURL *curl, CURLoption option, ...);
    CURLcode (*easy_perform)(CURL *curl);
    CURLcode (*easy_getinfo)(CURL *curl, CURLINFO info, ...);
    void (*easy_cleanup)(CURL *curl);
    struct curl_slist *(*slist_append)(struct curl_slist *list, const char *text);
    void (*slist_free_all)(struct curl_slist *list);
} Curl;

static Curl i_CURL;
static int i_STATE = 0;

#if defined(__linux__)

static int i_function(void *library, const char *name, void *function, size_t size)
{
    void *symbol = dlsym(library, name);

    if (symbol == NULL || size != sizeof(symbol))
        return 0;
    memcpy(function, &symbol, size);
    return 1;
}

static int i_load(void)
{
    void *library = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);

    if (library == NULL)
        library = dlopen("libcurl-gnutls.so.4", RTLD_NOW | RTLD_LOCAL);
    if (library == NULL)
        return 0;
    return i_function(library, "curl_global_init", &i_CURL.global_init, sizeof(i_CURL.global_init))
           && i_function(library, "curl_easy_init", &i_CURL.easy_init, sizeof(i_CURL.easy_init))
           && i_function(library, "curl_easy_setopt", &i_CURL.easy_setopt, sizeof(i_CURL.easy_setopt))
           && i_function(library, "curl_easy_perform", &i_CURL.easy_perform,
                         sizeof(i_CURL.easy_perform))
           && i_function(library, "curl_easy_getinfo", &i_CURL.easy_getinfo,
                         sizeof(i_CURL.easy_getinfo))
           && i_function(library, "curl_easy_cleanup", &i_CURL.easy_cleanup,
                         sizeof(i_CURL.easy_cleanup))
           && i_function(library, "curl_slist_append", &i_CURL.slist_append,
                         sizeof(i_CURL.slist_append))
           && i_function(library, "curl_slist_free_all", &i_CURL.slist_free_all,
                         sizeof(i_CURL.slist_free_all));
}

#else

static int i_load(void)
{
    i_CURL.global_init = curl_global_init;
    i_CURL.easy_init = curl_easy_init;
    i_CURL.easy_setopt = curl_easy_setopt;
    i_CURL.easy_perform = curl_easy_perform;
    i_CURL.easy_getinfo = curl_easy_getinfo;
    i_CURL.easy_cleanup = curl_easy_cleanup;
    i_CURL.slist_append = curl_slist_append;
    i_CURL.slist_free_all = curl_slist_free_all;
    return 1;
}

#endif

int cal_upload_available(void)
{
    if (i_STATE == 0)
        i_STATE = i_load() != 0 && i_CURL.global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK ? 1 : -1;
    return i_STATE == 1 ? 1 : 0;
}

static size_t i_OnRead(char *buffer, size_t size, size_t count, void *data)
{
    const CalUpload *upload = (const CalUpload *)data;
    const size_t length = upload->read(upload->data, buffer, size * count);

    return length == CAL_UPLOAD_READ_FAILED ? CURL_READFUNC_ABORT : length;
}

static size_t i_OnAnswer(char *buffer, size_t size, size_t count, void *data)
{
    (void)buffer;
    (void)data;
    return size * count;
}

static int i_OnProgress(void *data, curl_off_t down_total, curl_off_t down, curl_off_t total,
                        curl_off_t sent)
{
    const CalUpload *upload = (const CalUpload *)data;
    unsigned int percent = 0;

    (void)down_total;
    (void)down;
    if (total > 0)
        percent = (unsigned int)((double)sent * 100.0 / (double)total);
    return upload->step(upload->data, percent) != 0 ? 0 : 1;
}

static struct curl_slist *i_headers(const char *text)
{
    struct curl_slist *list = NULL;
    char line[4096];

    while (*text != '\0')
    {
        const size_t length = strcspn(text, "\n");

        if (length > 0 && length < sizeof(line))
        {
            struct curl_slist *longer;

            memcpy(line, text, length);
            line[length] = '\0';
            longer = i_CURL.slist_append(list, line);
            if (longer != NULL)
                list = longer;
        }
        text += length;
        if (*text == '\n')
            text += 1;
    }
    return list;
}

static const char *i_problem(const CURLcode result, const long status)
{
    if (result == CURLE_READ_ERROR || result == CURLE_ABORTED_BY_CALLBACK)
        return "The file could not be read, or sending was stopped.";
    if (result == CURLE_COULDNT_RESOLVE_HOST || result == CURLE_COULDNT_CONNECT)
        return "The file server of your XMPP provider cannot be reached.";
    if (result == CURLE_OPERATION_TIMEDOUT)
        return "The connection was too slow. Please try again.";
    if (result == CURLE_PEER_FAILED_VERIFICATION || result == CURLE_SSL_CONNECT_ERROR
        || result == CURLE_SSL_CACERT_BADFILE)
        return "The file server of your XMPP provider has no valid certificate.";
    if (result != CURLE_OK)
        return "The connection to the file server was lost.";
    if (status == 413)
        return "The file is too large for your XMPP server.";
    return "The file server of your XMPP provider refused the file.";
}

int cal_upload_run(const CalUpload *upload, char *error, size_t size)
{
    struct curl_slist *headers;
    CURL *curl;
    CURLcode result;
    long status = 0;

    error[0] = '\0';
    curl = i_STATE == 1 && strncmp(upload->url, "https://", 8) == 0 ? i_CURL.easy_init() : NULL;
    if (curl == NULL)
    {
        strncpy(error, "The file cannot be sent to this server.", size - 1);
        error[size - 1] = '\0';
        return 0;
    }
    headers = i_headers(upload->headers);
    if (headers != NULL)
        i_CURL.slist_append(headers, "Expect:");
    i_CURL.easy_setopt(curl, CURLOPT_URL, upload->url);
    i_CURL.easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    i_CURL.easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    i_CURL.easy_setopt(curl, CURLOPT_INFILESIZE_LARGE, (curl_off_t)upload->size);
    i_CURL.easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    i_CURL.easy_setopt(curl, CURLOPT_READFUNCTION, i_OnRead);
    i_CURL.easy_setopt(curl, CURLOPT_READDATA, (void *)upload);
    i_CURL.easy_setopt(curl, CURLOPT_WRITEFUNCTION, i_OnAnswer);
    i_CURL.easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, i_OnProgress);
    i_CURL.easy_setopt(curl, CURLOPT_XFERINFODATA, (void *)upload);
    i_CURL.easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    i_CURL.easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    i_CURL.easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
    i_CURL.easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    i_CURL.easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 60L);
    result = i_CURL.easy_perform(curl);
    if (result == CURLE_OK)
        i_CURL.easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    i_CURL.easy_cleanup(curl);
    i_CURL.slist_free_all(headers);
    if (result == CURLE_OK && status >= 200 && status < 300)
        return 1;
    strncpy(error, i_problem(result, status), size - 1);
    error[size - 1] = '\0';
    return 0;
}

#else

int cal_upload_available(void)
{
    return 0;
}

int cal_upload_run(const CalUpload *upload, char *error, size_t size)
{
    (void)upload;
    if (size > 0)
        error[0] = '\0';
    return 0;
}

#endif
