#pragma once

#include "compile.h"

// A game's components by what its files say, told by their words alone: nothing is checked, nothing said and nothing
// built. purr unity asks before it reads a project's prefabs and scenes, which hold the game's .purr components as
// Unity saves them: which components there are, and whether what it kept of their fields is of the game as it is now
// (cli/build.c, find_components).
typedef struct declared_components {
    const char **names; // Each one's whole name, `Combat.Health`, in the arena
    int count;
    char of[17]; // What the components are made of: the same as long as their fields and the types of those are
} declared_components;

// Of `inputs`, the Purr of the game and its packages, and after the first `purr` of them the game's C# as its front end
// lowered it, whose components are no part of it but whose types a .purr component's fields can have. A package that
// comes with purr counts in `of` by its name, as purr's version says what is in it; `every` reads those too, for their
// components' names. Uses the arena and forgets the lexer's symbols and the messages' sources, as a compile does.
void declared_read(const compile_input *inputs, int count, int purr, const codegen_options *opts, bool every,
                   declared_components *out);
