#pragma once

#include <stdbool.h>

#include "unity_mapping.h"

// The game's C# for Unity's Purr package, which purr unity writes into the project's Packages/dev.purrnet.cheetah.generated beside the
// schema, so it never waits on Unity compiling (a project whose scripts use the game's types compiles once they're
// there): a PurrComponent for each of the game's match components (Components/<namespaces>/<Name>.cs, a file each, as
// Unity finds a component's script by its file's name, its .meta's GUID made from its Purr name so scenes and prefabs
// keep it), the other types as structs laid out as the game's C lays them out (PurrGame.cs), and components.json,
// which the converter (unity_assets.c) reads the components' serialized fields by. A component's fields are what's
// authored outside Play and its entity's values in Play (dev.purrnet.cheetah's PurrComponent).

// The comment each C# file of them starts with: the folder is purr's, and what writes it again where it doesn't compile
// after dev.purrnet.cheetah or purr changed (an upgrade: Unity loads no editor code of the package while it fails).
// Its first line is how the package's editor tells purr's files there from others (PurrGenerated.cs).
#define UNITY_CODE_WORDS                                                                                                   \
    "// Packages/dev.purrnet.cheetah.generated is purr's: purr unity writes it of the game's types, and an edit here\n" \
    "// doesn't last. Where it doesn't compile after dev.purrnet.cheetah or purr changed, run\n"                       \
    "// `purr unity Assets -o Library/Purr --assets Assets` in the project's folder, with a purr built from the\n" \
    "// package's sources: it writes the folder again. Deleting the folder does too, where the project compiles without it.\n"

// Writes them into `dir` from the build's schema JSON and the declarations purrc gave it (print_outline's JSON, for
// text fields' defaults; NULL for none), each file only where it changed, and takes away component scripts the game
// no longer has. `packages` are the game's: what their unity.json says of their components (unity_mapping.h) is in
// their C# (fields hidden, components kept from Add Component, shapes the Scene view draws, fields by the scale).
// components.json says what it was written `of` (declared.h's; NULL says nothing), so a build knows whether it is of
// the game's components as they are. False after saying what's wrong.
bool unity_code_write(const char *dir, const char *schema, const char *outline, const unity_package *packages, int package_count,
                      const char *of);

// The same, but taking no component script away: from a build of the game's declarations alone (purr unity
// --declarations), which leaves out components only its code gives entities (Owner), whose scripts then stay.
bool unity_code_add(const char *dir, const char *schema, const char *outline, const unity_package *packages, int package_count,
                    const char *of);

// components.json alone, into `dir`: for a build that reads the project before its package has it (build.c)
bool unity_code_components(const char *dir, const char *schema, const char *outline, const unity_package *packages,
                           int package_count, const char *of);

// What a components.json says it was written of, "" where there's none, it doesn't say or doesn't read (one left with
// a merge's marks in it), and its components' scripts. Free `guids`.
typedef struct unity_components {
    char of[17];
    char (*guids)[33];
    int count;
} unity_components;
unity_components unity_code_read_components(const char *path);

// What became of the C# names of the game's types the last C# had (`was`, the schema it was written from) in the C#
// of `schema` (both as unity_code_write takes them), into the record at `record` (Library/Purr/renamed.json, local to
// the machine, never in source control), which dev.purrnet.cheetah reads to explain a script's C# error on one of them: a
// type, field or enum member renamed (one gone and one come of the same kind and fields, or the only ones of their
// kind; a field or member at the same place with the same type), with where the new one is declared, or removed
// (`removals`: false for a build of the declarations alone, which leaves some out). Names are C#'s after PurrNet.Cheetah.Game.
// ("Combat.Health.hp"). An entry goes when its old name is back, and a rename of a renamed name follows it on; the
// newest 100 are kept. False after saying what's wrong.
bool unity_code_record(const char *record, const char *was, const char *schema, const char *outline, const char *dir,
                       const unity_package *packages, int package_count, bool removals);

// Whether C# written of the schema `was` and the outline `outline_was` has all that a build of the declarations alone, of
// `schema` and `outline`, would write: every type, enum and function it declares, as it is there. Such a build leaves out what only the game's code brings in,
// and lays Purr's own types out for a game with no code, so neither counts; nor does the state of a simulated class,
// which none of the C# has.
bool unity_code_covers(const char *was, const char *outline_was, const char *schema, const char *outline);

// A component's script GUID: from its Purr name, the same on every machine and build ("purr component <name>"'s
// SHA-256, its first 16 bytes as hex). `out` gets 32 digits and a NUL.
void unity_code_guid(const char *name, char out[33]);
