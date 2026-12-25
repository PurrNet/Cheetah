#pragma once

#include <stdbool.h>
#include <stddef.h>

// The C# a game's Purr types have for game C# and scripts: a struct of each type a `.purr`
// file or a package declares, `PurrNet.Cheetah.Game[.<Purr namespace>].<Name>`, implementing Purr's marker interface, its
// fields in PurrNet.Cheetah.Api's types, and each enum in the same namespaces. Written here once for both that use it:
// purr unity's dev.purrnet.cheetah.generated (compiler/cli/unity_code.c, from a build's schema and outline) and
// `purrc --csharp-data` (csharp_api.c, from the checked sources, for purr-cs outside Unity).

// Where the C# goes
typedef struct csharp_out {
    void (*put)(void *user, const char *s, size_t n);
    void *user;
} csharp_out;

void csharp_put(const csharp_out *o, const char *s);

// The C# of a type that holds others, from theirs: C#'s collections, PurrNet.Cheetah.Api's grids, an array (whose length
// [Length] says beside the field) and C#'s own `T?`. Whoever asks knows what a type is and walks it (a checked type,
// csharp_api.c; the schema's shapes, unity_code.c): no type is read from its name. `item`, and a map's `value`, are
// malloc'd and freed here, and either may be NULL for one C# has none of, whose holder has none either. malloc'd.
typedef enum csharp_data_holder {
    CSHARP_LIST,
    CSHARP_SET,
    CSHARP_MAP,
    CSHARP_GRID2,
    CSHARP_GRID3,
    CSHARP_ARRAY, // Of what isn't an array: C# has none of an array of arrays here, nor of an array's `T?`
    CSHARP_OPTIONAL,
} csharp_data_holder;
char *csharp_data_holding(csharp_data_holder holder, char *item, char *value);

// `name<first>`, or `name<first, second>`: both malloc'd and freed here. malloc'd.
char *csharp_data_generic(const char *name, char *first, char *second);

// A function's type: what it takes, each `mut` or not, and gives (`nothing`, or a type). Each C# in it is malloc'd, or
// NULL for a type C# has none of, and csharp_data_call_free frees them.
typedef struct csharp_data_call {
    struct {
        char *cs;
        bool mut;
    } *params;
    int count;
    char *returns;
    bool nothing;
} csharp_data_call;
void csharp_data_take(csharp_data_call *call, char *cs, bool mut); // One more parameter
void csharp_data_call_free(csharp_data_call *call);

// C#'s Func of it, or its Action; NULL for one with a type C# has none of, or a `mut` parameter, which takes a
// delegate. malloc'd.
char *csharp_data_func(const csharp_data_call *call);

// A delegate of one, which says a `mut` parameter as `ref`, named `name`:
// `public delegate void CoverageFunction(SurfaceInput p0, ref Coverage p1);` and its line ending, after `indent`;
// NULL for a type C# has none of. malloc'd.
char *csharp_data_delegate(const csharp_data_call *call, const char *name, const char *indent);

// PurrNet.Cheetah.Api's C# of a value of Purr's own that `purr` names ("float3": global::Unity.Mathematics.float3; "string";
// "Entity": global::PurrNet.Cheetah.Entity), or NULL
const char *csharp_data_prim(const char *purr, size_t n);

// The C# of a handle of what this machine has, by its Purr name ("Resident": global::PurrNet.Cheetah.Resident; "Mesh", which
// takes one type argument, `generic`: global::PurrNet.Cheetah.Mesh): meshes, C's resident state and Unity's own objects
// (UnityEngine.Mesh, Material, AudioClip). NULL for another name.
const char *csharp_data_resource(const char *purr, size_t n, bool *generic);

// The namespace PurrNet.Cheetah.Api declares Purr's own type `name` in: "PurrNet.Cheetah.Builtins" for the names
// UnityEngine has too (Time, Transform, Random...), so a script with `using UnityEngine;` and `using PurrNet.Cheetah;`
// means Unity's by them; "PurrNet.Cheetah" for the rest.
const char *csharp_api_space(const char *name, size_t n);

// A Purr name as C# writes it: a keyword with @, which C# reads as the name itself (so the lowering's is Purr's)
void csharp_data_word(const csharp_out *o, const char *s, size_t n);

// The C# of a Purr type's name under `base` ("global::PurrNet.Cheetah.Game"): global::PurrNet.Cheetah.Game.Combat.Health. malloc'd.
char *csharp_data_full(const char *base, const char *purr);

// A float as a [Default] says it: 0.5f, float.NaN. `buf` holds 40.
void csharp_data_float(char *buf, size_t size, float v);

// A doc comment for Rider's and Visual Studio's hovers: `doc` (its lines), then `where`, a paragraph naming the
// declaration and its file; nothing for neither.
void csharp_data_summary(const csharp_out *o, const char *indent, const char *doc, const char *where);

typedef struct csharp_data_field {
    const char *name;    // Purr's
    const char *cs;      // Its C#: NULL leaves the field out
    int length;          // An array's, for [Length]; 0 for none
    const char *doc;     // Its summary, or NULL
    const char *initial; // What its [Default(...)] says ("1f", "0f, 1f, 0f"), or NULL for none
    bool local;          // A field of the type's local part: [Local]
} csharp_data_field;

typedef struct csharp_data_struct {
    const char *name;  // Purr's, with its namespace: "Box3D.Body"
    const char *kind;  // Purr's kind of it ("component", "singleton", "event", "input", "scene"; another has no marker)
    bool local;        // Wholly this machine's: [Local]
    const char *doc;   // Its declaration's doc, or NULL
    const char *file;  // Where it's declared, as a user names it ("the box3d package's box3d.purr"): NULL, no summary
    const csharp_data_field *fields;
    int field_count;
    const char *nested; // Declarations inside it, before its fields (each line indented), or NULL
} csharp_data_struct;

// The type's data struct, in its namespace under PurrNet.Cheetah.Game: `public partial struct`, so another file adds to it.
// Nothing for a package's event that PurrNet.Cheetah.Api has a struct of its own for (csharp_data_stood_for)
void csharp_data_put_struct(const csharp_out *o, const csharp_data_struct *s);

// Whether PurrNet.Cheetah.Api has a struct of its own that stands for the Purr type `name` ("Box3D.Touched"), in
// Unity's words (Runtime/Api/PurrNet.Cheetah.Touches.cs): its C# isn't written, so a game's C# names the one type
bool csharp_data_stood_for(const char *name);

typedef struct csharp_data_enum {
    const char *name;  // Purr's, with its namespace
    const char *ns;    // Its C# namespace after PurrNet.Cheetah.Game, or NULL
    const char *cs;    // Its C# name
    const char *doc, *file; // As a struct's
    int count;
    const char *const *ids;  // Each member's C# name, NULL for one left out
    const int *values;
    const char *const *docs; // Each member's doc, or NULL for none of any
    int size;                // Its bytes: 1 (`: byte`), 2 (`: ushort`), else an int's 4
    bool flags;              // A `flags enum`: [Flags] in C#, where a value is any of its members together
} csharp_data_enum;

void csharp_data_put_enum(const csharp_out *o, const csharp_data_enum *e);
