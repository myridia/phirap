#include "link.h"
#include "theme.h"

#include <string.h>

#if defined(__linux__)
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#else
#include <osapp/osapp.h>
#endif

static bool_t i_starts(const char_t *text, const uint32_t length, const char_t *start)
{
    uint32_t i;

    for (i = 0; start[i] != '\0'; i += 1)
    {
        char_t c;

        if (i >= length)
            return FALSE;
        c = text[i];
        if (c >= 'A' && c <= 'Z')
            c = (char_t)(c + 32);
        if (c != start[i])
            return FALSE;
    }
    return TRUE;
}

static bool_t i_has_scheme(const char_t *link, const uint32_t length)
{
    uint32_t i;

    for (i = 0; i < length && link[i] != '/' && link[i] != '?' && link[i] != '#'; i += 1)
    {
        if (link[i] == ':')
            return i + 1 < length && link[i + 1] >= '0' && link[i + 1] <= '9' ? FALSE : TRUE;
    }
    return FALSE;
}

bool_t cal_link_clean(const char_t *link, const uint32_t length, char_t *out, const uint32_t size)
{
    static const char_t *digits = "0123456789ABCDEF";
    static const char_t *scheme = "https://";
    uint32_t n = 0;
    uint32_t i;

    if (size < 16)
        return FALSE;
    out[0] = '\0';
    if (length == 0 || link[0] == '-')
        return FALSE;
    if (i_starts(link, length, "http://") == FALSE && i_starts(link, length, "https://") == FALSE)
    {
        if (i_has_scheme(link, length) == TRUE)
            return FALSE;
        n = (uint32_t)strlen(scheme);
        memcpy(out, scheme, n);
    }
    for (i = 0; i < length; i += 1)
    {
        unsigned char c = (unsigned char)link[i];

        if (c < 0x20 || c == 0x7F || n + 4 > size)
        {
            out[0] = '\0';
            return FALSE;
        }
        if (c >= 0x80 || strchr(" \"'<>\\^`{|}", (int)c) != NULL)
        {
            out[n++] = '%';
            out[n++] = digits[c >> 4];
            out[n++] = digits[c & 15];
        }
        else
        {
            out[n++] = (char_t)c;
        }
    }
    out[n] = '\0';
    return TRUE;
}

static bool_t i_start(const char_t *target)
{
#if defined(__linux__)
    pid_t child = fork();
    int result = 0;

    if (child < 0)
        return FALSE;
    if (child == 0)
    {
        if (fork() == 0)
        {
            cal_theme_clean_environment();
            execlp("xdg-open", "xdg-open", target, (char *)NULL);
        }
        _exit(0);
    }
    waitpid(child, &result, 0);
    return TRUE;
#else
#if defined(_WIN32)
    if (strlen(target) > 500)
        return FALSE;
#endif
    osapp_open_url(target);
    return TRUE;
#endif
}

bool_t cal_link_open(const char_t *url)
{
    uint32_t length = (uint32_t)strlen(url);

    if (i_starts(url, length, "http://") == FALSE && i_starts(url, length, "https://") == FALSE)
        return FALSE;
    return i_start(url);
}

bool_t cal_link_open_file(const char_t *path)
{
#if defined(__APPLE__)
    static const char_t *digits = "0123456789ABCDEF";
    char_t url[4096] = "file://";
    uint32_t n = 7;

    if (path[0] != '/')
        return FALSE;
    for (; *path != '\0'; path += 1)
    {
        unsigned char c = (unsigned char)*path;

        if (n + 4 > sizeof(url))
            return FALSE;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
            || strchr("/._-", (int)c) != NULL)
        {
            url[n++] = (char_t)c;
        }
        else
        {
            url[n++] = '%';
            url[n++] = digits[c >> 4];
            url[n++] = digits[c & 15];
        }
    }
    url[n] = '\0';
    return i_start(url);
#else
#if defined(__linux__)
    if (path[0] != '/')
        return FALSE;
#endif
    return i_start(path);
#endif
}
