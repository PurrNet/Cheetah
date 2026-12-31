#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/grid.h"
#include "purr/map.h"
#include "purr/text.h"

// The lists, maps, sets and grids a packed world's fields hold, made again for a build of the game whose elements are
// laid out otherwise: the half of carrying a world over (platform's purr/migrate.h) that is a world's heaps. The other
// half, which knows both builds' layouts, hands each element's conversion in.
//
// The new build's generated C names these functions in its layout (purr_layout_binding), as each build is a library
// with an engine of its own, and it's that engine that knows the build's heaps (purr_heaps_shape).
//
// The old world's heaps are only ever read, through the intake's checks (purr/intake.h), so bytes that aren't a
// world's are refused here as they are on their way in. What's made goes in a copy of them, each value in the heap,
// and the run's of it, that it was in; or, while something is copied (`copies`), in the heap of who it's copied for.

typedef struct purr_carry purr_carry;

// One element (a map's: one entry) of the old build's, `from`, into the new one's: `to`, zeros until then. It may
// carry what the element holds in turn the same way. False where a map's key has no value in the new build, whose
// entry goes; nothing else asks.
typedef bool (*purr_carry_each)(void *context, void *to, const void *from);

typedef struct purr_carry_api {
    // The heaps of an old world, as it packed them (purr_heaps_pack), for this thread until `end`. NULL: not heaps.
    purr_carry *(*begin)(const void *heaps, uint32_t size);
    // From here to the same with false, which nest: what's read goes to an owner of its own, whose `where` is `there`,
    // and the old one stays where it is, to be read again for another. What nothing names in the end goes with the
    // build's `reclaim` (purr/layout.h). Gives back the owner before, for the call that ends it.
    uint32_t (*copies)(purr_carry *c, bool on, uint32_t there);
    // Text, while something is copied: a copy of its owner's.
    bool (*text)(purr_carry *c, purr_handle *at, uint32_t where);
    // Each of these makes the value at `at` again from the old world's, and lets go of that; false where it isn't one.
    // `where` is its owner's (purr/text.h), `from` and `to` what an element takes in each build. `plain`: an element
    // holds no text, list, map or grid. One that does, in a list that's an asset's own bytes, names a pack that's
    // gone with the old build: that list starts again, empty.
    bool (*list)(purr_carry *c, purr_handle *at, uint32_t where, uint32_t from, uint32_t to, bool plain,
                 purr_carry_each each, void *context);
    // A map's and a set's entries keep their order, and those whose key has no value in the new build, or the value
    // another has already, go. `text`: its keys are text.
    bool (*map)(purr_carry *c, purr_map *m, uint32_t where, uint32_t from, const purr_map_kind *to, bool text, bool plain,
                purr_carry_each each, void *context);
    // A grid's cells that are zeros, as one nobody set is, stay zeros.
    bool (*grid)(purr_carry *c, purr_handle *at, uint32_t where, const purr_grid_shape *from, const purr_grid_shape *to,
                 purr_carry_each each, void *context);
    // The heaps as they are now, packed: how big, once everything is made...
    uint32_t (*size)(purr_carry *c);
    // ...and those bytes into `bytes` (NULL: not wanted), and everything let go of
    void (*end)(purr_carry *c, void *bytes);
    // Local state being carried, whose places can have objects of the match's: that match's heaps, packed, for this thread
    // until `end`. What a handle of the match's names is read there while something is copied. False: not heaps.
    bool (*beside)(purr_carry *c, const void *heaps, uint32_t size);
    // Object `id` of the match's, of the build's type `store` of those, has that key (purr_objects_desc.key), which maps and
    // sets find it by: said before `each` ends that made it an entry's key, as there's no match here to ask. With no `id`, that
    // the build has a type `store`: said of its last one first, as a key that nothing was said of, one of a state that's
    // damaged, is looked up too, and found nowhere
    void (*object)(purr_carry *c, uint32_t store, uint32_t id, uint64_t key);
} purr_carry_api;

extern const purr_carry_api purr_carry_heaps;
