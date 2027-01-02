#pragma once

#include <stdbool.h>
#include <stddef.h>

// Debug.Log and Debug.Assert, as generated code calls them.
//
// Output goes to stderr: the terminal under `purr run`, and the system's log on
// Android. On the web the game's own log goes to stdout instead, which is the
// page's `print` (console.log), and the engine's lines and every error to
// stderr, its `printErr` (console.error). A tick the client runs again after a
// rollback logs again, so a log of match state is best prefixed with Time.tick.
// Neither writes to the world, so the match stays the same on every machine
// with or without them.

// Prints `text` and a newline: the engine's own lines, said from no line of the game's.
void purr_debug_log(const char *text);

// A game's Debug.Log, as generated code calls it: `text` and a newline, and where the call is (the Purr file as the
// game was compiled, `#line`'s, and its line) for a listener to show beside it: `file` NULL for a game with its names
// stripped. What's printed has the text alone. An error is a line of this log too, one that starts with "Error: ", and
// goes where errors do.
void purr_debug_log_at(const char *text, const char *file, int line);

// ...and one in Purr that comes with Cheetah (Time.SetScale's, a built-in package's): a line of the engine's own.
void purr_debug_own_log_at(const char *text, const char *file, int line);

// What a line is to a listener: a Debug.Log, or an error of the game's code that it ran past (purr_debug_missed)
enum { PURR_DEBUG_LOG = 0, PURR_DEBUG_ERROR = 1 };

// Where Debug.Log's lines and the game's errors go beside where they're printed, each as it's said, on whichever thread
// says it: for a program that shows them itself (purr/embed.h hands them on, for Unity's Console). With its kind
// (PURR_DEBUG_LOG or PURR_DEBUG_ERROR) and where it was said: the file NULL and the line 0 for a line of the
// engine's own, or of a game compiled with its names stripped. NULL, as at the start, for nowhere else. A game's
// library has its own copy of this, which the host sets through purr_host_game.debug_log_to.
void purr_debug_log_to(void (*heard)(int kind, const char *text, const char *file, int line));

// A use of an entity the game's code was sure of found none (a World Get, Set or Edit the C# lowering marked
// Expected: a reference the developer didn't test, where Unity would have thrown). The code went on with zeros, or
// without the change; this says `text` as an error, with where (`file` NULL for a game with its names stripped),
// the first time this site misses and never again while the library is loaded: a site is its text, file and line. Any thread. Always false, for a generated expression to go on with.
bool purr_debug_missed(const char *text, const char *file, int line);

// An error that is said each time: `text`, and where in the game's code (`file` NULL for nowhere). Any thread.
void purr_debug_error(const char *text, const char *file, int line);

// ...and one whose text doesn't have to outlive the call.
void purr_debug_error_at(const char *text, const char *file, int line);

// An error of the game's that a package ran past (a shape Box3D can't make, a joint it can't hold), said the first time
// `key` comes and never again while the library is loaded: what makes two of them the same, which is the reason and what
// kind of entity it is, not which one, so a thousand of a kind spawned are one line. `text` is what's said. Neither has
// to outlive the call. Any thread.
void purr_debug_error_once(const char *key, const char *text);

// Prints to stderr, or `size` bytes of `text` to stdout, each whole. The players of `purr run --players` are processes that
// share both, and their lines would come out in pieces of each other: a C runtime writes what's longer than a stream's buffer
// in parts, and the one games have on Windows writes what isn't buffered a letter at a time. (On macOS another process's can
// still land in one that's longer than a pipe takes at once.)
void purr_debug_print(const char *format, ...) __attribute__((format(printf, 1, 2)));
void purr_debug_answer(const char *text, size_t size);

// Nothing when `ok`. Otherwise ends the program, naming the Purr file and
// line, the source line (`source`), and `message` when it isn't empty.
void purr_debug_assert(bool ok, const char *source, const char *file, int line, const char *message);
