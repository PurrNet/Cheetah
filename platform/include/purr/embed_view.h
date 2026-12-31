#pragma once

// Shared zero-copy view-packet reader, schema parser, frame row-diff iterator,
// and command payload encoder for native hosts (Godot, Unreal, C/C++/Rust)
// driving purr/embed.h.
//
// Design contracts:
// - Engine-agnostic C17; no host SDK dependencies.
// - Zero heap allocations per frame in steady state: purr_view_packet is stack
//   allocated and borrows packet bytes directly; purr_view_diff and
//   purr_view_command_builder reuse internal buffers across frames.
// - Memory safe on untrusted/truncated/malformed packets and schemas: every
//   header, count, offset, stride, and handle is bounds-checked before reading.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "purr/color.h"
#include "purr/embed_game.h"
#include "purr/math.h"

#ifdef __cplusplus
extern "C" {
#endif

// Packet, entity, and event flag masks (purr/embed_game.h).
enum {
    PURR_VIEW_PACKET_IN_MATCH = 1u,

    PURR_VIEW_ENTITY_OWNED_BY_ME = 1u,
    PURR_VIEW_ENTITY_OWNED = 2u,
    PURR_VIEW_ENTITY_LOCAL = PURR_PACKET_LOCAL_ENTITY, // 4u

    PURR_VIEW_EVENT_PREDICTED = 1u,
    PURR_VIEW_EVENT_VERIFIED = 2u,
    PURR_VIEW_EVENT_AGAIN = PURR_PACKET_EVENT_AGAIN, // 4u, beside one of those: purr_embed_hear_again asked for it
};

// ---------------------------------------------------------------------------
// Schema (parsed once per build/layout from purr_embed_schema JSON)

typedef enum purr_view_type_kind {
    PURR_VIEW_TYPE_STRUCT = 0,
    PURR_VIEW_TYPE_COMPONENT = 1,
    PURR_VIEW_TYPE_SINGLETON = 2,
    PURR_VIEW_TYPE_LOCAL = 3,
    PURR_VIEW_TYPE_PLACEMENT = 4,
    PURR_VIEW_TYPE_COMMAND = 5,
    PURR_VIEW_TYPE_EVENT = 6,
    PURR_VIEW_TYPE_WORK = 7, // A worker's inputs or its result (the schema's "workers")
} purr_view_type_kind;

typedef enum purr_view_field_kind {
    PURR_VIEW_FIELD_PLAIN = 0,
    PURR_VIEW_FIELD_INT = 1,
    PURR_VIEW_FIELD_FLOAT = 2,
    PURR_VIEW_FIELD_LONG = 3,
    PURR_VIEW_FIELD_DOUBLE = 4,
    PURR_VIEW_FIELD_BYTE = 5,
    PURR_VIEW_FIELD_BOOL = 6,
    PURR_VIEW_FIELD_ENUM = 7,
    PURR_VIEW_FIELD_STRUCT = 8,
    PURR_VIEW_FIELD_TEXT = 9,
    PURR_VIEW_FIELD_LIST = 10,
    PURR_VIEW_FIELD_MAP = 11,
    PURR_VIEW_FIELD_GRID = 12,
    PURR_VIEW_FIELD_ENTITY = 13,
} purr_view_field_kind;

// What a value is, whatever holds it: a field, a list's item, a map's key (purr_embed_shape, purr/embed_game.h, which
// says how each kind's bytes are). Read by it, never by its type's name.
typedef struct purr_view_shape {
    purr_shape_kind kind;
    uint32_t dim;          // A number's or a vector's lanes, a matrix's columns, a grid's axes; 0 for what has none
    uint32_t size;         // One value's bytes
    uint32_t count;        // An array's items
    int32_t ref;           // A struct's and a `T?`'s type id, an enum's id, else -1
    bool handles;          // A value has handles of the packet's STRINGS in it, so its bytes alone don't say what it is
    bool nests;            // ...and the entry a text, list, map, set or grid has there holds more of them
    const char *type_name; // "Map<string, List<int>>": to say it to somebody
    const struct purr_view_shape *item;  // Of a list, set, grid or array, a map's keys, the value of a `T?`
    const struct purr_view_shape *value; // A map's values
} purr_view_shape;

typedef struct purr_view_field {
    const char *name;
    const char *type_name; // As the layout has it: what a value is, `shape` says
    purr_view_field_kind kind;
    uint32_t dim;          // Vector lane count (1 for scalars, 2..4 for vectors)
    int32_t ref;           // Struct type id, enum id, or list element type id (-1 if none/primitive)
    uint32_t offset;       // Byte offset within the enclosing type
    uint32_t size;         // Field size in bytes
    uint32_t element_size; // List element byte size (0 for non-lists)
    const purr_view_shape *shape; // Never NULL, and of the field's size
    bool accumulate;       // An input's: each set adds to it until a tick takes it ([Accumulate])
} purr_view_field;

typedef struct purr_view_type {
    uint32_t id;             // Index in schema->types (packet section type & command type)
    const char *name;
    purr_view_type_kind kind;
    uint32_t size;           // Stride / byte size of one value
    int32_t local_type;      // Companion local-fields type id, or -1
    int32_t of_type;         // For PLACEMENT: the component type id it places, or -1
    int32_t owner_type;      // For LOCAL: the component/singleton type id that owns it, or -1
    bool is_scene;           // True for a scene tag component
    bool per_entity;         // True for component, placement, or component's local-fields type
    bool has_strings;        // True if this type (or a nested struct) holds STRINGS handles
    const uint8_t *defaults; // Decoded declared default bytes (defaults_size bytes), or NULL
    uint32_t defaults_size;
    uint32_t field_count;
    const purr_view_field *fields;
} purr_view_type;

typedef struct purr_view_enum_member {
    const char *name;
    int32_t value;
} purr_view_enum_member;

typedef struct purr_view_enum {
    uint32_t id;
    const char *name;
    uint32_t size; // A value's bytes, as a map's key or value has it: 1, 2 or 4
    uint32_t member_count;
    const purr_view_enum_member *members;
} purr_view_enum;

typedef struct purr_view_named {
    const char *name;
    uint32_t type_id;
    bool dev, owned;
    int32_t target; // Only for dev commands, as purr_dev_command.
} purr_view_named;

// A worker another program starts (the schema's "workers"; purr/embed.h, purr_embed_work). Its place in
// schema->workers is the number purr_embed_work takes.
typedef struct purr_view_worker {
    const char *name;
    int32_t inputs; // The type of its inputs (kind WORK: its parameters, by their names), or -1 for one that takes nothing
    int32_t result; // The type of its result (kind WORK: its one field, `value`), or -1 for one that returns nothing
} purr_view_worker;

typedef struct purr_view_schema {
    uint32_t abi;
    uint64_t hash;
    uint64_t types_hash;
    const char *game;
    uint32_t tick_rate;

    uint32_t type_count;
    const purr_view_type *types;

    uint32_t shape_count;
    const purr_view_shape *shapes; // What a shape holds comes before it

    uint32_t enum_count;
    const purr_view_enum *enums;

    uint32_t component_count;
    const uint32_t *components;

    uint32_t singleton_count;
    const uint32_t *singletons;

    uint32_t command_count;
    const purr_view_named *commands;

    uint32_t event_count;
    const purr_view_named *events;

    uint32_t prefab_count;
    const char *const *prefabs;

    uint32_t scene_count;
    const char *const *scenes;

    uint32_t worker_count;
    const purr_view_worker *workers;

    int32_t input; // The type of what a player sends, or -1 for a game with none: its input, or a type of purr's own that
                   // holds each of its several
    uint32_t input_count;
    const uint32_t *inputs; // ...and those a program sets with purr_embed_local_value, each on its own: `input`, or the several

    void *internal_;
} purr_view_schema;

// Parses purr_embed_schema JSON into indexed descriptors. Returns NULL on error
// and writes a human-readable message into `error` (if non-NULL).
purr_view_schema *purr_view_schema_parse(const char *json, size_t size, char *error, size_t error_size);
void purr_view_schema_free(purr_view_schema *schema);

// O(1) lookups by type id or name. find_type prefers non-placement types when a
// component and its local placement share the same name.
const purr_view_type *purr_view_schema_type(const purr_view_schema *schema, uint32_t type_id);
const purr_view_type *purr_view_schema_find_type(const purr_view_schema *schema, const char *name);
const purr_view_type *purr_view_schema_find_type_kind(const purr_view_schema *schema, const char *name,
                                                      purr_view_type_kind kind);
const purr_view_type *purr_view_schema_find_command(const purr_view_schema *schema, const char *name);
const purr_view_type *purr_view_schema_find_event(const purr_view_schema *schema, const char *name);
// The input `name` names, of those a program sets
const purr_view_type *purr_view_schema_find_input(const purr_view_schema *schema, const char *name);
// ...and the names of them all, "Move, Aim", in `out`: how many there are. Without `made`, one an engine's build made
uint32_t purr_view_schema_input_names(const purr_view_schema *schema, const char *made, char *out, size_t size);
// A worker's place in schema->workers by its name, or -1 for none of that name
int32_t purr_view_schema_find_worker(const purr_view_schema *schema, const char *name);
const purr_view_enum *purr_view_schema_enum(const purr_view_schema *schema, uint32_t enum_id);
const purr_view_enum *purr_view_schema_find_enum(const purr_view_schema *schema, const char *name);
int32_t purr_view_schema_find_prefab(const purr_view_schema *schema, const char *name);
int32_t purr_view_schema_find_scene(const purr_view_schema *schema, const char *name);

// Field & enum member helpers.
const purr_view_field *purr_view_type_find_field(const purr_view_type *type, const char *name, uint32_t *out_index);
bool purr_view_enum_value(const purr_view_enum *en, const char *member_name, int32_t *out_value);
const char *purr_view_enum_name(const purr_view_enum *en, int32_t value);

// ---------------------------------------------------------------------------
// Zero-copy view packet reader

typedef struct purr_view_entity {
    uint64_t birth;
    uint64_t lineage;
    uint32_t flags;  // PURR_VIEW_ENTITY_*
    uint32_t prefab; // Schema prefab index, or PURR_PACKET_NONE
    uint32_t parent; // Parent row index in the packet, or PURR_PACKET_NONE
    uint32_t row;    // Row index in the packet (0..entity_count-1)
} purr_view_entity;

typedef struct purr_view_section {
    purr_packet_kind kind;
    uint32_t type_id;
    uint32_t count;
    uint32_t stride;
    uint32_t bytes;
    uint32_t entity_count; // Owning packet's entity_count for row bounds checks
    uint32_t stamp;        // The same as in a packet of the same writer before: the same bytes. 0: nothing is said
    const uint8_t *rows;   // count u32 row indices (COMPONENT / COMPONENT_LOCAL), else NULL
    const uint8_t *values; // Value bytes (or section body for STRINGS / EVENTS)
} purr_view_section;

typedef struct purr_view_event {
    uint32_t type_id;
    uint32_t flags;        // PURR_VIEW_EVENT_PREDICTED | PURR_VIEW_EVENT_VERIFIED | PURR_VIEW_EVENT_AGAIN
    uint32_t tick;
    uint64_t target_birth;
    uint64_t target_lineage;
    uint32_t target_row;   // Entity row index in this packet, or PURR_PACKET_NONE
    const uint8_t *value;  // Event value bytes (zero-copy into packet)
    uint32_t value_size;
} purr_view_event;

typedef struct purr_view_bytes {
    const uint8_t *data;
    uint32_t size;
} purr_view_bytes;

typedef struct purr_view_str {
    const char *data; // UTF-8 bytes (not NUL-terminated; zero-copy into packet)
    uint32_t size;
} purr_view_str;

typedef struct purr_view_list {
    const uint8_t *data; // Contiguous elements side by side (zero-copy into packet)
    uint32_t count;
    uint32_t element_size;
} purr_view_list;

typedef struct purr_view_packet {
    const uint8_t *bytes;
    uint32_t size;
    uint64_t game_hash;
    uint32_t flags;        // PURR_VIEW_PACKET_*
    bool in_match;
    uint32_t tick;
    uint32_t verified_tick;
    float alpha;
    uint32_t entity_count;
    uint32_t section_count;
    uint32_t sections_offset;
    bool has_strings;
    uint32_t strings_body;
    uint32_t strings_count;
    uint32_t strings_bytes;
    bool has_events;
    uint32_t events_body;
    uint32_t events_count;
    uint32_t events_bytes;
} purr_view_packet;

// Validates header, magic, version, entity table, and all section/event/string
// bounds without allocating. `bytes` must stay alive while `pkt` is read.
bool purr_view_packet_open(purr_view_packet *pkt, const uint8_t *bytes, uint32_t size, char *error, size_t error_size);

// Entity table accessors.
bool purr_view_packet_entity(const purr_view_packet *pkt, uint32_t row, purr_view_entity *out);
// Sets bit `type_id` in `bits` (for type_id < word_count * 64) for every
// COMPONENT section that contains `row`. Clears `bits` first.
void purr_view_packet_entity_component_mask(const purr_view_packet *pkt, uint32_t row, uint64_t *bits,
                                            uint32_t word_count);

// Section iteration and typed section lookup.
typedef struct purr_view_section_iter {
    const purr_view_packet *pkt;
    uint32_t index;
    uint32_t offset;
} purr_view_section_iter;

void purr_view_section_iter_begin(purr_view_section_iter *it, const purr_view_packet *pkt);
bool purr_view_section_iter_next(purr_view_section_iter *it, purr_view_section *out);

bool purr_view_packet_find_section(const purr_view_packet *pkt, purr_packet_kind kind, uint32_t type_id,
                                   purr_view_section *out);
bool purr_view_packet_component(const purr_view_packet *pkt, uint32_t type_id, purr_view_section *out);
bool purr_view_packet_component_local(const purr_view_packet *pkt, uint32_t type_id, purr_view_section *out);
bool purr_view_packet_singleton(const purr_view_packet *pkt, uint32_t type_id, purr_view_section *out);
bool purr_view_packet_singleton_local(const purr_view_packet *pkt, uint32_t type_id, purr_view_section *out);
bool purr_view_packet_strings(const purr_view_packet *pkt, purr_view_section *out);
bool purr_view_packet_events(const purr_view_packet *pkt, purr_view_section *out);

// Component/singleton row helpers.
bool purr_view_section_row(const purr_view_section *sec, uint32_t row_index, uint32_t *out_entity_row,
                           const uint8_t **out_value);
const uint8_t *purr_view_section_value_for_entity(const purr_view_section *sec, uint32_t entity_row);
const uint8_t *purr_view_section_singleton_value(const purr_view_section *sec, uint32_t *out_size);

// Event iteration (zero-copy, in heard order).
typedef struct purr_view_event_iter {
    const purr_view_packet *pkt;
    uint32_t index;
    uint32_t offset;
} purr_view_event_iter;

void purr_view_event_iter_begin(purr_view_event_iter *it, const purr_view_packet *pkt);
bool purr_view_event_iter_next(purr_view_event_iter *it, purr_view_event *out);

// STRINGS section entry accessors (handle 0 = empty; 1..count = entry index + 1).
bool purr_view_packet_string_entry(const purr_view_packet *pkt, uint32_t handle, purr_view_bytes *out);
bool purr_view_read_string(const purr_view_packet *pkt, const uint8_t *value, uint32_t value_size, uint32_t offset,
                           purr_view_str *out);
bool purr_view_read_list(const purr_view_packet *pkt, const uint8_t *value, uint32_t value_size, uint32_t offset,
                         uint32_t element_size, purr_view_list *out);
bool purr_view_read_field_string(const purr_view_packet *pkt, const uint8_t *value, uint32_t value_size,
                                 const purr_view_field *field, purr_view_str *out);
bool purr_view_read_field_list(const purr_view_packet *pkt, const uint8_t *value, uint32_t value_size,
                               const purr_view_field *field, purr_view_list *out);

static inline const uint8_t *purr_view_list_at(const purr_view_list *list, const uint32_t index)
{
    if (!list || !list->data || index >= list->count) return NULL;
    return list->data + (size_t)index * list->element_size;
}

// ---------------------------------------------------------------------------
// Bounds-checked, alignment-safe typed value readers

static inline bool purr_view_read_bytes_(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                         void *out, const uint32_t n)
{
    if (!value || !out || offset > value_size || n > value_size - offset) return false;
    memcpy(out, value + offset, n);
    return true;
}

static inline bool purr_view_read_bool(const uint8_t *value, const uint32_t value_size, const uint32_t offset, bool *out)
{
    uint8_t b = 0;
    if (!out || !purr_view_read_bytes_(value, value_size, offset, &b, 1u)) return false;
    *out = b != 0u;
    return true;
}

static inline bool purr_view_read_u8(const uint8_t *value, const uint32_t value_size, const uint32_t offset, uint8_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 1u);
}

static inline bool purr_view_read_i8(const uint8_t *value, const uint32_t value_size, const uint32_t offset, int8_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 1u);
}

static inline bool purr_view_read_i16(const uint8_t *value, const uint32_t value_size, const uint32_t offset, int16_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 2u);
}

static inline bool purr_view_read_u16(const uint8_t *value, const uint32_t value_size, const uint32_t offset, uint16_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 2u);
}

static inline bool purr_view_read_i32(const uint8_t *value, const uint32_t value_size, const uint32_t offset, int32_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 4u);
}

static inline bool purr_view_read_u32(const uint8_t *value, const uint32_t value_size, const uint32_t offset, uint32_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 4u);
}

static inline bool purr_view_read_i64(const uint8_t *value, const uint32_t value_size, const uint32_t offset, int64_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 8u);
}

static inline bool purr_view_read_u64(const uint8_t *value, const uint32_t value_size, const uint32_t offset, uint64_t *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 8u);
}

static inline bool purr_view_read_f32(const uint8_t *value, const uint32_t value_size, const uint32_t offset, float *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 4u);
}

static inline bool purr_view_read_f64(const uint8_t *value, const uint32_t value_size, const uint32_t offset, double *out)
{
    return purr_view_read_bytes_(value, value_size, offset, out, 8u);
}

static inline bool purr_view_read_float2(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                         purr_float2 *out)
{
    float v[2];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 8u)) return false;
    *out = (purr_float2){v[0], v[1]};
    return true;
}

static inline bool purr_view_read_float3(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                         purr_float3 *out)
{
    float v[3];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 12u)) return false;
    *out = (purr_float3){v[0], v[1], v[2]};
    return true;
}

static inline bool purr_view_read_float4(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                         purr_float4 *out)
{
    float v[4];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 16u)) return false;
    *out = (purr_float4){v[0], v[1], v[2], v[3]};
    return true;
}

static inline bool purr_view_read_quaternion(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                             purr_quaternion *out)
{
    float v[4];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 16u)) return false;
    *out = (purr_quaternion){{v[0], v[1], v[2], v[3]}};
    return true;
}

static inline bool purr_view_read_int2(const uint8_t *value, const uint32_t value_size, const uint32_t offset, purr_int2 *out)
{
    int32_t v[2];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 8u)) return false;
    *out = (purr_int2){v[0], v[1]};
    return true;
}

static inline bool purr_view_read_int3(const uint8_t *value, const uint32_t value_size, const uint32_t offset, purr_int3 *out)
{
    int32_t v[3];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 12u)) return false;
    *out = (purr_int3){v[0], v[1], v[2]};
    return true;
}

static inline bool purr_view_read_int4(const uint8_t *value, const uint32_t value_size, const uint32_t offset, purr_int4 *out)
{
    int32_t v[4];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 16u)) return false;
    *out = (purr_int4){v[0], v[1], v[2], v[3]};
    return true;
}

static inline bool purr_view_read_color(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                        purr_color *out)
{
    float v[4];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 16u)) return false;
    *out = (purr_color){v[0], v[1], v[2], v[3]};
    return true;
}

static inline bool purr_view_read_entity(const uint8_t *value, const uint32_t value_size, const uint32_t offset,
                                         purr_entity *out)
{
    uint64_t v[2];
    if (!out || !purr_view_read_bytes_(value, value_size, offset, v, 16u)) return false;
    *out = (purr_entity){v[0], v[1]};
    return true;
}

// ---------------------------------------------------------------------------
// Reusable frame-to-frame entity & changed-row diff (zero alloc per frame)

typedef struct purr_view_diff purr_view_diff;

typedef enum purr_view_row_change {
    PURR_VIEW_ROW_ADDED = 1,    // Entity is new or just gained this component
    PURR_VIEW_ROW_MODIFIED = 2, // Component bytes (or referenced STRINGS entry) changed
    PURR_VIEW_ROW_REMOVED = 3,  // Entity lost this component (or entity disappeared)
} purr_view_row_change;

typedef struct purr_view_row_delta {
    purr_view_row_change change;
    uint32_t entity_row;      // Current packet entity row (PURR_PACKET_NONE if entity is gone)
    uint32_t prev_entity_row; // Previous packet entity row (PURR_PACKET_NONE if newly spawned)
    purr_entity entity;       // Logical entity identity (birth, lineage)
    bool is_local;
    const uint8_t *value;      // Current frame value bytes (NULL for REMOVED)
    const uint8_t *prev_value; // Previous frame value bytes (NULL for ADDED)
    uint32_t stride;
} purr_view_row_delta;

typedef struct purr_view_row_iter {
    purr_view_diff *diff;
    purr_view_section curr_sec;
    purr_view_section prev_sec;
    bool has_curr;
    bool has_prev;
    bool prev_index_built;
    bool scanning_removed;
    bool by_bytes; // The type's bytes say whether a row changed: it has no text or container
    uint32_t cursor;
    uint32_t prev_ahead; // How far on in the previous section the next row is, as a rule: as far as the last one was
    uint32_t one_by_one; // The rows before it are compared each by itself, the ones from it on by the block first
    uint32_t apart;      // How many of them there were
    uint32_t mark_gen;
    uint32_t type_id;
} purr_view_row_iter;

// Creates a reusable frame differ. `schema` is optional; when provided, types
// with STRINGS fields compare dereferenced string/list bytes instead of raw
// handle indices.
purr_view_diff *purr_view_diff_create(const purr_view_schema *schema);
void purr_view_diff_set_schema(purr_view_diff *diff, const purr_view_schema *schema);
void purr_view_diff_reset(purr_view_diff *diff); // Clears frame history without freeing reusable buffers
void purr_view_diff_free(purr_view_diff *diff);

// Opens the packet that `diff` is given next, as purr_view_packet_open does,
// without checking again the rows that packet says are the last one's (its
// stamps: purr/embed_game.h, Kept parts).
bool purr_view_diff_open(const purr_view_diff *diff, purr_view_packet *pkt, const uint8_t *bytes, uint32_t size, char *error,
                         size_t error_size);

// Advances to `pkt` (copied into an internal double buffer so previous and
// current packets remain readable across purr_embed_frame; what its stamps say
// a buffer has already isn't copied, so one differ reads one writer's packets).
// Pass NULL to retire all live entities.
bool purr_view_diff_update(purr_view_diff *diff, const purr_view_packet *pkt);

// Access the current (buffered) packet and entity lifecycle changes.
const purr_view_packet *purr_view_diff_packet(const purr_view_diff *diff);
// The entities are the ones of the last packet, each at its row, with nothing of them changed
bool purr_view_diff_same_entities(const purr_view_diff *diff);
const uint32_t *purr_view_diff_spawned(const purr_view_diff *diff, uint32_t *out_count);
const purr_view_entity *purr_view_diff_gone(const purr_view_diff *diff, uint32_t *out_count);
uint32_t purr_view_diff_prev_row(const purr_view_diff *diff, uint32_t curr_row);
uint32_t purr_view_diff_find_entity(purr_view_diff *diff, uint64_t birth, uint64_t lineage, bool is_local);
bool purr_view_diff_entity_changed(const purr_view_diff *diff, uint32_t curr_row, bool *out_parent_changed,
                                   bool *out_flags_changed);

// O(1) indexed section lookup on the current frame's packet.
bool purr_view_diff_section(const purr_view_diff *diff, purr_packet_kind kind, uint32_t type_id, purr_view_section *out);

// Iterates only added, modified, and removed rows for a COMPONENT or
// COMPONENT_LOCAL section (zero heap allocations per frame).
void purr_view_diff_rows_begin(purr_view_row_iter *it, purr_view_diff *diff, purr_packet_kind kind, uint32_t type_id);
bool purr_view_diff_rows_next(purr_view_row_iter *it, purr_view_row_delta *out);

// Checks whether a SINGLETON or SINGLETON_LOCAL section appeared or changed
// since the previous frame.
bool purr_view_diff_singleton_changed(const purr_view_diff *diff, purr_packet_kind kind, uint32_t type_id,
                                      const uint8_t **out_value, uint32_t *out_size);
// ...what it was, NULL where the previous packet had none of these bytes
const uint8_t *purr_view_diff_singleton_before(const purr_view_diff *diff, purr_packet_kind kind, uint32_t type_id, uint32_t stride);

// Whether a field of the type (its place among `fields`) says another thing in
// `value`, of the current packet, than in `prev_value`, of the previous one:
// text and containers by what they hold. True without a `prev_value`.
bool purr_view_diff_field_changed(const purr_view_diff *diff, uint32_t type_id, uint32_t field, const uint8_t *value,
                                  const uint8_t *prev_value, uint32_t stride);

// ---------------------------------------------------------------------------
// Command payload encoder (produces bytes ready for purr_embed_command)

typedef struct purr_view_command_builder {
    const purr_view_schema *schema;
    const purr_view_type *type;
    uint8_t *value;
    uint32_t value_cap;
    uint32_t *entries;
    uint32_t entry_count;
    uint32_t entry_cap;
    uint8_t *tail;
    uint32_t tail_size;
    uint32_t tail_cap;
    uint8_t *out;
    uint32_t out_size;
    uint32_t out_cap;
    uint8_t *open; // The bytes of the containers a purr_view_writer has begun and not ended, the innermost last
    uint32_t open_size;
    uint32_t open_cap;
    bool partial; // A purr_view_writer has begun a value and not said all of it
    bool failed;
} purr_view_command_builder;

// Starts encoding a command initialized from its schema defaults (or zeros), or a worker's inputs (a type of
// kind WORK: what purr_embed_work takes), which are laid out as a command's values are.
// Zero-initialize `purr_view_command_builder` before first use; reuse across
// commands for zero allocations in steady state, and call purr_view_cmd_free once.
bool purr_view_cmd_begin(purr_view_command_builder *b, const purr_view_schema *schema, uint32_t type_id);
bool purr_view_cmd_begin_named(purr_view_command_builder *b, const purr_view_schema *schema, const char *command_name);

// Starts a value for purr_embed_match_field or purr_embed_local_field: of a component, a singleton or the local fields of
// one, of which the program then writes the field it changes, as it writes a command's. purr_view_cmd_finish_field, in
// place of purr_view_cmd_finish, gives that field's bytes alone, as those calls take them.
bool purr_view_cmd_begin_change(purr_view_command_builder *b, const purr_view_schema *schema, uint32_t type_id);
bool purr_view_cmd_finish_field(purr_view_command_builder *b, uint32_t field_index, const uint8_t **out_bytes, uint32_t *out_size);

// The value's own bytes, zeros or its defaults: they stay where they are until the builder begins again. And bytes added
// to what follows the value, whose handle a text, list, map or set field holds in its first four bytes with the rest
// zero. 0 for no bytes, which is an empty one, and for a builder that failed (purr_view_cmd_finish says). A program that
// has a value of its own language to give uses a purr_view_writer below, which knows where each part goes.
uint8_t *purr_view_cmd_value(purr_view_command_builder *b, uint32_t *out_size);
uint32_t purr_view_cmd_add_entry(purr_view_command_builder *b, const void *bytes, uint32_t size);
void purr_view_cmd_free(purr_view_command_builder *b);

// Typed setters by field index (O(1)).
bool purr_view_cmd_set_bool_at(purr_view_command_builder *b, uint32_t field_index, bool v);
bool purr_view_cmd_set_u8_at(purr_view_command_builder *b, uint32_t field_index, uint8_t v);
bool purr_view_cmd_set_i32_at(purr_view_command_builder *b, uint32_t field_index, int32_t v);
bool purr_view_cmd_set_u32_at(purr_view_command_builder *b, uint32_t field_index, uint32_t v);
bool purr_view_cmd_set_i64_at(purr_view_command_builder *b, uint32_t field_index, int64_t v);
bool purr_view_cmd_set_u64_at(purr_view_command_builder *b, uint32_t field_index, uint64_t v);
bool purr_view_cmd_set_f32_at(purr_view_command_builder *b, uint32_t field_index, float v);
bool purr_view_cmd_set_f64_at(purr_view_command_builder *b, uint32_t field_index, double v);
bool purr_view_cmd_set_float2_at(purr_view_command_builder *b, uint32_t field_index, purr_float2 v);
bool purr_view_cmd_set_float3_at(purr_view_command_builder *b, uint32_t field_index, purr_float3 v);
bool purr_view_cmd_set_float4_at(purr_view_command_builder *b, uint32_t field_index, purr_float4 v);
bool purr_view_cmd_set_quaternion_at(purr_view_command_builder *b, uint32_t field_index, purr_quaternion v);
bool purr_view_cmd_set_int2_at(purr_view_command_builder *b, uint32_t field_index, purr_int2 v);
bool purr_view_cmd_set_int3_at(purr_view_command_builder *b, uint32_t field_index, purr_int3 v);
bool purr_view_cmd_set_int4_at(purr_view_command_builder *b, uint32_t field_index, purr_int4 v);
bool purr_view_cmd_set_color_at(purr_view_command_builder *b, uint32_t field_index, purr_color v);
bool purr_view_cmd_set_entity_at(purr_view_command_builder *b, uint32_t field_index, purr_entity v);
bool purr_view_cmd_set_enum_at(purr_view_command_builder *b, uint32_t field_index, int32_t v);
bool purr_view_cmd_set_enum_name_at(purr_view_command_builder *b, uint32_t field_index, const char *member_name);
bool purr_view_cmd_set_string_at(purr_view_command_builder *b, uint32_t field_index, const char *utf8, uint32_t byte_len);
bool purr_view_cmd_set_cstr_at(purr_view_command_builder *b, uint32_t field_index, const char *cstr);
bool purr_view_cmd_set_list_at(purr_view_command_builder *b, uint32_t field_index, const void *elements, uint32_t count,
                               uint32_t element_size);
bool purr_view_cmd_set_bytes_at(purr_view_command_builder *b, uint32_t field_index, const void *data, uint32_t size);

// Typed setters by field name.
bool purr_view_cmd_set_bool(purr_view_command_builder *b, const char *field_name, bool v);
bool purr_view_cmd_set_u8(purr_view_command_builder *b, const char *field_name, uint8_t v);
bool purr_view_cmd_set_i32(purr_view_command_builder *b, const char *field_name, int32_t v);
bool purr_view_cmd_set_u32(purr_view_command_builder *b, const char *field_name, uint32_t v);
bool purr_view_cmd_set_i64(purr_view_command_builder *b, const char *field_name, int64_t v);
bool purr_view_cmd_set_u64(purr_view_command_builder *b, const char *field_name, uint64_t v);
bool purr_view_cmd_set_f32(purr_view_command_builder *b, const char *field_name, float v);
bool purr_view_cmd_set_f64(purr_view_command_builder *b, const char *field_name, double v);
bool purr_view_cmd_set_float2(purr_view_command_builder *b, const char *field_name, purr_float2 v);
bool purr_view_cmd_set_float3(purr_view_command_builder *b, const char *field_name, purr_float3 v);
bool purr_view_cmd_set_float4(purr_view_command_builder *b, const char *field_name, purr_float4 v);
bool purr_view_cmd_set_quaternion(purr_view_command_builder *b, const char *field_name, purr_quaternion v);
bool purr_view_cmd_set_int2(purr_view_command_builder *b, const char *field_name, purr_int2 v);
bool purr_view_cmd_set_int3(purr_view_command_builder *b, const char *field_name, purr_int3 v);
bool purr_view_cmd_set_int4(purr_view_command_builder *b, const char *field_name, purr_int4 v);
bool purr_view_cmd_set_color(purr_view_command_builder *b, const char *field_name, purr_color v);
bool purr_view_cmd_set_entity(purr_view_command_builder *b, const char *field_name, purr_entity v);
bool purr_view_cmd_set_enum(purr_view_command_builder *b, const char *field_name, int32_t v);
bool purr_view_cmd_set_enum_name(purr_view_command_builder *b, const char *field_name, const char *member_name);
bool purr_view_cmd_set_string(purr_view_command_builder *b, const char *field_name, const char *utf8, uint32_t byte_len);
bool purr_view_cmd_set_cstr(purr_view_command_builder *b, const char *field_name, const char *cstr);
bool purr_view_cmd_set_list(purr_view_command_builder *b, const char *field_name, const void *elements, uint32_t count,
                            uint32_t element_size);
bool purr_view_cmd_set_bytes(purr_view_command_builder *b, const char *field_name, const void *data, uint32_t size);

// Finalizes the payload buffer ready to pass to purr_embed_command. The returned
// pointer remains valid until the next purr_view_cmd_begin or purr_view_cmd_free.
bool purr_view_cmd_finish(purr_view_command_builder *b, const uint8_t **out_bytes, uint32_t *out_size);

// ---------------------------------------------------------------------------
// A value of the program's own language, written as the game has it by its shape: a command's, a worker's inputs, the
// player's input. The program walks what it was given and says each part; the writer knows what is wanted next, where it
// goes, and what fits, and says what is wrong with one that doesn't, the same in every engine.
//
//     purr_view_write_begin(&w, &builder, "command `Buy`", NULL, NULL);   // After purr_view_cmd_begin
//     purr_view_write_field(&w, 0);                                       // Then one value, whatever it holds:
//     purr_view_write_items(&w, 2);                                       //   a list of two
//     purr_view_write_int(&w, 3);
//     purr_view_write_int(&w, 4);                                         //   which ends with its last
//     purr_view_cmd_finish(&builder, &bytes, &size);
//
// Each call says one value, or begins one that holds others, which are said next, in their order; it is false once
// something is wrong, and so is every one after it, and purr_view_cmd_finish: `why` has the sentence.

// What the program calls a value of `shape` to who gave it: "a Vector3", "an Array (`List<int>`)"
typedef void (*purr_view_label)(void *user, const purr_view_shape *shape, char *out, size_t size);

enum { PURR_VIEW_WRITE_DEPTH = 32 }; // Structs, lists, maps, sets and arrays in one another

typedef struct purr_view_write_frame {
    const purr_view_shape *shape; // The struct, array, list, map or set being written
    uint32_t at;                  // Where it is itself: a container's handle, an array's or a struct's first byte
    uint32_t block;               // A container's bytes, in the builder's `open`
    uint32_t next, count;         // Of its values: a map's are key, value, key, value
    bool open;                    // `at` is in `open`, not in the value
} purr_view_write_frame;

typedef struct purr_view_writer {
    purr_view_command_builder *b;
    const char *subject;
    purr_view_label label;
    void *user;
    const purr_view_field *field; // The one being written
    const purr_view_shape *shape; // Wanted next, NULL when nothing is
    uint32_t at;                  // ...where it goes
    bool open;
    uint32_t depth;
    purr_view_write_frame frames[PURR_VIEW_WRITE_DEPTH];
    bool unlike;   // What is wrong is that something else was given than is wanted
    char why[768]; // What is wrong, a sentence that says what is wanted, where, and what was given; "" while nothing is
} purr_view_writer;

// `b` has begun. `subject` says whose value it is, as the sentence begins with it: "command `Buy`". `label` may be NULL
// for the game's own names of types. Both stay the caller's while it writes.
void purr_view_write_begin(purr_view_writer *w, purr_view_command_builder *b, const char *subject, purr_view_label label,
                           void *user);
// The value said next is this field's, over its default. The one before it must have been said whole.
bool purr_view_write_field(purr_view_writer *w, uint32_t field_index);

// What is wanted next, a `T?`'s own value for a `T?`; NULL when nothing is, or something was wrong
const purr_view_shape *purr_view_write_next(const purr_view_writer *w);
// ...the field of a struct it is, whose name a program looks up in what it was given; NULL for an item of a container
const purr_view_field *purr_view_write_next_field(const purr_view_writer *w);

bool purr_view_write_nothing(purr_view_writer *w); // A null: an empty text or container, no entity, no prefab, a `T?` without a value
bool purr_view_write_bool(purr_view_writer *w, bool v);
bool purr_view_write_int(purr_view_writer *w, int64_t v); // An enum's, a player's and a prefab's number too, and a float's
bool purr_view_write_float(purr_view_writer *w, double v);
bool purr_view_write_text(purr_view_writer *w, const char *utf8, uint64_t size);
bool purr_view_write_entity(purr_view_writer *w, purr_entity v);
// A vector, quaternion, color, rect or matrix, of `dim` lanes or columns where the kind has them. Floats and ints given
// for doubles are made doubles.
bool purr_view_write_lanes(purr_view_writer *w, purr_shape_kind kind, uint32_t dim, const void *lanes);
// One value's bytes as the game has them, from a program that lays its types out as the game does: refused where `size`
// isn't the value's, and for what holds handles
bool purr_view_write_bytes(purr_view_writer *w, const void *bytes, uint32_t size);

// A list, a set or an array of `count` values, said next in their order; a map of as many, each key and then its value;
// a struct, each of its fields in the order purr_view_write_next_field says
bool purr_view_write_items(purr_view_writer *w, uint64_t count);
bool purr_view_write_pairs(purr_view_writer *w, uint64_t count);
bool purr_view_write_struct(purr_view_writer *w);
// A list, a set or an array whose `count` numbers or vectors are side by side already, copied whole where they are as the
// game has them and else made so one by one
bool purr_view_write_packed(purr_view_writer *w, purr_shape_kind kind, uint32_t dim, const void *values, uint64_t count);
// ...whose items are as the game has them, as purr_view_write_bytes's value is
bool purr_view_write_packed_bytes(purr_view_writer *w, const void *items, uint32_t item_size, uint64_t count);

// Refuses what is wanted next: for what was given instead, in the program's words ("a String"), and for a struct given
// without the field purr_view_write_next_field says. Both are false.
bool purr_view_write_refuse(purr_view_writer *w, const char *given);
bool purr_view_write_missing(purr_view_writer *w);

#ifdef __cplusplus
}
#endif
