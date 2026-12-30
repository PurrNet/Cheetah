#pragma once

#include "ast.h"
#include "types.h"

// What a project's shared .purr files and packages declare, for whoever says it in a language that code around the
// match is written in: C++ (unreal_api.c), GDScript and TypeScript (script_api.c), C# (csharp_api.c). The declarations
// are gone through once here, one table has what each language calls a type, and what a language can't have is left out
// of what it's told, as the match may have it for itself. Whoever uses it there is told why in the same words in all of them:
//   Combat.wait: GDScript can't have a function that waits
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
    bool follows; // Because it can't have another, whose reason `fix` ends with
} shared_no;

// A field or a method of a type that the language has without it
typedef struct shared_part {
    const char *called; // cells, and alive for the method Alive in GDScript
    shared_no no;
    const decl *of; // The command or the event it is, NULL for the type's own
} shared_part;

typedef struct shared_member {
    const char *called;
    const struct shared *of; // The event or the command
} shared_member;

typedef struct shared {
    const decl *d;
    int space;          // Its namespace's place in shared_api.spaces, -1 for one in none the language can have
    const char *called; // Its own name there, without its namespace: CalculateDamage is calculate_damage in GDScript
    const char *node;   // A component's in Godot, which is a script of its own that a scene's node has: DuelPlayer, what
                        // Godot calls it where a dot can't be, and Player for one in no namespace. NULL for the rest
    VEC(const decl *) on; // A command's: the shared components of the entity it's sent to, whose own it is in the language
                          // (player.Heal). None for one that no entity is sent, which is its namespace's
    VEC(shared_member) members; // Which a component has beside its fields, once shared_find_members found them
    shared_no no;
    VEC(shared_part) without;
    bool written, writing;
} shared;

typedef struct shared_space {
    const char *name;  // Combat, or Combat.Rules
    const char *file;  // The first of the project's own that declares it, NULL for a package's
    const decl *first;
    VEC(int) uses;     // Other namespaces whose types it holds
    VEC(const decl *) points; // C++: components of others it only points at, which its header names and doesn't include
    int seen;          // In a search for a circle: 1 while it's gone through, 2 after
    bool reflects;     // C++: it has something Unreal's header tool writes code for
    bool alone;        // C++: no namespace, but the header of a component that is in none, by the component's name
} shared_space;

typedef struct shared_api {
    const program *prog;
    shared_language to;
    const char *taken; // As shared_find is given it
    bool csharp_nodes; // The components' nodes are C# scripts, which GDScript has as its own too
    VEC(shared) all; // Structs, components, enums, functions, generics and events, as they're declared, then commands
    VEC(shared_space) spaces;
} shared_api;

// Every declaration of the checked program that a host's language may have, each with why it can't where that is known
// without its types: no namespace, a generic, a name the language has for itself, two of one name. `taken` is what the
// host alone knows it has, a line for each (NULL for none): `class Timer`, which no namespace or type can be called,
// `global Music`, which no first name of a namespace can, and `member get`, which nothing inside one can. For C#, which has
// the rest from csharp_api.c, the components alone, each with its node, and the commands they're sent.
void shared_find(shared_api *api, const program *prog, shared_language to, const char *taken);
shared *shared_of(const shared_api *api, const decl *d);
bool shared_is_function(const decl *d);
bool shared_is_event(const decl *d); // ...of the match, which is said to an entity or to all of it
bool shared_is_command(const decl *d);
// A command's values that a call must give: the first so many. The language can say what the rest are where they're left out
int shared_values_needed(const shared_api *api, const decl *command);
// Refuses each command, and each event of GDScript's (a signal, whose values have places), that holds what the language has
// no type for by now. False where one is new, which more may follow
bool shared_values_fit(shared_api *api);
// What a component has beside its fields: the commands its entity is sent, and in GDScript a signal for each event said to
// one, of its own namespace and those around it. What it can't have of them is left out of `s`
void shared_find_members(const shared_api *api, shared *s);
// The file of a component's script: purr.generated/Duel.Player.gd, and in C#, which names one as its class is,
// purr.generated/Duel/DuelPlayer.cs
const char *shared_node_file(const decl *d, bool csharp);
// Whether Godot's Inspector can set a field of the type, in a node's script or (`node` false) in a value the script holds
bool shared_can_export(type t, bool node);
// The property that Godot's Inspector sets a field by where it can't be the field: `stats__armor` of a struct's, and `target_`
// in C# of a type it has none for. NULL where the component `d` has a field of that name
const char *shared_inspected(const decl *d, const char *name);
// A field's name as Godot's Inspector says one, for the group its struct's are in: maxHp and max_hp as Max Hp
const char *shared_title(str name);

// The field of `s`, a struct or a component, before `at` that C++ reads as one of the same name: Unreal's tools tell no hp
// from an Hp. NULL for none
const field *shared_cased_twin(const decl *d, int at);
// What a method of the component's class calls a parameter that Unreal's tools would take for one of the component's own:
// InHealth for the `health` a command is given, where the component has one too. NULL where its own name will do
const char *shared_unreal_beside(const decl *component, str name);

// The language can't have it, for this reason: false. The first said of it stands.
bool shared_refuse(shared *s, loc at, const char *why, const char *fix);
// ...`what` ("the field 'cells'") for its type. `api` says which types it has instead.
bool shared_refuse_type(const shared_api *api, shared *s, loc at, const char *what, type t);
// The language has `s` without this part of it. `called` as it would write it
void shared_leave_out(shared *s, const char *called, shared_no no);
// ...without each method of its own, and without a field for its type, or for its name (true: its name is free)
void shared_leave_methods(const shared_api *api, shared *s);
void shared_leave_type(const shared_api *api, shared *s, const field *f);
bool shared_field_fits(const shared_api *api, shared *s, const field *f);
// What is left out and why, in the order it's declared: `name` as the language would write it, whole ("Combat.Stats.cells"),
// `says` a sentence that starts with the name in the library, and `fix` one that says what to do
typedef struct shared_left {
    const char *name, *says, *fix;
    const decl *d; // It, or the type it's a part of
    loc at;
} shared_left;
typedef VEC(shared_left) shared_lefts;
void shared_left_out(const shared_api *api, shared_lefts *out);
bool shared_has_field(const shared *s, str name); // Whether the language has that one of its fields
// Whether two namespaces have one file on Windows and macOS: Combat and combat. GDScript's is by the first name alone
bool shared_same_file(shared_language to, const char *a, const char *b);
bool shared_has_space(const shared_api *api, int space); // ...and anything of a namespace, by its place in api.spaces
// The words of one: "Combat.Hurt: GDScript can't have a function that changes what it's given, as 'hp'. Take it by value, ..."
const char *shared_said(const decl *d, const shared_no *no);
// ...of what each language is asked for by itself, for the one whose declarations are written elsewhere (csharp_api.c)
shared_no shared_no_generic(shared_language to, const decl *d);
shared_no shared_no_method(shared_language to, const decl *m);
shared_no shared_no_type(shared_language to, loc at, const char *what, type t);
shared_no shared_no_twin(shared_language to, const decl *d, const char *called);
shared_no shared_no_beside(shared_language to, const decl *d, const char *space);
shared_no shared_no_word(shared_language to, loc at, const char *word); // A name the language has for itself
// ...of a command that is sent to an entity whose components are none of a .purr file's: no `why` for another
shared_no shared_no_entity(shared_language to, const decl *command);

// What the language calls a type that a field or a parameter of namespace `from` has (a place in api.spaces, whose
// `uses` it adds to). NULL for one it has none of.
const char *shared_type(shared_api *api, int from, type t);
// ...as the GDScript lowering names it, which GDScript has two types of its own for: a PlayerID, which is an int, and
// an Entity, which is a Node
const char *shared_type_lowered(shared_api *api, int from, type t);
// ...and a shared type's name in it: Combat.Stats, FCombatStats. In C++ a component's is UCombatPlayer, and of one in no
// namespace USpin
const char *shared_type_name(const shared_api *api, const decl *d);
// A type of `kind` (U, F or E) in C++, with Purr in front of its name where Unreal has a type called that: UPurrPlayer, beside
// Unreal's UPlayer
const char *shared_unreal_name(const char *kind, const char *name);
// Whether Unreal's header tool would take two types for one: UShot and FShot, which it knows as Shot
bool shared_unreal_same(const char *a, const char *b);
// The class of a namespace's functions as Blueprint nodes: UDuelFunctions
const char *shared_nodes_class(const shared_space *space);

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

char *shared_format(const char *fmt, ...);
const char *shared_whole_name(const decl *d); // Combat.Stats
type shared_item(type t, int which);          // A list's or a set's item, and a map's key and value
bool shared_contains(type t);                 // A list, a set or a map
// Whether a field's, a parameter's or an enum member's name is one the language leaves free
bool shared_name_free(const shared_api *api, const shared *s, str name);
bool shared_name_fits(const shared_api *api, shared *s, loc at, str name); // ...or it can't have `s`
