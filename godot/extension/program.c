#include "program.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "command_line.h"

static void close_handle(void **h)
{
    if (*h && *h != INVALID_HANDLE_VALUE) CloseHandle(*h);
    *h = NULL;
}

// "The system cannot find the file specified (Windows error 2)"
static void say_why(const DWORD error, char *why, const size_t size)
{
    wchar_t wide[400] = L"";
    char text[1200] = "";
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS | FORMAT_MESSAGE_MAX_WIDTH_MASK, NULL, error, 0, wide, 400, NULL);
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, text, sizeof text, NULL, NULL);
    size_t n = strlen(text);
    while (n && (text[n - 1u] == ' ' || text[n - 1u] == '.')) text[--n] = 0;
    char *named = strstr(text, "%1"); // "%1 is not a valid Win32 application"
    if (named) *named = 0;
    if (n) snprintf(why, size, "%s%s%s (Windows error %lu)", text, named ? "the program" : "", named ? named + 2 : "", (unsigned long)error);
    else snprintf(why, size, "Windows error %lu", (unsigned long)error);
}

static wchar_t *command_of(const char *const *argv)
{
    size_t room = 1;
    for (uint32_t i = 0; argv[i]; i++) room += command_line_room(argv[i]);
    char *line = malloc(room);
    if (!line) return NULL;
    size_t n = command_line_quote(line, 0, argv[0]);
    for (size_t i = 0; i < n; i++) if (line[i] == '/') line[i] = '\\'; // The program's own path
    for (uint32_t i = 1; argv[i]; i++) n = command_line_quote(line, n, argv[i]);
    line[n] = 0;
    wchar_t *wide = command_line_wide(line);
    free(line);
    return wide;
}

bool purr_program_start(purr_program *p, const char *const *argv, const char *folder, const purr_program_way way, char *why, const size_t size)
{
    *p = (purr_program){0};
    SECURITY_ATTRIBUTES inherits = {.nLength = sizeof inherits, .bInheritHandle = TRUE};
    HANDLE in = NULL, out = NULL, errors = NULL; // Its ends
    wchar_t *command = command_of(argv), *where = folder && *folder ? command_line_wide(folder) : NULL;
    // Windows starts none in a folder of a longer path: it's the process's own then, which Windows itself passes on
    if (where && wcslen(where) >= MAX_PATH - 2u) {
        free(where);
        where = NULL;
    }
    bool ok = command && CreatePipe(&p->out, &out, &inherits, 1u << 16);
    if (way == PURR_PROGRAM_PIPES) {
        ok = ok && CreatePipe(&in, &p->in, &inherits, 1u << 16) && CreatePipe(&p->errors, &errors, &inherits, 1u << 16)
             && SetHandleInformation(p->in, HANDLE_FLAG_INHERIT, 0) && SetHandleInformation(p->errors, HANDLE_FLAG_INHERIT, 0);
    } else if (ok) {
        in = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherits, OPEN_EXISTING, 0, NULL);
        ok = in != INVALID_HANDLE_VALUE;
    }
    ok = ok && SetHandleInformation(p->out, HANDLE_FLAG_INHERIT, 0);
    // It's given these alone: another that starts at the same moment would hold this one's pipes open past its end
    HANDLE given[] = {in, out, errors};
    SIZE_T room = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &room);
    LPPROC_THREAD_ATTRIBUTE_LIST list = ok ? malloc(room) : NULL;
    const bool listed = list && InitializeProcThreadAttributeList(list, 1, 0, &room);
    ok = listed && UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, given, (errors ? 3u : 2u) * sizeof *given, NULL, NULL);
    PROCESS_INFORMATION started = {0};
    if (ok) {
        STARTUPINFOEXW startup = {
            .StartupInfo = {.cb = sizeof startup, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in, .hStdOutput = out,
                            .hStdError = way == PURR_PROGRAM_PIPES ? errors : way == PURR_PROGRAM_TOGETHER ? out : in},
            .lpAttributeList = list,
        };
        ok = CreateProcessW(NULL, command, NULL, NULL, TRUE, CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, NULL, where, &startup.StartupInfo,
                            &started);
    }
    if (!ok) say_why(GetLastError(), why, size);
    if (listed) DeleteProcThreadAttributeList(list);
    free(list);
    free(command);
    free(where);
    close_handle(&in);
    close_handle(&out);
    close_handle(&errors);
    if (!ok) {
        purr_program_close(p);
        return false;
    }
    CloseHandle(started.hThread);
    p->process = started.hProcess;
    return true;
}

size_t purr_program_read(purr_program *p, const bool errors, void *data, const size_t size)
{
    const HANDLE from = errors ? p->errors : p->out;
    DWORD got = 0;
    // A program may write nothing at all, which reads as 0 bytes and isn't its end
    while (from && ReadFile(from, data, (DWORD)size, &got, NULL)) if (got) return got;
    return 0;
}

void purr_program_write(purr_program *p, const void *data, const size_t size)
{
    DWORD wrote = 0;
    for (size_t at = 0; p->in && at < size; at += wrote) {
        if (!WriteFile(p->in, (const char *)data + at, (DWORD)(size - at), &wrote, NULL) || !wrote) return; // It ended
    }
}

bool purr_program_running(const purr_program *p) { return p->process && WaitForSingleObject(p->process, 0) == WAIT_TIMEOUT; }

int purr_program_code(const purr_program *p)
{
    DWORD code = (DWORD)-1;
    if (!p->process) return -1;
    WaitForSingleObject(p->process, INFINITE);
    GetExitCodeProcess(p->process, &code);
    return (int)code;
}

void purr_program_kill(purr_program *p)
{
    if (p->process) TerminateProcess(p->process, 1);
}

void purr_program_close(purr_program *p)
{
    close_handle(&p->in);
    close_handle(&p->out);
    close_handle(&p->errors);
    close_handle(&p->process);
}

char *purr_program_text(const char *said, const size_t size)
{
    const int length = (int)size;
    const UINT page = !size || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, said, length, NULL, 0) ? CP_UTF8 : CP_ACP;
    const int wide_length = size ? MultiByteToWideChar(page, 0, said, length, NULL, 0) : 0;
    wchar_t *wide = malloc(((size_t)wide_length + 1u) * sizeof *wide);
    if (!wide) return NULL;
    if (wide_length) MultiByteToWideChar(page, 0, said, length, wide, wide_length);
    const int n = wide_length ? WideCharToMultiByte(CP_UTF8, 0, wide, wide_length, NULL, 0, NULL, NULL) : 0;
    char *text = malloc((size_t)n + 1u);
    if (text) {
        if (n) WideCharToMultiByte(CP_UTF8, 0, wide, wide_length, text, n, NULL, NULL);
        text[n] = 0;
    }
    free(wide);
    return text;
}
