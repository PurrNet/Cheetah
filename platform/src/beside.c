#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__wasm__)
#define _DEFAULT_SOURCE
#endif

#include "beside.h"
#include "own_file.h"

#if !defined(__wasm__) && !defined(__ANDROID__)

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

static bool arguments_of(beside *a, const bool lines)
{
    uint32_t n = 0;
    char *p = a->text;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        if (n == BESIDE_ARGUMENTS) return false;
        a->args[n++] = p;
        if (lines) {
            while (*p && *p != '\n' && *p != '\r') p++;
        } else {
            char *to = p;
            bool quoted = false;
            for (; *p && (quoted || (*p != ' ' && *p != '\t')); p++) {
                if (*p == '"') quoted = !quoted;
                else *to++ = *p;
            }
            if (to < p) {
                if (*p) p++;
                *to = 0;
                continue;
            }
        }
        if (*p) *p++ = 0;
    }
    return n > 0;
}

static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb" PURR_OWN_FILE);
    if (!f) return NULL;
    char *text = calloc(1, BESIDE_TEXT);
    if (text) (void)!fread(text, 1, BESIDE_TEXT - 1u, f);
    fclose(f);
    return text;
}

bool beside_name(beside *a, const char *command, const char *file, const char *with)
{
    if (command) {
        a->text = malloc(strlen(command) + 1u);
        if (a->text) memcpy(a->text, command, strlen(command) + 1u);
    } else a->text = read_text(file);
    if (!a->text || !arguments_of(a, !command)) return false;
    const char *slash = NULL;
    for (const char *p = command ? "" : file; *p; p++) if (*p == '/' || *p == '\\') slash = p;
    if (slash) {
        const size_t n = (size_t)(slash - file);
        a->folder = calloc(1, n + 1u);
        if (a->folder) memcpy(a->folder, file, n);
    }
    const char *first = with ? with : a->args[0];
    const size_t room = strlen(first) + (a->folder ? strlen(a->folder) : 0u) + 2u;
    a->program = malloc(room);
    if (!a->program) abort();
    if (a->folder && strncmp(first, "./", 2) == 0) snprintf(a->program, room, "%s/%s", a->folder, first + 2);
    else snprintf(a->program, room, "%s", first);
    if (with) a->args[0] = a->program;
#ifndef _WIN32
    signal(SIGPIPE, SIG_IGN); // One that ended is found so by its end, not by this program's
#endif
    return true;
}

void beside_free(beside *a)
{
    free(a->text);
    free(a->program);
    free(a->folder);
    *a = (beside){0};
}

#ifdef _WIN32
// An argument onto a command line, as the C runtime takes one apart
static size_t quote(char *line, size_t n, const char *arg)
{
    if (n) line[n++] = ' ';
    line[n++] = '"';
    for (const char *p = arg;; p++) {
        uint32_t slashes = 0;
        for (; *p == '\\'; p++) slashes++;
        if (!*p) slashes *= 2u;
        else if (*p == '"') slashes = slashes * 2u + 1u;
        for (uint32_t i = 0; i < slashes; i++) line[n++] = '\\';
        if (!*p) break;
        line[n++] = *p;
    }
    line[n++] = '"';
    return n;
}

static wchar_t *wide(const char *text)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *out = n > 0 ? malloc((size_t)n * sizeof *out) : NULL;
    if (out) MultiByteToWideChar(CP_UTF8, 0, text, -1, out, n);
    return out;
}

bool beside_start(beside *a, char *why, const size_t size)
{
    SECURITY_ATTRIBUTES theirs = {.nLength = sizeof theirs, .bInheritHandle = TRUE};
    HANDLE in_read = NULL, in_write = NULL, out_read = NULL, out_write = NULL;
    bool ok = CreatePipe(&in_read, &in_write, &theirs, 1u << 16) && CreatePipe(&out_read, &out_write, &theirs, 1u << 16)
              && SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0) && SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
    DWORD mode = PIPE_NOWAIT;
    ok = ok && SetNamedPipeHandleState(in_write, &mode, NULL, NULL);
    size_t room = 1;
    for (uint32_t i = 0; a->args[i]; i++) room += 2u * strlen(i ? a->args[i] : a->program) + 3u; // Each letter a slash before a quote
    char *line = calloc(1, room);
    size_t n = line ? quote(line, 0, a->program) : 0;
    for (uint32_t i = 1; line && a->args[i]; i++) n = quote(line, n, a->args[i]);
    wchar_t *command = line ? wide(line) : NULL, *folder = a->folder ? wide(a->folder) : NULL;
    PROCESS_INFORMATION started = {0};
    if (ok && command && (folder || !a->folder)) {
        STARTUPINFOW startup = {.cb = sizeof startup, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in_read,
                                .hStdOutput = out_write, .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
        ok = CreateProcessW(NULL, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, folder, &startup, &started);
    } else ok = false;
    if (!ok) snprintf(why, size, "Windows error %lu", (unsigned long)GetLastError());
    free(line);
    free(command);
    free(folder);
    if (in_read) CloseHandle(in_read);
    if (out_write) CloseHandle(out_write);
    if (!ok) {
        if (in_write) CloseHandle(in_write);
        if (out_read) CloseHandle(out_read);
        return false;
    }
    CloseHandle(started.hThread);
    a->process = started.hProcess;
    a->in = in_write;
    a->from = out_read;
    return true;
}

void beside_close_input(beside *a)
{
    if (a->in) CloseHandle(a->in);
    a->in = NULL;
}

bool beside_ended(beside *a) { return WaitForSingleObject(a->process, 0) == WAIT_OBJECT_0; }

void beside_forget(beside *a, const bool kill_it)
{
    if (kill_it) TerminateProcess(a->process, 1);
    beside_close_input(a);
    CloseHandle(a->from);
    CloseHandle(a->process);
}

size_t beside_write(beside *a, const char *data, const size_t size)
{
    DWORD wrote = 0;
    return WriteFile(a->in, data, size < 4096u ? (DWORD)size : 4096u, &wrote, NULL) ? wrote : 0u;
}

size_t beside_read(beside *a, char *data, const size_t size)
{
    DWORD there = 0, got = 0;
    if (!PeekNamedPipe(a->from, NULL, 0, NULL, &there, NULL) || !there) return 0;
    return ReadFile(a->from, data, there < size ? there : (DWORD)size, &got, NULL) ? got : 0u;
}

void beside_nap(void) { Sleep(10); }
#else
bool beside_start(beside *a, char *why, const size_t size)
{
    int in[2] = {-1, -1}, out[2] = {-1, -1}, failed[2] = {-1, -1};
    if (pipe(in) || pipe(out) || pipe(failed)) {
        snprintf(why, size, "%s", strerror(errno));
        for (int i = 0; i < 2; i++) {
            if (in[i] >= 0) close(in[i]);
            if (out[i] >= 0) close(out[i]);
        }
        return false;
    }
    fcntl(in[1], F_SETFD, FD_CLOEXEC);
    fcntl(out[0], F_SETFD, FD_CLOEXEC);
    fcntl(failed[0], F_SETFD, FD_CLOEXEC);
    fcntl(failed[1], F_SETFD, FD_CLOEXEC);
    const pid_t pid = fork();
    if (pid == 0) {
        signal(SIGPIPE, SIG_DFL);
        setpgid(0, 0); // Ctrl+C in the server's terminal ends the server, whose going ends this
        if (dup2(in[0], 0) >= 0 && dup2(out[1], 1) >= 0 && (!a->folder || chdir(a->folder) == 0)) {
            if (in[0] > 2) close(in[0]);
            if (out[1] > 2) close(out[1]);
            execvp(a->args[0], a->args); // `./x` is of the folder it runs in now
            // One put beside the server on Windows came with no mark of being a program
            struct stat file;
            if (errno == EACCES && a->args[0][0] == '.' && stat(a->args[0], &file) == 0 && S_ISREG(file.st_mode)
                && chmod(a->args[0], (file.st_mode & 07777) | S_IXUSR) == 0) execvp(a->args[0], a->args);
        }
        const int error = errno;
        (void)!write(failed[1], &error, sizeof error);
        _exit(127);
    }
    close(in[0]);
    close(out[1]);
    close(failed[1]);
    int error = pid < 0 ? errno : 0;
    if (pid >= 0 && read(failed[0], &error, sizeof error) != (ssize_t)sizeof error) error = 0; // It closed as it ran
    close(failed[0]);
    if (error) {
        snprintf(why, size, "%s", strerror(error));
        if (pid > 0) waitpid(pid, NULL, 0);
        close(in[1]);
        close(out[0]);
        return false;
    }
    fcntl(in[1], F_SETFL, O_NONBLOCK);
    fcntl(out[0], F_SETFL, O_NONBLOCK);
    a->process = pid;
    a->in = in[1];
    a->from = out[0];
    return true;
}

void beside_close_input(beside *a)
{
    if (a->in >= 0) close(a->in);
    a->in = -1;
}

bool beside_ended(beside *a)
{
    if (!a->process) return true;
    int status;
    const pid_t got = waitpid(a->process, &status, WNOHANG);
    if (got != a->process && !(got < 0 && errno == ECHILD)) return false;
    a->process = 0;
    return true;
}

void beside_forget(beside *a, const bool kill_it)
{
    if (a->process && kill_it) kill(a->process, SIGKILL);
    if (a->process) waitpid(a->process, NULL, 0);
    a->process = 0;
    beside_close_input(a);
    close(a->from);
}

size_t beside_write(beside *a, const char *data, const size_t size)
{
    const ssize_t wrote = write(a->in, data, size);
    return wrote > 0 ? (size_t)wrote : 0u;
}

size_t beside_read(beside *a, char *data, const size_t size)
{
    const ssize_t got = read(a->from, data, size);
    return got > 0 ? (size_t)got : 0u;
}

void beside_nap(void)
{
    const struct timespec pause = {.tv_nsec = 10000000};
    nanosleep(&pause, NULL);
}
#endif

void beside_stop(beside *a)
{
    beside_close_input(a); // Which tells it to end
    uint32_t naps = 0;
    while (!beside_ended(a) && naps++ < 200u) beside_nap();
    beside_forget(a, naps > 200u);
}

#endif
