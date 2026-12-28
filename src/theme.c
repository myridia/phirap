#include "theme.h"

#if defined(__linux__)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int i_CHANGED = 0;

static void __attribute__((constructor)) i_apply_theme(void)
{
    const char *home = getenv("HOME");
    char path[1200];
    char line[128];
    char theme = '0';
    FILE *file;

    if (home == NULL || strlen(home) > 1000)
        return;
    snprintf(path, sizeof(path), "%s/.config/phirap/settings.txt", home);
    file = fopen(path, "rb");
    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL)
    {
        if (strncmp(line, "theme=", 6) == 0)
            theme = line[6];
    }
    fclose(file);
    if (theme != '1' && theme != '2')
        return;
    setenv("GTK_THEME", theme == '1' ? "Adwaita" : "Adwaita:dark", 1);
    i_CHANGED = 1;
}

bool_t cal_theme_available(void)
{
    return TRUE;
}

void cal_theme_clean_environment(void)
{
    if (i_CHANGED == 1)
        unsetenv("GTK_THEME");
}

void cal_theme_restart(void)
{
    char path[2048];
    ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);

    if (length <= 0)
        return;
    path[length] = '\0';
    cal_theme_clean_environment();
    execl(path, path, (char *)NULL);
}

#else

bool_t cal_theme_available(void)
{
    return FALSE;
}

void cal_theme_clean_environment(void)
{
}

void cal_theme_restart(void)
{
}

#endif
