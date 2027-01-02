#pragma once

#include "codegen.h"

// One file of a game.
typedef struct compile_input {
    const char *path;
    const char *package; // The package it's in, by name; NULL for the game's own files
    const char *text;    // Its text, when it isn't read from `path` (a Unity prefab, as `purr unity` makes it)
    bool game_text;      // ...and is the game's own code: what Unity's compile lowered of its C#, a file as another player has it
    bool builtin_package; // Built-in packages have dedicated host APIs, excluded from shared declarations.
} compile_input;

// The whole transpiler, as purrc and the purr command run it: reads the files,
// checks the program and writes the C (see codegen). The files compile in the
// order given, which decides the default order of systems: each package's
// files, then the game's, each by path. With
// `schedule`, it prints the tick's schedule there instead of writing code.
// Errors go to stderr; returns false after reporting them.
bool compile_inputs(const compile_input *inputs, int count, const codegen_options *opts, sb *schedule);

// What every file's #if conditions read as defined: the build's own symbols, and its packages. `inputs` stay the lexer's
// until its symbols are reset (lex_symbols_reset).
void compile_symbols(const compile_input *inputs, int count, const codegen_options *opts);

// TrackedTransform's declaration, for a game that names it: what tracked_prelude_add parses into the program, unless
// the game declares its own. The language server adds it as purrc does.
#define TRACKED_PRELUDE_PATH "<purr-tracked>"
bool tracked_prelude_wanted(const char *const *texts, const size_t *lens, int count);
const char *tracked_prelude(size_t *len);
bool tracked_prelude_add(program *prog, const source *src, token *toks);

// "dir/game.purr" -> "game", in the arena.
const char *path_stem(const char *path);
