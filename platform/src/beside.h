#pragma once

#include <stdbool.h>
#include <stddef.h>

// The program beside a dedicated server that checks who its players are (authenticator.h), as a process: named by a
// command or by the file <server>.authenticator, its standard input and output pipes that wait for nothing. The server
// starts it so, and `purr server-check` tries it so where the server is built (compiler/cli/server_check.c).

#ifdef _WIN32
typedef void *beside_pipe, *beside_process;
#else
typedef int beside_pipe, beside_process;
#endif

#define BESIDE_ARGUMENTS 64u
#define BESIDE_TEXT 8192u // The longest file that names one
#define BESIDE_ANSWER "purr-auth " // What each line of its that isn't its own output starts with
#define BESIDE_READY "ready" // ...and the rest of the one that says it can check players from now on

typedef struct {
    char *text;    // The arguments' bytes
    char *args[BESIDE_ARGUMENTS + 1];
    char *program; // args[0] as it's started: in the file's folder, where it's said from there
    char *folder;  // Where it runs; NULL for this program's own
    beside_process process;
    beside_pipe in, from;
} beside;

// What to start: `command`, a program and its arguments, with double quotes around one that has spaces. Or, with none,
// what `file` says: one on each line, in that file's folder, where a program that starts with `./` is. `with`, where it's
// given, is started in place of the program named. False where neither names one. beside_free either way.
bool beside_name(beside *b, const char *command, const char *file, const char *with);
bool beside_start(beside *b, char *why, size_t size); // False with why it can't be
bool beside_ended(beside *b);
size_t beside_write(beside *b, const char *data, size_t size); // How much it took of it
size_t beside_read(beside *b, char *data, size_t size);
void beside_close_input(beside *b);
void beside_forget(beside *b, bool kill_it); // One that has ended, or has to
void beside_stop(beside *b); // Tells it to end, and waits 2 seconds for that
void beside_nap(void);
void beside_free(beside *b);
