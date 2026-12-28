#pragma once

// What CreateProcessW is told on Windows, for whoever starts a program there: beside.c, and Godot's extension
// (godot/extension/program.c).

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// An argument onto a command line, as the C runtime takes one apart. It needs room for command_line_room of it.
static inline size_t command_line_quote(char *line, size_t n, const char *arg)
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

static inline size_t command_line_room(const char *arg) { return 2u * strlen(arg) + 3u; } // Each letter a slash before a quote

// UTF-8 as Windows takes it, to be freed: NULL where there's no memory
static inline wchar_t *command_line_wide(const char *text)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
    wchar_t *out = n > 0 ? malloc((size_t)n * sizeof *out) : NULL;
    if (out) MultiByteToWideChar(CP_UTF8, 0, text, -1, out, n);
    return out;
}
#endif
