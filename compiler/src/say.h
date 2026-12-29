#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

// What purr and purrc tell whoever ran them. Everything goes through here: what's wrong with the
// code, what purr itself can't do, what a compiler it ran printed, and how far a build is. Said as text for a
// terminal, or after say_json() (`--messages json`) as one JSON object a line, which every engine's plugin reads in
// place of the text:
//
//   {"event":"progress","step":"compiling C/C++","detail":"game.c","done":3,"of":12}
//   {"event":"message","severity":"error","file":"C:/Game/Assets/Hero.cs","line":12,"column":5,"text":"...", ...}
//   {"event":"end","result":0,"outputs":[...],"reads":[...]}
//
// It needs nothing else of the compiler, so a tool or a test that only prints links it alone.

#ifdef __GNUC__
#define SAY_FORMAT(at, from) __attribute__((format(printf, at, from)))
#else
#define SAY_FORMAT(at, from)
#endif

typedef enum say_severity {
    SAY_ERROR,
    SAY_WARNING,
    SAY_INFO, // Nothing to fix
} say_severity;

// The program saying it, "purr" or "purrc": what a message with no file starts with. "purrc" until it's called.
void say_program(const char *name);
// From here on, one JSON object a line, on stderr, where the text goes: what a command prints on stdout as its answer
// (`purr schedule --bindings`) stays the answer alone. Called before anything is said.
void say_json(void);
bool say_is_json(void);
// What's in `copy` is a copy of `of` with the same names, made to build from (an engine's shared .purr files beside
// its lowered ones): a message about a file there is said at the file it's a copy of, the one the developer wrote.
void say_copied(const char *copy, const char *of);
#define SAY_COPY_OF ".copy-of" // The file in such a folder that says which folder it's a copy of, for the purr that builds it
// The file `path` is a copy of, whole, or NULL where it's no copy. Malloc'd.
char *say_copy_of(const char *path);

// A message, and what's under it. `text` has no line end; more lines of it are the same message.
void say_error(const char *fmt, ...) SAY_FORMAT(1, 2);
void say_cant_write(const char *path); // A file or folder that couldn't be written, and what to do about it
void say_warning(const char *fmt, ...) SAY_FORMAT(1, 2);
void say_info(const char *fmt, ...) SAY_FORMAT(1, 2);
// The same at a file: a line or a column of 0 for none. No file (NULL) where the message names what it's about itself.
void say_error_at(const char *file, int line, int column, const char *fmt, ...) SAY_FORMAT(4, 5);
void say_warning_at(const char *file, int line, int column, const char *fmt, ...) SAY_FORMAT(4, 5);
void say_info_at(const char *file, int line, int column, const char *fmt, ...) SAY_FORMAT(4, 5);
// More about the message before it: what to do.
void say_note(const char *fmt, ...) SAY_FORMAT(1, 2);
// While it's on, a warning or an info isn't said, nor what's under it: for code compiled a second time in one command,
// whose warnings the first said.
void say_errors_alone(bool on);
// What a command was asked for and couldn't do, as an error whose `code` is a word of the command's own list, which the
// program that ran it goes by (purr register's "sign-in"). In a terminal it's the command's answer, on stdout:
// `sign-in: Nobody is signed in to PurrNet.`
void say_refused(const char *code, const char *fmt, ...) SAY_FORMAT(2, 3);
// What a command did, on stdout in a terminal ("purr: built the game in Builds").
void say_done(const char *fmt, ...) SAY_FORMAT(1, 2);

// A compiler's message, with everything known of its place.
typedef struct say_place {
    const char *file;          // NULL for none
    int line, column, element; // `element` a graph's, by its id, in place of a line
    bool brackets;             // `Hero.cs(12,5)`, as C#'s and C++'s own compilers write a place, not `hero.purr:12:5`
    // The line itself, for the excerpt. NULL for none.
    const char *source;
    size_t source_length;
    // Where in the Purr a front end wrote for it. NULL where that's the file itself.
    const char *purr;
    int purr_line, purr_column;
} say_place;

void say_at(say_severity severity, const say_place *at, const char *text);
void say_note_under(const char *text); // A note lined up under say_at's excerpt

// How far a build is: `step` says what's being done, `detail` (or NULL) with what, and `of` (0 for unknown) how many
// there are, of which `done` are. As text, only what `text` says it as (NULL: nothing).
void say_progress(const char *step, const char *detail, int done, int of, const char *text);

// Text as it is, with nothing before it: what a build was asked to measure (PURRC_TIMES), what build code logged.
void say_plain(const char *fmt, ...) SAY_FORMAT(1, 2);

// What a compiler or a linker purr ran printed: as it is in a terminal, and as JSON each of its messages one of ours,
// which is the only place that reads clang's and lld's text.
void say_output(const char *text);

// What the command made and read, for the `end` event. `kind` says what a file is to whoever ships it ("game", "pack").
void say_made(const char *kind, const char *file);
// A file (`kinds` NULL), or under a folder every file whose name ends with one of `kinds` (".h .cpp"; "" for every one),
// but in a hidden folder: a change to one makes what was made old. Said once, however many steps read it.
void say_read(const char *path, const char *kinds);
// The end of the command: the last thing said. One that failed has always said an error.
void say_end(int result);
// Something purr can't go on without, like memory: says it, and ends the program.
_Noreturn void say_fatal(const char *text);

// The warnings said since the program started are kept, so what's kept of a build can hold its own: a build with
// nothing to do says them again. say_so_far() is where they are now, the same as long as none is said, say_since(it)
// those said after it (malloc'd, "" for none), and say_again says them once more, as they were said first.
size_t say_so_far(void);
char *say_since(size_t so_far);
void say_again(const char *warnings);

// Whether what's printed to stderr is colored: it's a terminal that takes escape sequences, and NO_COLOR isn't set.
// For what else writes there, like a C compiler purr runs.
bool say_colored(void);
// A file's path as a message shows it: from the working directory when the file is under it, and whole otherwise.
const char *say_shown_path(const char *path);
