#pragma once

#include <stdbool.h>
#include <stdint.h>

// A game's data layout, for hot reloading under `purr run` (see purr/host.h):
// its types, and where each world keeps what, by name. With it, a world can be
// carried over to a build of the game whose layout changed. purrc only writes
// it when asked (codegen_options.layout), so games purr builds don't have it.

// How a field carries over to a field of the same name.
typedef enum purr_layout_kind {
    PURR_LAYOUT_PLAIN,  // As it is, to a field of the same type
    PURR_LAYOUT_INT,    // int and int vectors (`dim` numbers): also to floats and longs, as ints convert
    PURR_LAYOUT_FLOAT,  // float and float vectors
    PURR_LAYOUT_LONG,   // long (`dim` 1): also to floats
    PURR_LAYOUT_ENUM,   // An enum's member (`decl`), by its name; an int's that names its kinds, `[Kind("Hunt")]`, the same
    PURR_LAYOUT_STRUCT, // Another type (`decl`), field by field
    PURR_LAYOUT_BYTE,   // byte (`dim` 1): also to ints, longs and floats
    PURR_LAYOUT_DOUBLE, // double and double vectors; byte/int/long/float widen into these
    PURR_LAYOUT_FLAGS,  // A flags enum's value (`decl`, an enum): each member it has, by its name
    // What holds many of a type: each element as a field of that type carries over. `decl` is the type past
    // `type_count` that says what one is (purr_layout, below). A field of a build before these were said is
    // PURR_LAYOUT_PLAIN: its bytes as they are
    PURR_LAYOUT_LIST,  // List<T>
    PURR_LAYOUT_ARRAY, // T[N] (`dim`: N), side by side in the field
    PURR_LAYOUT_MAP,   // Map<K, V> and Set<K>: an entry's key and value
    PURR_LAYOUT_GRID,  // Grid2<T> and Grid3<T> (`dim`: its axes, and above them how its chunks are cut: PURR_LAYOUT_CELLS)
    // An object the match keeps once, however many places name it (purr/store.h): its number there, 0 for none. `decl`
    // is the type past `type_count` that says what one has: a class's fields, or for a list, a map or another value
    // kept so, that as its one field. `dim`: 1 where the place always has an object, so a new one is made for it
    // (PURR_LAYOUT_ALWAYS), and above that bit what the place says of a collection's numbers (purr_layout_numbered_in)
    PURR_LAYOUT_OBJECT,
} purr_layout_kind;

#define PURR_LAYOUT_ALWAYS 1u

// A grid's `dim`: its axes in the low byte, then a byte each for the cells along a chunk's x, y and z, as powers of two
// (purr_grid_shape)
#define PURR_LAYOUT_CELLS(dims, x, y, z) ((uint32_t)(dims) | (uint32_t)(x) << 8 | (uint32_t)(y) << 16 | (uint32_t)(z) << 24)

typedef struct purr_layout_field {
    const char *name;
    const char *type; // Its type's name
    uint32_t kind;    // purr_layout_kind
    uint32_t dim;     // Numeric kinds: how many numbers
    int32_t decl;     // PURR_LAYOUT_STRUCT, LIST, ARRAY, MAP, GRID and OBJECT: a type; PURR_LAYOUT_ENUM and FLAGS: an enum;
                      // PURR_LAYOUT_INT: what its numbers stand for (purr_layout.numberings), or -1 for a plain number
    uint32_t offset;
    uint32_t size;
    // A component's or singleton's field that holds text, lists, maps, sets
    // or grids: the id of the heap they're in (purr/heap.h, A world's heaps),
    // 0 for the world's own. Its handles say that id, so the field only
    // carries over to a build where it's the same.
    uint32_t heap;
    // The engine's own (a command's sequence, a ghost's, a scene's audience): carried over like any other, and in no
    // tool, which neither shows nor changes it (purr/inspect.h)
    bool hidden;
} purr_layout_field;

// A component, singleton, input or struct.
typedef struct purr_layout_type {
    const char *name;
    uint32_t size;
    bool scene; // A scene's component: its entity is the scene
    uint32_t field_count;
    const purr_layout_field *fields;
    void (*defaults)(void *value); // A value with every field's declared default; text and lists empty
} purr_layout_type;

typedef struct purr_layout_member {
    const char *name;
    int32_t value;
} purr_layout_member;

typedef struct purr_layout_enum {
    const char *name;
    uint32_t member_count;
    uint32_t width; // A value's bytes: 1, 2 or 4; 0 in a checkpoint kept before this was said
    const purr_layout_member *members;
} purr_layout_enum;

// Where a singleton is in its world's struct, or which column of an
// archetype a component's lanes start at (purr_lane_width bytes of it in each).
typedef struct purr_layout_place {
    int32_t type;
    uint32_t offset;
    // In an archetype: a sparse component, kept as a presence byte at `offset`
    // (1 while the row has it) and its lanes after it, rather than in an
    // archetype of its own.
    bool sparse;
} purr_layout_place;

#define PURR_LAYOUT_STORE 1u // The `offset` of one of a world's `attached` that is a store of objects

// An archetype's columns (purr/table.h): the entity, the scene each is in
// (`scenes`), then its components' lanes (after a presence byte, for a sparse one).
typedef struct purr_layout_archetype {
    bool scenes;
    uint32_t component_count;
    const purr_layout_place *components; // Their columns, in order
} purr_layout_archetype;

// A world's table of tasks (purr/table.h, one column): those of an async
// function or handler, named with a fingerprint of its code and its frame's
// layout, so a waiting task only carries over to a build where both are the
// same.
typedef struct purr_layout_tasks {
    const char *name;
    uint32_t size; // A row's
} purr_layout_tasks;

// For a value's defaults, whose objects are in stores of their own, gone once it's back: takes those it names, and what they
// name. `read`: field `field` of object `id` there, in the `store`th of the world's stores, or NULL
typedef const void *(*purr_layout_read)(uint32_t store, uint32_t id, uint32_t field);
typedef void (*purr_layout_take)(void *context, purr_layout_read read);
typedef void (*purr_layout_made)(void *value, purr_layout_take take, void *context); // Makes a type's defaults whole

// Only the live destination knows how to walk its heap. Files carry just the archetype numbers.
typedef struct purr_layout_binding {
    const uint32_t *archetype_numbers;
    // Lets go of what nothing in a world's packed bytes names: its objects, then its heaps' blocks, whose bytes start
    // at `heap_at`
    bool (*reclaim)(uint8_t *bytes, uint32_t *size, uint32_t heap_at);
    // What makes its lists, maps and grids again where their elements changed (purr/carry.h), in this build's own
    // engine; and by type past `type_count`, a map's purr_map_kind and a grid's purr_grid_shape. NULL: it has none
    const struct purr_carry_api *carry;
    const void *const *ways;
    // By type, those whose defaults have objects: `defaults`, and with those too, once `take` has them
    const purr_layout_made *whole;
} purr_layout_binding;

// The match (purr_world) or the local world (purr_local), as its bytes are
// (purr_world_pack): its struct with the storage zeroed, then (the local
// world of a game with commands: `outbox`) the commands waiting, its entity
// table, its archetypes' tables in this order, its queue, its tables of tasks
// in this order, its tables of local fields in this order, its residents'
// canonical bytes in this order, its stores of objects in this order
// (purr_objects_pack), and its heap.
typedef struct purr_layout_world {
    uint32_t size; // Of its struct
    uint32_t singleton_count;
    const purr_layout_place *singletons;
    uint32_t archetype_count;
    const purr_layout_archetype *archetypes;
    int32_t input;         // The match: the input's type, or -1
    uint32_t inputs;       // ...its players' and the server's inputs, in the struct,
    uint32_t previous;     // ...and last tick's
    uint32_t input_count;
    bool heap;             // It has a heap
    uint32_t task_count;
    const purr_layout_tasks *tasks;
    uint32_t task_order;   // With tasks: where its struct counts the tasks started so far
    uint32_t frames;       // With tasks, the local world: where it counts its frames, which its tasks wait for
    // The local world: what it keeps for the match's entities, the local
    // fields of the match's components (purr/attached.h). Each is a table of
    // two columns: the entity, and a value of the place's type, "<Component>
    // local", which carries over by that name.
    // Then either world's stores of objects (purr/store.h), each the type past `type_count` that says what one has, with
    // PURR_LAYOUT_STORE for its `offset`.
    uint32_t attached_count;
    const purr_layout_place *attached;
    // The match: its singletons' Resident fields (purr/resident.h), in the order
    // their canonical bytes come after the tables of local fields, each named
    // "Namespace.Singleton.field", which carries over by that name.
    uint32_t resident_count;
    const char *const *residents;
    uint32_t identity_clock; // Match's uint64 logical Entity clock offset; 0 for local/handwritten worlds without one.
    uint32_t lifecycle_occurrences; // Clock-local uint64 occurrence counters, one per public player identity, whose top bit stays: they were in the match before.
    uint32_t lifecycle_count;
    uint32_t main_occurrence; // Clock-local uint64 occurrence of implicit Main roots, whose top bit says a player's counter isn't 0; 0 when absent.
    // The local world of a game with commands: the commands waiting to be sent are in its bytes right after its
    // struct, before its entity table (purr_local_pack): how many, then each one's channel, size and bytes, all
    // varints but the bytes. They're a build's own wire values, so a world carried to another layout has none
    // (purr/migrate.h).
    bool outbox;
    // Each of `archetypes`' number among the game's, which its entities' locations name: the match's and the local
    // world's archetypes are numbered together, in the game's order, so a world's need not be 0, 1, 2... NULL: their
    // places in `archetypes` (a layout read back from bytes, which only says what a world was)
    bool bound; // In the padding after outbox in an older layout. Always false in packed data.
    union {
        const uint32_t *archetype_numbers;
        const purr_layout_binding *binding;
    };
} purr_layout_world;

// An entity of a prefab or a scene whose Transform is its Unity GameObject's own (`offered` in the prefab's text),
// by name: "Prefab.Child", or "local Prefab.Child" for the local world's. A build makes it with the Transform only
// where its code can reach it. `kept`: some Spawn of its prefab makes it with one; `dropped`: some Spawn makes it
// without. A world carries over to a build that makes every such entity of both builds as the old one could have:
// nothing in a world says which prefab's entity one is, so one made without can't be given its Transform back, and
// one made with it has nowhere to go where the new build makes none like it.
typedef struct purr_layout_offered {
    const char *name;
    bool kept;
    bool dropped;
} purr_layout_offered;

// What the numbers a build gives its assets, its scenes and what is in them stand for, where a world keeps such numbers: they
// are places in a list, so one asset more or less gives those after it others, and a world is carried over by the keys
// instead. A key is what a thing keeps from build to build (an asset's GUID or path), and its name is what a message says.
typedef struct purr_layout_numbered {
    int32_t number;
    int32_t type;     // A scene's own type, or -1: its entities carry over by the key too, whatever the build names it
    const char *keys; // Its "key\tname", then those of its parts from part 0 on, each after a line break
} purr_layout_numbered;

typedef struct purr_layout_numbering {
    const char *name; // "SceneLoads"; two builds' numberings of a name are the same one's
    // Of parts, not things: the numbering of the things whose they are, or -1. A part's number is `step` times its thing's
    // and its place in it. 0: its place alone, in the thing the int field right before the part's has the number of
    int32_t of;
    uint32_t step;
    // Its numbers are made of the keys (a hash of a node's path), not places in a list: one that's gone is no other's, and a
    // field that has it keeps it
    bool kept;
    uint32_t count;
    const purr_layout_numbered *items; // In the order of their numbers
} purr_layout_numbering;

typedef struct purr_layout {
    uint32_t type_count;
    // Past `type_count`, for carrying over alone, one for each kind of list, array, map, set and grid its fields hold:
    // what an element takes and has, as one field `item`, or a map's entry's `key` and `value`; then one for each kind
    // of object a world keeps in a store. No tool that goes through the game's types meets them;
    // purr_layout_types_all counts them, by the fields and the worlds' stores that name them
    const purr_layout_type *types;
    uint32_t enum_count;
    const purr_layout_enum *enums;
    purr_layout_world match;
    purr_layout_world local;
    // The entities prefabs offer a Transform, in the order of their names' bytes, each once: none in a game that
    // has none, or that keeps every one whatever its code reaches
    uint32_t offered_count;
    const purr_layout_offered *offered;
    // What its fields' numbers stand for. Read their count with purr_layout_numberings: a packed layout of a build made before
    // these were said ends above
    uint32_t numbering_count;
    const purr_layout_numbering *numberings;
} purr_layout;

// How many `numberings` it has. A packed layout is its struct and right after it its types, so one without them is one whose
// types begin where they would be.
static inline uint32_t purr_layout_numberings(const purr_layout *l)
{
    const uintptr_t at = (uintptr_t)l, types = (uintptr_t)l->types;
    return !types || (types > at && types - at < sizeof *l) ? 0u : l->numbering_count;
}

// Of a place that names a collection the match keeps as an object, whose ints stand for things (purr_layout_numbering): the
// type past `type_count` that says what one of its elements is there, as such a list in a plain field has for `decl`; or
// -1. Every collection of one type is an object of one type, so what its numbers are is in each place that names it.
static inline int32_t purr_layout_numbered_in(const purr_layout_field *f)
{
    return f->kind == PURR_LAYOUT_OBJECT ? (int32_t)(f->dim >> 1) - 1 : -1;
}

// How many types `types` has, those past `type_count` too.
static inline uint32_t purr_layout_types_all(const purr_layout *l)
{
    uint32_t n = l->type_count;
    for (int k = 0; k < 2; k++) {
        const purr_layout_world *w = k ? &l->local : &l->match;
        for (uint32_t i = 0; i < w->attached_count; i++) {
            if (w->attached[i].type >= 0 && (uint32_t)w->attached[i].type >= n) n = (uint32_t)w->attached[i].type + 1u;
        }
    }
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t k = 0; k < l->types[i].field_count; k++) {
            const purr_layout_field *f = &l->types[i].fields[k];
            if (f->kind >= PURR_LAYOUT_LIST && f->decl >= 0 && (uint32_t)f->decl >= n) n = (uint32_t)f->decl + 1u;
            if (purr_layout_numbered_in(f) >= (int32_t)n) n = (uint32_t)purr_layout_numbered_in(f) + 1u;
        }
    }
    return n;
}
