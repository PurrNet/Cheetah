#pragma once

#include <stdbool.h>

#include "shared_api.h"

// `purrc --csharp-api <out.cs>`: every built-in of Purr's as C# declarations, which game code written in C# compiles
// against. It's written from the compiler's own tables: the built-in
// functions and constants (builtins.c), the settings, the built-in types (types.c), and the declarations the checker
// makes for every program (check.c: Time, Owner, Transform, Session, the events, the enums, the devices) and the
// Purr code it compiles in (web.purr, storage.purr). The calls the checker takes by name, which
// no table lists (Session.Open, Scene.Load, Wait.Seconds, a grid's methods...), are written here.
// The bodies are never run: the lowering reads the signatures. False after saying why on stderr.
bool csharp_api_write(const char *path);

// `purrc --csharp-api-godot <out.cs>`: the same for Godot's addon, in Godot's types (Vector3, Transform3D): Math, World,
// Wait and LocalEntity. The rest of Godot's API is written by hand (godot/addons/purr/csharp/Api).
bool csharp_api_godot_write(const char *path);

struct program;
struct sb;

// `purrc --words`: the names that aren't free in Purr, as JSON, which tools/purr_words.mjs writes for each front end
// that isn't in C: "words" are written '@name' (lex_is_keyword), "leading" only where they name a type or a function
// (lex_is_word), and "builtin", "generic" and "engine" can't name a type, a function or a constant ("engine" can in a
// namespace, and "generic" where the game never uses the built-in one).
bool purr_words_print(void);

// `purrc --csharp-data`: what a checked program's files declare, as C# for game C# outside Unity (purr-cs --purr): a
// data struct of each type and each enum as purr unity writes them (csharp_data.h), and each namespace's functions as
// the statics of a class of its last name (`PurrNet.Cheetah.Game.Box3D.Box3D`). Into `out`. With `nodes`, the components that
// Godot has a node of (shared_find, for SHARED_CSHARP), a function that takes one takes its node too.
typedef enum csharp_target {
    CSHARP_STANDALONE,
    CSHARP_UNITY_HELPERS, // Unity's schema writer emits the data structs itself.
    CSHARP_GODOT
} csharp_target;
void csharp_data_print(const struct program *prog, struct sb *out, csharp_target target, const shared_api *nodes);

// ...and the script of each: PurrNet.Cheetah.Game.Duel.DuelPlayer in purr.generated/Duel/DuelPlayer.cs, with the component's fields
void csharp_node_texts(const shared_api *nodes, shared_texts *out);
