#pragma once

// What a program shows of a match, said to it as what changed since it last asked: which entities came and went, by a
// number (a slot) each keeps from the one to the other, and which of the rows it reads are others than they were. For
// native programs driving purr/embed.h (Unreal's bridge, Godot's extension) and for a page's own (purr_page_shown_step).
//
// A program names the components it shows entities by and reads (purr_shown_follow). Then, each frame it wants to show,
// it asks what changed (purr_shown_changes), makes what it shows those that came with and says so (purr_shown_hold), and
// asks each type's rows (purr_shown_values). Between two askings the frames may be many or none, the entities at other
// rows, the game another build and the ticks run again: what is said is what differs from the last asking.
//
// An entity is shown as something: the last of the classes it has, and what bytes of that class's value say (which scene
// it was made from), and of the parts it has (which of a level's own it is). One that turns into something else goes, and
// comes again under another slot: a program makes what it shows an entity with once, as it comes, and has nothing to look at
// after that. So does one that lost its class and has one again, and one that is shown with another by a part of what that
// is shown with, when that goes or comes.

#include "purr/embed_view.h"

#ifdef __cplusplus
extern "C" {
#endif

// ---------------------------------------------------------------------------
// A packet's components by their type, in each the place of an entity's row, and an entity's row by which it is. What's
// found is kept from packet to packet and checked where it's used: most frames have the entities of the last at the same
// rows. Where it doesn't hold it's found again for all, once a packet.

typedef struct purr_view_column {
    purr_view_section section;
    uint64_t opened;  // The packet `section` is of
    uint64_t looked;  // The packet `places` was last written of
    uint32_t *places; // By the entity's row
    uint32_t room;
} purr_view_column;

typedef struct purr_view_index {
    purr_view_column *all; // By type
    uint32_t count;
    const purr_view_packet *of;
    uint64_t packet;    // Which one, counted
    uint32_t *entities; // A table of rows by what `birth` and `lineage` come to, `buckets` of them, each one and one
    uint32_t buckets;
    uint64_t named;     // The packet `entities` was last written of
} purr_view_index;

bool purr_view_index_learn(purr_view_index *index, uint32_t types); // Another build's types
void purr_view_index_free(purr_view_index *index);
void purr_view_index_open(purr_view_index *index, const purr_view_packet *packet); // Both stay as they are until the next. NULL for none
void purr_view_index_add(purr_view_index *index, const purr_view_packet *packet);  // The sections of another of the same entities, too
// NULL where no entity has the component
const purr_view_section *purr_view_index_section(const purr_view_index *index, uint32_t type);
// The place of an entity's row in it, PURR_PACKET_NONE where the entity hasn't the component
uint32_t purr_view_index_place(const purr_view_index *index, uint32_t type, uint32_t row);
// The row of an entity of the match, PURR_PACKET_NONE where the packet has none
uint32_t purr_view_index_entity(purr_view_index *index, uint64_t birth, uint64_t lineage);

static inline uint32_t purr_view_row_at(const uint8_t *rows, const uint32_t place)
{
    uint32_t row;
    memcpy(&row, rows + (size_t)place * sizeof row, sizeof row);
    return row;
}

// ---------------------------------------------------------------------------

typedef struct purr_shown purr_shown;

#define PURR_SHOWN_AS 24u // The most bytes that say what an entity is shown as

// A type the program reads: a component, what one has of this machine's own (its local_type), or a singleton
typedef struct purr_shown_class {
    uint32_t type;
    bool part;        // It shows no entity by itself: a component's class, a body, a singleton
    bool refers;      // It holds what shows another entity, so its rows are all said when one came or went
    bool absent;      // An int at `absent_at` that is -1: it shows no entity by this one, as if that hadn't the class
    bool rooted;      // An Entity at `root_at`, whose own shows this one with it (a child of a scene): it comes anew when that does
    // How many bytes of its value from `as_at` say what shows the entity. 0: the class alone does. A part's say it of each
    // entity that has it, beside its class's
    uint8_t as_size;
    uint32_t as_at, absent_at, root_at;
} purr_shown_class;

enum {
    PURR_SHOWN_PLACES = 1u, // `moved` is said: who stands elsewhere, whatever of what it's under moved
    PURR_SHOWN_LOCAL = 2u,  // Entities of this machine's own local world are shown, too
    PURR_SHOWN_ANEW = 4u,   // The program shows nothing: all of it comes
    PURR_SHOWN_WHOLE = 8u,  // What it shows is said whole the next time, as with another build
};

typedef struct purr_shown_entity {
    uint64_t birth, lineage;
    uint32_t row;         // In the packet `changes` was given, PURR_PACKET_NONE for one that goes
    uint32_t class_index; // The last of the classes it has, as `follow` was given them, none of them a part's. PURR_PACKET_NONE
                          // for one that went with its class, which `follow` was given no more
    int32_t owner;        // The player who owns it, 0 for none
    uint8_t mine, local, purr_pad[2];
} purr_shown_entity;

typedef struct purr_shown_changes { // Until the next `changes`. Slots in the order of their rows, `gone` in their own
    const purr_shown_entity *shown;     // By slot
    const uint32_t *parents;            // By slot: the slot of what it's under, PURR_PACKET_NONE for nothing that is shown
    const uint8_t (*as)[PURR_SHOWN_AS]; // By slot: what its class's `as_size` bytes are, what its parts' are, then zeros
    const uint32_t *roots;              // By slot: that of the entity it is shown with (`rooted`), PURR_PACKET_NONE for none
    const uint32_t *came, *gone, *moved, *owned, *parented; // `owned`: `owner` or `mine`. `parented`: `parents`
    uint32_t came_count, gone_count, moved_count, owned_count, parented_count;
} purr_shown_changes;

typedef struct purr_shown_values { // Until the next `values` or `lost`; the bytes until the next `changes`, and not aligned
    const uint32_t *slots;
    const uint8_t *const *values; // `stride` bytes each
    const uint8_t *const *before; // What each was, NULL for one that's said whole
    uint32_t count, stride;
} purr_shown_values;

purr_shown *purr_shown_new(void);
void purr_shown_free(purr_shown *s);

// Opens the packet that `s` is given next (purr_view_diff_open): `s` may be NULL
bool purr_shown_open(const purr_shown *s, purr_view_packet *packet, const uint8_t *bytes, uint32_t size, char *error, size_t error_size);

// What's shown and read from now on, of the build `schema` is of: asked again for another build's, whose types are others,
// and where the program reads more. What is shown stays so, and of what's read for the first time all is said
bool purr_shown_follow(purr_shown *s, const purr_view_schema *schema, const purr_shown_class *classes, uint32_t count, uint32_t flags);

// More of the packet the next `changes` is given (purr_embed_view_more), which has none of its types. It stays as it is
// until the one after that
void purr_shown_add(purr_shown *s, const purr_view_packet *packet);

// False for a build that isn't followed, and out of memory: the next one says everything
bool purr_shown_changes_of(purr_shown *s, const purr_view_schema *schema, const purr_view_packet *packet, purr_shown_changes *out);

// The program has something to show the slot's entity with: it's no longer said to have come, and has its rows from here on
void purr_shown_hold(purr_shown *s, uint32_t slot);
// What the program showed the slot's entity with is gone, though the entity is there (the game's own code destroyed it):
// it's said to have come again, under the same slot, and what's under it has all of its own said and is said parented
void purr_shown_let_go(purr_shown *s, uint32_t slot);
// The next build has other numbers for what the entities of `type`, as it was followed, are shown as (the int at `absent_at`):
// `pairs` are what each was and is now, `count` of them in the order of what they were. What's shown stays so, where the
// match's own numbers came to be the same (purr_layout.numberings). Said before the first `changes` of that build
void purr_shown_renumber(purr_shown *s, uint32_t type, const int32_t (*pairs)[2], uint32_t count);
// Everything of it is said the next time
void purr_shown_again(purr_shown *s, uint32_t slot);
// The slot an entity has, or left with the last `changes`. PURR_PACKET_NONE for one that isn't shown
uint32_t purr_shown_slot(const purr_shown *s, uint64_t birth, uint64_t lineage);
// Whether an entity came and the program has nothing to show it with yet (its level is loading): an event sent to it is
// for later (purr_embed_hear_again), as it's nobody's now. False for one that isn't shown, whose events are nobody's
bool purr_shown_waits(const purr_shown *s, uint64_t birth, uint64_t lineage);

// The rows of a followed type that are others than they were, of the slots held: all of a slot's that is new, and where
// the type is Transform, whose places are by what an entity is under, those of one that's under another
void purr_shown_values_of(purr_shown *s, uint32_t type, purr_shown_values *out);
// ...and of types an entity is placed by one of, the first that it has (its body, else its Transform): the rows of
// `types[which]` of those that have none of the ones before it. One that lost one of those has all of its row said
void purr_shown_first_of(purr_shown *s, const uint32_t *types, uint32_t which, purr_shown_values *out);
// Whether a field (its place among the type's) of one of these says another thing than it did: text and containers by what
// they hold. True for one that is said whole. `schema` is the program's own as it is now: it can have read it anew since
// `changes`, as the parts of a scene that opened read more
bool purr_shown_field_changed(const purr_shown *s, const purr_view_schema *schema, uint32_t type, uint32_t field, const uint8_t *value,
                              const uint8_t *before, uint32_t stride);
// The slots whose entity hasn't the component any more, and of those said whole all that haven't it: how many. Until the
// next, or `values`
uint32_t purr_shown_lost(purr_shown *s, uint32_t type, const uint32_t **slots);
// A slot's value of a followed type as it is now, NULL for one that hasn't it
const uint8_t *purr_shown_value(const purr_shown *s, uint32_t type, uint32_t slot);
// Whether everything of a slot is said this time
bool purr_shown_whole(const purr_shown *s, uint32_t slot);
// A followed singleton's value where it's another than it was, or the program is told everything, and what it was, NULL
// for one that is said whole. NULL where it isn't
const uint8_t *purr_shown_singleton(const purr_shown *s, uint32_t type, const uint8_t **before, uint32_t *size);
// The packet its values are in, which their texts and lists are read by (purr_view_read_string). Its rows are its own
const purr_view_packet *purr_shown_packet(const purr_shown *s);

// ---------------------------------------------------------------------------
// All of the above as one block of bytes, for a program that reaches this one through a page and can call none of it for
// each entity: what changed, whom it's of and the fields that say another thing. The program lists once what it reads;
// what comes is held as it's said.

#define PURR_STEP_PARTS 3u

typedef struct purr_step_read {
    purr_shown_class is;
    uint32_t placed;     // Of the types with the same number here, but 0, the first an entity has is said (purr_shown_first_of)
    uint32_t part_count; // Bytes of its value that are said side by side, where one of them changed. 0: all of it, and which fields
    struct { uint32_t at, size; } parts[PURR_STEP_PARTS];
} purr_step_read;
_Static_assert(sizeof(purr_step_read) == 56, "purr_web_simulation.gd writes these");

#define PURR_STEP_MAGIC 0x53444954u // "TIDS"

// Little-endian, each part at a multiple of 4. After this, in this order: the slots gone; what came; the owned; the
// parented; the reads that say something; the events; the packet's texts and lists, by their handles in the values
typedef struct purr_step_header {
    uint32_t magic, size;
    uint32_t tick, verified_tick;
    float alpha;
    uint32_t in_match, anew; // `anew`: every slot said before is nobody's, and all that is shown comes
    uint32_t gone_count, came_count, owned_count, parented_count; // uint32_t; purr_step_came; 2 uint32_t: the slot, and its owner or parent
    uint32_t read_count, event_count;
    uint32_t strings_at, strings_count; // From the block's start, as the packet's STRINGS section has them; 0 where nothing said has any
    uint32_t purr_pad;
} purr_step_header;

typedef struct purr_step_came {
    uint64_t birth, lineage;
    uint32_t slot, read, parent, root; // `read`: what it's shown by, by its place in the list. PURR_PACKET_NONE for no parent and no root
    int32_t owner;
    uint32_t mine;
    uint8_t as[PURR_SHOWN_AS];
} purr_step_came;

// Of one type: `count` slots; for each `fields` words, a bit a field that says another thing; `count` values of `stride`
// bytes; then `lost` slots, whose entity hasn't it any more. A singleton has one value, and its slot is PURR_PACKET_NONE.
// Those that entities are shown by have none: what came says it. One that's read besides is in the list twice
typedef struct purr_step_rows {
    uint32_t read, count, stride, fields, lost;
} purr_step_rows;

typedef struct purr_step_event { // ...and its value, `size` bytes, to the next multiple of 4
    uint64_t birth, lineage;     // Of the entity it's sent to, zeros for the world
    uint32_t type, flags, tick, slot, size, purr_pad;
} purr_step_event;
_Static_assert(sizeof(purr_step_header) == 64 && sizeof(purr_step_came) == 64 && sizeof(purr_step_rows) == 20 && sizeof(purr_step_event) == 40, "purr_web_simulation.gd reads these");

typedef struct purr_step purr_step;

purr_step *purr_step_new(void);
void purr_step_free(purr_step *s);
// `schema` is the build's (purr_embed_schema). False for one that can't be read, and out of memory
bool purr_step_follow(purr_step *s, const char *schema, uint32_t schema_size, const purr_step_read *reads, uint32_t count, uint32_t flags);
// What changed with `view` (purr_embed_view), until the next. NULL for bytes that are no packet, for one of a build that
// isn't followed, and out of memory, after which the next one says everything
const uint8_t *purr_step_take(purr_step *s, const uint8_t *view, uint32_t view_size, uint32_t *size);
void purr_step_let_go(purr_step *s, uint32_t slot); // purr_shown_let_go

#ifdef __cplusplus
}
#endif
