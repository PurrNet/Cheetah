#pragma once

#include "ast.h"
#include "types.h"

// What a project's shared .purr files and packages declare, for whoever says it in a language that code around the
// match is written in: C++ (unreal_api.c), GDScript and TypeScript (script_api.c), C# (csharp_api.c). The declarations
// are gone through once here, one table has what each language calls a type, and what a language can't have is
// refused in the same words in all of them:
//   Combat.purr:4:6: error: Combat.Wait: GDScript can't have a function that waits
//     = note: share one that gives its value at once, and says in it what went wrong

typedef enum shared_language {
    SHARED_CPP,
    SHARED_GDSCRIPT,
    SHARED_TYPESCRIPT,
    SHARED_CSHARP,
    SHARED_LANGUAGES
} shared_language;

// A file a language is told a project's libraries by, with what is generated of them
typedef struct shared_text {
    const char *path; // Combat.purr.gd, purr.generated.d.ts, PurrShared.g.cs
    const char *text;
} shared_text;
typedef VEC(shared_text) shared_texts;

// "C++"
const char *shared_language_name(shared_language of);

// Why the language can't have something: `why` a sentence with no end ("GDScript can't have a generic one"), and
// `fix` what to do, as a note says it ("share one of the type you need")
typedef struct shared_no {
    const char *why; // NULL: it can
    const char *fix;
    loc at;
    bool follows; // Because it can't have another, which is said
} shared_no;

typedef struct shared {
    const decl *d;
    int space;          // Its namespace's place in shared_api.spaces, -1 for one in none the language can have
    const char *called; // Its own name there, without its namespace: CalculateDamage is calculate_damage in GDScript
    shared_no no;
    bool written, writing;
} shared;

typedef struct shared_space {
    const char *name;  // Combat, or Combat.Rules
    const char *file;  // The first of the project's own that declares it, NULL for a package's
    const decl *first;
    VEC(int) uses;     // Other namespaces whose types it holds
    int seen;          // In a search for a circle: 1 while it's gone through, 2 after
    bool reflects;     // C++: it has something Unreal's header tool writes code for
} shared_space;

typedef struct shared_api {
    const program *prog;
    shared_language to;
    VEC(shared) all; // Structs, components, enums, functions and generics, as they're declared
    VEC(shared_space) spaces;
} shared_api;

// Every declaration of the checked program that a host's language may have, each with why it can't where that is known
// without its types: no namespace, a generic, a method, a name the language has for itself, two of one name.
void shared_find(shared_api *api, const program *prog, shared_language to);
shared *shared_of(const shared_api *api, const decl *d);
bool shared_is_function(const decl *d);

// The language can't have it, for this reason: false. The first said of it stands.
bool shared_refuse(shared *s, loc at, const char *why, const char *fix);
// ...`what` ("the field 'cells'") for its type. `api` says which types it has instead.
bool shared_refuse_type(const shared_api *api, shared *s, loc at, const char *what, type t);
// Every reason as an error at its place, but one that follows another's. Whether there were any
bool shared_say(const shared_api *api);
// The words of one: `Combat.Hurt: GDScript can't have ...` with its note
void shared_say_no(const decl *d, const shared_no *no, bool warning);
// ...of what each language is asked for by itself, for the one whose declarations are written elsewhere (csharp_api.c)
shared_no shared_no_generic(shared_language to, const decl *d);
shared_no shared_no_method(shared_language to, const decl *m);
shared_no shared_no_type(shared_language to, loc at, const char *what, type t);
shared_no shared_no_twin(shared_language to, const decl *d, const char *called);
shared_no shared_no_beside(shared_language to, const decl *d, const char *space);
shared_no shared_no_word(shared_language to, loc at, const char *word); // A name the language has for itself

// What the language calls a type that a field or a parameter of namespace `from` has (a place in api.spaces, whose
// `uses` it adds to). NULL for one it has none of.
const char *shared_type(shared_api *api, int from, type t);
// ...as the GDScript lowering names it, which GDScript has two types of its own for: a PlayerID, which is an int, and
// an Entity, which is a Node
const char *shared_type_lowered(shared_api *api, int from, type t);
// ...and a shared struct's or enum's name in it: Combat.Stats, FCombatStats
const char *shared_type_name(const shared_api *api, const decl *d);

// A constant expression's value, as each language writes it: a field's or a parameter's default
typedef enum shared_value_kind {
    SHARED_UNSAID, // Worked out in a way none of them is told: a call of Math's, a struct with fields set
    SHARED_ZERO,   // What the type starts as, where nothing is written, or `default`
    SHARED_BOOL,
    SHARED_WHOLE,  // An int, a long or a byte
    SHARED_REAL,   // A float or a double
    SHARED_TEXT,
    SHARED_MEMBER, // An enum's
    SHARED_PARTS,  // A vector's, a quaternion's or a color's
} shared_value_kind;

typedef struct shared_value {
    shared_value_kind kind;
    bool truth;
    int64_t whole;
    double real;
    str text; // Its escapes as written: \" \\ \n \r \t, which every one of the languages has
    const enum_member *member;
    double parts[4];
} shared_value;

shared_value shared_value_of(const expr *e, type t);
// What to do about a default that is SHARED_UNSAID
#define SHARED_DEFAULT_FIX "write it as a number, true or false, a text, an enum's member or a vector of numbers, or set it in a function that makes the value"
// How many numbers a value of the type is: 3 for a float3 or an int3
int shared_parts(type_kind kind);
bool shared_whole_parts(type_kind kind); // ...ints

const char *shared_format(const char *fmt, ...);
const char *shared_whole_name(const decl *d); // Combat.Stats
type shared_item(type t, int which);          // A list's or a set's item, and a map's key and value
bool shared_contains(type t);                 // A list, a set or a map
// Whether a field's, a parameter's or an enum member's name is one the language leaves free
bool shared_name_free(const shared_api *api, str name);
bool shared_name_fits(const shared_api *api, shared *s, loc at, str name); // ...or it can't have `s`
