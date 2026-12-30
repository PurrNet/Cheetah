#pragma once

#include "ast.h"

// Built-in functions and constants reached through a type or one of the
// engine's names, like `Math`, `Frame` and `File`: Math.Dot(a, b),
// quaternion.AxisAngle(axis, angle), Color.red, Frame.dt.

// Is `name` something that can own static members: Math, Frame, Debug, File and
// the engine's other such names, or a built-in type?
bool builtin_owner(str name);

// Whether the language has `owner.name`: Math.Sin, Shards.Owns, Scene.Load. A game's namespace may be named as an owner
// is, and what it declares under any other name is its own.
bool builtin_has(str owner, str name);

// Whether the language has members of `owner` that have no signature: Session.Kick, Wait.Ticks, Scene.Load.
bool builtin_spoken(str owner);

// Whether `name` is a clock's, as code asks Frame for one, in any case:
// Frame.time, Frame.elapsed, Frame.Now(). Frame has 'dt' alone, so the error
// says what to write instead.
bool builtin_frame_clock(str name);

// The program's List<byte> and List<string>, which the file functions take and
// give: NULL for one the program has none of, and both before a program's
// first call is resolved.
void builtins_use_io(const decl *bytes, const decl *paths);

// Web.Request's types, which are Purr's own code: WebRequest, with the
// methods that build one, and WebResponse. A program that names any of them
// compiles this source with its files, after them (purrc and purrls both).
// It's Purr so that a request is a struct like a game's, with every rule a
// struct with text and a list has; the compiler knows two things of it,
// Web.Request(url), which is WEB_REQUEST_MAKER's call, and a request's Send.
#define WEB_PRELUDE_PATH "<purr>/web.purr"
#define TWEAKS_PRELUDE_PATH "<purr>/tweaks.purr" // A dev build's PurrTweaks, made from the game's tweaks
#define INSPECT_PRELUDE_PATH "<purr>/inspect.purr" // A dev build's PurrSetField, the inspector's changes to the match
#define WEB_REQUEST_MAKER "WebRequestTo"
const char *web_prelude(size_t *len);
bool web_prelude_wanted(const char *text, size_t len);
// The server's store (Storage.Save, Load, Delete and List in match code): the
// events a load's and a listing's answers come as, Loaded and Listed, and
// StorageKeys, what an awaited listing gives, are Purr's own code the same way,
// which a program that loads or lists compiles (storage_prelude_wanted: which
// of them its code names; StorageKeys comes with Listed).
#define STORAGE_PRELUDE_PATH "<purr>/storage.purr"
enum { STORAGE_PRELUDE_LOADED = 1, STORAGE_PRELUDE_LISTED = 2 };
const char *storage_prelude(unsigned wanted, size_t *len);
unsigned storage_prelude_wanted(const char *text, size_t len);
// The match's own time scale: the singleton Time.Scale and Time.SetScale, which changes it, the
// engine's own code the same way. A program that names Time.Scale compiles it (time_prelude_wanted). In one where
// nothing takes it `mut`, the match always runs at its own speed, and Time.Scale is only another name of Time, whose
// `value` is the constant 1: such a program has no state for it and nothing to work out.
#define TIME_PRELUDE_PATH "<purr>/time.purr"
enum { TIME_PRELUDE_READ = 1, TIME_PRELUDE_SET = 2 };
const char *time_prelude(unsigned wanted, size_t *len);
unsigned time_prelude_wanted(const char *text, size_t len);
// Baked poses' types and methods, the engine's own code the same way: a crowd's
// animation posed once (BakedPoses), and the rows each instance
// shows (BakedFrame), which the engine a game runs in skins its mesh from. A
// program that names one of its types compiles it (baked_prelude_wanted).
#define BAKED_PRELUDE_PATH "<purr>/baked.purr"
#define OBJECTS_PRELUDE_PATH "<purr>/objects.purr" // PurrKept<T>, which a collection is an object in (objects_check.inc)
#define SCENES_PRELUDE_PATH "<purr>/scenes.purr" // SceneLoads, opening a match's scenes by their numbers (scene_loads.inc)
bool text_has(const char *text, size_t len, const char *word);
const char *baked_prelude(size_t *len);
bool baked_prelude_wanted(const char *const *texts, const size_t *lens, int count);
// The list type owner.name takes as its argument `index`, when every version
// of it that has one takes the same: what `[a, b, c]` written there is. When
// versions take different lists, it's the one whose elements `list`'s first
// one names, as in `[Vertex3 { ... }, ...]`.
bool builtin_list_param(str owner, str name, int index, const expr *list, type *out);

// Resolves owner.name(args) for a call whose arguments are already checked.
// Fills e->call, e->c_callee, e->c_pack, e->arg_want, e->arg_mut and
// e->arg_out. Reports errors and returns TY_ERROR on failure. An argument
// written `out` goes to the parameter in its place, `out` or not: the caller
// says what's wrong with it.
type resolve_builtin_call(str owner, expr *e);

// Whether a version of owner.name has an `out` parameter, like
// int.TryParse(text, out value): its calls' arguments can say `out`.
bool builtin_takes_out(str owner, str name);

// The name of parameter `index` of the function a call was resolved to.
str builtin_param_name(const expr *e, int index);

// Resolves owner.member, such as quaternion.identity. Fills e->c_constant.
type resolve_builtin_member(str owner, expr *e);

// The owner of a built-in function named `name` ("Math" for Sin), or NULL.
const char *builtin_function_owner(str name);

// ---------------------------------------------------------------------------
// The methods of lists, of maps and sets, and of grids
//
// The checker takes a call by its row here, and what the call does with the list and with what it's handed is said by the
// same row, for every pass that asks. (A list's methods with a block, `items.Any(one) { ... }`, are written out as the
// statements they run, list_blocks.inc, and Sort's block is the call's own.)

typedef struct list_method {
    const char *name;
    const char *form;
    int argc;
    bool index;    // The first argument is an index
    bool element;  // The last argument is an element: where the method changes the list and doesn't compare, the list keeps it
    bool changes;  // The list
    bool compares; // Its elements, with '=='
    type_kind result;
} list_method;

typedef struct map_method {
    const char *name;
    const char *form;
    bool set_only;
    bool map_only;
    bool key;     // Takes a key
    bool changes; // The map or the set
    type_kind result; // TY_OPTIONAL: the value under the key. TryGet's `out` is that too
} map_method;

typedef struct grid_method {
    const char *name;
    bool changes; // The grid
    bool copies;  // Gives a grid of its own with the same cells
} grid_method;

extern const list_method list_methods[];
extern const map_method map_methods[];
extern const grid_method grid_methods[];
extern const int list_methods_count, map_methods_count, grid_methods_count;

// NULL where there is no such method
const list_method *list_method_named(str name);
const map_method *map_method_named(str name);
const grid_method *grid_method_named(str name);

// ---------------------------------------------------------------------------
// For editors (the language server)

typedef struct builtin_member {
    const char *name;
    bool is_function;
    const char *detail;  // "Math.Dot(float3 a, float3 b) -> float", or "Math.PI: float"; with
                         // " (+1 version)" after a function's first version when it has others
    const char *doc;     // One line, or NULL; then a function's other versions, each as code with what it says of its own
    const char *snippet; // "Dot(${1:a}, ${2:b})" for functions, NULL for constants
} builtin_member;

// Calls `visit` for every static member of `owner`, overloads once.
void builtin_list_members(str owner, void (*visit)(void *user, const builtin_member *m), void *user);

// Appends every signature of owner.name, one per line, then its doc. False if unknown.
bool builtin_describe(str owner, str name, sb *out);

// Calls `visit` with each signature of owner.name, like
// "Math.Dot(float3 a, float3 b) -> float", and its doc (or NULL).
void builtin_signatures(str owner, str name, void (*visit)(void *user, const char *label, const char *doc), void *user);

// ---------------------------------------------------------------------------
// For purrc --csharp-api, which declares every built-in in C# (csharp_api.h)

typedef struct builtin_signature_info {
    const char *owner;
    const char *name;
    const char *result;        // Its type as Purr writes it: "float2", "List<byte>", "void"
    int argc;
    const char *params[8];     // ...and each parameter's
    const char *param_names;   // "a, b", or NULL
    const char *doc;           // Or NULL
    const char *c_name;        // Its C function: an awaited call's ends in "_begin"
    unsigned mut;              // A bit per parameter the call changes
    unsigned out;              // ...and per one it makes (`out`), whose bit in `mut` is set too
    int optional;              // The last `optional` parameters a call can leave out...
    const char *const *defaults; // ...each one's default by its index, as Purr writes it ("1")
} builtin_signature_info;

// Every built-in function's signature, in the table's order, overloads each once.
void builtin_each_signature(void (*visit)(void *user, const builtin_signature_info *s), void *user);

// Math's component-wise functions (Abs, Min, Lerp, ...): `argc` parameters, numbers or vectors of one size, ints too
// with `ints`.
void builtin_each_componentwise(void (*visit)(void *user, const char *name, int argc, bool ints, const char *param_names,
                                              const char *doc),
                                void *user);

// Every static member that's a value (Math.PI, Color.red): its owner, name and type as Purr writes it.
void builtin_each_member(void (*visit)(void *user, const char *owner, const char *name, const char *type, const char *doc),
                         void *user);

// ---------------------------------------------------------------------------
// Settings: the engine's, which a game sets in `settings { ... }`

typedef struct setting {
    const char *name;
    type_kind kind;        // What it's set to: TY_INT, TY_STRING, TY_BOOL, or TY_ENUM for one of the engine's enums
    const char *otherwise; // What it is when the game doesn't set it, in words: "60"
    const char *doc;
} setting;

// The setting named `name`, or NULL.
const setting *setting_named(str name);

// Whether a front end sets it for its engine's world, so no game's code does (C#'s [Settings] has none).
bool setting_of_host(const setting *s);

// Every setting, and how many there are.
const setting *settings_list(int *count);
// The engine's enum a TY_ENUM setting is one of: `prediction` a Prediction
decl *setting_enum(const program *prog, const setting *s);
