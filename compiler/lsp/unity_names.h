#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "json.h"

// What purr keeps, on this machine, of the C# it last wrote into the project's Packages/dev.purrnet.cheetah.generated,
// from the project's folder. Not beside that C#, which is in source control: each of these is another for a field more
// of a simulated class or one prefab more, which change none of it, and two branches of those would conflict.
#define UNITY_RECORDS_FOLDER "Library/Purr/package/"
#define UNITY_SCHEMA_FILE UNITY_RECORDS_FOLDER "schema.json"         // The game's schema it was written from
#define UNITY_COMPONENTS_FILE UNITY_RECORDS_FOLDER "components.json" // How Unity saves its components (unity_code.h)

// The names a game's types have in C#, as purr unity writes them into a Unity project's Packages/dev.purrnet.cheetah.generated
// (compiler/cli/unity_code.c) from the game's schema: shared with purrls, whose renames reach the project's C# by
// them, so both name every type, field and enum member alike.
//
// - Unity's class of a type is in `PurrNet.Cheetah.Authoring`, its Purr namespace's parts after it (`Combat.Health` is
//   `PurrNet.Cheetah.Authoring.Combat.Health`; its data struct, by Purr's names, `PurrNet.Cheetah.Game.Combat.Health`; an enum `PurrNet.Cheetah.Game`'s), its
//   name an identifier C# takes (what C# can't hold as `_`, `?` as `Optional`, a C# keyword with `@`). A local part
//   (`Ball local`) is its component's name with `Local` after. Two of one C# name in one namespace: the later one in
//   the schema has `_` after, as many times as it takes.
// - A component's class is a script, and a script named as one of Unity's own components has Unity say so each time
//   the scripts load: such a one has its namespace's last part before its name (`Box3D.MeshCollider` is
//   `PurrNet.Cheetah.Authoring.Box3D.Box3DMeshCollider`), `Purr` where it has no namespace (unity_cs_script). Its
//   Purr name, its menu's path, its script's GUID and its data struct are as they were.
// - A field's name is the first of its identifier, with `_` after, that its type's names haven't taken: the type's own
//   name, and for a class (a component, singleton, event or command) or a struct of Unity code's (`members`), the
//   members of those (Value, PurrName, ReadLive, Pack, From, Tick, Verified, Target, TargetEntity, WriteAssets,
//   PutLocal, WriteValue). A class has its
//   local part's fields after its own, named among them (`local_ids`).
// - An enum's member is its identifier; a second of one identifier is left out.

typedef struct unity_cs_type {
    const char *name; // The schema's: "Ball", "Combat.Health", "Ball local"
    const char *kind; // ...and its kind: "component", "singleton", "event", "command", "struct", "local"
    char *bare;       // Its name without " local"
    char *ns;         // Its C# namespace after PurrNet.Cheetah.Game, NULL for none ("Combat")
    char *cs;         // Its C# name
    // Which of the package's classes it is (PurrComponent, PurrSingleton, PurrEvent, PurrCommand), or NULL; a struct
    // Unity code has as one of its own (`live`); an authored match component (`component`)
    const char *base;
    bool live, component, scene;
    bool members;          // Its fields keep clear of a class's or a C# struct's members: base or live
    int field_count;
    const char **fields;   // Its fields' Purr names, in the schema's order
    char **ids;            // ...their C# names
    int local;             // Its local part's type, or -1
    char **local_ids;      // ...whose fields its class names after its own (that part's field_count of them), or NULL
} unity_cs_type;

typedef struct unity_cs_enum {
    const char *name;
    char *ns, *cs;
    int member_count;
    const char **members; // Purr's names
    char **ids;           // C#'s, NULL for one left out as a second of its identifier
} unity_cs_enum;

typedef struct unity_cs_names {
    unity_cs_type *types;
    int type_count;
    unity_cs_enum *enums;
    int enum_count;
} unity_cs_names;

// Reads the types' and enums' Purr names from a schema (its "types" and "enums"), pointing into its tree, and names
// them (unity_cs_assign). False if it has no types.
bool unity_cs_read(const json *schema, unity_cs_names *out);

// Names every type, field and member again from their Purr names (`name`, `fields`, `members`), which a caller may
// have changed: what a rename makes of them.
void unity_cs_assign(unity_cs_names *n);

void unity_cs_free(unity_cs_names *n);

// A name C# takes, as unity_code.c writes it. malloc'd.
char *unity_cs_identifier(const char *name, size_t n);

// The name a component's script class has: `id` (malloc'd, taken), or with its C# namespace's last part before it
// (`Purr` for none) where Unity has a component of that name. malloc'd.
char *unity_cs_script(const char *ns, char *id);

// The C# namespace of a dotted Purr one, each part an identifier; NULL for none. malloc'd.
char *unity_cs_namespace(const char *name, size_t n);

// A type's or enum's C# name after `PurrNet.Cheetah.Game.` ("Combat.Health"). malloc'd.
char *unity_cs_full(const char *ns, const char *cs);
