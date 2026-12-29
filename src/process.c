#include "process.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)

#include <windows.h>

#define CAL_PROCESS_PATH 1024

struct _cal_process_t
{
    HANDLE process;
    HANDLE input;
    HANDLE output;
};

static void i_close(HANDLE *handle)
{
    if (*handle != NULL)
        CloseHandle(*handle);
    *handle = NULL;
}

CalProcess *cal_process_start(const char *program)
{
    WCHAR path[CAL_PROCESS_PATH];
    WCHAR command[CAL_PROCESS_PATH + 3];
    SECURITY_ATTRIBUTES attributes;
    STARTUPINFOW start;
    PROCESS_INFORMATION info;
    HANDLE child_input = NULL;
    HANDLE child_output = NULL;
    CalProcess *process;
    BOOL started = FALSE;

    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, program, -1, path, CAL_PROCESS_PATH) == 0)
        return NULL;
    process = (CalProcess *)calloc(1, sizeof(CalProcess));
    if (process == NULL)
        return NULL;

    command[0] = L'"';
    lstrcpyW(command + 1, path);
    lstrcatW(command, L"\"");
    memset(&attributes, 0, sizeof(attributes));
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    if (CreatePipe(&child_input, &process->input, &attributes, 0) != FALSE
        && CreatePipe(&process->output, &child_output, &attributes, 0) != FALSE
        && SetHandleInformation(process->input, HANDLE_FLAG_INHERIT, 0) != FALSE
        && SetHandleInformation(process->output, HANDLE_FLAG_INHERIT, 0) != FALSE)
    {
        memset(&start, 0, sizeof(start));
        memset(&info, 0, sizeof(info));
        start.cb = sizeof(start);
        start.dwFlags = STARTF_USESTDHANDLES;
        start.hStdInput = child_input;
        start.hStdOutput = child_output;
        started = CreateProcessW(path, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL,
                                 &start, &info);
    }
    i_close(&child_input);
    i_close(&child_output);
    if (started == FALSE)
    {
        i_close(&process->input);
        i_close(&process->output);
        free(process);
        return NULL;
    }
    CloseHandle(info.hThread);
    process->process = info.hProcess;
    return process;
}

CalProcess *cal_process_video_frame(const char *video)
{
    (void)video;
    return NULL;
}

int cal_process_read(CalProcess *process, unsigned char *data, unsigned int size, unsigned int *received)
{
    DWORD count = 0;
    const BOOL read = ReadFile(process->output, data, size, &count, NULL);

    *received = (unsigned int)count;
    return read != FALSE && count > 0 ? 1 : 0;
}

int cal_process_write(CalProcess *process, const unsigned char *data, unsigned int size,
                      unsigned int *written)
{
    DWORD count = 0;
    const BOOL sent = process->input != NULL ? WriteFile(process->input, data, size, &count, NULL) : FALSE;

    *written = (unsigned int)count;
    return sent != FALSE ? 1 : 0;
}

void cal_process_end_input(CalProcess *process)
{
    i_close(&process->input);
}

void cal_process_finish(CalProcess **process)
{
    if (process == NULL || *process == NULL)
        return;
    i_close(&(*process)->input);
    WaitForSingleObject((*process)->process, INFINITE);
    i_close(&(*process)->output);
    i_close(&(*process)->process);
    free(*process);
    *process = NULL;
}

#else

#include <nappgui.h>
#include <osbs/osbsall.h>

struct _cal_process_t
{
    Proc *proc;
    bool_t input;
};

static char *i_command(const char *before, const char *program, const char *after)
{
    char *command = (char *)malloc(strlen(before) + strlen(program) * 4 + strlen(after) + 3);
    char *out = command;

    if (command == NULL)
        return NULL;
    strcpy(out, before);
    out += strlen(before);
    *out++ = '\'';
    for (; *program != '\0'; program += 1)
    {
        if (*program == '\'')
        {
            memcpy(out, "'\\''", 4);
            out += 4;
        }
        else
        {
            *out++ = *program;
        }
    }
    *out++ = '\'';
    strcpy(out, after);
    return command;
}

static CalProcess *i_start(char *command)
{
    CalProcess *process = (CalProcess *)calloc(1, sizeof(CalProcess));

    if (command != NULL && process != NULL)
        process->proc = bproc_exec(command, NULL);
    free(command);
    if (process != NULL && process->proc == NULL)
    {
        free(process);
        return NULL;
    }
    if (process != NULL)
        process->input = TRUE;
    return process;
}

CalProcess *cal_process_start(const char *program)
{
    return i_start(i_command("exec ", program, ""));
}

CalProcess *cal_process_video_frame(const char *video)
{
    return i_start(i_command("exec ffmpeg -nostdin -v error -i ", video,
                             " -map 0:V:0 -frames:v 1 -vf thumbnail=30 -q:v 3 -f mjpeg - 2>/dev/null"));
}

int cal_process_read(CalProcess *process, unsigned char *data, unsigned int size, unsigned int *received)
{
    uint32_t count = 0;
    const bool_t read = bproc_read(process->proc, (byte_t *)data, (uint32_t)size, &count, NULL);

    *received = (unsigned int)count;
    return read == TRUE ? 1 : 0;
}

int cal_process_write(CalProcess *process, const unsigned char *data, unsigned int size,
                      unsigned int *written)
{
    uint32_t count = 0;
    const bool_t sent = process->input == TRUE
                            ? bproc_write(process->proc, (const byte_t *)data, (uint32_t)size, &count, NULL)
                            : FALSE;

    *written = (unsigned int)count;
    return sent == TRUE ? 1 : 0;
}

void cal_process_end_input(CalProcess *process)
{
    if (process->input == TRUE)
        bproc_write_close(process->proc);
    process->input = FALSE;
}

void cal_process_finish(CalProcess **process)
{
    if (process == NULL || *process == NULL)
        return;
    cal_process_end_input(*process);
    bproc_wait((*process)->proc);
    bproc_close(&(*process)->proc);
    free(*process);
    *process = NULL;
}

#endif
