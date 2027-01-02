#pragma once

#include <string.h>

#include "common.h"
#include "lexer.h"
#include "skinned_language.h"

// Components and archetypes a game can have. Components are bits of a mask,
// which spawn sites, filters and archetypes are made of.
#define MAX_COMPONENTS 1024
#define MAX_OBJECT_TYPES 16384 // Classes, and each type of list, map, set, grid and array of a game whose those are objects
#define MAX_ARCHETYPES 1024
// Parameters of one system, view, handler or query. Generated functions take up to three each (rows_parameters in
// codegen.c), and WebAssembly allows a function 1000.
#define MAX_SYSTEM_PARAMS 320
#define MAX_RESIDENT_FIELDS 8 // Match singleton fields, matching purr/resident.h's resident kinds

// A set of components: by value, and never changed once made. A game of up to 64 * MASK_NEAR components has its sets in
// here, and one of more has them in the arena, so what a set costs goes by the game's components, not by the most a game
// can have. Its last word isn't 0.
#define MASK_NEAR 3
typedef struct comp_mask {
    int words;
    union {
        uint64_t near_words[MASK_NEAR];
        const uint64_t *far_words; // Past MASK_NEAR
    };
} comp_mask;

extern const uint64_t mask_bits[64][MAX_COMPONENTS / 64]; // Each bit in the last word of a row, after words of 0 (types.c)

static inline const uint64_t *mask_words(const comp_mask *m)
{
    return m->words <= MASK_NEAR ? m->near_words : m->far_words;
}

// A set of these words, which are the caller's
static inline comp_mask mask_of(const uint64_t *w, int words)
{
    while (words > 0 && !w[words - 1]) words--;
    comp_mask m = {.words = words};
    if (words <= MASK_NEAR) {
        for (int i = 0; i < words; i++) m.near_words[i] = w[i];
        return m;
    }
    uint64_t *far = arena_alloc(sizeof(uint64_t) * (size_t)words);
    memcpy(far, w, sizeof(uint64_t) * (size_t)words);
    m.far_words = far;
    return m;
}

static inline comp_mask mask_none(void)
{
    return (comp_mask){0};
}

static inline comp_mask mask_bit(const int i)
{
    comp_mask m = {.words = i / 64 + 1};
    if (m.words <= MASK_NEAR) m.near_words[i / 64] = (uint64_t)1 << (i % 64);
    else if (i >= MAX_COMPONENTS) { // (A type of objects, of more than there can be components)
        uint64_t *const far = arena_alloc(sizeof(uint64_t) * (size_t)m.words);
        far[m.words - 1] = (uint64_t)1 << (i % 64);
        m.far_words = far;
    } else m.far_words = &mask_bits[i % 64][MAX_COMPONENTS / 64 - m.words];
    return m;
}

static inline bool mask_has(const comp_mask m, const int i)
{
    return i / 64 < m.words && (mask_words(&m)[i / 64] >> (i % 64)) & 1u;
}

// Whether every bit of a is in b.
static inline bool mask_subset(const comp_mask a, const comp_mask b)
{
    if (a.words > b.words) return false;
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    for (int i = 0; i < a.words; i++) {
        if (x[i] & ~y[i]) return false;
    }
    return true;
}

static inline bool mask_eq(const comp_mask a, const comp_mask b)
{
    if (a.words != b.words) return false;
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    for (int i = 0; i < a.words; i++) {
        if (x[i] != y[i]) return false;
    }
    return true;
}

static inline bool mask_any(const comp_mask a)
{
    return a.words > 0;
}

static inline bool mask_intersects(const comp_mask a, const comp_mask b)
{
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    for (int i = 0; i < a.words && i < b.words; i++) {
        if (x[i] & y[i]) return true;
    }
    return false;
}

// What these make is a set they were given wherever it's the same, so that adding a set to one over and over, as most
// code here does, makes nothing new.
static inline comp_mask mask_or(const comp_mask a, const comp_mask b)
{
    if (mask_subset(b, a)) return a;
    if (mask_subset(a, b)) return b;
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    const int words = a.words > b.words ? a.words : b.words;
    uint64_t w[MAX_OBJECT_TYPES / 64];
    for (int i = 0; i < words; i++) w[i] = (i < a.words ? x[i] : 0) | (i < b.words ? y[i] : 0);
    return mask_of(w, words);
}

static inline comp_mask mask_and(const comp_mask a, const comp_mask b)
{
    if (mask_subset(a, b)) return a;
    if (mask_subset(b, a)) return b;
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    const int words = a.words < b.words ? a.words : b.words;
    uint64_t w[MAX_OBJECT_TYPES / 64];
    for (int i = 0; i < words; i++) w[i] = x[i] & y[i];
    return mask_of(w, words);
}

// a without b's bits
static inline comp_mask mask_andnot(const comp_mask a, const comp_mask b)
{
    if (!mask_intersects(a, b)) return a;
    const uint64_t *x = mask_words(&a), *y = mask_words(&b);
    uint64_t w[MAX_OBJECT_TYPES / 64];
    for (int i = 0; i < a.words; i++) w[i] = x[i] & ~(i < b.words ? y[i] : 0);
    return mask_of(w, a.words);
}

typedef struct decl decl;
typedef struct expr expr;
typedef struct stmt stmt;
typedef struct property property;

// Skinned values use ordinary structs and the ordinary list ownership rules.
// Catalog members are compile-time views over the model's immutable bytes.
typedef enum skinned_kind {
    SKIN_NONE, SKIN_MESH, SKIN_ANIMATIONS, SKIN_SKELETON, SKIN_BONES,
    SKIN_ANIMATION, SKIN_BONE, SKIN_POSE, SKIN_TRANSFORM, SKIN_BLEND_SHAPES, SKIN_BLEND_SHAPE,
    SKIN_HUMANOID_RIG, SKIN_RETARGET_MAP,
} skinned_kind;

typedef struct skinned_member {
    str name;
    str source_name;
    int index;
    bool explicit_name; // Contract aliases use the exact export; inferred members already know it.
    str source_file; // Original path for combined animation catalog completion/hover.
} skinned_member;

// ---------------------------------------------------------------------------
// Types

typedef enum type_kind {
    TY_ERROR, // Already reported; suppresses follow-up errors.
    TY_VOID,
    TY_BOOL,
    TY_BYTE,      // byte: an unsigned 8-bit integer; arithmetic promotes to int
    TY_CHAR,      // char: one character, a Unicode code point in an int's 32 bits. It goes where an int does; an int becomes one with char(n)
    TY_INT,
    TY_LONG,       // long: a 64-bit int. An int converts to it implicitly; floats convert both ways only explicitly
    TY_INT2,
    TY_INT3,
    TY_INT4,
    TY_FLOAT,
    TY_FLOAT2,
    TY_FLOAT3,
    TY_FLOAT4,
    TY_QUATERNION,
    TY_FLOAT2X2,
    TY_FLOAT3X3,
    TY_FLOAT4X4,
    TY_ENTITY,
    TY_LOCAL_ENTITY, // LocalEntity: an entity of the local world, which only local code can hold
    TY_PLAYER,     // PlayerID
    TY_COLOR,
    TY_STRING,     // Text: literals, and function parameters and locals that hold them
    TY_RECT,       // Rect: a rectangle, x and y from the top left, width and height
    TY_ACTION,      // Action: a function's last parameter, the code its caller writes in braces after the call
    TY_RESIDENT,   // Resident: a C library's state the world keeps as pages (purr/resident.h): a match singleton's field, which only C reads
    TY_LIST,       // List<T>: decl is the list type, whose one field is its element
    TY_MAP,        // Map<K, V>: decl is the map type, whose fields are its key and its value
    TY_SET,        // Set<K>: decl is the set type, whose one field is its key
    TY_GRID,       // Grid2<T> and Grid3<T>: decl is the grid type, whose one field is its cell
    TY_ARRAY,      // T[N]: decl is the array type (DECL_ARRAY), whose one field is its element and array_length N
    TY_MESH,       // Raw imported geometry; ordinary Mesh<V> values use its checked asset-reference struct.
    TY_WORLD,      // World: a system's, view's or handler's parameter, which reads (or with mut, changes) any entity's components by handle
    TY_QUERY,      // A read-only entity set, borrowed by helpers; decl is its compiler-only row struct
    TY_COMPONENT,
    TY_SINGLETON,
    TY_INPUT,      // The game's input declaration
    TY_RECORD,     // Built-in read-only data: Devices, Keyboard, Button, ...
    TY_STRUCT,     // A struct: plain data, copied like any value
    TY_EVENT,      // An event's value: what `Send` sends and a handler receives
    TY_ENUM,       // A value of an enum: one of its members, an int underneath
    TY_OPTIONAL,   // T?: a value or nothing. decl is a DECL_RESULT whose field 0 is the value
    TY_FAILABLE,   // What a function that `fails` gives: its value (field 0, maybe void) or its error (field 1)
    TY_DOUBLE,    // IEEE binary64; appended to preserve existing type identities
    TY_DOUBLE2,
    TY_DOUBLE3,
    TY_DOUBLE4,
    TY_DOUBLE2X2,
    TY_DOUBLE3X3,
    TY_DOUBLE4X4,
    // UnityEngine.Mesh, UnityEngine.Material and UnityEngine.AudioClip: objects of the program Purr runs inside
    // (Unity's own assets), which only that program has. A local field holds one, set there; code compares it and
    // hands it back to that program, and reads nothing of it. A number each (purr_external_ref), 0 for none.
    TY_UNITY_MESH,
    TY_UNITY_MATERIAL,
    TY_UNITY_CLIP,
} type_kind;

typedef struct type {
    type_kind kind;
    decl *decl; // For components, singletons, inputs, records, structs and events.
    // Entity<T> and LocalEntity<T>: T, the component the reference's entity is expected to have.
    // NULL for a plain Entity. It is no part of what the type is in C, in a layout or in a hash: the
    // kind and `decl` say all of that, and code that compares those two alone takes the two for one type. A list,
    // an array, a T? and a map of them (the map's values) carry their elements' here, their declaration being the
    // plain Entity's: `type_inside` gives an element its own.
    struct decl *of;
} type;

// `{TY_INT, NULL}` and `(type){TY_LIST, d}` are written some six hundred times across the compiler, the language
// server and the build driver, and each says a type with no `of`: C makes a member an initializer leaves out
// NULL. clang's -Wmissing-field-initializers (of -Wextra) asks for a third value at every one of them, so it is off
// for what follows this line in a file that includes this header. Everything else of -Wall -Wextra -Wpedantic
// stays an error.
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

// ---------------------------------------------------------------------------
// Files and names

// One source file of a program, or one `namespace Name { ... }` block of a
// file: where declarations get their namespace, and what their code reads
// names through. A block's unit has its file's source and its `using`s, and
// the namespace its name makes inside the one it's written in. Both are in
// program.units, a file's before its blocks', each block where it opens.
typedef struct unit {
    const source *src;
    str ns;           // `namespace Game.Combat;`, or empty for the global namespace
    loc ns_at;
    VEC(str) usings;  // `using Physics;`: the file's, which its blocks share
    VEC(loc) using_at;
    const struct unit *outer; // A block's: the file or the block it's written in. NULL for a file
    str ns_written;   // A block's name as written, at ns_at: `Combat` in a file of `namespace Game;`, where ns is Game.Combat
    loc block_at;     // A block's `namespace` word
    loc open_at;      // ...its '{'
    loc close_at;     // ...and its '}'; no line where it's missing
    bool values;      // What a front end's file has after its line `// plain code:`: Purr's own code (objects.h)
    // The column its declarations start at, which is how a parser that
    // recovers and the editors tell where one starts: 1 in a file, and in a
    // block that of its first line after the '{', or four past its
    // `namespace` word, as the formatter puts them.
    int decl_col;
} unit;

// A type as it's written: a name, maybe qualified, what it takes in <>, and
// `?` after it. The parser builds one for every place a type is written (a
// field's, a parameter's, a local's, a constant's, an asset's, what a function
// returns or fails with, the types in <>, what's after `is`), and the checker
// resolves it into a `type` (resolve_type in check.c). `text` is the type as
// messages and editors write it: "List<Grid2<Color>>", "Map<K, V>" with that
// comma and space, "int?".
typedef struct type_ref {
    decl *alias; // The authored alias name, while the checked type keeps its underlying identity.
    str name;    // "List", "Combat.Health", "int"
    loc at;      // Where it starts: its namespace if it's qualified
    loc name_at; // Its last part: the name itself
    VEC(struct type_ref *) args; // What's in its <>, in order; none for a plain name
    VEC(loc) arg_mut;           // Func's argument qualifiers: the `mut` location, or zero for read-only.
    VEC(expr *) sizes;           // T[N][M]: what's in each [] after it, the first the outer; constant expressions
    bool optional;   // `T?`
    struct type_ref *failure; // Task<T fails E>: the declared completion error type
    loc question_at; // ...the '?'
    str text;        // As written, without spaces but the one after a map's comma
    loc end;         // Just past its last token
    type known;      // The checker's own, of a type nobody wrote (a Func's `List<Line>`, which has no name): what it is
} type_ref;

// One parameter of a declaration that's named with its parameters, as C#'s
// `cref` names an overload: `Position` or `with Player` in
// [After(Move(Position, with Player))]. Its type as written, with neither a
// name nor `mut`.
typedef struct sig_item {
    int mode;      // PARAM_READ, PARAM_WITH, PARAM_WITHOUT or PARAM_QUERY
    bool verified; // `verified Health`, `with verified Dead`: a view's, from the world the server has
    str type_name; // "ownership" for `with ownership`; empty for a query
    const type_ref *type_ref; // ...as written; NULL for `ownership` and a query
    loc at;        // Where it starts
    loc type_at;   // The type's name (the last part if it's qualified)
    loc type_qual_at;
    VEC(struct sig_item) query; // PARAM_QUERY: its own parameters
    const struct param *param;  // The parameter it names, once checked
} sig_item;

typedef VEC(sig_item) sig_items;

// A field of objects of the type `of` that code reads, or all of them (`field` NULL)
typedef struct shared_read {
    const struct decl *of;
    const struct field *field;
} shared_read;

// A name that may be qualified by a namespace: Health, Combat.Health.
typedef struct qname {
    str text;    // Without spaces: "Combat.Health"
    loc at;      // The first part
    loc name_at; // The last part: the name itself
    struct decl *decl; // What it names, once checked
    const struct enum_member *enum_member; // Ordering attributes: a phase in this enum
    bool ticks; // ...and 'Tick' in an After or a Before of a game with no system of that name: every [Tick] system
    bool has_signature;  // Written with its parameters, `Move(Position, with Player)`: which of the declarations that share the name
    sig_items signature;
} qname;

// [Before(Physics.Integrate)]
// `where T : comparable` after a generic's type parameters: one rule of one parameter, as written. What each
// rule is, the checker says (check_type_rules), into decl.param_rules.
typedef struct type_rule {
    str param;
    loc param_at;
    str rule;
    loc rule_at;
} type_rule;

// A type argument whose `where` rule needs its struct's operators, which are known once every signature is.
typedef struct pending_rule {
    const struct decl *generic;
    type arg;
    int param;
    loc at;
} pending_rule;

enum {
    RULE_EQUATABLE = 1,  // `equatable`: == and != take it
    RULE_COMPARABLE = 2, // `comparable`: <, <=, > and >= take it (and == and !=)
    RULE_HASHABLE = 4,   // `hashable`: a map's key or a set's element can be it
};

typedef struct attribute {
    str name;
    loc at;
    VEC(qname) args;     // On declarations, names: [After(Physics.Gravity)]
    VEC(expr *) values;  // Constant values: field bounds, NativeName's text, or Stage's optional offset
    expr *call; // Retarget uses ordinary positional and named call arguments.
} attribute;

// A step a tick runs before, or after, by what it does with the match (tick_order.inc)
typedef struct placed_step {
    struct decl *enumeration;
    const struct enum_member *member;
    bool before;
} placed_step;

// ---------------------------------------------------------------------------
// Declarations

typedef struct field {
    str name;
    str type_name;
    loc at;      // The name
    type type;
    expr *default_value; // Constant expression, or NULL for zero.
    loc type_at; // The type's name (the last part if it's qualified)
    VEC(attribute) attributes; // Bounds, [Snap], [Absolute], [Accumulate], and view correction roles
    int view_correction; // 0: ordinary interpolation, 1: [Position], 2: [Rotation]
    loc type_qual_at; // Where the type starts: its namespace if it's qualified
    bool hidden; // The engine's own, in generated C only: a scene's visibility and players
    int leaf;    // In the device records: 1 + where its values start among its record's (a value is one)
    bool window; // ...a position on this machine's screen, which the match can't read
    bool typed;  // ...what the keyboard typed, as text: a frame's, which only views read, and no device value
    bool is_local; // `local List<Vertex3> verts;` in a match component or singleton: this machine's, outside the match
    loc local_at;  // ...the `local` keyword
    const type_ref *type_ref; // The type as written; NULL for the engine's own fields and a container's
    // [Native]: a C library's state, which means nothing on another shard. A component's is 0 wherever its
    // entity is copied or arrives; a singleton's is each shard's own (shard_codegen.inc)
    bool native;
    bool gather;         // [Gather], on a local singleton's: what another program writes between two samples is kept for the next one
    bool glides; // An object's: a frame shows it between the match's last two ticks (objects_glide)
    uint8_t own_holds; // An object's or this machine's state's: whose objects its own code puts in it (objects_apart.inc)
    // `since.Snap()` somewhere: it counts its own snaps in a hidden int after the fields, purr_snaps_<name>,
    // and views see it as it is between two ticks whose counts differ
    bool snap_counted;
    // What the game's code does with a local one (is_local): the files whose code reads it, and those whose code
    // writes it or a place in it (each a loc.file, once). One only ever assigned whole is not read. For what
    // holds game code that isn't Purr's (print_local_uses); nothing in the compiler goes by them.
    VEC(int) local_readers, local_writers;
    // Some code can put a value in it: an assignment to it or to a place in it, a method that changes it, a `mut` or
    // `out` argument, a value's initializer in code. A reference (an Entity, a list of them) nothing writes names what
    // the prefabs' text says and nothing else, by which a prefab's offered Transforms are kept (transform_kept.inc)
    bool code_writes;
    // ...and code reads where the entity it names is, which kept those entities' Transforms and no other's: what
    // writes the match from outside its code puts no entity with none in it (embed_codegen.inc)
    bool places;
    bool names_part;     // Some prefab's text has it name an entity of its own tree: a just spawned one's names another (made.c)
    bool form_run, form_asked; // purrMachine_<Name> or purrTree_<Name>: code runs it, or only restarts, resets or reads it
    struct prefab_numbers *last_numbers; // This field's last checked numeric initializer (prefab_check.inc)
    double precision;     // [Precision], on a TrackedTransform: the metres of a step; 0 for its default
    // An input's, hidden (keep_tracked): what its field number last_of - 1 was the tick before the last, or, of the game's
    // several inputs in it, field number last_part - 1 of that one
    int last_of, last_part;
    bool plain_left; // It can come to hold the object it's in, so an inspector's value has none of it (plain.h)
    bool heard; // An object's: a local handler's code may read it, so an event's record has it (heard_heap_codegen.inc)
    str kept_name; // Of the match's constants' one object: the constant it is, `STEPS`, or the data type's field, `Item.drops` (objects_constants.inc)
    uint64_t kept_said; // ...and what the build says of it, once it's written: the name then has that too (constants_said)
    int kept_as; // A data type's, whose rows' objects the match has: which field of its constants' one has them, from 1 (objects_constants.inc)
    int object_at; // An input's, whose class the match has objects of: which field of decl.input_objects has them, from 1 (objects_inputs.inc)
} field;

typedef enum param_mode {
    PARAM_READ,
    PARAM_MUT,
    PARAM_WITH,
    PARAM_WITHOUT,
    PARAM_EVENT, // An event handler's trigger: `event(Hit hit)`, always its first parameter
    PARAM_SENDER, // A command handler's authenticated PlayerID, following its payload
    PARAM_IN,    // `in Stats stats`, an extern function's: C gets a read-only pointer to the value (another's: param.itself)
    PARAM_QUERY, // `query (Body body, with Fighter) fighters`: a selection, or a helper's borrowed row requirements
} param_mode;

// One value the devices send, like keyboard.space or gamepad.leftStick.
typedef struct device_leaf {
    const char *path;          // Its C access from purr_devices: "keyboard.space"
    const struct field *field; // Its field in the device records
} device_leaf;

#define DEVICE_WORDS 4 // Bits for up to 256 device leaves

// `with scene Arena` and `without scene Arena`: the scenes whose entities code, or one of its queries, takes, and
// those it doesn't. A row passes by the scene it's in, so neither is one of the row's own components
typedef struct scene_filters {
    VEC(struct decl *) in;
    VEC(struct decl *) out;
} scene_filters;

typedef struct param {
    // A command's trigger: its payload, which its code reads by its fields' names, as it was written
    // (`command(int slot) PickCard(...)` reads `slot`). It has no name of its own in the code
    bool command_payload;
    const struct expr *capture_source; // Compiler-only source identity of a lambda capture.
    bool owner_context; // Entity identity borrowed from an attached component argument.
    bool owner_world;   // Its owning world is needed too; no stored component metadata.
    param_mode mode;
    bool held_late; // A system's or a handler's: its code reads this component through the World after it may have changed its copy (held_reads.inc)
    bool rows_put;  // ...or goes through its rows then: a loop puts the copy in its row first (held_rows.inc)
    str type_name;
    const type_ref *type_ref; // The type as written; NULL for `ownership` and the parameters the checker makes
    str name; // Empty for with/without, and for a trigger without a name: `event(EarlySpawned)`.
    str outside_name; // ...what callers know it by, where the code's own local has that name (objects_on_entry)
    loc at;   // The first token, a modifier or the type
    type type;
    loc type_at;      // The type's name (the last part if it's qualified)
    loc type_qual_at; // Where the type starts: its namespace if it's qualified
    loc name_at;
    bool read;    // The body names it
    bool written; // The body assigns through it
    bool names_object;   // Written `mut`, and the number of an object in a store: what's changed through it is that object's
    const char *lent;        // ...or in this version of the function (decl.object_params) a plain value that something has for good: what has it
    bool stays;          // ...or, in code whose lists are objects, a plain one: no call leaves the caller another name of it (stays.h)
    bool object_changed; // ...or changes an object in a store that it names, which leaves what's here as it is
    bool heap_written; // A function's: its code can change text, lists or grids through it (check.c, settle_heap_passes)
    bool c_passed;     // A function's: its code hands it, whole or in part, to C, itself or through other functions (settle_c_lends)
    bool by_place; // What it's given is its caller's own, which another argument can be a part of (refs.h): handed by where it is
    bool c_indirect; // Internal CPU ABI: a proven read-only aggregate can borrow its caller's storage
    bool ownership; // `with ownership`, `without ownership`: by whether this machine's player owns the entity; no type, `type_at` is the word
    bool scene;     // `with scene Arena`, `without scene Arena`: by whether the entity is a loaded Arena's; no type, ...
    struct decl *scene_of; // ...but the scene, once the checker found it
    // `verified Health health`, `with verified Dead`, `event(verified Died died)`: from the world the server has
    // confirmed, in a view; in a local handler's trigger, once the server confirmed the tick that sent the event
    bool verified;
    loc verified_at; // ...the word
    // `query (previous Trooper other) others`: a system's query binding that reads every entity's component as it was
    // when this tick started, whatever has run since in the tick. It waits for no system and no system waits for it
    // (parallel.c); the tick keeps those components' pages from its start (previous_codegen.inc)
    bool previous;
    loc previous_at; // ...the word
    // `event(Changed<Health.value> c)`: a trigger heard when a match field changed over a tick. type_name is
    // the field's path, "Health.value", type_at its first part; the checker makes the event (check_changed)
    bool changed;
    bool placement_local; // `local Component value`: access to machine-local storage of a shared component type
    loc placement_at;
    bool function_param; // A method's or function's: a copy, or with mut, the caller's variable itself
    bool view_time_param; // A system's or handler's `ViewTime`: the owning player's engine-stamped viewTime
    // `world.Edit<Party>(id, party) { ... }`'s `party`: the Edit call. A `mut` component of the entity it names, in
    // scope in the block alone, as the code's own `mut` parameter is for its entity; not one of the code's params
    const struct expr *edit;
    // `out Health health`, a function's or method's, as C#'s: the call makes the caller's variable, which starts
    // unassigned in the code and is assigned on every path that returns. Its mode is PARAM_MUT, as for everything
    // else it's a variable the call changes, by address. An extern function's `out List<byte> image` is a list C
    // makes the elements of, through a purr_list_out (purr/list.h).
    bool is_out;
    loc out_at; // ...the word
    struct expr *default_value; // ...and what a call that leaves it out passes, `float multiplier = 1`: a constant expression, or NULL
    str default_text;           // ...as its declaration writes it, for messages and editors: "1"
    str mode_word;       // `mut` or `out` as a system, view or handler writes it, for what editors offer in its place
    const struct decl *mut_by; // The function a call of which made it `mut`, where nobody wrote that (given.inc)...
    loc mut_at;                // ...and the call
    bool task_ref;       // An async function's component or singleton: its task gets it again each time it goes on
    // An async function's own query: where its code first goes through it before a wait that is sure (no line:
    // nowhere, so a call that leaves the query out costs the code that starts the task nothing). Known once every
    // body is checked, where some call leaves a query out (compiler/src/task_world.inc, task_query_flows)
    loc task_early_at;
    // A function's or method's singleton that it starts a task with, itself or through a function it passes it to:
    // the task gets the world's own again each time it goes on, so every call passes its own parameter, never a copy.
    // And its component that it starts a task with: an entity's, by name at every call, and the task is that
    // entity's (owner_context goes with it; compiler/src/task_world.inc, "A function starts a task with its component")
    bool task_own;
    loc task_own_at;     // ...where it first does
    // A match component or singleton with local fields (its type's local_part):
    bool local_use;      // The code reads or writes its local fields, itself or through a function it passes it to
    loc local_use_at;    // ...where it first does
    bool local_written;  // ...and writes one
    bool local_shared;   // The outer binding shares live attached storage with local-field queries
    bool task_fields;    // A view's or handler's that starts a task with it, which uses its local fields: both write the entity's row
    bool match_write;    // A helper's: it changes the match's fields of it, itself or through another helper
    loc match_write_at;  // ...where it first does
    // A match singleton a local event's handler takes: the event comes in a match and out of one, so there's no value of
    // the match's to read, and its local fields are all the handler has of it (check_param_side)
    bool fields_alone;
    VEC(struct expr *) named; // A match singleton's: each place the code names it (expr.fields_only)
    bool match_use;      // ...and whether one uses more of it than its local fields, itself or through a function (spread_match_use)
    loc match_use_at;    // ...where it first does
    VEC(struct param) query; // PARAM_QUERY's read-only bindings and component filters
    comp_mask query_need_mask;
    comp_mask query_without_mask;
    scene_filters query_scenes; // Its `with scene` and `without scene` filters, which are in neither mask
    bool query_local; // The candidates belong to the local world rather than the match
    const struct decl *query_of; // Its first component, which says whose its entities are; NULL with none
    // A view's query with `verified` bindings or filters, as a view's own
    // (decl.verified_need): what its entities need and lack in the world the
    // server confirmed, and whether it goes through that world's entities (all
    // of it is `verified`) or the drawn world's that are in both
    comp_mask query_verified_need;
    comp_mask query_verified_without;
    bool query_verified_entities;
    bool query_verified_join;
    // A view's or a local handler's over the match: its entries are made before
    // the code runs, as it sees the match (blended, or as its event's tick left it)
    bool query_rows;
    struct param *query_source; // A nested binding or filter's containing query parameter
    bool ref;    // `purr_ref Item from`, a front end's: another name of what it's handed, to read (refs.h)
    bool place;  // `mut purr_ref Item from`, a front end's `ref`: the place it's handed, whatever object comes to be there (objects_check.inc)
    bool itself; // `in Unit from`, a Purr function's: the component itself, to read as it is all through (given_handed.inc)
    bool given; // One purrc made or a `given` clause wrote: every call passes it by itself (given.inc)
    bool given_refused; // ...that its code can't be given, which was said (given.inc)
    bool given_reread; // A query's: some read of it is through the World, as its loop changes it (given.inc)
    bool given_bound;  // A `with`, made a binding for what a call reads of it: a system's own, or a query's (given.inc)
    bool given_kept;   // A query's binding: something reads it as the row has it (given.inc)
    bool given_named; // Its code names it only as the entity of a call that is given nothing of it (given.inc)
    // A function's query: the queries of systems that run once a tick it's handed, through whatever functions hand
    // it on, that aren't the match's rows as they are (one with a `previous` binding, or whose rows are made for its
    // code): what can keep its plain loops in order (settle_row_callers in check.c, row_loop_why in codegen.c)
    VEC(struct rows_source) rows_sources;
} param;

// A system's query, by its place among the system's parameters
typedef struct rows_source {
    const struct decl *owner;
    int index;
} rows_source;

static inline bool param_binding(const param *p) { return p->mode == PARAM_READ || p->mode == PARAM_MUT; }

// Whether scene filters have a `with` (or, not `with`, a `without`) of `scene`
static inline bool asks_scene(const scene_filters *f, const decl *scene, const bool with)
{
    const int count = with ? f->in.count : f->out.count;
    for (int i = 0; i < count; i++) if ((with ? f->in.items[i] : f->out.items[i]) == scene) return true;
    return false;
}

// Whether two pieces of code, or two queries, take the entities of the same scenes, in whatever order they say so
static inline bool same_scenes(const scene_filters *a, const scene_filters *b)
{
    if (a->in.count != b->in.count || a->out.count != b->out.count) return false; // (None is there twice)
    for (int i = 0; i < a->in.count; i++) if (!asks_scene(b, a->in.items[i], true)) return false;
    for (int i = 0; i < a->out.count; i++) if (!asks_scene(b, a->out.items[i], false)) return false;
    return true;
}

// Why a system waits for one that runs before it in the tick (see parallel.c).
typedef enum conflict_kind {
    CONFLICT_BOTH_WRITE,     // Both write the data
    CONFLICT_EARLIER_READS,  // The earlier system reads what this one writes
    CONFLICT_EARLIER_WRITES, // The earlier system writes what this one reads
    CONFLICT_TEXT,           // Both change one owner's text, lists or grids (`data`): its heap
    CONFLICT_SHARED_HEAP,    // Each changes text, lists or grids of an owner (`data`, NULL for the match's tasks) that
                             // shares a heap with the other's: the match's own, or two names with one id
    CONFLICT_TASKS,          // Both start tasks: the match keeps them in the order they start
    CONFLICT_ENTITIES,       // One is in C, which is handed the entity table, and the other spawns into it
} conflict_kind;

typedef struct conflict {
    struct decl *data; // A component or singleton
    conflict_kind kind;
    // Where the two meet in only some of its fields: the first of them, and how many more. NULL: all of it
    const struct field *field;
    int more_fields;
    // Of a component one of the two reads by `position` of its own entities alone, which reads the Transforms above
    // them (world_use.above), where the other writes its own entities': the archetypes the two meet in, the writer's
    // that can be above the reader's, as archetype_kinds lists them. NULL for every other wait
    const struct decl *const *above;
    // Of a component one of the two reaches through its World by references that say what their entity has
    // (world_reach): the archetypes the two meet in, listed the same way. NULL for every other wait
    const struct decl *const *among;
    // Of a component one of the two reaches through its World by plain references, any entity's, where one that
    // said what its entity has would be of none the other reaches: such a component, 'Entity<typed>', and whether
    // it's the later of the two, the one that waits, whose references those are. NULL where there's none
    const struct decl *typed;
    bool typed_later;
    // Of a wait by `above`: how the reader's code asks for what is above its entities (world_use.above_by)
    unsigned above_by;
} conflict;

// A view's or listener's filter by whether this machine's player owns the entity (decl.ownership).
// `with ownership`: it has an Owner, whose player is Session.player. `without
// ownership`: every other entity, with an Owner or without.
enum {
    OWNERSHIP_NONE,
    OWNERSHIP_WITH,
    OWNERSHIP_WITHOUT,
};

// An async function's world (decl.task_side): what it does decides where it can run.
enum {
    TASK_EITHER, // Neither changes the match nor uses local state: it runs in whichever world starts it
    TASK_MATCH,
    TASK_LOCAL,
};

// A place in a function's code that is something else in its root form (decl.roots): `at`, the expression as the
// function is written, and `as`, what it is there (position of a Transform it's handed, as that entity's
// localPosition). Code generation writes the root form with the one in the other's place, and puts it back.
typedef struct root_site {
    expr *at;
    const expr *as;
} root_site;

// How code asks what is above the entity it runs for (world_use.above_by)
enum {
    ABOVE_POSITION = 1, // position of its own Transform
    ABOVE_MATRIX = 2,   // world.ParentToWorld(this)
    ABOVE_LINK = 4,     // world.Parent(this)
    ABOVE_TURN = 8,     // world.ParentTurn(this)
    ABOVE_FLIPS = 16,   // world.ParentFlips(this)
};

// Whose a code's calls through its World can be, of one component: what it reads of it, or what it writes
// (world_use.reads, world_use.writes_of). `every`: some call names a plain Entity, or reads the Transforms above
// its entity, whatever those have: any entity's. Else each call's entity has every component of one of `needs`:
// the T of the Entity<T> it's read through (generated code asks whether the entity has one now, before it
// touches anything), what the filters of a system need where the entity is `this`, what a query takes where it's
// a row's `entity` (check.c, entity_needs). The schedule settles which archetypes that makes (parallel.c, "The
// schedule narrowed by typed references"): `where`, as bits, (MAX_ARCHETYPES + 63) / 64 words, NULL where it's
// any entity's or there's no such call; and `own`, whether one of them is an archetype the system runs for.
// `beyond`: some call reads more than its own entity's, whatever reference it's through.
// `above`, for Transform: the same as `needs`, of the calls that read the Transforms above their entity
// (world.LocalToWorld(e) and world.ParentToWorld(e), and position of a system's own entities where that isn't all
// it reaches: check.c, note_reach_above and settle_position_typed). Their reach is then the archetypes those
// entities can be in and the ones that can be above them (program.above), where who can be above whom is all
// known; a world from bytes is held to that as it is for position (program.above_settled).
typedef struct world_reach {
    bool any;
    bool every;
    bool beyond;
    VEC(comp_mask) needs;
    VEC(comp_mask) above;
    const uint64_t *where;
    bool own;
    // ...and `needs` for what is said of it, where `where` is set: each as its components, a NULL after each
    // and one more at the end; and `above` the same way
    const struct decl *const *said, *const *said_above;
} world_reach;

// A component code reaches through its World parameter or a query, beyond
// the entity the system runs for. It's access to every entity's, which the
// schedule counts as the system's own, or to those its references say (`reads`, `writes_of`).
typedef struct world_use {
    struct decl *component;
    bool writes;  // Some call is a Set
    loc at;       // The first call that names it
    loc write_at; // ...and the first Set
    bool query_read; // A query parameter also reads this component's candidate rows
    bool through_world; // Some World call names it
    bool write_edits;   // The first Set is an Edit, for what's said of it
    bool takes_value;   // Some World call takes what it holds (a Get, a TryGet), not only whether it's there (a Has)
    // For Transform (check.c, settle_position_roots). `others`: a World call in this code's own text names it, or
    // something it calls reaches it, other than position of the entity a system runs for. `under_at`: where one of
    // the entities a system runs for is put under a Transform, when their position, which reads the Transforms
    // above them, is all the system reaches of others'
    bool others;
    loc under_at;
    // Whose its World calls can be: those that read it (Get, Has, TryGet, Parent) and those that write it (Set,
    // and an Edit, whose read is its write's own), each by the references the calls are made through.
    // A function's are each of its callers' too
    // (check_world_passing).
    world_reach reads, writes_of;
    // ...and what the calls in this code's own text read, before any function's are counted with them: for
    // Transform, where a system's reads are reckoned again without position of its own entities
    // (check.c, settle_position_typed)
    world_reach own_reads;
    // Settled with them. `read_unwritten`: it's written, and no entity its calls read it of is one they write it
    // of, so a read of it is the same before a write as after (what a system puts off: gather_codegen.inc).
    // `typed_own`: its calls are of any entity because their references are plain ones, and this is a component
    // none of the system's own entities has that some entity with the use's component does: through an
    // Entity<typed_own> the calls would be of no row the system runs for. NULL where there's none.
    bool read_unwritten;
    const struct decl *typed_own;
    // For Transform again, with `under_at` set and the reckoning whole (program.above): the archetypes the entities
    // above the system's can be in, as bits, (MAX_ARCHETYPES + 63) / 64 words: all its position reads of others' Transform
    // is theirs, so the schedule holds it against the systems that write those archetypes' and no others
    // (parallel.c). `above_own`: one of them is an archetype the system itself runs for, so one of its rows can
    // be above another; `own_child` and `own_parent`, two such archetypes, an entity of the first under one of
    // the second, and `own_at`, where the first link up from such a child is made, for what `purr schedule` says
    const uint64_t *above;
    bool above_own;
    int own_child, own_parent;
    loc own_at;
    // How the code asks what is above the entity it runs for, ABOVE_ bits: position of its own Transform, in its
    // text or in a function handed it (set by settle_position_roots); and its World, asked in its own text
    // (check.c, above_call): world.ParentToWorld(this), which reads of others' what position of that entity does,
    // and world.Parent(this), which reads the link up alone. None of the three is `others`.
    unsigned above_by;
    // ...and `own_self`: one of the archetypes it runs for can be above itself (a chain of one kind), which no
    // filter can tell apart; where none can, a system for each kind has no row above another of its own
    bool own_self;
    // ...and the same for what is said (`purr schedule`, the editors): the archetypes of `above`, and `own_child`
    // and `own_parent`, each archetype as the components it is made of (archetype_kinds)
    const struct decl *const *above_kinds, *const *child_kinds, *const *parent_kinds;
    // The first Set or Edit, in this code or in what it calls, of an entity that isn't its own as it's written
    // (check.c, names_own_entity): where another entity's component is changed, which the schedule's hint is said of
    loc other_write_at;
} world_use;

typedef VEC(world_use) world_use_list;

// One World call in the text of an async function that takes the World, and whether its task comes to it only
// once it has waited (compiler/src/task_world.inc)
typedef struct task_world_use {
    world_use use;
    bool later;
} task_world_use;

// What keeps a per-entity system's writes through its World (world.Edit, world.Set) from being put off until
// its rows are done (gather_codegen.inc, World writes put off), which keeps its entities on one thread
typedef enum world_kept {
    WORLD_KEPT_NONE,      // Nothing known: it has none, they're put off, or something else keeps its rows in order
    WORLD_KEPT_GET,       // It reads the component through its World too, Get or TryGet, somewhere that isn't put off
    // What it reads of the component, in a statement that would be put off with the read, reaches code that can't
    // be: world_kept_words says what that code does, "sends", and the place is that code's
    WORLD_KEPT_REACHES,
    WORLD_KEPT_PARAM,     // It takes the component as a parameter: world_kept_words is set where that's `mut`
    WORLD_KEPT_QUERY,     // A query of its reads, or writes, the component
    WORLD_KEPT_OWN,       // It changes a component of its own entities and reads others' through its World or a query
    // It calls a function (world_kept_by) that reaches the component through the World some way that isn't
    // followed: one that's virtual, or through a property
    WORLD_KEPT_CALL,
    // It calls a function (world_kept_by) that reads the component through the World, itself or in what it calls
    WORLD_KEPT_READS,
    // It writes through its World in a function (world_kept_by) of a kind that has no form that logs
    // (decl.puts_off): callee_kept_words(world_kept_by) says what kind
    WORLD_KEPT_THROUGH,
    WORLD_KEPT_COMPONENT, // The component can't be changed from a log: world_kept_words says why
    // What would be put off calls a function (world_kept_by) of a kind whose code isn't known to be all that runs:
    // world_kept_words is the part that calls it, "its block", and callee_kept_words(world_kept_by) what kind
    WORLD_KEPT_CALLEE,
    WORLD_KEPT_WORDS,     // Anything else, as world_kept_words says it: "its block sends"
} world_kept;

typedef struct system_wait {
    struct decl *on;         // A system earlier in the tick
    VEC(conflict) conflicts; // The data they share; empty if only an attribute orders them
    bool ordered;            // [After] or [Before] orders them
    struct decl *through;    // Another system it waits for that already waits for `on`, or NULL
} system_wait;

typedef enum decl_kind {
    DECL_PREFAB, // A named authored entity tree; neither a component nor a runtime value type.
    DECL_COMPONENT,
    DECL_SINGLETON,
    DECL_SYSTEM,
    DECL_INPUT,  // input PlayerInput { fields; PlayerInput(Devices devices) { ... } }
    DECL_RECORD, // Built-in device data; not in program.decls
    DECL_STRUCT, // struct Stats { fields }: a value type for fields and locals
    DECL_METHOD, // bool IsDead() { ... } in a struct or component; in its `methods`, not program.decls
    DECL_FUNCTION, // void Heal(mut Stats stats, float amount) { ... }: code other code calls; `extern` ones are C's
    DECL_EVENT,    // event Hit { fields }: something that happened, sent with Send
    DECL_ENUM,     // enum Page { Title, Options }: a type with named values
    DECL_LIST,     // List<T>, one per element type: its one field is the element; in program.lists
    DECL_MAP,      // Map<K, V> or Set<K>, one per key and value type: fields key and (maps) value; in program.maps
    DECL_GRID,     // Grid2<T> or Grid3<T>, one per cell type and dimensions: its one field is the cell; in program.grids
    DECL_ARRAY,    // T[N], one per element type and length: its one field is the element, array_length N; in program.arrays
    DECL_MESH,     // Mesh<V>, one per vertex struct: its one field is the vertex; in program.meshes
    DECL_RESULT,   // T? or `T fails E`, one per combination: field 0 is the value, field 1 the error; in program.results
    DECL_CONST,    // const int MAX_HEALTH = 100;: a value code reads by name, the same on every machine
    DECL_SETTINGS, // settings { tickRate = 30; }: the engine's settings, as fields; in program.settings
    DECL_ASSET,    // asset Grid2<Color> hero = "art/hero.png";: a file's contents under a name, read-only, packed with the game
    DECL_ALIAS,    // using Name = Type;: a namespace-scoped name for an existing closed type.
    DECL_GENERIC,  // T Max<T>(T a, T b) { ... }: a generic function, never checked or generated as written; each
                   // instantiation is a DECL_FUNCTION of its own (generic_instances). With an owner, a struct's
                   // method with type parameters of its own (owner.generic_methods), each instantiation a DECL_METHOD
    DECL_GENERIC_STRUCT, // struct Pair<T> { ... }: a generic struct, never checked or generated as written; each
                         // instantiation is a DECL_STRUCT of its own, Pair<int> (generic_instances)
} decl_kind;

// One of an enum's members: `Options`, or `Options = 3`.
typedef struct enum_member {
    str name;
    loc at;
    struct expr *value; // The value written after '=', or NULL for the one after the previous member's
    int64_t number;     // Its value, once checked
} enum_member;

// A type Json.Read<T> or Json.Write is called with. Generated C has a function
// for each way it's used (purr_json_read<n>, purr_json_read_bytes<n> and
// purr_json_write<n>, by its place in program.json_roots), which calls the
// reader or the writer of the type and of each type in it (decl.json_reads,
// decl.json_writes).
typedef struct json_root {
    type type;
    type result;      // T?, what reading it gives
    bool reads_text;  // Json.Read<T>(text)
    bool reads_bytes; // Json.Read<T>(bytes)
    bool writes;      // Json.Write(value)
} json_root;

// A channel commands are in: an enum's member, named by [Channel]
typedef struct command_channel {
    struct decl *enumeration;
    const enum_member *member;
} command_channel;

// `Aura: Aura_power`, a case of a function that is a dispatch (decl.dispatch): the component, which the last may leave out
typedef struct dispatch_case {
    str component;
    loc component_at;
    struct expr *function; // Its name, an E_NAME or an E_MEMBER chain
} dispatch_case;

typedef struct decl {
    // Generated per-invocation causal counter slots: its own places and those of every function that takes a
    // block written into it, each call's apart (codegen.c, causal_copies). The first causal_match of them are
    // the places the match can follow, its own and then those calls'; and up to causal_keyed those that make objects.
    uint32_t causal_sites;
    uint32_t causal_match, causal_keyed;
    uint8_t causal_summed; // (The sums above are being made, or made: 1, 2, and so on)
    decl_kind kind;
    const type_ref *alias_ref;
    type alias_type;
    int alias_state; // 0 unresolved, 1 resolving (cycle guard), 2 resolved.
    str name;
    str qualified; // With its namespace, for messages: "Combat.Health"
    loc at;
    loc end; // The closing brace
    const unit *unit; // The file it's in; NULL for built-ins
    VEC(attribute) attributes;
    bool builtin;
    bool query_row;   // Compiler-only foreach row: entity and named read-only component values
    struct param *query_source; // Its query parameter, for editor binding lookup
    bool is_shared;   // `shared struct Slot { ... }`: reference-counted object in a purr_store
    bool is_object;   // ...by what its language means by it, not by a word (objects_check.inc): a place that has no T? always has one (always_object)
    struct decl *value_of; // ...that is the same as this struct but for that, which places that keep a plain value have
    struct decl *input_objects; // An input's: the fields of it that match code reads an object of, as those objects (objects_inputs.inc)
    VEC(struct stmt *) input_fills; // ...and what makes them, as a tick starts
    struct decl *values_of; // This is `values_of` with plain values in every place, for what goes in and out of the match (objects_values.inc)
    bool is_plain;    // A value in the language it's written in too, as C#'s structs are (objects_plain)
    bool plain_lists; // ...and a list of it is one
    bool is_class;    // Its values are objects in its language, and plain ones here wherever that is the same
    bool is_box;      // ...and what it is there for is the collection in its one field: PurrKept<List<int>>
    int shared_index; // Index in prog->shared_structs, or -1
    bool can_cycle;   // `shared struct` can reach itself in the shared-reference graph
    int cycle_scc;    // Strongly connected component ID among `shared_structs`, from 0 up, what holds another first (-1 if !can_cycle)
    bool glides;      // A frame shows its objects between the match's last two ticks: some field of theirs that blends
    int key_field;    // 1 + the field that says which of the match's each is, by what made it (objects_caused); or 0
    bool lent;        // This machine's state may keep one of the match's, by that
    bool leads_to_gliding; // ...or its fields hold one of such a type: a view's fields that hold one say so (type_blends)
    comp_mask shared_reads;  // Systems/functions: shared stores whose fields are read
    comp_mask shared_writes; // Systems/functions: shared stores whose fields are written
    comp_mask shared_allocs; // Systems/functions: shared stores allocated into (Slot { ... })
    comp_mask shared_rcs;    // Systems/functions: shared stores retained/released
    comp_mask shared_locals; // Routines: shared stores held by any local variable or value param
    VEC(shared_read) shared_fields; // ...and which fields, by this routine's own code
    VEC(shared_read) shared_changes; // ...and which it writes
    bool shared_unknown;     // Runs code that isn't followed, which may read or change anything of any object
    VEC(struct decl *) shared_calls; // Routines: the ones their code calls, whose reads and writes of objects are theirs too
    comp_mask shared_caller_live; // Functions/methods: shared stores live in a local/value-param across any call site
    // A per-entity system that changes objects, each of which it gets from its own entity's components: its entities go to
    // threads while no two places have one of the objects of `objects_apart`, and in their order on one otherwise
    // (objects_alone.inc)
    bool objects_alone;
    comp_mask objects_apart;
    // ...and one that makes objects, or what it makes them for, too: its entities go to threads in runs, each with places of its
    // own for what it makes (purr/store.h, A system's runs on threads), where they have enough to do, by what one costs
    bool objects_runs;
    uint64_t objects_cost;
    // A system that goes through its rows on one thread makes some objects as their row's own (purr/store.h, PURR_STORE_FRESH):
    // of these stores, and `starts_rows` says so of their types (settle_row_objects)
    comp_mask row_objects;
    bool starts_rows;
    // ...and why it isn't one, for a system that changes objects: `objects_kept` (its words: what its code does, or gets one
    // from) with a type of theirs, and where
    const char *objects_kept;
    const struct decl *objects_kept_of;
    loc objects_kept_at;
    bool gathers_shared_store; // Per-entity system whose shared-store field writes run via sharded gather
    bool gathers_shared_alloc; // Per-entity system whose shared-store allocs/RCs are logged in entity order and replayed in done
    struct shared_gather_plan *shared_gather; // Plan for sharded-gather shared-store writes (NULL otherwise)
    bool is_local;    // `local`: belongs to this machine, not the match. Views are always local code.
    bool native_state; // A singleton with [Native] fields: each shard keeps those, and has the root's other fields
    // [FixedStep]: a system that runs only in a tick with the fixed step, or an event the step sends. Both read the
    // step's own Time
    bool fixed_step;
    bool prefab_value; // The enum a Prefab or a Prefab<T> holds (program.prefab_value)
    // `data ItemData { ... }` (data_check.inc): the enum that names one of its rows, whose `data_shape` is the struct
    // of the rows' fields (in no list of the program's), and the rows written for it, in the order they're read
    struct decl *data_shape;
    VEC(struct data_row *) data_rows;
    struct decl *placement_of; // A private local storage specialization; values have the source component's type
    struct decl *local_placement; // The source component's local specialization, created only when used
    loc local_at;     // The `local` keyword
    bool scene_container; // Front end's synthetic parent of the authored scene roots
    bool form_made; // A constant the parser made: a `tree` statement's nodes (state_forms.inc)
    bool each;            // [Each]: a match handler that hears an event sent to the match once for each entity it runs for
    bool is_scene;    // `scene Arena { ... }`: a DECL_COMPONENT whose entity is a loaded scene
    struct prefab_node *prefab_root;
    struct prefab_instance *prefab_checked; // Neutral authored analysis, including unused prefabs.
    struct prefab_instance *prefab_spawned[2]; // Its tree as a Spawn in the match, and in the local world, has it (prefab_check.inc)
    bool is_sparse;   // [Sparse], or a tag made sparse to keep the archetypes within the limit (sparse_fallback): a presence byte and its lanes in every archetype it can reach, not an archetype of its own
    bool kept_previous; // A component some system's query binds `previous`: a tick keeps its pages from its start (previous_codegen.inc)
    bool sparse_fallback; // Owner given to children, or a tag Add or Remove names that would take the archetypes past the limit if it moved entities (derive_archetypes)
    bool visibility_optional; // Whole-component visibility needs an independent per-row presence byte on clients.
    bool named;       // The built-in Random and WorkerPriority: some code names it, so generated C has it
    // A match component's or singleton's `local` fields are a declaration of
    // their own, its local part: a local one of the same kind and name, which
    // isn't in program.decls. A component's is kept for the match's entities
    // in a table of the local world (purr/attached.h), a row for each entity
    // something was written for; a singleton's is a local singleton.
    struct decl *local_part; // Its local fields, or NULL when it has none
    struct decl *part_of;    // A local part: the component or singleton it's of
    bool starts_objects;     // ...whose defaults can make objects, so an entity a view reads one of keeps its own (attaches_first)
    struct decl *sent_in;    // One of a game's several inputs: program.input, a field of which holds it
    bool is_extern;   // `extern float Noise(float x);`: a DECL_FUNCTION written in C, with no body
    // `virtual` before a declaration with a body (a system, view, handler,
    // function or method) says another package can replace it, and
    // `override` before one replaces it, as in C#. An override is the
    // declaration of the same name and parameters (their types, with a
    // system's filters: what tells overloads apart), and takes its place while
    // compiling: in program.decls and the lists made of it (or its type's
    // `methods`), with its name, its namespace and its attributes, so the
    // schedule, every reference and generated C have the override where the
    // other was. What it replaced is in program.replaced: still checked for
    // errors, and nothing else.
    bool is_virtual;
    loc virtual_at;    // The `virtual` keyword
    bool is_override;
    loc override_at;   // The `override` keyword
    str override_name; // An override's name as written, which can be qualified: "Combat.Move", "Combat.Stats.Hurt"
    loc override_qual_at;     // ...where it starts; `at` is its last part
    struct decl *replaces;    // An override's: the declaration it took the place of
    struct decl *replaced_by; // What an override replaced: the override
    bool placed;              // An override that's in the place of what it replaces
    // The file whose namespace a declaration's name is in, and where its
    // attributes are written: its own (NULL), but for an override in place,
    // the file of what it replaced. Its code still reads names as its own
    // file does (`unit`).
    const struct unit *named_in;
    bool params_checked;      // A system, view or handler whose parameters were checked ahead of the others: a virtual one, or an override
    // `extern system Move(mut Position position, Time time);`: a DECL_SYSTEM written in C, with no body. C is
    // called for each run of rows the system's filters admit, with their components as arrays (purr/rows.h) and
    // the singletons it takes; to the schedule it's the system its signature says
    bool extern_system;
    bool by_chunk; // ...with [ByChunk]: its C is asked what each chunk has for it first (purr/rows.h, By chunk)
    // [Rests], which a package's or a front end's own system says of itself: a chunk whose rows it left as they were is
    // left alone until something they go by is written (rest_codegen.inc)
    bool rests;
    loc rests_at;
    // ...and whether its rows go by nothing but their own components (purity.c, infer_rests), and what is above them,
    // as ABOVE_ bits. What else they go by, where they do
    bool rests_still;
    unsigned rests_above;
    const char *rests_why;
    loc rests_why_at;
    const char *c_name; // Records: the C struct name. Extern functions and systems: the C function, from [NativeName] or the name.
    const char *gen_name; // Its name in generated C (Combat_Health for Combat.Health), which codegen gives every declaration once, before it writes any
    // Overloads, as in C#: functions that share a name, a type's methods that
    // do, and systems, views, handlers, frags and verts that do. Their
    // parameters tell them apart: their types in order, with a system's
    // filters, whatever their names, `mut` and defaults.
    bool shares_name;     // Another declaration of its kind has its name, where it's declared
    bool meets_function;  // ...or, of a system, a function has: each is found by its kind, and only C has to tell them apart
    const char *c_suffix; // ...so its name in generated C goes on with its parameters' types: "_float_Weapon"
    const char *signature; // ...and messages and tools write it with them, as code names it: "Move(Position, with Player)"
    // Generics. A DECL_GENERIC's type parameters as written, `T` and `U` of `Max<T, U>`, and how to read it again
    // (parse_generic_instance): each instantiation is parsed anew from its tokens, a syntax tree of its own
    VEC(str) type_params;
    VEC(loc) type_param_at;
    VEC(type_rule) type_rules; // ...what its `where` says of them, as written
    VEC(int) param_rules;      // ...and as checked: each parameter's RULE_ bits
    void *generic_parser;
    VEC(struct decl *) generic_methods; // A struct's methods with type parameters of their own: DECL_GENERICs
    VEC(struct decl *) param_decls;     // ...each type parameter as one name, for tools: a DECL_ALIAS (type_param)
                                        // that no code finds, which every instantiation's own stands for
    struct decl *probe;                 // ...and, when nothing instantiates it, what checked its code (probe_generic)
    VEC(struct decl *) generic_instances; // ...each one made, found by its type arguments
    // An instantiation: the DECL_GENERIC it's of, its type arguments in the parameters' order, and for each of
    // them a DECL_ALIAS (type_param) that its code finds the parameter's name as, which no other code does
    struct decl *generic_of;
    struct code_stays *stays; // Which of its own lists are no objects of the match, as nothing else ever has them (stays.h); or NULL
    bool object_takes;      // It changes a list, a map or a class's value it's handed, which can be an object in a store
    bool makes_entry;       // PurrEntry: a call of it stands for the place `map[key]`, which is found when the place is
    uint64_t object_params; // ...and which of its parameters are one, a bit each, in this version of the function `generic_of`. Of a language with objects: which are lent
    VEC(type) type_args;
    VEC(struct decl *) type_arg_decls;
    const char *generic_name; // As tools and messages write it: "Max<float>"
    loc generic_at;           // The first call that made it, for messages
    int generic_depth;        // How many instantiations made it, one inside another (an endless chain stops)
    bool generic_placed;      // In program.decls: a call picked it, so it's checked and generated
    bool type_param;          // A type parameter's DECL_ALIAS, bound to alias_type; generic_of is the generic it's of
    int type_param_index;     // ...and which of its parameters it is
    bool generic_probe;       // An instantiation with every type parameter unknown (bound to the error type), which
                              // checks what of a generic nothing calls doesn't depend on them; never in the program
    int instance_step;        // A generic struct's instantiation: how far the checker has taken it (check.c, INSTANCE_)
    bool device_group;  // Devices, Keyboard, Mouse, Gamepad, Dpad, Touch, ...: records made of device values
    int leaves_count;   // ...how many
    VEC(int) instances; // ...where each place it has in the devices starts in program.device_leaves
    struct decl *array_of; // Records that are arrays of another, like Touchscreen.touches: the element
    int array_length;      // ...and how many
    int laid_size, laid_align; // Its layout, kept while C is written, when its fields are what they'll be (types.c, decl_lay_out); 0 before
    int long_arrays;       // A struct: whether it holds an array of more than 4,096 elements (0 not worked out, 1 no, 2 yes: check.c, holds_long_array)
    skinned_kind skin_kind;
    struct decl *asset_ref_of; // Asset<T>: named static/skinned model identity, resolved without ownership on .Value
    bool asset_ref_geometry;   // ...Mesh<V> itself: the identity, or (id < 0) geometry the game made, in two hidden lists
    bool mesh_decoded;         // ...and Mesh<V>.Decode makes one: its adapter goes in the generated C
    bool grid_to_bytes;        // A grid type: cells.ToBytes() is called, so its helper and its cells' repair go in the generated C
    bool grid_from_bytes;      // ...Grid3<T>.FromBytes(bytes) is, the same
    type grid_from_bytes_result; // ...and what that gives: Grid3<T> fails IOError
    bool task_handle; // Task<T>/LocalTask<T>: shared operation identity, not an owned result
    bool task_local;
    type task_value; // The complete result, including optional/failure wrapping
    struct decl *task_origin; // A world-polymorphic creator, until its side is settled
    struct decl *worker_adapter; // Private async entry for a first-class worker call
    bool prioritized_handles;    // A worker: a call that gives a handle says its `priority:`, which its adapter takes last
    struct decl *task_result_store; // Private completed-result storage declaration
    bool handles_tasks; // Values of calls of this async function escape as handles
    unsigned task_access[2]; // Match/local operation registry: 1 read, 2 write
    loc task_write_at;       // ...and where it first writes the match's, itself or by the first call that does
    type skin_vertex;
    struct decl *skin_contract;
    struct decl *skin_animations;
    struct decl *skin_skeleton;
    struct decl *skin_bones;
    VEC(skinned_member) skin_catalog;
    VEC(str) skin_sources; // Known original names, including names unavailable through dot access.
    int skin_metadata_status; // 0 unknown, 1 known; unavailable metadata is never a missing-member error.
    bool skin_inferred;

    // Components, singletons, inputs, records, structs and events
    VEC(field) fields;
    // Local, owned callable values. Their stored representation is ordinary
    // typed data; no native code pointer is stored.
    bool callable;
    bool generated_callable;
    const char *callable_display;
    struct decl *call_dispatch;
    VEC(type) call_types; // Arguments, then the result.
    unsigned call_mut; // One bit per mutable argument; the result has none.
    VEC(struct decl *) call_targets;
    VEC(int) call_tags;
    VEC(int) call_capture_first;
    VEC(property *) properties; // Computed members; never part of stored state.
    int index; // Component bit / singleton index / event index / system order / list, map or grid number. Constants: 1 while checking, 2 once checked.
    int match_singleton_index; // Match-only ordinal: local singletons/attached fields do not affect seeding or simulation identity.
    int dims;  // Grids: 2 or 3
    bool resized;         // Lists: some code calls Resize, so generated C has its helper
    bool sized;           // Lists: some code writes [default; n], so generated C has its helper
    bool paths;           // Lists and maps: code reaches into an element's fields (`rows[i].x`), so generated C has the helpers that point at one
    bool is_set;          // Maps: a Set<K>, with no values
    struct decl *entry;   // Maps: the struct a foreach over the map gives, `Entry<K, V>`: fields key and value
    bool map_entry;       // That struct
    struct decl *optional; // Maps: the V? that Get gives, once something calls it
    struct decl *optional_of; // Structs: the T? this one keeps for a field, `int? target;`: its fields are the value and whether there is one
    struct decl *stored;      // A T?: the struct a field of it is kept as (optional_of), once a field is one
    struct decl *plain;          // What holds objects of the match's store: the same with their values in it, as another program has it (plain.h)
    const struct decl *plain_of; // ...and that one's: the one it is of
    bool plain_made;             // Whether it holds any has been found out
    bool plain_other;            // ...and whether it's another type there
    bool holds_itself;           // Lists and maps: a value of it can come to be in itself, through objects...
    bool has_itself;             // ...and what one that can may be in
    struct decl *plain_one;      // An object's struct that can be in itself with no list between: what another program has for one, a list of none or one
    bool has_one;                // ...and what may have such in it
    bool tries;           // Maps: some code calls TryGet, so generated C has its helper
    bool tried_previous;  // ...or world.TryGetPrevious of it
    bool tried;           // Components: some code calls world.TryGet of it, so generated C has its helper
    bool world_set_used;  // Components: World.Set needs the owned-value/active-binding helper
    bool world_held;      // Components: read through the World by what code that holds a changed copy runs (parallel.c, find_world_held)
    bool made_looked;     // Components: code asks for it of an entity it has just spawned (expr.made)
    struct decl *made_by; // ...and the [Made] function that says what it starts as, which such a look runs first (made.h)
    bool made_again;      // ...and that one looks at what a [Made] function says too, its own component of another entity among it
    bool made_in;         // Code: a run that looks at what it spawned gets to it (made.h)
    bool sees_made;       // ...and it makes such a call, itself or in what it calls
    bool made_started;    // Async functions: one can start for an entity the code that starts it has just spawned (made.h)
    bool made_run;        // Systems, views, handlers and async functions: such a call can find what their runs spawned, so each says where its Spawns start
    bool added_looked;    // Components: code asks for it of an entity it may have added it to (expr.added)
    bool added_through;   // ...and one read through an Entity<T> of it
    bool added_changing;  // ...and one changed through an Entity<T> of it
    bool sees_added;      // Code: it makes such a call, itself or in what it calls
    bool tick_end;        // Components: [TickEnd]: the code that adds it has it at the tick's end, as all other code
    bool rows_held;       // Components: some loop's rows are read after code that holds one has changed it. Code: such a loop is in it, or in what it calls (held_rows.inc)
    bool above_read;      // Transform: some code reads where an entity is by the walk up from it, which takes each one's (hierarchy_codegen.inc)
    bool world_edit_used; // Components: world.Edit needs its helper, which finds an active binding or loads the row

    // Events
    bool world_event;        // Built-in events the engine sends to the world, never to an entity
    // `command(int slot) PickCard(mut Hand hand)`: a call of it submits its payload to the match, whose one
    // handler receives its sender. On the payload's type, an event of the command's name with a field for each
    // value it's called with, and on its handler, whose trigger is that type
    bool is_command;
    bool match_called; // On a command's type: match code calls it too, with no player and no network
    // `[Shown]` before an event: one a View sends (the C# lowering's made events; check_shown_attribute). It
    // begins `Entity self; int line;`, and what makes it the same event under rollback is those two and its order
    // among the tick's sends of them: its other fields are what the line is handed, which a correction may change
    bool shown_line;
    // On a command's handler: what its first parentheses hold, as written there. The command's own type, or for
    // an override, which has none, what it says the command it replaces is called with
    struct decl *written_payload;
    const struct decl *needs_target; // A handler that takes data from the entity the event is sent to, or NULL
    VEC(struct decl *) handlers;     // Its handlers, in the order they run
    VEC(struct decl *) listeners;    // A match event's local handlers (decl.listens), in the order they run
    // `Changed<Health.value>`, an event the engine records as a tick ends: the match component or singleton
    // whose field changed over the tick, and the field, through the structs it's in, outermost first
    struct decl *watches;
    VEC(const struct field *) watch_path;
    type watch_plain; // ...and what is kept of its value to tell a change by: its own type, or of objects what they have, as plain values

    // Structs and components: their methods
    VEC(struct decl *) methods;
    struct decl *preparation; // A scene's prepare(...) block.
    struct decl *preparation_owner; // Its private lifecycle handler's scene.
    bool has_preparation_state;

    // Enums
    VEC(enum_member) members;
    str backing;    // `enum Voxel : byte`: the type it's stored as, or empty for int
    loc backing_at;
    const type_ref *backing_ref; // Authored enum backing type, including a qualified alias.
    int width;      // ...in bytes: 1 (byte), 2 (ushort) or 4 (int), once checked
    int numbered;   // Its members' numbers: 0 not worked out yet, 1 being worked out, 2 worked out (check_enum)
    bool is_flags;  // `flags enum Sides { Left, Right }`: a value is any of its members together
    loc flags_at;   // ...the word
    int64_t flags_union; // ...every member's bits, once numbered: what a value of it is held to

    // Methods and functions
    struct decl *owner;       // A method's struct or component; NULL for a function
    struct decl *placement_method; // Independently parsed body for a component method's local specialization
    // What a function is given (given.inc): its clause's parameters as written,
    // and once worked out, how many of `params` are what it and all it calls are given: the first ones
    VEC(param) givens;
    loc given_at;
    int given_count;
    VEC(dispatch_case) dispatch; // `= Aura: Aura_power, Weapon_power;` in place of a body
    struct given_code *given_code;
    bool given_made;             // It is one of those
    bool dispatch_hands;         // A dispatch's own, named for it: what looks up for one body what that takes (IHurt_Hurt_any_Body)
    VEC(struct decl *) given_wrappers; // The functions made for its calls at another entity whose value is used, one for each
    const struct expr *given_mark;     // way the entity is marked: of one of those, the first call's mark, or NULL
    bool body_checked; // Prevents repeated checks of lazily instantiated placement methods
    bool is_mut_method;       // `mut void Damage(...)`: it may change the fields
    bool changes_object;      // ...of an object in a store, by the number it is called on: what has that number stays as it is
    property *accessor;       // A property's ordinary, inlineable getter or setter.
    bool is_operator;         // `Money operator +(Money a, Money b)`: in a struct, with no value of its own
    bool signed_first;        // An operator whose types are resolved, before the constants and defaults that use it are checked
    bool is_interpolate;      // `Angle Interpolate(Angle from, Angle to, float t)`: how views blend its type, no value of its own
    bool uses_this;           // A component's method that reads `this`, itself or through its other methods: it's given the entity
    struct param *owner_world; // Contextual `world` inside an attached component method.
    bool uses_owner_world; // Reads the receiver's world, directly or through implicit method calls.
    bool borrows_owner_world; // A caller needs world access through component bindings.
    loc this_at;              // ...where it first does
    struct decl *interpolate; // Structs and components: their Interpolate, if they have one
    int kind_field;           // Structs: 1 + the place of their [Kind] field, which says what the others are of, or 0
    const attribute *kinds;   // ...and that [Kind], where it names them: 1 is its first value's text
    bool snapped;             // Singletons: something calls .Snap() on it, so it counts its snaps
    bool shown;               // Values with fields, and lists: text shows one somewhere, so it has a text helper
    bool json_reads;          // Structs, enums, lists, maps and arrays: Json.Read reads one somewhere, so it has a reader
    bool json_writes;         // ...and Json.Write, or the match's result, writes one, so it has a writer
    tok_kind op;              // An operator's: T_PLUS, T_EQ, ...; T_MINUS is negation with one parameter
    str return_type_name;     // "void" if it returns nothing. A constant's type.
    const type_ref *return_type_ref; // ...as written; NULL for what has none (a system)
    loc return_type_at;       // Its last part, if it's qualified
    loc return_type_qual_at;
    type return_type;
    str fails_name;           // `int Parse(string text) fails ParseError`: the error type, or empty
    const type_ref *fails_ref; // ...as written, or NULL
    loc fails_at;             // The `fails` keyword
    loc fails_type_at;        // The error type's last part
    loc fails_type_qual_at;
    type fails;               // The error type; TY_VOID if it can't fail
    type result;              // What a call gives: return_type, or `return_type fails E` (TY_FAILABLE)

    // Constants, and assets (whose value is their path, a constant text)
    struct expr *value; // A constant expression of its type (return_type)
    // Assets: the files the path resolved to, once checked (asset_files.h); NULL where it couldn't
    struct asset_value *asset;
    VEC(struct expr *) asset_paths; // Checked path literals, including an AnimationCatalog file list.
    int asset_kind;  // The asset_kind its type says, once checked (asset_files.h)
    bool server_asset; // Codegen-only membership in the retained simulation asset closure.
    double import_ms;  // How long reading its files took as it was checked, for a build's report (build_report.h)
    int asset_animation_index; // A singular Animation's checked source clip.
    // [LOD] before it: a mesh's levels of detail are made as the game is built
    bool lod;
    float lod_multiplier; // [LOD(multiplier)]: positive finite error tolerance multiplier, default 1
    // [BlendShapes("jawOpen", "default*")] before a SkinnedMesh asset: the only shapes its import keeps, by name
    // patterns where * is any run of characters (blend_shapes_kept); none when the attribute names none
    bool blend_shapes_chosen;
    VEC(str) blend_shape_patterns;
    // [Parts("Body_LOD0", "Helmet*")] before a SkinnedMesh asset: the only parts (nodes holding meshes) its
    // import keeps, by the same patterns (part_kept)
    bool parts_chosen;
    VEC(str) part_patterns;
    bool asset_many; // A List or Map: a glob's matches, or the one file its path names

    // Systems, views, methods, functions, and an input's Sample
    VEC(param) params;
    stmt *body;
    loc body_at;
    stmt *sanitize; // An input's Sanitize() { ... }
    loc sanitize_at;
    stmt *extrapolate; // An input's Extrapolate() { ... }, on guessed ticks only
    loc extrapolate_at;
    bool is_view;        // A view: a DECL_SYSTEM that runs once per frame, and reads the world.
    bool is_filter;      // A filter: a DECL_SYSTEM that says what a client predicts, `predict ChasesMe(...)`. Never scheduled.
    bool is_handler;     // An event handler: a DECL_SYSTEM that runs when its event is sent, `event(Hit hit) Name(...)`.
    struct decl *event;  // A handler's event
    struct decl *forgets; // A local handler of Forgotten: the match component or singleton whose local fields it hears go
    // A local handler of one of the match's events, `local event(Hit hit) ShowHit(...)`: it runs at the start of a
    // frame, for what the ticks since the last one sent, with the entity's components as the event's turn left them.
    // It's among its event's `listeners`, not its `handlers`, which the tick runs.
    bool listens;
    bool listens_verified; // ...once the server confirmed the tick: `local event(verified Hit hit)`
    bool embed_tap;        // ...made by purrc --embed, not written: what it hears goes to another program (purr/embed.h)
    bool embed_hears;      // An event of the game's own that the other program's code hears: an [Embed] handler says so
    bool embed_own;        // Made by purrc --embed, not written, and part of the match (add_embed_players): in no outline
    bool tracked;          // TrackedTransform, which inputs and commands send in steps (purr/tracked.h, add_tracked)
    bool delta_group;      // A struct an input delta sends with one bit first for "none of it changed" (add_player_camera)
    bool embed_late;       // An [Embed] view of purrc --embed's build: the other program runs it after its own views
                           // (purr_frame_late, purr_embed_late_views), and purr_frame doesn't
    int embed_pass;        // An [Embed(n)] view of purrc --embed's build: the n-th of the native passes the other program
                           // asks for between its own views (purr_frame_pass, purr_embed_view_pass); 0 for one purr_frame runs
    bool per_entity;     // Runs once per matching entity, not once per tick.
    bool entity_local;   // Its entities are the local world's (views of local components)
    // A system, or an event handler of the match, whose reads and writes of position, of the entities it runs for,
    // are compiled as localPosition: nothing puts one of them under a Transform (check.c, settle_position_roots)
    bool position_settled;
    // A system some of whose archetypes can be under a Transform and some can't: the rows of those that can't are
    // run by a second form of its code, purr_rooted_<System>, where position of its own entity is localPosition as
    // above (`root_sites` has each place that differs). The other rows are as they were.
    bool root_rows;
    // A system whose asks of what is above the entity it runs for, in its own text, are one walk up a row
    // (check.c, settle_position_walks): position of its own Transform, read and set, and world.ParentToWorld(this).
    // And of Transform's rowPosition accessors, `row_above`: they are handed the row's walk (purr_above_row).
    // `row_turns`: the walk keeps the turn of what is above too (world.ParentTurn(this), world.ParentFlips(this)).
    // `row_scales`: all it asks is world.ParentFlips(this), and its code leaves localScale as it is. Its walk loads the
    // scales alone (purr_row_scales), so the schedule holds it against what writes those and no more, its own rows
    // among them (parallel.c), whichever entities are above which.
    bool row_walk, row_above, row_turns, row_scales;
    // ...but not where its code puts an entity that has a row under one it has just spawned (made.h): what is above the
    // row's own can then change as it runs
    bool made_over_own;
    // ...and whose rows read nothing above their entities that another of its rows writes: it writes no Transform,
    // or none of its entities can be above another of its own. A run of its rows keeps what is above the last
    // parent it walked up from (its matrix, and that matrix's inverse) for the next row under the same parent.
    bool row_keeps;
    bool view_context;   // A function that reads this frame's Devices, itself or through the functions it calls:
                         // it has the views' context (purr_views *purr_vs), and only views and functions call it
    loc view_context_at; // ...where it first does
    // Uses this machine's own objects (a UnityEngine.Mesh, Material or AudioClip) or a function value, directly or
    // through its calls
    bool render_resources;
    loc render_resources_at;
    bool uses_io;         // Filesystem access, directly or through helpers: this machine's local state
    loc io_at;
    bool io_network;      // ...and what it first reaches is the network (Web.Fetch), for the message
    bool uses_fetch;      // Awaits Web.Fetch itself: its task's frame keeps the fetch's ticket
    unsigned awaits_store; // Awaits Storage.Load (1) or Storage.List (2) itself: its frame keeps the request and answer
    bool frame_time;      // Reads Frame.dt, directly or through helpers: this machine's local state has it
    loc frame_time_at;
    bool rolls;           // Rolls with Random.NextInt and the like, directly or through helpers: it's handed a generator
    loc rolls_at;
    // Calls a built-in that gives no value (Debug.Log, Debug.Assert, Shards.Together), directly or through helpers:
    // what it prints or tells the engine comes in the order its calls run (mark_log_callers in check.c)
    bool logs;
    bool logs_seen;       // ...its own code was looked through for one
    // Whether every call of it returns after a bounded amount of work: no loop in it, nor in what it calls, and
    // no call of itself (rows_straight in check.c, which keeps what it found here: 0 not looked at yet)
    int rows_straight;
    bool reads_seed;      // Reads Random.seed, directly or through helpers: a function is handed the match's seed
    bool reads_tweaks;    // Reads a tweak in a dev build (BIND_TWEAK), directly or through helpers: a function is handed them
    loc reads_seed_at;
    bool takes_action;   // A function whose last parameter is an Action: inlined where it's called
    bool borrows_queries; // A synchronous helper whose query parameters borrow its callers' selections
    // ...and the systems that hand it one, through whatever functions hand it on (settle_row_callers in check.c):
    // whether one of them runs once a tick, and the first that doesn't, or NULL. What `purr schedule` says of its
    // plain loops over a query's rows; the code goes by each form of it (codegen.c, borrow_once)
    bool rows_once;
    const struct decl *rows_else;
    bool borrows_asset_collections; // Reads, takes or returns a collection of meshes or of Unity's objects, itself or through what it calls: a worker doesn't
    bool calls_c;        // Code that calls an extern function, itself or through others: its calls run in order
    bool reaches_extern; // ...of which a game's own extern C, which could reach a value its caller lends (calls_c
                         // also marks the engine's resource and I/O builtins, which only need their order kept)
    bool own_c;          // ...of which C that may keep something of its own (keeps_nothing), or what the server's store says:
                         // a machine joining a match can't run it over to start the match itself (start_is_pure)
    bool c_self_indirect; // Private CPU ABI for a proven read-only aggregate method receiver
    bool writes_text;    // A system that writes text, lists or grids into its world: its heap, which one system changes at a time
    loc writes_text_at;  // ...where it first does
    // ...and whose they are: components, singletons and events that hold some, and NULL for the match's own
    // (note_heap_owner in check.c). A function's or method's: what it sends, spawns or adds holding some.
    VEC(struct decl *) heap_owners;
    // A system's: whether its own code sets visibility groups' audiences (Visibility.Set(group, audience)), which in
    // runs on threads its rows log for its `done` to set in its entities' order (VISIBILITY_LOGGED); and whether
    // anything else of it changes the match's own heap (a NULL owner above), which keeps its rows in order
    bool sets_groups;
    bool match_heap_written;
    bool writes_text_at_logged; // writes_text_at is a logged Set's, which keeps nothing in order: the next write's goes there
    // A component's, singleton's or event's: the id of the heap its text, lists and grids are in, 0 for the
    // match's own (assign_heaps in check.c), and whether C can write it, which keeps it there
    uint16_t heap_id;
    bool c_written;
    bool code_makes;     // A component code gives a value of its own (`Den { ... }`, `default`): one that reads it may read no entity's
    bool heap_runs;      // ...and a system changes it in runs, each run's blocks in a heap of its own (system_heap_runs;
                         // set by analyze_parallelism)
    // A per-entity system that changes singletons only in statements nothing of its rows reads back: its rows
    // go to threads, and those statements run from a log in the rows' order (codegen.c, gather_codegen.inc;
    // set by analyze_parallelism)
    bool gathers;
    bool gathers_little; // ...or would, but adding is most of what its rows do: it stays in order (system_one_thread says so)
    // ...and one that changes other entities' components through its World (world.Edit, world.Set), the same
    // way: `gathers_world` where those statements are what its rows log, or among them. Where they aren't,
    // what kept them where they are, for the schedule to say (system_one_thread): the rule, the component and
    // the function it's about, its words where the rule has several, and the place in the code
    bool gathers_world;
    // ...and those statements, once its rows are done, run on the tick's threads by the entity they change, each
    // entity's in its rows' order, where a tick's log is worth it (gather_codegen.inc, The log's run by share)
    bool gathers_shared;
    world_kept world_kept;
    const struct decl *world_kept_of;
    const struct decl *world_kept_by;
    const char *world_kept_words;
    loc world_kept_at;
    const struct decl *world_kept_in; // The function it calls that the rule is broken in: NULL in its own code
    // A function or method: some system that puts off its World writes reaches one through this, in its code or
    // in what it calls. It's written a second time, as purr_put_off_<its name>, which logs them where the plain
    // one writes; the system's code calls that one (gather_codegen.inc, World writes in functions).
    bool puts_off;
    // A function or method handed a Transform (check.c, settle_position_roots). `position_params`: its
    // parameters whose position it asks, itself or through the functions it hands them on to, a bit each by the
    // parameter's place. `position_others`: it reaches a Transform through the World any other way (a World
    // call, a function that isn't followed, a Transform that isn't one of its parameters). Where it doesn't,
    // a system that hands it its own Transform reaches through it what position of its own entity reaches.
    uint64_t position_params;
    bool position_others;
    // ...and some system none of whose entities is ever under a Transform calls it so, in its code or through
    // what it calls: it's written again as purr_root_<its name>, with position of those parameters their
    // localPosition, and such a system's code and the other root forms call that one. `root_sites`: each place
    // in its code that differs, and what it is in that form (a system with `root_rows` has its own too)
    bool roots;
    VEC(root_site) root_sites;
    bool spawns;         // A system that spawns or loads scenes: entity IDs are handed out in order
    bool starts_tasks;   // Code that starts tasks, calling an async function without await: they're the world's, in order
    loc starts_at;       // ...where it first does
    const char *starts_what; // ...and for a function or method, which starts them as the code that calls it would (itself
                             // or through the functions and methods it calls), what, for messages: "starts 'Countdown'"
    bool asks_tasks;     // ...or counts or ends an entity's tasks (Task.Count, Task.CancelAll), itself or through what it
                         // calls: starts_tasks is set with it, as that code is in the tasks' order too

    // Async functions and handlers: they run as tasks, which can wait
    bool is_async;       // `async`
    bool is_worker;      // `local worker`: owned calculation, awaited by local tasks
    bool gives_ref;      // `Item Best(Backpack self) purr_ref`, a front end's: what it returns is another name of a place (refs.h)
    struct resizes *resizes; // Which lists it adds to or removes from, once that's asked
    struct fields_written *fields_written; // refs.c's: which fields of components it and what it calls change
    bool uses_workers;   // Awaits a worker, directly or in an awaited task
    bool native_entry; // A synchronous call on the host's values, with no world (native_codegen.inc)
    bool embed_worker;   // `[Embed] local worker`: another program starts it too (purr/embed.h, purr_embed_work)
    loc worker_at;
    // Build code: a `build` function runs only while the game builds. An asset or a
    // constant made by code has a function of its own (build_fn), which purrc makes from its body or its value:
    // `void <name>(mut T <name>)`, T its editable form. Its result (built) is what the game is built with.
    bool is_build;        // `build`, or a function purrc made for an asset's or a constant's code
    loc build_at;         // ...the word, or the declaration it was made for
    struct decl *build_fn;    // An asset or a constant: the function that makes its value, or NULL
    struct decl *match_fn;    // ...and the one the match makes its object of it with, where that has another constant's in it (objects_constants.inc)
    struct stmt *match_fill;  // ...what puts that in the match's constants, or what the build made
    struct decl *build_owner; // That function: the asset or constant it makes
    struct build_value *built; // An asset or a constant: what its code made, once it has run (build_code.h)
    // A list constant written out, `const List<int> QUAD = [0, 1, 2];`, directly or through the constant it names: its
    // [a, b, c], whose elements C reads where it's indexed (no list is made for `QUAD[i]` or `QUAD.count`),
    // and the array type of as many (`int[3]`; TY_ERROR for an empty list), which they index it as.
    struct expr *list_literal;
    type list_array;
    int kept_as; // A constant that the match has an object of: which field of its constants' one it is, from 1 (objects_constants.inc)
    // Purity (compiler/src/purity.c): a function or method with code is pure when
    // its result comes from its arguments alone and running it leaves nothing changed. Worked out once every
    // body is checked (infer_purity); `impure_why` says the first thing that keeps it from being pure
    // ("rolls with Random"), `impure_at` where, and `impure_through` the function it calls there that isn't,
    // when that's why.
    bool pure;
    // ...or that, but that it also reads other entities through a World it's handed and can't change (infer_looks): it
    // gives the same again until something it reads there is changed
    bool looks;
    // ...or that, but that it goes through the rows of the queries it's handed, and takes nothing else, in a `cached`
    // function: it gives the same again until one of those rows is changed (kept_codegen.inc)
    bool keeps;
    unsigned char ends;   // Whether it's pure and always ends soon (gather_ends): 0 not asked yet, 1 yes, 2 no, or being asked
    int inline_candidate; // Index + 1 in the split helper pass, or zero
    bool inline_code; // Small pure helper kept static inline in calling split partitions (bounded fanout)
    const char *impure_why;
    loc impure_at;
    const struct decl *impure_through;
    // `cached float4 Eyepiece(...)`: called again with equal arguments, it gives the result it remembers
    // (cached_codegen.inc). Only a pure function's can be.
    bool is_cached;
    loc cached_at;
    // `dev command GiveAmmo { ... }`: only in a dev build (codegen_options.dev); code without it can't use it
    bool is_dev;
    loc dev_at;
    const struct decl *written_in; // A lambda's function: the declaration whose code it's written in
    // `tweak float KickUp = 0.00012;`: a DECL_CONST whose value a .tweaks file can change (its value, then, is the file's).
    // A dev build reads it from the match's PurrTweaks (BIND_TWEAK), which a tweak's change goes through
    bool is_tweak;
    loc tweak_at;
    // A dev build's PurrSetField (inspect_prelude): its handler's body is the generated C's, purr_inspect_apply
    bool inspect_set;
    struct expr *code_value; // ...the value the code gives it, where a .tweaks file gives another (then `value`)
    loc tweaked_at;          // ...and where, at its name
    const char *tweaked_text; // ...and its value there, as the file writes it
    const char *tweaked_file; // ...in this .tweaks file, absolute
    const struct decl *tweak_owner; // A tweak field's type: `component Gun { tweak float kick = 0.1; }`, read as gun.kick
    VEC(struct decl *) tweaks;      // ...and a type's tweak fields, which are tweaks in a namespace of its name, Gun.kick
    loc async_at;        // The `async` keyword
    int task_side;       // An async function's world, from what it does: TASK_EITHER, TASK_MATCH or TASK_LOCAL
    loc task_side_at;    // ...where it first decides
    bool task_root;      // Something starts it without await: its tasks have a table of their own
    bool runs_in[2];     // Worlds it runs in, the match's ([0]) and the local one ([1]): codegen makes each
                         // ...and for a function or method that starts tasks, the worlds its callers run in
    VEC(struct decl *) awaits;  // Async functions it awaits, once each: their frames are in its own
    VEC(loc) await_at;          // ...and where it first awaits each
    VEC(struct decl *) callees; // Functions it calls, once each
    VEC(loc) callee_at;         // ...and where it first calls each
    bool comes_back;            // It can come back to itself through what it calls, in a development build (endless.h)
    uint64_t device_uses[DEVICE_WORDS]; // Device values it reads through parameters, a bit per device leaf
    loc position_at;     // ...where it first reads a position on the screen that way (the mouse's, a touch's)
    const char *position_what; // ...whose: "the mouse's position"
    world_use_list world_uses; // Query reads and World access, by component: query declaration order, then first body use
    // An async function that takes the World (compiler/src/task_world.inc): its parameter. `start_uses`: what its
    // code reaches through it before its first wait, itself and through what it calls. That much runs inside the
    // code that starts it and is that code's reach (check_world_passing); the rest of world_uses is its task's,
    // which goes on at the tick's end with nothing beside it. `surely_waits`: every path through it waits before
    // it ends, so what comes after an await of it comes after a wait.
    const struct param *task_world;
    const char *task_match_by; // What made its task the match's, where a parameter did: for what's said of it
    world_use_list start_uses;
    VEC(task_world_use) task_world_calls; // ...and each World call of its own text
    // Of any code: the tasks that take the World it starts, itself or through the functions it calls, in the
    // order found, for what `purrc --schedule` says of a system (compiler/src/task_schedule.inc)
    VEC(struct decl *) task_starts;
    bool surely_waits;
    // An async function that takes queries: each place its own text goes through one (a foreach's source, an
    // argument), and whether some call leaves its queries out, which is what makes the compiler work out where it
    // has waited (compiler/src/task_world.inc)
    VEC(struct expr *) task_query_uses;
    bool task_queries_out;
    // ...and the tasks this code starts with their queries left out, itself or through the functions it calls: for
    // what the schedule says of the systems that start them (task_schedule.inc)
    VEC(struct decl *) task_query_starts;
    // The components its queries bind `previous`: read as the tick started, from pages the tick keeps, so they're
    // no access of the schedule's (parallel.c) and never among world_uses; tools say them apart
    VEC(struct decl *) previous_reads;
    loc previous_read_at; // ...and where its World first reads one (GetPrevious), itself or through a function: local code and tasks can't
    // A function or method that takes the World: what it reaches through it, itself and through the
    // functions it passes it on to (its world_uses, once every body is checked), says which worlds it's
    // handed in generated C: the match's (`purr_w`, which it changes if it sets), this machine's (`purr_l`)
    // (`world_asks`: it asks its World about entities and no component of theirs, which is no use of one: Exists,
    // ChildCount, Child, FirstChild and NextSibling. 1 the match's, 2 this machine's)
    unsigned world_asks;
    bool reads_shard; // Reads the current thread's shard or border delay
    bool world_match;
    bool world_local;
    bool world_sets;
    // A function or method that sends, spawns or changes entities, itself or through the functions and
    // methods it calls, does it as the code that calls it would: in the match ([0]) or on this machine
    // ([1]). Nothing is wrong with it by itself: a call from code that couldn't do it is (check_acts).
    // In generated C it's handed that world, and the scene its spawns join.
    bool acts[2];
    loc acts_at[2];           // ...where it first does: the Send itself, or the call of what does
    const char *acts_what[2]; // ...and what, for messages: "sends 'Hit'"
    bool acts_spawn[2];       // ...a Spawn among it: its entities join the scene of the entity its caller runs for
    bool acts_text;           // ...and what it sends, spawns or adds in the match holds text or lists: the match's heap
    // ...and what it does in the match that is no record in the tick's queue alone, or NULL: a scene loaded or
    // unloaded, a task changed or started. A row loop's step that calls it stays in order (rows_called_why)
    const char *acts_turn;
    bool acts_more;           // ...and in the match it does more than send: a spawn, a change to an entity or a task, its own or of what it calls
    uint8_t shows_only;       // Whether its only acts are sends local code alone hears (codegen.c, shows_only): 0 not asked, 1 yes, 2 no, 3 being answered
    comp_mask need_mask; // Components an entity must have (access and `with`).
    comp_mask without_mask;
    // A view's `verified` parameters and filters name the world the server has
    // confirmed. With components of both worlds, it runs for the entities of
    // the world views draw that are in the confirmed one too, with these there
    // (verified_join). With `verified` components only, it runs for the
    // confirmed world's entities, and need_mask and without_mask are theirs
    // (verified_entities).
    comp_mask verified_need;
    comp_mask verified_without;
    bool verified_join;
    bool verified_entities;
    bool takes_verified; // Some parameter of it is `verified`, a singleton's too: it needs a confirmed world to run
    int ownership;       // OWNERSHIP_WITH or OWNERSHIP_WITHOUT: a view's or listener's ownership filter
    scene_filters scenes; // Its `with scene` and `without scene` filters
    comp_mask query_fields; // Attached local fields reached through queries, including synchronous callees
    comp_mask query_mut_fields; // Query field references that can change a caller's readonly local-field borrow
    VEC(struct decl *) after; // Systems or views that must run first ([After], and [Before] on them)
    struct decl *order_enum; // [Stage]: the enum whose declaration order defines the phases
    const enum_member *order_member;
    int order_offset; // Position within the phase, not added to the enum's value
    loc order_at;
    // [Tick]: a developer's tick, which a front end wrote; First and Last are against the others. `placed_steps`:
    // where what it does with the match put it against the packages' steps (tick_order.inc), beside its attributes
    enum { TICK_NONE, TICK_ANY, TICK_FIRST, TICK_LAST } tick;
    VEC(placed_step) placed_steps;
    // A command's ordering: [Channel(Channels.Uploads)], a channel of the
    // game's, numbered from 1 in program.channels (0 is the default
    // channel), or [Unordered], no order at all (PURR_COMMAND_UNORDERED)
    struct decl *channel_enum;
    const enum_member *channel_member;
    uint32_t channel;
    bool unordered;
    bool host_only; // [HostOnly]: a server takes it from its own machine alone, whose player sends it, or nobody
    loc channel_at;
    // A command that players don't run themselves in a match that hides state (settle_client_runs in
    // visibility_check.inc): [Secret], or one whose code changes who sees what (`server_why` says which). And an async
    // function or handler whose waits players are never told: one whose code changes who sees what
    bool secret;
    loc secret_at;
    bool server_only;
    const char *server_why;
    // ...and for the others, of the components some player's world may lack, those its code uses: a player runs it who
    // has each of them that what it's about has. `client_beyond`: those it uses of more than its own entity
    comp_mask client_uses, client_beyond;
    // ...and of an async function or handler: all its code changes of the match is of the entity it runs for
    bool changes_own_only;
    // What this code's own text uses, for that: the components it names, those of an entity that isn't the one it
    // runs for (or may not be), whether it changes who sees what, and what each entity it makes is made of
    comp_mask touches, touches_beyond;
    bool changes_visibility;
    VEC(comp_mask) makes;
    // ...and of what it changes, for whose inputs a player is told (settle_inputs): something of the entity it runs for,
    // or of others, those that have all of one of `changes` as far as its references say (none: any), and who sees the
    // one it runs for, others (a group's audience among them), and what it makes
    bool changes_own;
    VEC(comp_mask) changes;
    bool hides_own, hides_others;
    VEC(comp_mask) hides_made;

    // Systems in the tick, from analyze_parallelism
    VEC(system_wait) waits;       // Earlier systems it must wait for: every one that's its own, and the first few through others
    int waits_unlisted;           // ...and how many more it waits for through others
    VEC(struct decl *) alongside; // Systems it can run at the same time as: the first few
    int alongside_count;          // ...and how many there are
    int stage;                    // 1 + the deepest stage it waits for; 0 before the analysis

    bool worker_cpu; // Reachable from a local worker: its loops have the worker's cancellation safe points.
    bool preparation_cpu; // Synchronous preparation helper chains have cancellation safe points.
    bool loads_scenes;
    bool hears_join_again; // A PlayerJoined handler that reads its `scene`: it hears the players joining a scene again
                           // (one that's [Each] hears those of its entity's scene without reading it)
    unsigned preparation_reads; // Match/local scene metadata, propagated through helpers.
    bool reads_cameras;         // PurrPlayerCamera.Of, its own or a helper's: it's handed the match's world
    bool called_by_none;        // Called where no code runs: a default, a constant
    bool match_runs;            // A system, a handler or a task of the match gets to it (settle_cameras, where a camera is read)
    VEC(struct decl *) sent_events; // Preparation restrictions include synchronous event handlers.
    bool waits_each;    // [Coroutine]: each await in it takes a tick at least, also of what is done at once (gen_wait_a_tick)
    bool ended_by_name; // An async function or handler some Task.CancelAll names
} decl;

struct property {
    str name;
    loc at;
    loc end;
    const type_ref *type_ref;
    decl *owner;
    decl *get;
    decl *set;
};

// ---------------------------------------------------------------------------
// Expressions

typedef enum expr_kind {
    E_INT,
    E_FLOAT,
    E_BOOL,
    E_STRING,  // "text"; `text` holds it without the quotes, escapes as written
    E_NAME,
    E_MEMBER,
    E_CALL,    // name(args): float3(...), Spawn(...)
    E_METHOD,  // object.name(args): e.Add(...)
    E_BINARY,
    E_UNARY,
    E_LITERAL, // Transform { position = ... }
    E_CONDITIONAL, // cond ? lhs : rhs
    E_SWITCH,      // object switch { inits[i].value => args[i] }; NULL label is the final '_'
    E_INTERP,  // $"score {score}": `parts` around the values in `args`, each with its format
    E_INDEX,   // object[lhs]: a list's element
    E_LIST,    // [a, b, c]: a list of `args`, whose type comes from where it goes, or its values where it's read; a map's [k: v, ...] has `entries`
    E_THIS,    // this: the entity the code runs for
    E_DEFAULT, // `default`: the default value of the type where it goes
    E_NULL,    // `null`: the nothing of the T? where it goes
    E_COALESCE,  // lhs ?? rhs: lhs's value, or rhs when it failed or is nothing
    E_IS,        // lhs is Type name: whether lhs holds a value (or error) of that type, which `binding` names
    E_TRY,       // try lhs: lhs's value, or its error passed on to the caller
    E_DEFAULTED, // lhs!: lhs's value, or its type's default when it failed or is nothing
    E_AWAIT,     // await lhs: an async call's value once it's done, or Wait.Ticks(n) and the like
    E_STEP,      // ++lhs, lhs++, --lhs, lhs--: lhs goes up or down by 1, and its value after (or, `postfix`, before) is the expression's.
                 // Of a property, `object` is the call that sets it
    E_HAS,       // T has float3 normal: whether type `name` has a field `pattern_field` of type `pattern_ref`, a constant
    E_BLOCK,     // items.Any(one) { ... }, checked: the statements of `block`, then lhs's value, a local of theirs (list_blocks.inc)
} expr_kind;

// What `x is ...` looks for.
typedef enum is_pattern {
    IS_VALUE,  // is int score: the value
    IS_ERROR,  // is ParseError why: the error
    IS_MEMBER, // is ParseError.Empty: that error, one of an enum's members (enum_member)
} is_pattern;

typedef enum builtin_call {
    CALL_NONE,
    CALL_CONSTRUCT, // float3(...), int(...), quaternion(...), float4x4(...), and an enum's Card(number)
    CALL_ENUM_COUNT, // Enum.Count(): the number of declared members, a compile-time int
    CALL_BUILTIN,   // Math.Dot(...), quaternion.AxisAngle(...): calls c_callee
    CALL_SPAWN,
    CALL_ADD,
    CALL_REMOVE,
    CALL_DESTROY,
    CALL_PARENT,    // entity.SetParent(parent[, worldPositionStays]): a checked deferred hierarchy change
    CALL_TRANSFORM, // world.LocalToWorld(entity): explicit reads of ancestor transforms
    CALL_EXISTS,    // world.Exists(entity): whether the entity is there, whatever components it has
    CALL_METHOD,    // stats.IsDead(), or IsDead() inside another of Stats' methods
    CALL_FUNCTION,  // Heal(unit.stats, 5), or Combat.Heal(...)
    CALL_SEND,      // Send(RoundOver { ... }), or target.Send(Hit { ... }): type_decl is the event
    CALL_LOAD,      // Scene.Load(Arena { ... }): a spawn whose entity is its own scene; type_decl is the scene
    CALL_UNLOAD,    // Scene.Unload(scene)
    CALL_FINISH,    // Scene.Finish(): finish the match after the current tick
    CALL_IS_PREPARED, // Scene.IsPrepared(scene[, player])
    CALL_JOIN_AGAIN, // Scene.JoinAgain(scene): each player of the match joins again, next tick, heard by the scene's entities
    CALL_SCENE_OF,   // Scene.Of(entity): the scene an entity is in
    CALL_PLAYER_CAMERA, // PlayerCamera.Of(player): the player's camera, from their input in the world (purrc --embed)
    CALL_KEEP,       // Scene.Keep(entity): the entity, with what is under it, leaves its scene (Unity's DontDestroyOnLoad)
    CALL_MOVE_SCENE, // Scene.Move(entity, scene): the entity, with what is under it, goes to another scene (Unity's MoveGameObjectToScene)
    CALL_SESSION,   // Session.Start, Open, Close, Kick, Ban and the rest: `name` says which; type_decl is Start's scene
    CALL_CLIPBOARD, // Clipboard.Copy(text)
    CALL_QUIT,      // Application.Quit()
    CALL_SNAP,      // entity.Snap(), singleton.Snap() or field.Snap(): views see it as it is this tick; type_decl is a singleton's
    CALL_ACTION,    // content(): runs the Action its function was given
    CALL_TEXT,      // name.Contains(...), text's methods: calls c_callee with the text first
    CALL_WORLD,     // world.Get<Health>(e), Has and Set, the World's methods: `name` says which; type_decl is the component
    CALL_LIST,      // items.Add(...), a list's methods: `name` says which
    CALL_MAP,       // scores.Has(k), a map's or a set's methods: `name` says which; type_decl is the map
    CALL_WAIT,      // Wait.Ticks(n), Wait.Seconds(s) and Wait.Frames(n), awaited: `name` says which
    CALL_TASK,      // A shared task handle's Cancel() or completion query
    CALL_TASKS,     // Task.Count(entity[, Burn]) and Task.CancelAll(entity[, Burn]): tasks_call says which
    CALL_GRID,      // cells.Clear(), a grid's methods: `name` says which; type_decl is the grid
    CALL_NEW_GRID,  // Grid2(1024, 1024) or Grid3(...): a grid with that size (0: open), whose type comes from where it goes
    CALL_NEW_MESH,  // Mesh(vertices, indices): a static mesh of the game's own lists, copied
    CALL_MESH_DECODE, // Mesh<V>.Decode(bytes): a static mesh read from a file's bytes; type_decl is the Mesh<V>
    CALL_SKINNED,   // Deterministic model lookup, sampling and pose operations.
    CALL_RANDOM,    // random.NextInt(6), a Random's methods: calls c_callee with the generator's address first
    CALL_ROLL,      // Random.NextInt(6), on the type: calls c_callee with the generator its code was handed
    CALL_JSON,      // Json.Read<T>(text), Json.Write(value), string.FromBytes(bytes) and int.TryParse(text, out value):
                    // calls c_callee with its arguments as values, text a purr_str, and an `out` one by address
    CALL_VISIBILITY, // Shared audience groups and typed whole-component restrictions.
    CALL_GRID_BYTES, // cells.ToBytes() and Grid3<T>.FromBytes(bytes): `name` says which; type_decl is the grid. They only read
    CALL_EXPECTED,    // Expected(entity); in a helper no developer wrote: whoever calls it says so where it names nothing (untested.h)
    CALL_ENUM_VALUES, // Enum.Values(): an array of every declared member, in declaration order; its type is that array
} builtin_call;

// (VISIBILITY_STORAGE: a call of the server's store, Storage.Save and its kin, which takes the world the same way)
// VISIBILITY_LOGGED: a group's audience set in a per-entity system's own code, which its rows log in runs on threads
// (sets_groups)
enum { VISIBILITY_RECEIVER = 1, VISIBILITY_MUT = 2, VISIBILITY_WORLD = 4, VISIBILITY_COMPONENT = 8, VISIBILITY_STORAGE = 16,
       VISIBILITY_LOGGED = 32 };

// expr.added: the component the call names, the T of the Entity<T> its entity is, and a SetParent's parent's
enum { ADDED_NAMED = 1, ADDED_THROUGH = 2, ADDED_PARENT = 4 };

// How a constructor call builds its value.
typedef enum ctor_form {
    CTOR_SCALAR,         // float(x), int(x)
    CTOR_SPLAT,          // float3(1): every component the same
    CTOR_CONVERT,        // float3(int3), int3(float3)
    CTOR_COMPONENTS,     // float4(v.xy, 1, 2): components from scalars and vectors
    CTOR_QUAT_FROM_F4,   // quaternion(float4)
    CTOR_QUAT_FROM_MAT,  // quaternion(float3x3)
    CTOR_MAT_COLUMNS,    // float3x3(c0, c1, c2)
    CTOR_MAT_SCALARS,    // float2x2(m00, m01, m10, m11), row by row
    CTOR_MAT_FROM_QUAT,  // float3x3(quaternion)
    CTOR_MAT_FROM_ROT_T, // float4x4(float3x3 rotation, float3 translation)
    CTOR_PLAYER,         // PlayerID(index)
    CTOR_COLOR,          // Color(v.xy, b): 3 or 4 components from scalars and vectors; alpha 1 for 3
    CTOR_RECT,           // Rect(corner, w, h): 4 components from scalars and vectors
    CTOR_ENUM,           // Card(number), Combat.Stance(number): the enum's value with that number; type_decl is the enum
    CTOR_CHAR,           // char(number): the character with that code point, or '\0' for a number none has
    CTOR_ENTITY_OF,      // Entity<Enemy>(e): the same handle, said to be an Enemy's; nothing is checked or made
} ctor_form;

typedef enum binding_kind {
    BIND_NONE,
    BIND_PARAM,
    BIND_LOCAL,
    BIND_TYPE,  // A component or event name used as a value: Spawn(Player), Send(RoundOver).
    BIND_FIELD, // A field of the input, named directly inside its Sample or Sanitize.
    BIND_NAMESPACE, // `Combat` in Combat.Health
    BIND_DEVICES,   // `Devices`: this machine's devices, in views and the input's Sample
    BIND_CONST,     // A constant, MAX_HEALTH or Combat.MAX_HEALTH: `constant` is it
    BIND_TWEAK,     // A tweak, in a dev build's code that runs: read from the match's PurrTweaks or this machine's copy; `constant` is it
    BIND_ASSET,     // An asset, hero or Art.hero: `constant` is its declaration, read as a value of its type
} binding_kind;

typedef enum input_edge {
    EDGE_NONE,
    EDGE_DOWN, // input.jump.down: true now, false last tick
    EDGE_UP,   // input.jump.up: false now, true last tick
} input_edge;

// In a batch build, keep the short numeric initializers of large prefabs as tokens
// until checking knows their field type. Copies keep the same spelling and source.
typedef struct prefab_numbers {
    const unit *unit;
    const field *field;
    expr *checked;
    int count;
    token tokens[];
} prefab_numbers;

static inline bool prefab_same_numbers(const prefab_numbers *a, const prefab_numbers *b)
{
    if (a->unit != b->unit || a->count != b->count) return false;
    for (int i = 0; i < a->count; i++)
        if (a->tokens[i].kind != b->tokens[i].kind || !str_eq(a->tokens[i].text, b->tokens[i].text)) return false;
    return true;
}

typedef struct field_init {
    str name;
    loc at;
    expr *value;
    field *field;
    prefab_numbers *numbers;
} field_init;

typedef struct prefab_node {
    str name, base;
    loc at;
    const unit *unit;
    loc base_at, base_qual_at;
    decl *base_decl;
    bool loose; // `loose entity Gun { ... }`: made with the tree, under nothing
    VEC(expr *) components;
    VEC(struct prefab_node *) children;
} prefab_node;

// What keeps a prefab entity's offered Transform (transform_kept.inc), in the order they're asked
typedef enum transform_keeper {
    KEPT_NOT,        // Nothing can reach it: the entity is spawned without one
    KEPT_SWITCH,     // purrc --keep-transforms: every one is kept
    KEPT_SETTING,    // A sharded match, or predictionRange: where an entity is comes from its Transform
    KEPT_ANYWHERE,   // Code reaches the Transform of an entity it has from a field or a parameter: any entity's
    KEPT_GIVEN,      // The Spawn or Scene.Load gives its root one
    KEPT_FILTER,     // A system, handler or view takes Transform, or leaves it out, and can run for the entity
    KEPT_QUERY,      // ...or a query does
    KEPT_REACHED,    // A World call, SetParent, Add or Remove reaches the entity's own
    KEPT_BELOW,      // An entity below it in the prefab holds one, or is reached
} transform_keeper;

typedef struct prefab_entity {
    str path;
    int parent; // The entity of the tree it's under, or -1: the root, and a loose one
    expr *spawn;
    // A Transform the prefab offered (expr.offered), and what became of it (transform_kept.inc)
    bool offered;
    transform_keeper kept;
    const struct decl *kept_code; // KEPT_FILTER, KEPT_QUERY: the code whose filter or query it is
    bool kept_without;            // ...which leaves out entities that have one, rather than taking it
    const char *kept_what;        // KEPT_REACHED: what the code says there, "world.Get<Transform>"
    const struct decl *kept_through; // ...and the T of the Entity<T> it reads the entity through, or NULL
    const struct decl *kept_holder;  // ...and the component whose field the prefab's text names the entity in, or NULL
    const struct field *kept_field;  // ...which field
    loc kept_at;                  // KEPT_QUERY, KEPT_REACHED: where
    int kept_below;               // KEPT_BELOW: the entity below it that holds one, or is reached
} prefab_entity;

typedef struct prefab_instance {
    decl *declaration;
    int index;
    bool load;
    int expanded; // Additional entities introduced by following nested prefab references.
    int *paths; // Entity index + 1 by path in a large composition. Zero is an empty slot.
    unsigned path_mask;
    VEC(prefab_entity) entities;
    VEC(expr *) overrides;
    bool names_entity, names_local; // A value names one of its entities as an Entity, or as a LocalEntity (prefab_spawned)
    bool said;                      // Checking it said something, or a Spawn has it as its own tree already
    bool owns_below;                // Its root is spawned with an Owner, which entities below it take (takes_owner)
} prefab_instance;

// A call of a function that is given what it needs, or `at` an entity (given.inc)
typedef struct given_call {
    expr *entity;               // `F(...) at entity`: whose components the function is given; NULL once worked out
    loc at;                     // ...the word
    expr *held;                 // `F(...) at entity with bag`: that entity's component as the code has it already, or NULL
    struct given_code *callee;  // The function it calls, while what each is given is worked out
    decl *gives;                // E_BLOCK, of a call at an entity it changes: the function whose value it leaves, NULL once checked;
                                // a `held`: its component
    const decl *case_of;        // Of a call that is one case of another, which picks by what the entity has: that one's function
    int row;                    // Of a call `at row.entity`: its query among what the code needs, from 1
    int whose;                  // Of what's passed to a call: whose component it is (given_handed.inc), and of one its code is
    int whose_arg;              // handed itself, which of its parameters
    int first;                  // How many of the written arguments, the first, are what the function is given, where another written one
                                // changes something: they're worked out after the others, as the function's own reads are
    int put;                    // How many of them, the first, purrc wrote: what the function is given
    struct given_code **may;    // The functions it may be of, where their name and how many arguments it has don't say which
    int may_count;
    bool apart;                 // ...and they aren't alike in what matters to another entity's component passed to it
    bool sure;                  // `callee` is the very function it means, among those of its name
    bool fine;                  // E_DEFAULT, what a call that can fail gives where it isn't run: it didn't fail
    bool loose;                 // Which one it means wasn't found: it's passed nothing, so it can't be one that is given something
} given_call;

// Which of the functions of one name a call means, found by checking the program, for what each function is given to be
// worked out by it (given.inc)
typedef struct call_pick {
    loc at;           // The call, by its place and its name...
    str name;
    const char *in;   // ...and the instantiation of a generic it's in, or NULL,
    loc in_of;        // of the one declared there
    loc of;           // Where the function is declared
    const char *made; // ...and which instantiation of it the call means, or NULL where it isn't generic
} call_pick;

typedef VEC(call_pick) call_picks;

enum { HELD_READ_FIRST = 1, HELD_READ_LATE = 2 };

struct expr {
    // What every walk of the tree reads, together: the struct is many cache lines long, and most of it is of a few kinds
    expr_kind kind;
    loc at;
    str name;     // E_NAME, and the callee/method name for E_CALL/E_METHOD
    expr *object; // E_MEMBER, E_METHOD
    expr *lhs;    // E_BINARY, E_UNARY; E_CONDITIONAL's two sides
    expr *rhs;
    expr *cond;   // E_CONDITIONAL
    VEC(expr *) args;         // E_CALL, E_METHOD
    struct given_call *given; // What it says of whom its function is given things of, and what was worked out of that (given.inc); or NULL
    str member;               // E_MEMBER, E_METHOD
    VEC(field_init) inits;    // E_LITERAL
    struct stmt *block;       // A call's block, written in braces after it: Repeat(3) { ... }
    VEC(param) lambda_params;
    struct expr *lambda_body;
    struct stmt *binding;     // E_IS: the local its name declares, an S_VAR with no value
    struct stmt *out_local;   // The local an argument written `out` declares, or the place `out _` makes
    // A local worker call's `priority:`, a WorkerPriority, or NULL: written after the call's arguments by its
    // name, and kept off `args`. Every pass that goes through a call's parts goes through it.
    struct expr *priority_arg;

    uint32_t causal_site;
    uint32_t made_site; // 1 + the place of the objects it makes itself (makes_keyed), or 0
    // The declaration whose places those are: the code generator's numbering went to it as part of that one's code, and
    // nothing else may be written with them (place_of in codegen.c)
    const struct decl *placed_in;
    // A call of a function that takes a block: where the function's places start among the caller's, those the
    // match can follow, those that make objects and those only local code hears
    uint32_t copy_match, copy_keyed, copy_heard;
    const unit *authored_unit; // A copied prefab value keeps its source namespace.
    str prefab_scope;          // Its source prefab instance's root path.
    int prefab_entity;         // Authored entity reference, when prefab_reference is set.
    bool prefab_reference;
    // A prefab's `offered Transform { ... };`: the Transform a Unity GameObject has of its own, which no PurrEntity
    // lists. The entity is spawned with it only where code can reach it (transform_kept.inc)
    bool offered;
    bool prechecked;           // Checked already, to pick what takes it: checking it again gives its type
    bool shared_place; // A property compound operation reuses this receiver path.
    bool pure_seen;    // merge_repeats has been here: a node two places hold is gone through once
    bool of_value;     // E_LITERAL of a class's twin: its one value is a whole plain one, whose fields a new object takes
    bool own_lines;        // E_BLOCK: `purr_value { ... }`, a front end's own lines (lines_first.h)
    bool keeps_outs;   // One of its `out` variables is made as another type first (out_other)
    type out_other;    // An `out` argument's: its parameter's type, which is its own but for what's kept as an object (keep_outs)
    bool taken;        // Out of what nobody else has a name for, once: an object for a place that keeps them (made_again)
    bool by_place;     // In Purr's own code: the object it reaches or is handed is the one in its place once the statement's calls have run (objects_copied.inc)
    bool around;       // What a call changes, in an element it may move: it's handed a copy, which is put back (call_around)
    bool given_named;  // The code changes what this gives, an object: it gets a name of its own before that (named_check.inc)
    bool for_plain;    // What a list that stays is given: an object there is one too many (stays.h)
    bool copied;       // Written `a.Copy()`: the language makes a copy here, which for Purr's own values is `a` (objects.h)
    int others;        // E_BINARY: whether anything else has the object `lhs` names, 1 + how many places that name is (copy_if_shared)
    prefab_instance *prefab;
    // A prefab as a value. A prefab's name where a Prefab or a Prefab<T> is
    // asked: the prefab it names. And Spawn(value, ...): a Spawn of each prefab the value can name, checked as the
    // Spawn of that prefab's name with the same components is (each one of program.prefab_sites, none in the
    // code's own statements), and the call's place among program.prefab_choices
    struct decl *prefab_value;
    // E_MEMBER that reads a field of a data row through its handle, `item.maxStack` (data_check.inc): the field
    const struct field *data_field;
    bool spawns_value;
    bool idle_spawn; // One of those of a value nothing in the game can hold (prefab_reached.inc)
    VEC(struct expr *) prefab_choices;
    int prefab_choice; // The call's place among program.prefab_choices; of a name, and of one of a call's Spawns, the number of its prefab's member
    struct decl *wanted_of; // E_CONDITIONAL checked where a Prefab<T> is asked: T, as type_decl is the value's enum
    // E_BINARY that a flags value's test was written as: 1 for `held.Has(sides)`, which is `(~held & sides) == default`,
    // 2 for `held.HasAny(sides)`, which is `(held & sides) != default`. `at` and `name` are the method's, for editors
    int flags_test;
    loc end; // E_SWITCH: just past its closing brace, for editor spans
    type type;
    bool lambda;
    bool callable_reference;
    bool waits_prefab; // A prefab's name in a call that its arguments pick, or a '?:', a 'switch' or a list with one: checked once its parameter is known
    // Task.Count(entity[, Burn]) and Task.CancelAll(entity[, Burn]) (CALL_TASKS): 1 counts, 2 ends. task_fns are
    // the async functions and handlers of the name it gives, none for every task of the entity
    int tasks_call;
    VEC(struct decl *) task_fns;
    struct expr *callable_source; // Authored function reference, retained for editor navigation.
    struct expr *callable_receiver; // The authored receiver of a lowered callable invocation.

    // E_INT, E_FLOAT. int_value is a case label's value too, worked out by the checker.
    str text;
    int64_t int_value;
    float float_value; // E_FLOAT with is_degrees: the converted, single-precision radians
    bool is_double; // E_FLOAT with a d/D suffix; unsuffixed literals remain float
    bool is_degrees;  // E_FLOAT: a deg suffix; text keeps the source spelling for editors
    bool is_long; // E_INT: a long literal (an L suffix, or a value past int's range)
    bool is_char; // E_INT: a char literal, 'a', whose value is its code point

    // E_BOOL
    bool bool_value;

    // E_NAME
    binding_kind bind;
    param *param;       // BIND_PARAM
    stmt *local;        // BIND_LOCAL: the S_VAR declaring it
    decl *type_decl;    // BIND_TYPE, E_LITERAL's type, CALL_SEND's event, and CTOR_ENUM's enum
    decl *type_alias;   // The authored alias, separate from its canonical type declaration.
    decl *constant;     // BIND_CONST, on an E_NAME or E_MEMBER
    bool asset_reference; // BIND_ASSET converted to its checked persistent reference
    bool asset_ref_value; // .Value on a checked static/skinned model Asset<T>

    // E_MEMBER, E_METHOD
    field *field;          // Field of a component, singleton, input or record; BIND_FIELD's field.
    field *snapped_field;  // CALL_SNAP of one field, `f.since.Snap()`: that field (type_decl is its component or singleton)
    property *property;    // Source member, including after lowering its read to a getter call.
    input_edge edge;       // .down / .up on an input field.
    int swizzle_len;       // Vector swizzle: number of components (0 if not a swizzle).
    int swizzle[4];        // Component indices: 0..3 for x, y, z, w.
    const char *c_constant; // Static member such as quaternion.identity, as C.
    const enum_member *enum_member; // Page.Title: the member (type_decl is its enum)
    bool states;           // E_SWITCH: a machine's states, numbered (state_forms.inc): one given twice is said as that
    bool enum_shorthand;   // .Title: object is an implicit enum type, supplied by the expected type
    bool typed_text;       // keyboard.text: what was typed, which C keeps as code points
    bool local_field;      // box.verts: a local field of a match component or singleton, in its local part (`field` is that one's)
    bool input_objects;    // The `aim` of aim.at, where that's an object: this tick's objects of what its player sent (decl.input_objects)
    field *member_sent;    // ...and the field that has what they sent
    bool fields_only;      // The `stats` of stats.shown, a local field of a singleton, and of a call that hands it to a function
    bool sent_whole;       // The `aim` of aim.viewTime, one of several inputs: all its player sent (program.input), which has the field

    // A call of a command, `PickCard(0)` or `fighter.PickCard(0)`: a CALL_SEND whose one argument is the payload
    // the checker made of what was written (`written`), and whose event is the command
    bool command_call;
    // ...with no entity named, in code that runs for an entity of the match: that one, where the command's code
    // takes an entity (decl.needs_target)
    bool implicit_target;
    struct decl *command_value; // E_LITERAL: the payload a command's call makes, of this command's type
    struct decl *made_type;     // E_LITERAL the checker wrote: the struct it makes, whatever its name means there
    struct expr *command_namespace; // `Shop` of `Shop.Buy(1)`, a command's call written with its namespace (an E_CALL)
    bool payload_value;         // E_MEMBER: a value a command's code reads by name, `slot`, of its payload

    bool entries;               // E_LIST: [k: v, ...], a map's: `args` is each key, then its value
    bool sized;                 // E_LIST: [default; n], n of the element type's default: `args` is n alone

    // E_CALL, E_METHOD
    // Arguments written with their parameter's name, `crit: true`, and
    // parameters a call leaves out for their defaults. The parser leaves
    // `args` as written. Where a call names arguments or leaves some out, the
    // checker makes `args` what each parameter gets, in the parameters' order
    // (a parameter's own default where the call wrote nothing, the same
    // expression at every such call, until the code generator numbers places: a call whose default makes objects then has a copy
    // of its own), and keeps what was written in `written`.
    VEC(str) arg_names;   // Each argument's name as written, empty for one without; no items when none has one
    VEC(loc) arg_name_at;
    bool settled;         // `args` is in the parameters' order, defaults filled in: `written` has what the call wrote
    VEC(expr *) written;  // The arguments as written, for a settled call (none, when it wrote none)
    VEC(int) arg_order;   // Named arguments out of the parameters' order: each written argument's place in `args`, in the order written, which they're worked out in
    bool names_taken;     // The checker matched the names to parameters; it refuses names on calls that take none
    builtin_call call;
    ctor_form ctor;         // CALL_CONSTRUCT; CTOR_ENUM even where the checker refused the conversion
    const char *c_callee;   // CALL_BUILTIN
    const char *c_pack;     // ...and the function that makes the one value it takes of its arguments, or NULL
    VEC(type) arg_want;     // CALL_BUILTIN, CALL_METHOD and CALL_FUNCTION: the type each argument converts to.
    struct decl *method;    // CALL_METHOD and CALL_FUNCTION: the method or function called
    // ...by its root form (decl.roots): a call in the code of a system none of whose entities is ever under a
    // Transform, or in a root form (there it's set in the form's own copy of the call: root_site)
    bool root_call;
    // ...or, a read or a set of position of the Transform a system runs for, and world.ParentToWorld(this), in the
    // own text of a system whose asks are one walk a row (decl.row_walk): written where the row's code is, it goes
    // by the row's walk (codegen.c, gen.row_above)
    bool row_walk;
    bool task_start_value; // This async/worker call returns a started task handle
    // In an async function that takes the World: its task comes here only once it has waited, so what this reaches
    // is no part of what the code that starts the task reaches (compiler/src/task_world.inc)
    bool task_later;
    // An E_DEFAULT that stands, among a call's arguments, for a query of an async function's own that the call
    // leaves out: nothing is passed, and no code is written for it (compiler/src/task_world.inc)
    bool own_query;
    // A call that starts a task with a component other code holds, the one an Edit changes or a function's own
    // parameter: that argument, a name. The task is the entity's that component is of, not the entity's this code
    // runs for (compiler/src/task_world.inc, "A task of another entity" and "A function starts a task with its
    // component"; compiler/src/task_owner_codegen.inc)
    const struct expr *task_for;
    // E_AWAIT of Wait.Ticks or Wait.Seconds by a constant that is sure to wait: the task stops here whatever
    // the clock says, so nothing after it is part of the step before
    bool task_waits;
    struct expr *task_source; // Authored engine awaitable before private async lowering
    bool task_completion; // A Task.isRunning/isCompleted/isCancelled property
    comp_mask spawn_mask; // CALL_SPAWN: components the new entity has.
    int spawn_archetype;  // CALL_SPAWN: index into the archetype list.
    // A use the developer didn't test: the message, said once a site as an error where the entity has no such component
    // (purr_debug_missed). Of a CALL_WORLD Get, GetPrevious, Set or Edit; or of an entity, handed to world.LocalToWorld
    // or to a helper no developer wrote, that must be there. mark_untested (untested.h) finds them in what a front end
    // lowered; a front end writes one itself as `Expected(entity, "message")`, which the checker takes off
    str expected;
    bool maybe; // An entity written `Maybe(entity)`: the developer's own test of it is the call's, so nothing is said
    bool given_as; // An Entity<T>(entity) which elaborating a call `at` an entity added (given.inc): no developer said it is a T
    bool given_known; // ...in the case of a dispatch that asked whether it is one: nothing asks again
    bool given_whose; // The entity of a World call which elaborating a call `at` it made: nobody wrote the pair (through_use.given)
    bool given_again; // The entity of a read which elaborating asks for again, after a change: what it may lack was said where it was first read
    bool given_edit; // world.Edit, made for a call at an entity (given.inc)
    // A World read (held_reads.inc): HELD_READ_FIRST where the system's own code gets to it before it can have changed
    // the copy it holds, HELD_READ_LATE where it may have. 0 in code nothing was worked out of: as LATE
    unsigned char held_read;
    // A World call, CALL_TRANSFORM or CALL_SCENE_OF whose entity can be one the run of the code has just spawned: where it has
    // no row yet, the call goes to its Spawn, in the queue (made.h)
    bool made;
    // ADDED_* bits. Such a call, or a change to an entity: the run of the code may have added what it asks for to the entity
    // by then, and it goes to the Add, in the queue (made_adds.inc)
    unsigned char added;
    // ...of a change (Add, Remove, SetParent): the entity can be one the run of the code has just made, which knows by itself
    // whether that has the T (made.h)
    unsigned char made_through;
    bool world_previous;  // CALL_WORLD: world.GetPrevious, TryGetPrevious, HasPrevious: `name` is Get, TryGet or Has, of the tick's start (previous_codegen.inc)
    bool local_world;     // CALL_SPAWN, CALL_ADD, CALL_REMOVE, CALL_DESTROY and CALL_SEND: in the local world
    // A World call's or an entity method's entity is an Entity<T> whose entity isn't known to have T: the T, which
    // the generated call tests for as it runs (codegen.c, "through"). NULL where nothing is tested: a plain Entity,
    // one known to have it (check.c, known_to_have), a World call of T itself. `through_parent`: a SetParent's parent
    struct decl *through, *through_parent;
    bool placement_local; // `local Spawn(...)`: explicit machine-local placement; on `Scene`, `local Scene.Load(...)`
    bool switches_scene;  // CALL_LOAD: Scene.Switch, which unloads its world's scenes first
    struct stmt *compare[2]; // CALL_LIST Sort: the two elements its block compares, as read-only locals of the block
    // CALL_WORLD Edit, `world.Edit<Party>(id, party) { ... }`: the block's binding, the entity's component itself, as a
    // `mut` component parameter is (param.edit), which the block's end puts back (gen_world_edit)
    struct param *edit_binding;
    struct stmt *step;    // E_STEP: the assignment it makes, `lhs += 1`, which is all of it when it's a statement
    bool postfix;         // ...written after its variable: the value is what the variable held before
    const char *hoisted;  // Spawns, and calls, units and operators that keep their order: the temporary codegen ran it into, before the statement
    bool kept;            // ...or any value read before a call that writes: `hoisted` is its copy, as it was then
    const char *hoisted_where; // ...or a field of an object in a store that's being changed: `hoisted` is that field, by its address, and this where it is (purr/text.h)
    bool hoisted_once;    // ...and a loop around it found its object once (stored_place)
    bool stored;          // BIND_FIELD of a method of a class kept as objects: the field is in a store (stored_field)
    unsigned arg_mut;     // A built-in call: a bit per argument the call changes, which it takes by address
    unsigned arg_out;     // ...and per argument it makes, for an `out` parameter: its bit in arg_mut is set too
    bool stacked;         // One of the calls listed with commas before one block: each one's block is the
                          // call after it, and the last one's the block itself
    int skin_operation;  // Checked model/pose operation; shared with generated adapters.
    unsigned visibility_operation; // VISIBILITY_* flags for private generated helpers.
    // A Mesh<V> value's lists, 'tree.vertices' and 'tree.indices': 1 for its vertices and 2 for its indices
    int mesh_part;
    bool io_operation;       // File/Directory operation: gets this machine's provider
    bool path_operation;     // Pure Path operation: receives purr_str, rather than a C string
    bool storage_flush;      // Storage.Flush, awaited through a provider completion ticket
    bool web_fetch;          // Web.Fetch, awaited the same way: its body is the task's value
    bool web_request;        // ...and a WebRequest's Send, with web_fetch: its object is the request, its value a WebResponse
    bool storage_await;      // Storage.Load(key) or Storage.List(prefix[, after]) awaited by a match task: its answer is the value
    str type_arg;         // E_METHOD: the type written in <> after its name, world.Get<Health>(e), or empty
    loc type_arg_at;      // ...its last part, if it's qualified
    loc type_arg_qual_at; // ...and where it starts
    const type_ref *type_arg_ref; // ...as written, or NULL
    VEC(const type_ref *) type_args; // E_CALL, E_METHOD: the types written in <> before the arguments, Max<float>(a, b)
    str pattern_field;    // E_HAS: the field's name
    loc pattern_field_at;

    // E_BINARY, E_UNARY; E_CONDITIONAL's two sides. `method` is the struct's
    // operator, if one is used.
    tok_kind op;

    // E_INTERP: the text before, between and after the values (escapes as written),
    // and each value's format as written ("F2") and as purr/text.h takes it
    VEC(str) parts;
    VEC(str) formats;
    VEC(int32_t) format_codes;

    // E_LITERAL
    bool passed; // A call's argument: a value its function is given, on no entity by itself
    loc qual_at; // Where a qualified name starts (Combat.Health { }); `at` is its last part

    // E_IS: the type after `is` as written ("ParseError", or "ParseError.Empty"),
    // and the local its name declares (`binding`)
    str pattern;
    const type_ref *pattern_ref; // ...as written (an enum's member reads as a qualified name)
    loc pattern_at;      // Its last part
    loc pattern_qual_at; // Where it starts
    is_pattern looks_for;
    bool binding_ok;     // In an if's or loop's condition, joined by &&: its name is in scope where it's true

    // An argument written with `out`, for an `out` parameter, as C#'s. The
    // expression is the variable the call makes: one the code has (`out
    // health`, `out body.health`), or an E_NAME of the local the argument
    // declares (`out var health`, `out Health health`: `out_local`, an S_VAR
    // with no value) or of a place nothing names (`out _`: `out_local` too,
    // with `discard`). Once checked it's bound like any variable, so the code
    // that takes a `mut` argument by address takes it the same way.
    bool is_out;
    loc out_at; // The word

    // E_INDEX of the grid a parallel loop goes over, at its step's place plus
    // constants: read from, or written in, the step's window (the loop's
    // `windowed`), this far from its place.
    bool window;
    int window_offset[3];

    // In a row loop's step: a singleton's field one of the loop's folds is of, named by a statement of its form
    // (1 + its place in the loop's `folds`), and the loop. Its rows' tasks read and write their partial there
    // (gen_expr), and no other code does.
    int fold;
    const struct stmt *fold_loop;
};

// What a row loop's steps change of the code around them, each in a form whose partial values, one for each run
// of rows, put together in the runs' order give what the foreach leaves (check.c, Row loops).
typedef enum fold_kind {
    FOLD_SUM,     // += -= ++ --, of whole numbers: from 0, put together with +
    FOLD_MUL,     // *=: from 1, with *
    FOLD_OR,      // |=, and a bool's `= true`: from no bits, with |
    FOLD_AND,     // &=, and a bool's `= false`: from every bit, with &
    FOLD_XOR,     // ^=: from no bits, with ^
    FOLD_MIN,     // m = Math.Min(m, v): from the most there is (a float's from NaN), with Math.Min
    FOLD_MAX,     // m = Math.Max(m, v)
    FOLD_LAST,    // v = e, nowhere read: the last run that set it
    FOLD_BEST,    // if (key < m) { m = key; ... }: the guard's variable, from what no key beats
    FOLD_WITH,    // ...and each other variable its block sets, kept with it
    FOLD_COLLECT, // list.Add(e): each run's own elements, added to the list in the runs' order
} fold_kind;

typedef struct row_fold {
    fold_kind kind;
    const struct expr *place; // The variable or the field, as its first statement names it
    const struct stmt *local; // A variable of the system's, whole: a run's partial has its name. NULL for a field's (purr_f<n>)
    loc at;                   // That statement
    bool flagged;             // The partial counts once a statement set it (purr_s<n>): FOLD_LAST, FOLD_BEST, and a float's Math.Min(v, m)
    bool flipped;             // FOLD_MIN, FOLD_MAX: written with the value first
    tok_kind op;              // FOLD_BEST: a key beats the variable where `key op variable`
    int best;                 // FOLD_WITH: its FOLD_BEST's place in the list
    const char *c_callee;     // FOLD_MIN, FOLD_MAX: the function, purr_min_f
    const struct decl *list;  // FOLD_COLLECT: the list's type
    // While the loop is looked at (check.c): the ways its statements change it
    bool sets_true, sets_false, sets_other, totals, alone;
    loc mixed_at;
} row_fold;

// ---------------------------------------------------------------------------
// Statements

typedef enum stmt_kind {
    S_BLOCK,
    S_IF,
    S_RETURN,
    S_VAR,
    S_ASSIGN,
    S_EXPR,
    S_SWITCH,
    S_BREAK,
    S_WHILE,    // while (cond) then_stmt
    S_FOR,      // for (init; cond; step) then_stmt: each part optional
    S_CONTINUE,
    S_FOREACH,  // foreach (var name in value) then_stmt: `type` is the element's, and it's the variable's declaration
    // parallel (var name in value by by offset offset) then_stmt: a grid's cells
    // or blocks, at once; `type` is a position's, and it's the variable's declaration
    S_PARALLEL,
    S_FAIL,     // fail value;: ends a function that `fails` with an error
} stmt_kind;

// A switch's section: its labels, then the statements they run.
typedef struct switch_case {
    VEC(struct expr *) labels; // `case` values; NULL for `default`
    VEC(loc) label_at;         // Each label's `case` or `default`
    VEC(struct stmt *) body;
} switch_case;

struct stmt {
    // What every walk of the tree reads, together, as expr's
    stmt_kind kind;
    loc at;
    VEC(stmt *) stmts; // S_BLOCK
    // S_VAR initializer (NULL for the name after `is`), S_ASSIGN value, S_EXPR
    // expression, S_RETURN value (or NULL), S_FAIL error
    expr *value;
    expr *target;    // S_ASSIGN
    expr *cond;      // S_IF, and S_SWITCH's value; S_WHILE and S_FOR, with then_stmt their body
    stmt *then_stmt;
    stmt *else_stmt;
    stmt *init;      // S_FOR: a local, an assignment or a call, or NULL
    stmt *step;      // S_FOR: an assignment, i++ or a call, or NULL
    str name;        // S_VAR, S_FOREACH, S_PARALLEL
    // S_PARALLEL: each step's block (a constant int or vector; NULL for a
    // cell) and where blocks start (NULL for 0), and the block's cells along
    // each axis (`block`). A foreach over a grid whose steps only touch their own cell
    // runs as one (`parallel`).
    expr *by;
    expr *offset;
    VEC(switch_case) cases; // S_SWITCH

    uint32_t causal_site;
    // How many expressions inside it take a cause or may, and whether that was counted: the code generator's
    // numbering sets both (causal_stmt), and a statement it never went through is taken to hold some
    // (causal_inside, codegen.c)
    uint32_t causal_within;
    uint32_t made_site; // The place of what it makes objects by, itself or through a helper (makes_keyed)
    const struct decl *placed_in; // Whose places those are, as an expression's
    bool causal_counted;

    // S_BLOCK
    loc end; // The closing brace, or where a block cut short by a syntax error ends
    bool given_said;    // A local that is what a call at an entity gives: its type is what is assigned to it (given.inc)
    bool given_several; // The block is the statements one became, for the block around it to take in (given.inc)
    bool given_unmade;  // An `if` that makes what a call's `out`s would have, where the call wasn't run (given.inc)
    bool given_outside; // A local an `out` argument declares, which is in the `given_outs` of a block around it
    // Of the block a call at an entity became: the locals its `out`s declare, which are of the code around the block. Each
    // has a value after it, what the call made or its type's default (given.inc)
    VEC(stmt *) given_outs;
    VEC(expr *) given_sets; // ...and of one at a Maybe, the variables the code has already which its `out`s make, where it's run
    loc form_end; // The block stands for a `machine` or a `tree` statement (state_forms.inc): just past its '}'. Else no line

    // S_VAR
    str called;      // S_VAR: the command's field whose object it is, which is what the code calls it (objects_on_entry)
    bool is_mut;
    bool loop_var; // Declared by a for: only its step changes it, unless it's mut
    bool ref;      // `purr_ref Item best = items[i];`, a front end's: another name of the place, to read (refs.h)
    bool opens;    // ...of a list whose elements are made again, each a plain value with no object in it (made_again)
    struct stmt *ref_at; // S_FOREACH: where in its list it is, by a name of its own, which its steps read the list at
    bool read;     // Something reads it: its name is somewhere other than where an assignment writes
    bool assigned; // An assignment writes it, after its declaration
    struct entity_given *given; // A local that holds an entity: what it's given after its declaration, the last first
    bool unused;   // Nothing reads it (a local a statement declares): the checker warns
    bool typed;    // One of a list method's loop (list_blocks.inc): its type is known, and its name is checked there
    const char *lent; // It names a plain value that something has for good: what has it, as `param.lent` (objects_check.inc)
    bool stays;      // A list, a map or a set that's a plain value where others are objects: nothing else ever has it (stays.h)
    bool names_same; // ...the checker's own, one more name of what its value is: in Purr's own code too (objects_copied.inc)
    bool remade;     // ...a grid, of the cells of another, and the loop over those: a worker can have one too (remade_grid)
    bool as_started; // ...or of something a component had as the tick started (as_started)
    int errors_before; // The errors reported before it was declared: more by its scope's end hide uses
    // A local an `out` argument declares, `out var health`: it has no value of
    // its own, and is unassigned until the call that makes it has run
    bool out_decl;
    bool delayed; // An explicitly typed local declared without an initializer
    // In async code: the awaits checked before it was declared and the loops around it, for whether a use of it
    // may come after a wait (compiler/src/task_world.inc, task_forgets)
    int awaits_before, loops_around;
    bool discard;  // ...or the place `out _` makes for what the call gives, which no code names
    const expr *out_arg; // ...and the argument that declares it
    str type_name; // Empty for `var`. With its namespace if it's qualified.
    const type_ref *type_ref; // ...as written; NULL for `var`
    type type;
    loc type_at;      // The type's name (the last part if it's qualified)
    loc name_at;
    loc type_qual_at; // Where the type starts: its namespace if it's qualified

    param *query; // S_FOREACH or S_PARALLEL over a query parameter; its compiler-only row is `type`

    // S_FOREACH and S_PARALLEL: `indexed` written before the loop (a promise), and what the
    // checker found (compiler/src/indexing.c): the bounds its guard puts on the rows'
    // fields, or why it found none
    bool indexed;
    loc indexed_at;
    struct loop_index *index;
    const char *index_why;
    loc index_why_at;
    bool index_guarded; // Its body starts by skipping rows on a condition

    bool rows_put;     // S_FOREACH and S_PARALLEL over a query: what the code around it holds is put in its rows first (held_rows.inc)
    unsigned rows_own; // ...and its steps change it: the query's bindings, a bit each, read again for the entity's own row

    // S_PARALLEL
    int block[3];
    bool parallel;
    // ...whose steps make objects more than one place has, change them or change which places have one: every step
    // counts those together, so they run one after another on the loop's thread (settle_object_loops in shared_check.inc)
    bool changes_objects;
    // A parallel loop whose steps read and write the cells near their places
    // through a window: each task copies the cells its blocks reach, from
    // window_lo to window_hi cells around a block's place, once, and its
    // steps read and write those as plain memory (purr_par_window).
    bool windowed;
    int window_lo[3];
    int window_hi[3];
    // A windowed loop over a grid of one-cell blocks whose every step writes
    // its own cell before anything can end it: the window its steps write
    // needs none of the cells it was found with (writes_own_cell in check.c).
    bool writes_own;

    // S_FOREACH over a query, written in the code of a system that runs once a tick, or of a function one hands
    // its query (`row_loop`): the first thing
    // its steps do that keeps its rows in order, and where, or NULL for a loop whose steps could go through them
    // at once (settle_row_loops in check.c; row_loop_why in codegen.c adds what only code generation knows, and
    // is what everything asks). It stays a foreach: nothing that reads `parallel` or S_PARALLEL sees it.
    bool row_loop;
    bool adds_beyond; // ...and a step can ask for what another step, or the code before the loop, added to an entity (made.h)
    const char *rows_why;
    loc rows_why_at;
    // ...and for one whose steps could: what they change of the code around them (above), in the order found
    VEC(row_fold) folds;
    // ...whether they record changes to entities in the tick's queue, themselves or through what they call (Add,
    // Remove, Destroy, SetParent, Spawn, a function's Send), which go where a step's own sends do; and whether
    // they spawn, whose keys a task hands back for the loop's thread to make in the rows' order (purr_loop_keys)
    bool rows_acts;
    bool rows_spawns;
    // ...and whether a `break` can end it: its tasks stop at theirs, and the loop's thread keeps what the runs up
    // to the first that broke did (rows_break in check.c; purr_loop_broke)
    bool rows_breaks;
    // S_ASSIGN in such a loop's step: the fold whose partial this statement sets, 1 + its place in `folds`,
    // where the partial counts only once set (row_fold.flagged), and the loop
    int fold_set;
    const struct stmt *fold_loop;

    // A foreach over rows that each write grids at a cell of their own (check.c, settle_grid_scatter_loops): what of it
    // its code goes by, or NULL. And an assignment to such a cell in one: which of the loop's it is, from 1
    struct grid_scatter *scatter;
    int scatter_op;

    // S_ASSIGN
    expr *property_set; // Checked setter call; target is the getter for compound assignments.
    tok_kind op; // T_ASSIGN, a compound one like T_PLUS_ASSIGN, or T_PLUS_PLUS and T_MINUS_MINUS (value 1)
    struct decl *operator_decl; // A compound assignment's struct operator: `money += tip` uses `+`
    bool shared_free_now; // Shared-struct overwrite where no uncounted local/value-param of that type is live after it
    bool renews;          // `x = x.Copy()`, where `x` is an object: one nobody else has from here on
};

// ---------------------------------------------------------------------------
// Program

typedef VEC(comp_mask) mask_list;

// Entities a player's input can have to do with, by what the code that takes inputs does and leads to: those `code`
// runs for, or with none those it makes or changes (program.input_works)
typedef struct input_work {
    const decl *code;
    bool takes;    // `code` takes the input of the player whose entity it runs for
    comp_mask own; // ...and uses these of it, of the components some player may lack
    comp_mask with; // With no `code`: those made with these components, and hidden as they are
    bool changed;   // ...or those that have them, which it changes (decl.changes)
} input_work;

typedef struct grid_scatter {
    int prefix_stmts;     // The variables its body begins with that where the row's cell is may go by
    const expr *key[2];   // Where that is, along x and y: the same in every grid it writes
    int shift[2];         // Cells of one 1 << shift square are one share's
    int grid_count;
    const expr *grids[8]; // The grids it writes
} grid_scatter;

// A use of a reference nothing on its path tested (untested.h), the first of each reference in its code: for an editor
typedef struct untested_use {
    loc at;
    const struct decl *code;
    const char *name; // The reference, as the developer wrote it: "target.next"
    const char *hint;
} untested_use;

// A call that reads its entity through an Entity<of> not known to have `of`: the helpers the generated C needs
// for it. `component`: the one a World call names (Get, Has, TryGet, Set, Edit), or NULL for a call that takes the
// handle alone. `forms`: THROUGH_ bits of the World calls made of that pair.
enum { THROUGH_GET = 1, THROUGH_HAS = 2, THROUGH_SET = 4, THROUGH_EDIT = 8 };
typedef struct through_use {
    struct decl *of, *component;
    unsigned forms;
    loc at;                  // The first such call, for an error of the pair
    const struct decl *code; // ...and the code it's in
    bool given;              // Only calls `at` an entity made it: no error where nothing has `of`, a class not spawned yet
} through_use;

// An Add or Remove, and whose entity it changes: the system (or handler, or
// view) it runs for, through `this`; the entity a Spawn or Scene.Load made in
// the same code, through a local that isn't mut; one of a query's rows; or,
// with none of these, any entity of its world (one read from a field or a
// parameter). The archetypes derive from the ones each site can reach.
typedef struct change_site {
    comp_mask comps;
    const struct decl *from;
    const struct expr *spawn;
    bool local;
    const struct decl *of; // With neither: the entity is an Entity<of>'s, so one of those that can hold `of`
    const struct param *row; // ...or a row's of this query, so one of those its filters admit (changes_reached.inc)
    const struct expr *entity; // The entity as the code writes it, in the text of `code`: with neither, what a function's
    const struct decl *code;   // calls hand it is followed once all the code is checked (changes_reached.inc)
} change_site;

typedef VEC(change_site) change_sites;

// Where code gives an entity a parent: a SetParent whose parent isn't null, or an entity nested in a prefab. Whose
// the child and the parent are, as a change_site says whose entity an Add changes (`from` and `spawn` both NULL: any
// entity of the world). The archetypes whose entities can be under a Transform derive from these (check.c,
// derive_under).
typedef struct stays_met { // Places in the code, each by a mark of it
    size_t *at;
    int count, room;
} stays_met;

typedef struct parent_site {
    const struct decl *child_from, *parent_from;
    const struct expr *child_spawn, *parent_spawn;
    bool local;
    loc at;
    const struct decl *child_of, *parent_of; // As change_site.of
    const struct param *child_row, *parent_row; // ...and .row
    const struct expr *child, *parent;       // ...and as its entity and its code
    const struct decl *code;
} parent_site;

typedef VEC(parent_site) parent_site_list;

// Where code reaches an entity's Transform otherwise than by a filter or a query that names it: a World call of
// Transform (Get, Has, TryGet, Set, Edit and those of the tick's start), world.LocalToWorld and ParentToWorld, a
// SetParent's child and its parent (a detach has a child alone), an Add or Remove of Transform, and Visibility's
// Set<Transform> and Reset<Transform>. Whose entity is `entity`'s, in the text of `code`, or anyone's where `anyone`
// says so: what that can be is followed once all the code is checked, through the locals, parameters and references it
// comes from. Which of a prefab's offered Transforms are kept derives from these (transform_kept.inc).
typedef struct transform_site {
    const struct expr *entity;
    const struct decl *code;
    bool local;
    bool anyone;
    bool writes; // A Set or an Edit
    loc at;
    const char *what; // "world.Get<Transform>", "SetParent", ...: what the code says there
    const struct decl *of; // The T of the Entity<T> the call reads its entity through, or NULL: one with no T is none
} transform_site;

// A value code gives a local that holds an entity or a Prefab, after its declaration: an assignment's, in the text of `code`, or
// NULL for what a call puts in it (a `mut` or `out` argument)
typedef struct entity_given {
    const struct expr *value;
    const struct decl *code;
    struct entity_given *next;
} entity_given;

// What code gives something that holds entities, for which handles can name one a step places (tick_places.inc): `field` of
// the type `to` (a component, a struct, an event), what is in the list of the local `to` (an S_VAR), or what the function
// `to` returns. With `under`, `value` is an entity given the parent `under`.
typedef struct entity_give {
    const void *to;
    str field;
    const struct expr *value, *under;
    const struct decl *code;
} entity_give;

// The World calls that read the Transforms above an entity, and not its own: their matrix, ParentToWorld, their
// rotation, ParentTurn, and which axes their scales flip, ParentFlips (check.c, check_world_call)
static inline bool reads_above_alone(const str name)
{
    return str_eq_c(name, "ParentToWorld") || str_eq_c(name, "ParentTurn") || str_eq_c(name, "ParentFlips");
}

// A call, in the own text of code that runs for an entity, of what is above that entity: world.ParentToWorld(this),
// world.ParentTurn(this) or world.ParentFlips(this) (check.c, above_call). Where nothing can put the code's entities
// under a Transform the first two are the identity and the third 1 for each axis, and they are compiled as those
// (settle_position_roots).
typedef struct above_ask {
    struct decl *from;
    struct expr *call;
} above_ask;

// A query that names Transform among its bindings and filters: what its entities need and lack, in the world it
// goes through and in the one the server confirmed together, and whose code it is.
typedef struct transform_query {
    comp_mask need, without;
    const struct decl *code;
    loc at;
} transform_query;

// An entity a prefab offers a Transform, as a build's layout description names it (purr_layout_offered):
// "Prefab.Child", or "local Prefab.Child" for the local world's. `kept`: some Spawn of its prefab makes it with the
// Transform; `dropped`: some Spawn makes it without.
typedef struct offered_name {
    const char *name;
    bool kept, dropped;
} offered_name;

// Declarations by a hash of a name of theirs, for the checker (check.c).
typedef struct decl_index {
    int *first;  // By bucket: the first declaration there, or -1
    int *next;   // By declaration: the next one in its bucket, in decls' order, or -1
    int buckets; // A power of two
    int count;   // The declarations it covers
} decl_index;

// `data ItemData Sword { maxStack = 1 }`: one row of a data type's table, the values in `value`'s inits
typedef struct data_row {
    str type_name; // As written, a namespace's name and all
    loc type_at;
    str name;
    loc at;
    const unit *unit;
    expr *value; // An E_LITERAL of the shape: its inits are the row's values
    decl *of;    // The data type, once it's found
} data_row;

typedef struct camera_read { // The camera an input carries, read
    decl *code; // By which code: NULL where none runs
    int part;   // ...and which part (CAMERA_PLACE and so on)
} camera_read;

// The value of a constant or of a row's field, which the checker changes as it checks it, and what was written
typedef struct constant_written {
    const expr *checked;
    expr *written;
} constant_written;

// What fills in a constant, or a row's place in one, which holds another's object: which field of the constants' one it's in
// (decl.kept_as), and whether it's the whole of that
typedef struct constant_fill {
    struct stmt *fill;
    int kept;
    bool whole;
} constant_fill;

// A name in the code that the checker bound to a constant, or to a field of a data type's rows, which has an object in it (constant_reads.h)
typedef struct constant_mention {
    loc at;
    str name;
} constant_mention;

// `by` reads the object the match has of a constant: which field of the constants' one (decl.kept_as)
typedef struct constant_read {
    decl *by;
    int kept;
} constant_read;

typedef struct shared_gather_capture {
    const expr *value;
    int index;
} shared_gather_capture;

typedef struct shared_gather_group {
    const decl *store_decl;
    const expr *handle;
    VEC(const stmt *) stmts;
    VEC(shared_gather_capture) caps;
    int tag;
} shared_gather_group;

typedef struct shared_gather_plan {
    VEC(shared_gather_group) groups;
} shared_gather_plan;

// The `index`th parameter of the functions and methods named `routine`: overloads count together
typedef struct replaced_param {
    str routine;
    int index;
    int function; // How many it has, for a function or a lambda, which a Func can be. 0 for a method
} replaced_param;

// Fields that an attribute marks, each with its component and where it says so. `values`: a [MatchResult] field's, where it
// holds objects: the function that gives its plain value
typedef struct field_mark { decl *component; int field; loc at; decl *values; } field_mark;
typedef VEC(field_mark) field_marks;

typedef struct program {
    VEC(expr *) prefab_sites;
    // What a Prefab or a Prefab<T> holds: an enum of the compiler's own, made where the game first names such a
    // type and in no other game (prefab_values in check.c). Its member 0 is no prefab, and member n the game's
    // prefab n - 1 in its declarations' order, which `prefab_valued` lists. `prefab_choices`: each Spawn of a value.
    decl *prefab_value;
    VEC(decl *) prefab_valued;
    VEC(expr *) prefab_choices;
    // Data (data_check.inc): every `data ItemData Sword { ... }` row, as files are read, and the data types, as declared
    VEC(struct data_row *) data_rows;
    VEC(decl *) data_types;
    decl *prefab_scene[2]; // Private loaded-root marker, per placement.
    VEC(unit *) units; // Its files, in the order they're parsed: sorted by path
    VEC(decl *) decls; // In source order, file by file, builtins first.
    VEC(decl *) replaced; // What overrides replaced (decl.replaced_by), which is no longer in `decls` or any list made of it
    bool dry;             // A copy of the program that replaced code is checked against: what it would add to the build is dropped
    decl_index by_name;   // ...by namespace and name, once the checker asks
    decl_index by_c_name; // ...and by name in generated C
    decl_index in_folders; // ...and a Unity project's prefabs and scenes by name alone (check.c, decls_in_folders)

    // Filled by the checker
    VEC(decl *) components;
    VEC(decl *) singletons;
    VEC(decl *) systems;
    VEC(decl *) views;
    VEC(decl *) filters;  // `predict Name(...)`: which entities a client predicts (predict_far_codegen.inc)
    VEC(decl *) handlers; // Every event handler, in the order they run
    VEC(decl *) events;   // Built-in ones first
    VEC(decl *) command_types; // Commands are event-shaped values, with a separate incoming wire API
    VEC(command_channel) channels; // The channels [Channel] names, in order: channel i + 1
    decl *early_spawned;  // Built-in events
    decl *spawned;        // After every EarlySpawned of the entities made with it; declared where a handler names it
    decl *preparing;      // Private scene-preparation lifecycle event.
    decl *prepared_ack;   // Readiness enters match state through ordinary commands.
    decl *prepared_players;
    // Scene.JoinAgain (prog->joins_again, seen as the files are read): the players in the match, kept in a hidden
    // singleton, purr_match_players { purr_match_players_set joined; Entity again; }, and PlayerJoined's `scene`
    bool joins_again;
    decl *match_players_set;
    decl *match_players;
    bool uses_scene_of;
    bool keeps_scene; // Scene.Keep is called (PURR_CMD_KEEP)
    // ...and the words each Scene.Keep(entity, "words") gives, said for an entity it can't keep (one under another): the
    // front end's own sentence, in the developer's language. A site's number in its command is its index here plus one
    VEC(str) keep_words;
    bool moves_scene; // Scene.Move is called (PURR_CMD_MOVE_SCENE)
    // ...and the two sentences each Scene.Move(entity, scene, "under", "not loaded") gives: for an entity under another,
    // and for a scene that isn't loaded. A site's number is half its first one's index here, plus one
    VEC(str) move_words;
    // Whose entity each Scene.Move moves, its parent's side empty: a scene's container or its own entity, which
    // are parent_sites once every type is known (link_moves)
    parent_site_list move_sites;
    decl *preparation_order;
    bool uses_prepared;
    bool sees_made;   // Some code looks at an entity it has just spawned (made.h)
    bool made_beneath[2]; // ...and for what is under one that has a row, where it can have put what it spawned (local_world)
    bool made_over[2];    // ...or where it can have taken it from, to put it under what it spawned
    bool sees_added;  // ...or asks for a component it has just added
    bool uses_givens; // Some function has a `given` clause or is a dispatch, or some call has an `at` (given.inc)
    bool from_front_end; // It has a word only front ends write (`purr_value`), which no graph holds
    const call_picks *picks; // What an earlier check of the same program found its calls to mean, or NULL
    bool finds_picks;        // This check is that one, and says nothing: it stops once every body is checked
    call_picks found;        // ...what it has found so far
    bool changes_world; // Some call is an Edit or a Set of a component: a query's row may be read after it (given.inc)
    int trees; // The `tree` statements parsed so far: each one's nodes are a constant with its number in its name
    bool uses_storage;   // Match code uses the server's store (Storage.Save, Load, Delete or List), first at storage_at
    loc storage_at;
    bool bare_load;      // ...and some Storage.Load names no entity, at bare_load_at
    loc bare_load_at;
    bool bare_list;      // ...and some Storage.List names no entity, at bare_list_at
    loc bare_list_at;
    type stored_load;    // What an awaited Storage.Load gives (List<byte> fails IOError), where one is awaited
    type stored_list;    // ...and an awaited Storage.List (StorageKeys fails IOError)
    decl *destroyed;
    decl *shown;          // Local availability transitions of match entities/components
    decl *hidden;
    decl *player_joined;
    decl *player_left;
    decl *player_numbered; // purrc --embed's: what the host's network calls a player (add_embed_players in compile.c)
    decl *camera_sent;     // purrc --embed's: the player's camera as every input sends it, quantized (add_player_camera)
    decl *camera_now;      // ...the local singleton the host writes it into each frame, which Sample copies last
    decl *player_camera;   // ...and PurrPlayerCamera, what PurrPlayerCamera.Of(player) (C#'s PlayerCamera.Of) gives of it
    decl *main;          // The scene named Main, where the program starts
    const char *startup_name; // Explicit compiler/CLI startup override, or NULL.
    decl *startup;       // settings.startScene or the explicit override; prefab or scene.
    decl *startup_create; // Checked Scene.Load factory for an authored prefab startup.
    int main_archetype;  // Main's archetype
    decl *input;         // What each player sends for a tick, if anything: the game's input, or with several one of the
                         // compiler's own that holds each (send_inputs in check.c), its fields' types TY_STRUCTs of them
    VEC(decl *) inputs;  // The inputs the game declares
    decl *vertex;        // The built-in struct Vertex, a corner of a 2D mesh
    decl *vertex3;       // The built-in struct Vertex3, a corner of a 3D mesh
    decl *worker_priority; // The built-in enum WorkerPriority, a local worker call's `priority:`: the same
    decl *io_error;      // The built-in IOError enum, shared with purr/io.h
    VEC(struct expr *) io_calls; // Checked filesystem calls, for result adapters in generated C
    VEC(json_root) json_roots; // The types Json.Read and Json.Write are called with: generated C has their functions
    uint64_t json_vector_reads;  // The vectors, quaternions and colors Json.Read reads, a bit for each type's kind (1 << TY_FLOAT3): each has a reader
    uint64_t json_vector_writes; // ...and the ones Json.Write writes, each with a writer
    bool from_bytes;     // string.FromBytes(bytes) is called: its adapter goes in the generated C
    type from_bytes_result; // ...and what it gives: string?
    bool decodes;        // grid.Decode(bytes) is called: its adapter and purr/png.h go in the generated C
    bool mesh_decodes;   // Mesh<V>.Decode(bytes) is called: purr/mesh_data.h goes in the generated C
    type decode_result;  // ...and what it gives: void fails IOError
    decl *time;          // The built-in singleton Time
    // The match's own time scale, Time.Scale (TIME_PRELUDE_PATH), in a program that changes it, and NULL in any other,
    // whose match always runs at its own speed. With one, Time has what each tick makes of it (add_builtins), a wait of
    // seconds follows it, and what's [FixedStep] runs only in the ticks that have the step (time_codegen.inc)
    decl *time_scale;
    decl *random;        // The built-in struct Random: a random number generator's state
    // Time.seed, the match's seed: Time's last field while code is checked, and
    // only in the world when something uses it (uses_seed): code that reads it,
    // or a Random in the match's state, which the engine seeds from it.
    field *seed;
    bool uses_seed;
    // Random.NextInt(6) and the like, on the type: whether the match's code rolls so, and local code
    bool rolls_match;
    bool rolls_local;
    bool seed_local; // Local code reads Random.seed: this machine's local state has the match's, as the last frame had it
    // Application.title is read: generated C has the game's title as text
    // (its title setting, or the program's name), and no other game's does.
    bool uses_title;
    VEC(decl *) packed_constants;  // List constants too long to be written where they're read, all numbers: the pack's (constant_lists.h)
    VEC(const expr *) list_values; // Every value written of a component with a long list written out in it (constant_lists.h)
    VEC(const expr *) collider_values; // Every value written of Box3D's mesh and height field colliders (collision_room_codegen.inc)
    VEC(const expr *) shape_values;    // ...and of every component of Box3D's and Box2D's, for the shapes among them (baked_shapes.h)
    bool uses_resident;  // A match singleton has a Resident field: the worlds carry its pages, the local state the arenas' registry
    bool quiet_names;    // While a built-in struct's own fields resolve: what they name isn't the game naming it
    decl *session;       // The built-in local singleton Session: this machine's part in a match
    decl *connected;     // Built-in local events: this machine joined a match, and left it
    decl *disconnected;
    decl *forgotten;     // ...and a match entity's local fields are going, as it's gone
    VEC(decl *) changed; // The `Changed<Health.value>` events local handlers hear (decl.watches), once each
    VEC(decl *) local_parts; // The local parts of the match's components and singletons (decl.local_part), in their order
    VEC(decl *) start_scenes; // Scenes Session.Start starts matches in
    bool out_args;       // Some call has an `out` argument: generated C declares the locals they make before their statements
    bool uses_text;      // Some code makes text, in the scratch area the run functions clear
    bool asks_tasks;     // Some code counts or ends an entity's tasks: generated C keeps the tasks that are running findable
    loc asks_at;         // ...where the first does
    bool uses_heap;      // Some field holds text or a list: the worlds have a heap
    // ...and the entities' places as it began: a match handler reads the tick's start, or a function does through its
    // World, once entities have come, gone and moved
    bool keeps_previous_entities;
    bool keeps_previous; // Some system's query has a `previous` binding: the worlds keep those components as each tick began
    bool local_heap;     // Some local field of the match's does: the local world has a heap, whether the match has or not
    VEC(decl *) lists;   // Every List<T> type the program uses, one per element type
    VEC(decl *) maps;    // Every Map<K, V> and Set<K> type, one per key and value type
    VEC(decl *) grids;   // Every Grid2<T> and Grid3<T> type, one per cell type and dimensions
    VEC(decl *) arrays;  // Every T[N] type, one per element type and length
    VEC(decl *) meshes;  // Every Mesh<V> type, one per vertex struct
    VEC(decl *) asset_refs; // Persistent Asset<Mesh<V>> value types
    VEC(decl *) task_handles; // One opaque task type per result and placement
    decl *task_slots[2]; // Compiler-private match/local operation registries
    VEC(decl *) skinned_types; // Owned model values and their inferred/contracted catalog views.
    bool library; // Declarations another program uses (purrc --csharp-data): no entry point is asked of it
    bool embedding; // For another program (purrc --embed): an [Embed] local handler is one of add_embed_taps' taps
    bool camera_read; // The game reads a camera through PurrCamera's helpers: its input carries purrCamera, embed or not
    enum { CAMERA_PLACE = 1, CAMERA_TURN = 2, CAMERA_LENS = 4, CAMERA_WHOLE = 7 } camera_goes_by; // What the match's
                      // code reads of the cameras inputs carry. A guess wrong in the rest is right (purr_game.give_unread)
    VEC(camera_read) camera_reads; // ...and every read of them (settle_cameras)
    decl *animation, *bone, *skeleton, *pose, *bone_transform, *animations, *bones, *playback;
    decl *blend_shape, *blend_shapes; // Made the first time a program names them, so others keep their C
    decl *humanoid_rig, *humanoid_bone, *humanoid_status, *retarget_map, *retarget_error;
    bool asset_metadata_only; // purrls reads model names without importing geometry or fetching URLs.
    bool edits_merged;        // merge_edits (edits.c) has gone through its code: neighbouring Edits of one component are one
    bool edit_tests_merged;   // ...and merge_edit_tests: tests of what an Edit changes are in the Edit
    bool tests_ordered;       // order_own_tests (own_tests.c) has gone through its code: a row's own tests come before its reads of others
    bool calls_merged;        // merge_repeats (repeats.c) has gone through its code: what it works out more than once is one
    bool calls_as_written;    // ...or is to leave it as written (purrc --no-call-merging), for comparisons
    bool objects;              // The lists, maps and classes of the game's languages are objects in stores (objects.h)
    bool of_objects;           // Some of its files are of a language with objects (objects_unit): what's written there changes one where it is
    bool objects_said;         // ...which those files say themselves (objects_said)
    bool objects_compared;     // `==` takes two objects of a class, and asks if they're one, where no C is written and none is in a store
    decl *object_box;          // ...PurrKept<T>, the box a collection is one in
    decl *object_maybe;        // ...PurrRowMaybe<T>, what a row has where its data type says T?, as no list holds one
    decl *object_remake;       // ...PurrRemade<From, To>, between a value whose places keep objects and a plain one (objects_values.inc)
    decl *object_remake_or;    // ...and PurrRemadeOr<From, To, Error>, of what may have failed
    decl *object_whole;        // ...PurrWhole<T>, a copy of a value and of each object in it, which purrc writes in C (objects_whole_codegen.inc)
    decl *object_parts;        // ...PurrParts<T>, a component or an event with a copy of each object in it (objects_copied.inc)
    decl *object_entry;        // ...PurrEntry<Key, T>, the object a map has for a key, made where it has none (objects_copied.inc)
    VEC(constant_written) constants_written; // Constants' and rows' values as they're written, those that name something
    bool input_objects; // Some input has a class the match has objects of (decl.input_objects)
    VEC(constant_fill) constants_rest; // What a match fills in of its constants once it has made them: those that hold another's object
    VEC(constant_read) constant_reads; // Which code reads the match's object of a constant
    VEC(decl *) constants_made; // The constants whose code a match runs as it starts (decl.match_fn), each after those it reads
    decl *object_constants;    // ...PurrConstantObjects, what the match has of constants, or NULL when that's nothing (objects_constants.inc)
    VEC(replaced_param) replaced_params; // The `mut` parameters whose code puts another object in them
    VEC(replaced_param) replacing_values; // ...of the functions and lambdas the game has as values (callable_replaces)
    const struct constant_names *constants_read; // The constants that the first compile found to be only read, and have no object then (constant_reads.h). NULL as it finds them
    struct constant_names *constants_found;      // ...and what it finds
    VEC(constant_mention) constant_mentions;     // ...from the places that name one
    stays_met stays_met;       // Where the code names a list that stays, as the walk that found them came by it (stays.h)
    bool stays_off;            // None does, as one was found to be wrong
    bool stays_wrong, stays_another; // One is, by a name nothing looked at, or by what it's given
    loc stays_at;              // ...where
    bool constants_asked;      // ...and code that can't read the match's object of one reads one: whether that's an error is known then
    bool tweaks_live;         // A dev build with tweaks: code reads them from PurrTweaks (BIND_TWEAK), which they change through
    VEC(decl *) left_out;     // `dev` declarations a build without dev left out, for code naming one to be told why
    VEC(const char *) tweak_files; // The .tweaks files the build read, absolute
    VEC(source *) given_tweaks;     // The language server's: the .tweaks files it has, read in place of the folders'
    VEC(decl *) results; // Every T? and `T fails E` it uses, one per combination
    VEC(decl *) optional_fields; // What each T? a field has is kept as: a struct of the value and whether there is one (decl.optional_of)
    decl *owner;         // The built-in Owner component.
    decl *transform;     // Shared Transform component; placement determines its world
    bool property_slots; // A property of an element is set: `rows[i].half = v`. Its setter may be handed no slot (check_assign in check.c)
    bool element_fields; // What an element's field holds is changed where it is: `squads[i].men.Add(x)` (slots_reach in check.c)
    decl *hierarchy[2];  // Private per-world hierarchy state, present only when hierarchy operations are used
    decl *hierarchy_node;
    bool exists_asked[2]; // world.Exists is called, of the match's entities or the local world's
    bool under_asked[2];    // world.NextUnder is called (children_asked is then true too)
    bool turns_asked[2];    // world.ParentTurn or world.ParentFlips is called: their helpers are written
    bool children_asked[2]; // world.ChildCount, Child, FirstChild or NextSibling is called: their helpers are written
    decl *visibility, *visibility_group, *audience;
    bool patches_visibility; // Deferred edits to individual policies on pending entities.
    decl *visibility_state, *visibility_policy, *visibility_anchor; // Private groups, overrides and exact hierarchy boundary transforms.
    decl *devices;       // The built-in Devices record.
    VEC(decl *) records; // Built-in records: Devices, Keyboard, Mouse, Gamepad, Dpad, Button.
    VEC(device_leaf) device_leaves; // Each value the devices send: a button, stick, trigger, axis, int or bool
    bool match_devices;  // Systems or handlers take Devices: the input sends the devices too
    uint64_t device_uses[DEVICE_WORDS]; // The leaves match code reads: all the input sends of them
    VEC(decl *) structs; // In an order where each comes after the structs it contains.
    VEC(decl *) shared_structs; // `shared struct` declarations, in declaration order.
    bool uses_shared; // True iff shared_structs.count > 0.
    bool renews; // Code asks whether anything else has an object, to copy it only then (copy_if_shared)
    bool objects_lent; // This machine's state may keep one of the match's objects, of the types that say so (decl.lent)
    VEC(decl *) plains; // Every decl.plain, each after those it holds (plain.h)
    bool uses_cycles; // True iff at least one `shared struct` has `can_cycle == true`.
    bool objects_glide; // True iff at least one `glides`
    bool local_objects; // This machine's own code or state has objects of its own, beside the match's (purr_stores_beside)
    VEC(pending_rule) pending_rules; // `where` rules a struct's operators meet or not, said once every signature is known
    int instance_step; // How far the checker has taken every struct: a generic struct's instantiation made later is taken as far (check.c, INSTANCE_)
    int ready_step;    // ...and the step an instantiation is being taken now (check.c, take_step), 0 for none

    mask_list archetypes;      // Component masks (the components that aren't sparse), in derivation order.
    mask_list possible;        // Per archetype: the sparse components its entities can have (stored with a presence byte each)
    comp_mask sparse_mask;     // The sparse components (decl.is_sparse)
    // Per component, as bits, (MAX_ARCHETYPES + 63) / 64 words each: the archetypes whose entities have it, or can
    // have it where it's sparse (parallel.c, settle_holders). NULL where the archetypes are more than can be told
    const uint64_t *holders;
    VEC(bool) archetype_local; // Per archetype: in the local world rather than the match
    VEC(bool) spawn_target;    // Per archetype: does some Spawn create it directly?
    mask_list idle_prefabs;    // What the prefabs have that no Spawn the game can come to makes (prefab_reached.inc)
    comp_mask spawned_mask;    // Union of components that appear in spawns.
    comp_mask added_mask;      // Components that appear in Add.
    comp_mask removed_mask;    // Components that appear in Remove.
    change_sites adds;         // Every Add, and whose entity it changes
    VEC(untested_use) untested_uses; // What mark_untested found, in the order of the code
    VEC(through_use) through_uses; // What generated code tests an Entity<T>'s entity for, and by which calls
    // Some Add, Remove, Destroy, Snap or SetParent is of an Entity<T>'s entity not known to have its T, in the
    // match's world [0] or the local one [1]: its commands say which T (codegen.c, "through")
    bool through_changes[2];
    bool lets_go;            // Something says DestroyAlone
    change_sites removes;      // Every Remove, likewise
    // In a match that hides state: what of a player's a recipient must see to be told that player's input
    // (settle_inputs in visibility_check.inc). `input_uses`: the components some player may lack that the code that
    // takes inputs uses of entities it doesn't run for. `input_hides`: that code changes who sees what of any, so all
    // of a player's counts. `input_of_server`: some of it runs for no entity, and takes the server's input
    VEC(input_work) input_works;
    comp_mask input_uses;
    bool input_hides;
    bool input_of_server;
    bool input_cameras; // Something reads any player's camera (PurrPlayerCamera.Of), whatever it runs for
    parent_site_list parent_sites; // Every place an entity is given a parent
    // Per archetype: 1 + the parent_site that can put its entities under an entity that holds a Transform, now or
    // once either has moved to another archetype, or 0 where nothing can: their position is their localPosition
    VEC(int) under;
    VEC(bool) lifts; // Per archetype: a parent in it holds a Transform or can be under one, now or once it has moved
    // Some system's Transform.position is compiled as its entities' localPosition, none of them ever under: the
    // header says `under` and `lifts`, and a world taken from bytes is refused where a link contradicts them
    bool roots_settled;
    // Per archetype, as bits, (MAX_ARCHETYPES + 63) / 64 words each; NULL where the reckoning isn't whole (a move
    // leads to an archetype that isn't one of the program's), and then any entity can be above any. `parents`: the
    // archetypes an entity of it can have its parent in, among those that lift (a link to a parent that doesn't
    // has no Transform at it or above it). `above`: the archetypes of everything above it: its parent's, and on up.
    // And per parent_site, the same bits: the archetypes its child and its parent can be in (check.c, derive_above).
    const uint64_t *parents, *above;
    const uint64_t *site_children, *site_parents;
    // Some system's schedule goes by `above` (world_use.above): the header says `parents`, and a world taken from
    // bytes is refused where a link under a parent that lifts is none of them
    bool above_settled;
    VEC(transform_site) transform_sites; // Every place code reaches an entity's Transform by its handle
    VEC(entity_give) entity_gives;       // Everything code gives a field, a list or its caller that holds entities
    VEC(above_ask) above_asks; // Every place code asks its World for the matrix of what is above the entity it runs for
    VEC(transform_query) transform_queries; // ...and every query that names Transform
    // Which of the Transforms prefabs offer are kept (transform_kept.inc): how many were offered and how many of
    // them kept, and, where one thing keeps every one of a world's (the match's, then the local one's), what:
    // `transforms_site` is 1 + the transform_site for KEPT_ANYWHERE, `transforms_from` the handle it can be any by.
    // `keep_transforms` is purrc --keep-transforms, which keeps them all: the rule off, for the tests that compare a
    // game with and without.
    bool keep_transforms;
    int transforms_offered, transforms_kept;
    transform_keeper transforms_all[2];
    int transforms_site[2];
    loc transforms_from[2];
    // What the entities a prefab offers one can have beside it, by world, whether they kept it or not: a call through
    // a reference that no such entity's reaches finds none, and isn't one that no game could make find one (check_through)
    comp_mask transforms_beside[2];
    // ...and what a reload needs of it: each entity a prefab offers one, by name and once, with whether this build
    // spawns it with the Transform and without. `offered_print` is a fingerprint of those some Spawn makes without
    // (`offered_dropped`: there are some), which the header says. None with --keep-transforms.
    VEC(offered_name) offered_names;
    bool offered_dropped;
    uint64_t offered_print;
    bool uses_destroy;
    bool uses_finish; // A hidden match singleton carries the finish through snapshots and replay.
    VEC(struct fix) fixes;     // Quick fixes for editors

    // The engine's settings for the game (builtins.h), from `settings { ... }`
    VEC(decl *) settings;      // Each block written: a game's are one list, a setting set once among them
    VEC(decl *) assets;        // Every asset declaration, in source order: what the pack holds
    VEC(decl *) build_roots;   // The assets and constants build code makes (decl.build_fn), as the checker found them
    decl *mesh_level;          // MeshLevel: a level of detail a mesh asset's build code makes
    const char *game_folder;   // Where the game's .purr/ is (purr says; NULL for purrc on its own): asset hashes and fetched URLs are kept there
    uint32_t tick_rate;        // tickRate, or 0 where it isn't set
    float max_rewind;
    bool uses_rewind_limit;
    bool match_view_time;
    decl *view_time;
    uint32_t max_players;      // maxPlayers, or 0 where it isn't set: PURR_PLAYERS_DEFAULT
    uint32_t timeout;          // timeout, in seconds, or 0 where it isn't set: PURR_TIMEOUT_DEFAULT
    int late_join;             // lateJoiners and lateJoinLimit as purr_game.late_join has them, or 0 where neither is set
    const expr *title;         // title, the text it's set to, or NULL
    const expr *app_id;        // appId, likewise
    const expr *version;       // version, likewise
    bool host_migration;       // hostMigration
    bool owned_below;          // Children are given owners (check_prefab_spawn, derive_owned): past the limit of archetypes, Owner is sparse before any tag is
    bool owners_alone;         // propagateOwnership = false: an owner is its entity's alone, not its children's too
    bool z_up;                 // zUp: the host's world is z up and looks along x, as Unreal's
    float meter;               // meter: how many of the game's units one is, 1 where not said
    bool right_handed;         // rightHanded: its z goes the other way than Unity's, as Godot's and Three.js's
    bool y_down;               // yDown: its y goes down, as Godot's 2D
    loc host_migration_at;
    bool delay_prediction;     // prediction = Prediction.Delay: clients never predict (purr_prediction)
    bool owned_prediction;     // Prediction.Owned: predict owned entities and descendants
    bool late_inputs;          // earlyInputs = false: a player's inputs reach the others with their ticks, not before
    loc early_inputs_at;       // ...where it's set to true
    bool stats;                // stats: the host shows its stats overlay
    bool debug_views;          // debugViews: hosts show their debug views when asked
    bool ticks_alongside;      // ticksAlongsideViews: the host's ticks run beside the frames that draw
    decl *prediction;          // The built-in enum Prediction
    decl *late_joiners;        // The built-in enum LateJoiners
    // Shards (`settings { shards = true; reach = 64; }`)
    VEC(uint16_t) heap_ids; // The ids of the match's heaps, ascending from 0, the match's own: its slots (purr/heap.h)
    bool shards;
    double shard_range;        // reach, or 0 where it isn't set
    loc shards_at, shard_range_at;
    // The [Position] vectors of match components, which say where an entity is:
    // it goes by the first of the game's it has, then of the packages', then
    // by its Transform
    field_marks positions;
    // [Together] Entity fields: what one names is kept on the same shard as the entity that has it
    field_marks together;
    // [PartOf] Entity fields: Prediction.Owned has an entity that's under nothing go with what one names, as with a parent
    field_marks parts;
    // The fields marked [MatchResult], all of one singleton, in its order (codegen.c, gen_match_result)
    field_marks result_marks;
    decl *shard_ghost;         // The hidden sparse component a ghost (another shard's entity, read-only) has
    decl *shard_dying;         // ...and the one an entity has while its destroy waits for its Destroyed handlers to run
    decl *shard_anchor;        // ...and the one naming what an entity spawned with no position goes with: the entity whose code spawned it
    // The schedule goes by whole components: a build for a debugger, whose rows are copied whole (codegen.c)
    bool rows_whole;
    // ...and whether the build that isn't one has the keys of its guards' few rows in its world
    // (purr_world.purr_live_keys): said as rows_whole is set, since the debugger's world has every member the other's has
    bool live_keys_plain;
    decl *shard_state;        // The hidden singleton of what makes a world a shard
    // Prediction near this player alone (`settings { predictionRange = 40; }`)
    double predict_range;      // predictionRange, or 0 where it isn't set: a client predicts everything
    loc predict_range_at;
    decl *predict_far;         // The hidden sparse tag a client's predicted ticks leave out: an entity farther than that
    decl *far_absent;          // What `with Far` names without the setting: a tag no entity ever has
} program;

// A change that fixes a diagnostic, which editors offer as a quick fix.
typedef enum fix_kind {
    FIX_ADD_MUT,    // Writing through a read-only parameter: declare it mut
    FIX_REMOVE_MUT, // A mut parameter that's never written
    FIX_USE_WITH,   // A component parameter that's never used: filter with `with` instead
    FIX_REMOVE_PARAM, // A parameter that's never used and isn't a component's: remove it
    FIX_MUT_LOCAL,  // Writing a read-only local: declare it mut
    FIX_MUT_METHOD, // A read-only method that changes a field or calls a mut method: declare it mut
    FIX_CREATE_FUNCTION,  // A call of an unknown function: declare it, taking the arguments' types
    FIX_CREATE_STRUCT,    // An unknown type where a struct fits: declare one
    FIX_CREATE_COMPONENT, // An unknown type where a component fits: declare one
    FIX_USE_THIS,   // An Entity or LocalEntity parameter: remove it, and use `this`
    FIX_UNWRAP,     // A failable call's or a T?'s value that nothing handles: `!` after it, or `try` before it
    FIX_UNUSED_LOCAL, // A local that's never read, with nothing to offer: it's assigned later, or a for declares it
    FIX_REMOVE_LOCAL, // ...whose value does nothing: remove its declaration
    FIX_KEEP_CALL,    // ...whose value is a call that does something: keep the call, as a statement of its own
    FIX_LOCAL_WORD,   // `local` on a field where it means nothing: remove the word
    FIX_ADD_OUT,      // An argument for an `out` parameter, written without the word: `out` before it
    FIX_REMOVE_OUT,   // `out` before an argument no `out` parameter takes: remove the word
    FIX_DISCARD_OUT,  // A local an `out` argument declares that nothing reads: `out _` instead
    // A return, or a function's end, that leaves an `out` parameter (`param`) of `method` unassigned:
    // `x = default;` before it. At the function's name for its end
    FIX_ASSIGN_OUT,
    // An `out` parameter (`param`) of `method` read before it's assigned: `x = default;` as the function
    // starts, or the parameter as `mut`, with the word gone from its calls
    FIX_ASSIGN_FIRST,
    FIX_ADD_VIRTUAL,  // An override of a declaration (`method`) that isn't marked: `virtual` before it
    FIX_ADD_OVERRIDE, // A declaration (`method`) with the name and parameters of a virtual one in another package: `override` before it
} fix_kind;

typedef struct fix {
    fix_kind kind;
    loc at; // Where the diagnostic points
    const param *param;
    const stmt *local;   // FIX_MUT_LOCAL, and the unused local's
    const decl *method;  // FIX_MUT_METHOD; FIX_UNWRAP: the function `try` would pass the error on from, if it fits
    const expr *call;    // FIX_CREATE_FUNCTION; FIX_UNWRAP: the value to unwrap
    str name;            // FIX_CREATE_STRUCT and FIX_CREATE_COMPONENT
} fix;

program *program_new(void);

// Works out which systems in the tick can run at the same time, and why the
// others wait (fills decl.waits, alongside, their counts and stage). Two systems conflict
// when one writes a component or singleton the other reads or writes, unless
// their entities can never be the same (disjoint archetypes). Conflicting
// systems keep their order in the tick, and [Before]/[After] order them too.
// Needs the archetypes.
void analyze_parallelism(program *prog);

// The bytes of a component or singleton a system's generated code touches, a
// byte each of the value's layout: 1 where it can read (`reads`) or write
// (`writes`) it. A size of 0: all of it, or it can't be said. What the schedule
// compares (codegen.c, schedule_bytes_codegen.inc, which asks what decides the
// generated C: a component's bytes come as whole lanes).
typedef struct data_bytes {
    int size;
    const uint8_t *reads, *writes;
} data_bytes;
// Of its parameter `param`, a component or singleton it reads or takes `mut`
data_bytes system_param_bytes(const program *prog, const decl *sys, int param);
// Of `component`, through the loops over its queries (never written): all of it where its World reaches it too
data_bytes system_query_bytes(const program *prog, const decl *sys, const decl *component);
// Whether the code of a system can change localScale of the Transform it takes, or that can't be said
bool system_writes_scales(const program *prog, const decl *sys);
// Where field `f` of `d` is in its layout; false where that can't be said
bool field_bytes(const decl *d, const struct field *f, int *off, int *size);
// Before the first of those for a program: what they worked out for the last one is gone
void schedule_bytes_reset(void);
// Whether `p` is written as the match's time scale, Time.Scale, in a program that never changes it (program.time_scale)
bool names_unscaled(const program *prog, const param *p);
const expr *got_from_world(const expr *e);
// Whether a per-entity system only gathers into the singletons it takes `mut` (decl.gathers), and puts off what it
// writes through its World: sets the system's gathers, gathers_little, gathers_world and world_kept
void system_gather_check(const program *prog, decl *sys);

// Whether a system's entities are split across threads, a task per chunk of
// them: it runs per entity, and what it changes is its entities' own, in no
// order across them. One system at a time changes the heap, and a singleton is
// everyone's. Its spawns get temporary handles until it's done (purr/jobs.h).
// C is trusted: what it does on several threads at once is the game's to get
// right.
bool system_splits(const decl *sys);
bool system_splits_in_order(const decl *sys);
// ...of which those that change their rows' text, lists or grids, in runs (purr/heap.h, A heap in runs),
// and of those, the ones whose rows queue nothing: their runs are each entity's own, by its identity, not
// shares of the order.
bool system_objects_alone(const decl *sys);
bool system_object_runs(const decl *sys);
uint64_t system_row_cost(const decl *sys); // codegen.c
comp_mask shared_goes_of(const decl *code); // shared_check.inc
void loop_objects(const decl *code, const stmt *loop, decl *found);
bool system_heap_runs(const decl *sys);
bool system_heap_runs_scattered(const decl *sys);
bool system_logs_groups(const decl *sys);

// For a per-entity system written in Purr whose entities don't go across
// threads: the first thing in it that keeps them in order on one, as "it
// changes the singleton Score", and where in the code (line 0 where there's no
// one place). False, with nothing written, for any other system. `quote` wraps
// names, written as code in `from`'s namespace writes them (put_decl_name).
bool system_one_thread(const decl *sys, const char *quote, const decl *from, sb *out, loc *at);

// Whether a system reads through its World or a query a component it also changes
// through a parameter: it runs on one thread, and writes its rows in place, so
// what it reads of the rows it changed is the same on every machine.
const world_use *world_reads_own_writes(const decl *sys);
// Goes through a system's or a handler's code in the order it runs, and gives `test` each loop over a query and each
// function called where it may have changed the copy of `comp` it holds (held_reads.inc)
typedef bool held_rows_test(void *with, struct stmt *loop, const struct decl *called);
void held_rows_after_change(const decl *code, const decl *comp, held_rows_test *test, void *with);
// Whether no call of a system's use through its World is of an entity the system runs for, by what its references say
bool world_use_apart(const world_use *u);
// Whether a read of `component` through the World, anywhere in what `code` reaches, can be of an entity whose
// `component` code it reaches writes through the World: false where it writes none, or only of entities its
// reads' references say they aren't (world_use.read_unwritten)
bool world_reads_what_it_writes(const decl *code, const struct decl *component);

// The components code reads (writes = false) or writes through World or queries:
// "Transform and Health". `quote` wraps names, written as code in `from`'s
// namespace writes them (qualified without one). Returns how many there are.
int world_use_names(const decl *sys, bool writes, const char *quote, const decl *from, sb *out);
// ...and those it reads or writes through its World of the entities its references say they are, 'Entity<T>':
// "Health of entities with Enemy; Body of entities with Tower". How many.
int world_reach_words(const decl *sys, bool writes, const char *quote, const decl *from, sb *out);
// The components its queries bind `previous` (decl.previous_reads), named the same way: how many
int previous_read_names(const decl *sys, const char *quote, const decl *from, sb *out);
// Where all a system reaches of other entities' Transform is what `position` of its own entities reads, the
// Transforms above them (world_use.under_at): "position reads the Transforms of the entities above its own, which
// can be (Hull, Transform)", and `at`, where one of its own is given a parent. False, with nothing written, for
// any other system.
bool position_above_words(const decl *sys, const char *quote, const decl *from, sb *out, loc *at);
// Archetypes, as bits ((MAX_ARCHETYPES + 63) / 64 words), for what is said of them: each as the components it is
// made of with a NULL after it, and one more NULL after the last
const decl *const *archetype_kinds(const program *prog, const uint64_t *bits);

// The loops a statement holds whose steps run at once, on threads: parallel
// loops, and foreach loops over grids that run as one.
int parallel_loops(const stmt *s);

// A grid type's chunk: its cells' size in bytes, and 1 << shift[i] cells
// along axis i (codegen.c).
void grid_shape(const decl *grid, int *cell, int shift[3]);

// Why `sys` waits for `w->on`, like "both write Transform". `quote` wraps names
// ("`" for Markdown).
void describe_wait(const decl *sys, const system_wait *w, const char *quote, sb *out);

// The file whose namespace a declaration's name is in: its own, or for an
// override in place, the file of what it replaced.
static inline const unit *decl_home(const decl *d)
{
    return d->named_in ? d->named_in : d->unit;
}

// A declaration's name as code in `from`'s namespace writes it: short in the
// same namespace, qualified elsewhere, and always qualified without `from`.
void put_decl_name(sb *out, const decl *d, const char *quote, const decl *from);

// The whole tick's schedule as text, for `purrc --schedule`.
// Marked where schedule_mark is on (schedule_text.h), with what the marks are of into `facts` (NULL for none)
void print_schedule(const program *prog, const char *game, sb *facts, sb *out);
// ...and its section on the Transforms prefabs offered: which were kept, and by what (check.c, transform_kept.inc).
void print_transforms_kept(const program *prog, sb *out);
// Whether a value of type `t`, a Prefab or a Prefab<T>, can name prefab `p`: any for a Prefab, one whose root has T
// for a Prefab<T> (check.c)
bool prefab_value_names(const program *prog, type t, const decl *p);
// After it, with a run's measured times (the report `purr run --profile` writes, at `path`): what the systems took
// one after another, the longest chain of waits and the costliest systems. False, having said why, if it can't be read.
bool print_schedule_measured(const program *prog, const char *path, sb *out);
// After it: each parallel loop, what a step of it is reckoned to cost and when its steps go to the threads
void print_parallel_loops(const program *prog, sb *out);

// Plain loops over a query's rows (stmt.row_loop). Whether a system's code runs once a tick, which is whose
// loops are looked at (check.c). Each such loop of a program, in the order written, with its system
// (codegen.c). Why one keeps its rows in order, as words that follow "line N " (`at` is that line's place), or
// NULL for a loop that's compiled both ways, the plain loop and its rows as tasks, with what a step is reckoned
// at in `step`: the one answer code generation, `purr schedule` and the editors go by. After the schedule's
// parallel loops: each of them, "at once from N steps" or "in order:" and why. And for one loop, the same as an
// editor shows it above the loop.
bool runs_once_a_tick(const decl *d);
bool rows_stay_put(const program *prog, const decl *code);
bool rows_function(const decl *d);
void each_row_loop(const program *prog, void (*visit)(const decl *sys, const stmt *loop, void *context), void *context);
const char *row_loop_why(const program *prog, const decl *sys, const stmt *loop, loc *at, uint64_t *step);
void print_row_loops(const program *prog, sb *out);
void row_loop_summary(const program *prog, const decl *sys, const stmt *loop, sb *out);
// What the schedule says of each task a system starts that takes the World, or whose queries the start leaves out:
// "starts Burn: ...", one line a task, the `which`th of them, as `purr schedule` prints it under the system and an
// editor shows it above it. False past the last. `started` gets the task's function.
bool task_start_said(const decl *sys, int which, sb *out, const decl **started);

// What the game declares, file by file, as JSON (outline.c), for `purrc --outline` and purr unity's outline.json.
struct shared_api;
struct shared_text;
// `api`: the declarations as a language of the host's has them, whose names of them are said too (shared_api.h), or
// NULL. `texts`: the `text_count` files the host's languages are told them by.
// What a Unity project's C# calls of the .purr files, as members of the outline's JSON (print_outline's `helpers`): the
// C# of their functions, and the commands with what each is a method of
void print_unity_helpers(const program *prog, sb *out);
void print_outline(const program *prog, sb *out, bool bindings, const char *helpers, struct shared_api *api, const struct shared_text *texts,
                   int text_count);
// What the game's code does with the local fields of the match's components and singletons, as JSON (outline.c):
// each one some code reads or writes, with the files that do. For `purrc --local-uses` and purr unity's
// local-uses.json.
void print_local_uses(const program *prog, sb *out);
// A declaration's doc, as the outline has it: the `//` lines above `at` (or, `trailing`, a comment after it on its line).
// NULL for none.
const char *outline_doc(const source *src, loc at, bool trailing);
// A field's or an enum member's own, which isn't `d`'s where all of it is on one line
const char *outline_member_doc(const decl *d, loc at);

// Parses one file into `prog`. Without `recover`, stops at the first syntax
// error and returns false. With it, reports every syntax error it finds and
// keeps what it could read, skipping a broken statement or declaration: for
// editors, which need structure while code is half typed.
bool parse_file(program *prog, const source *src, token *toks, bool recover);
// Batch compilation owns the lexer buffer and can compact the authored prefab syntax.
bool parse_batch_file(program *prog, const source *src);
decl *parse_generic_instance(const decl *generic);
decl *parse_generic_struct_instance(const decl *generic);
// --scene's text as one expression (Battle { side = 50 }), or NULL with the error said
expr *parse_expression_text(program *prog, token *toks);
// A .tweaks file's entries: `Name = value;`, each its qualified name, where it is, its value and that value's text
typedef struct tweak_entry {
    str name;
    loc at;
    expr *value;
    str text;
} tweak_entry;
typedef VEC(tweak_entry) tweak_entries;
bool parse_tweaks_file(program *prog, token *toks, tweak_entries *out);

// Whether the attributes starting at toks[i] (a '[') belong to a field: after
// the last ']' come a type name and a field name. Otherwise they belong to a
// declaration. For recovery, which takes a '[' at column 1 as a declaration.
bool attributes_before_field(const token *toks, int i);
bool check(program *prog);
// The type a name means in the file or the namespace block `from` (NULL: outside any), as it's looked up there: `Row`,
// `Combat.Row`. NULL for none, or two
decl *type_named(const program *prog, const unit *from, str name);
bool takes_owner(const program *prog, comp_mask mask); // Whether an entity of `mask` takes the Owner given to one above it

// A bool known from a checked expression: constants, integer and bool
// comparisons, and their conditional and short-circuit expressions. Shared
// by compile-time choices and control-flow checks; no game code is run.
bool fold_bool(const expr *e, bool *out);

// Definite assignment, as C#'s, for what starts unassigned: a function's or
// method's `out` parameters, which its code assigns before it reads them and
// on every path that returns, and the locals `out` arguments declare, which
// are only read where the call that makes them has run (assigned.c). `code`
// is the function or method whose body it is, or NULL for other code.
void check_assigned(program *prog, const decl *code, const stmt *body);
int switch_choice(const expr *e); // A constant switch's selected arm, or -1 for a runtime selector

// A field's key in JSON: what its [Json("key")] says, as written between the quotes, or its name.
str json_field_key(const field *f);
const attribute *input_reads(const field *f); // [Reads("...")], NULL for none

// What the numbers of a front end's assets, scenes and objects stand for (numberings.c)
typedef struct numbered_thing {
    int number, declared;   // `declared`: how many were before it
    const decl *scene;      // Its own, or NULL
    str key, name;
    const attribute *parts; // The [Numbered] whose values from the fourth on are its parts' keys and names, or NULL
} numbered_thing;

typedef struct numbering {
    str name;
    int of;       // Of parts: which of the list numbers their things. Of things: -1
    int64_t step; // ...and what a thing's number counts for in a part's, 0 for nothing. Of things: -1
    bool kept;    // Of things: a number is a thing's for good
    VEC(numbered_thing) things;
} numbering;

typedef VEC(numbering) numbering_list;

void check_numbered_attribute(const attribute *a);
void check_number_attribute(const decl *d, const field *f, const attribute *a);
numbering_list numberings_of(const program *prog, decl *const *types, int count); // Those the types' fields name
int field_numbering(const numbering_list *all, const field *f); // Which its [Number] names, or -1
// `h` and what every number stands for that could be another thing's in another build
uint64_t numberings_hash(const numbering_list *all, uint64_t h);
