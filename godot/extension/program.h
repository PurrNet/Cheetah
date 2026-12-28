#pragma once

// A program the addon starts on Windows (addons/purr/build/purr_program.gd). Godot's OS.execute and OS.execute_with_pipe
// read the folder the process is in with two calls and name it as the new program's, while DirAccess, on any thread,
// moves the process into each folder it opens and back. The program then runs in one of the game's folders, or, where the
// folder's name grew between the two reads or the folder is gone, isn't started: "Could not create child process". Here
// the folder is the caller's to say, and nothing reads the process's.

#include <stdbool.h>
#include <stddef.h>

typedef struct purr_program {
    void *process;         // NULL: none
    void *in, *out, *errors;
} purr_program;

typedef enum purr_program_way {
    PURR_PROGRAM_PIPES,    // It's written to, and what it prints and its errors are read apart
    PURR_PROGRAM_TOGETHER, // It's told nothing, and its errors come with what it prints
    PURR_PROGRAM_PRINTS,   // It's told nothing, and its errors go nowhere
} purr_program_way;

// `argv` ends with NULL and is UTF-8, its first the program: a path, or a name on PATH. `folder` is where it runs, "" for
// the process's own. False with Windows' reason.
bool purr_program_start(purr_program *p, const char *const *argv, const char *folder, purr_program_way way, char *why, size_t size);
// Waits for something it prints (or, with `errors`, says as an error): 0 once it ended and all of it was read
size_t purr_program_read(purr_program *p, bool errors, void *data, size_t size);
void purr_program_write(purr_program *p, const void *data, size_t size);
bool purr_program_running(const purr_program *p);
int purr_program_code(const purr_program *p); // Waits for its end
void purr_program_kill(purr_program *p);
void purr_program_close(purr_program *p);     // Lets go of it: one that still runs runs on, with nothing more to read

// What a program printed, as UTF-8 to be freed: one that isn't is in the system's own code page. NULL with no memory
char *purr_program_text(const char *said, size_t size);
