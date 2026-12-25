#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/embed_game.h"
#include "purr/entity.h"
#include "purr/layout.h"
#include "purr/net.h"

// A dev build's inspector: what a host needs to show the match's and this machine's state, and to change a field of
// it. purrc makes the table (purr_game_inspect(), NULL for a build without dev). The state comes as view packets
// (purr/embed_game.h lays out their bytes): one of the match, with its entities, their components, its singletons and
// the local fields of each, and one of this machine's local world, with its entities, their components and its
// singletons. A field of the match changes through the server (a dev build's PurrSetField command), so it changes for
// every machine and the game's Changed handlers hear it as they would the game's own write; one of the local world
// changes here at once.

// The most bytes a field written at once has: a double4
#define PURR_INSPECT_BYTES 32u

typedef struct purr_inspect_api {
    const purr_layout *layout; // The types the packets' sections name, their fields and enums
    const purr_shapes *shapes; // ...and what each field is and holds
    // The match's packet into `match` (NULL outside a match: an empty one), and the local world's into `local`; their
    // text, lists, maps and grids in their STRINGS, as purr/embed_game.h says
    void (*view)(const void *world, const void *local_state, purr_packet *match, purr_packet *local);
    // Sends a change of `size` bytes at `offset` in the value of layout type `type` to the server: a component's of
    // the entity `target`, or a singleton's (target zeros). The server writes it only if that's a field
    // purr_inspect_writable allows, and the entity still has the component.
    void (*set)(void *local_state, purr_entity target, int32_t type, uint32_t offset, const void *bytes, uint32_t size);
    // The same for the local world, written here at once: a local entity's component, a local singleton, or the local
    // fields of the match's entity or singleton (`target` the match's entity, or zeros). False when it isn't written.
    bool (*set_local)(void *local_state, purr_entity target, int32_t type, uint32_t offset, const void *bytes,
                      uint32_t size);
} purr_inspect_api;

// Reading a packet (one written whole, by purr_packet_end): its entities, then its sections one by one, each checked
// against its size.
typedef struct purr_packet_part {
    uint32_t kind;          // purr_packet_kind
    uint32_t type;          // The layout's type
    uint32_t count;
    uint32_t stride;        // A value's bytes
    const uint32_t *rows;   // COMPONENT, COMPONENT_LOCAL: each value's entity, as its place among the entities
    const uint8_t *values;  // `count` values of `stride` bytes; STRINGS: its entries, then their bytes
} purr_packet_part;

// The packet's entities, and entity `i` (its handle, and its flags in `flags`, if that isn't NULL)
uint32_t purr_packet_entities(const uint8_t *packet, uint32_t size);
purr_entity purr_packet_entity(const uint8_t *packet, uint32_t size, uint32_t i, uint32_t *flags);
// Its next section after `*at` (0 for the first) into `out`, moving `*at` past it: false after the last, or for one
// cut short
bool purr_packet_next(const uint8_t *packet, uint32_t size, uint32_t *at, purr_packet_part *out);
// The text or list a value's field holds (the packet's handle of it): its bytes and length, NULL for none (empty)
const uint8_t *purr_packet_text_of(const uint8_t *packet, uint32_t size, uint64_t handle, uint32_t *length);

// What the field of layout type `type` at `offset` is, that a value of `size` bytes would be written over, found through the
// fields of the types in it, and the field in `field` (NULL: not wanted): NULL unless it's a whole field an editor can
// change (a number or a vector of them, a bool, a Color, an enum, a prefab), never text, a list, an entity or what holds one.
const purr_embed_shape *purr_inspect_field(const purr_layout *layout, const purr_shapes *shapes, int32_t type, uint32_t offset,
                                           uint32_t size, const purr_layout_field **field);

// Whether `bytes` may be written there: such a field, a value it can hold (a bool 0 or 1, an enum one of its members,
// a float or double finite).
bool purr_inspect_writable(const purr_layout *layout, const purr_shapes *shapes, int32_t type, uint32_t offset, const void *bytes,
                           uint32_t size);

// Where two packets of the match at one tick differ (purr_inspect_api's views of two worlds of the same build: a desync
// check's), as lines a person reads, each ending in a newline: a field of a component or a singleton
// that isn't the same, `Health.amount of entity 12/3: 10 (replayed) vs 12 (played)`, bit for bit (a float's -0 isn't
// its 0), its text and containers by what they hold, each value as purr_inspect_get writes it, from near where they part
// for a long one; a component one entity has in one and not the other; an entity only one has. The match's alone: local
// entities and local fields are this machine's. `a_name` and `b_name` say which is which. At most `max` lines, then how
// many more; cut to fit `capacity` (with its 0). How many differences.
uint32_t purr_packet_diff(const purr_layout *layout, const purr_shapes *shapes, const uint8_t *a, uint32_t a_size, const char *a_name,
                          const uint8_t *b, uint32_t b_size, const char *b_name, uint32_t max, char *out,
                          size_t capacity);

// The state a name asks for, from the two packets purr_inspect_api's `view` writes, as a run's `get` prints it: `Player`
// (every field of each player's class), `Player.health` (one), `Arena.Player.stats.lives`, `Transform.localPosition.x`.
// A class goes by its whole name or its last part. Into `out`, a line each entity has it on (or the singleton's one):
//
//     purr: get {<head>"type":"Arena.Player","entity":"5/0","value":{"health":3}}
//
// `head` is what goes first in the object ("\"frame\":12,"). A class nothing has now is one line, with "count":0. JSON as
// values are: a vector an array, a char text of one character, an enum its member's name, a prefab its name or null, an
// entity "birth/lineage" or null, text, lists, maps (by key) and grids by what they hold, NaN and infinities as text.
// False: why, a sentence to act on, is in `out` instead.
bool purr_inspect_get(const purr_layout *layout, const purr_shapes *shapes, const purr_packet *match, const purr_packet *local,
                      const char *name, const char *head, purr_writer *out);
