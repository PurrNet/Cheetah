#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/layout.h"

// Carrying a world over to a build of its game whose data layout changed, for
// hot reloading (see purr/host.h), by name:
//
// - Singletons and components keep their fields of the same name. A field of
//   the same type keeps its value; an int one that became a float, or an int
//   vector a float vector of the same size, is converted; an enum keeps its
//   member by name. Any other field, and every new one, has its declared
//   default; new text and lists start empty.
// - What a list, an array, a map, a set or a grid holds carries over the same
//   way, element by element: a struct's fields and an enum's members by name.
//   A list's or an array's element whose member is gone is 0, the enum's own
//   default (a map's key whose member is gone goes, with its value), and a
//   grid's cell that is all zeros, as one nobody set is, stays zeros. A build
//   made before layouts said what these hold has them carried byte for byte.
// - An int that has the number the build gave an asset, a scene or an object
//   in one (purr_layout.numberings) has the new build's number for the same
//   one, by its key. Where that's gone it has the field's declared default (a
//   map's key goes, with its value), or the number it had where such a number
//   is no other's (`kept`), and its name is said. A scene's own type
//   carries over by the scene's key the same way. A build made before layouts
//   said what such numbers stand for has them carried as they are.
// - Entities keep their IDs. An entity whose component was removed goes where
//   entities with the rest of its components go, and is dropped when no such
//   storage exists in the new build.
// - The inputs carry over like singletons, and the heap as it is but for what
//   is made again there.
// - A waiting task carries over to a build where its code and its frame are
//   the same (its table has the same name); the others are dropped, counted
//   and their functions named.
// - The local fields of the match's components and singletons carry over with
//   the local world, like any value: an entity's by its component's name, a
//   singleton's as the local singleton they are. A component that's gone, or
//   has no local fields left, takes them with it.
// - The commands the local world had waiting to be sent (purr_layout_world.outbox) are dropped: they are the old
//   build's wire values, which another layout has no translation of. The session lets go of its own the same.
//
// A world whose scene is gone can't be carried over.

typedef struct purr_migration {
    uint32_t entities_dropped;
    uint32_t tasks_dropped;
    uint32_t commands_dropped; // The local world's, waiting to be sent
    // Places that have their defaults, as what they had holds itself and is no object of its own in this build, but a plain
    // value. (More than those whose types changed, which purr_layout_fields_reset counts.)
    uint32_t fields_reset;
    // Whose the dropped tasks were: the async functions and handlers they waited in, each once, in the old build's
    // order ("Burn, Wander"), with "..." after those that fit
    char tasks_named[96];
    // The assets, and the objects in them, that a value of the world's stood for and the new build hasn't, each once
    // ("Assets/Crate.prefab, Door of Assets/Level.unity"), with "..." after those that fit
    char gone_named[160];
    char failed[160]; // Why the world couldn't be carried over, or empty
    char scene_dropped[64]; // purr_migrate_world_forced: a scene that's gone, whose entities it dropped, or empty
} purr_migration;

// Makes the bytes of a world of `to_layout`'s game, which its unpack function
// (purr_world_unpack, purr_local_unpack) makes a world of, from `from`, the
// bytes of a world of `from_layout`'s (purr_world_pack, purr_local_pack).
// `from_world` and `to_world` say which world they are: the layouts' match or
// local. The new bytes go in `*to`, which the caller frees. False, with
// `m->failed` saying why, if it can't.
bool purr_migrate_world(const purr_layout *from_layout, const purr_layout_world *from_world, const void *from,
                        uint32_t from_size, const purr_layout *to_layout, const purr_layout_world *to_world, void **to,
                        uint32_t *to_size, purr_migration *m);

// The local state's, where its places can have objects of the match's (purr_layout_local_objects): `match`, the bytes of the
// match it was shown with, which the old build packed too, once its places said what they have by that one, those of the
// confirmed world too (purr_local_lent, given it and no other). A place the new build has a plain value in gets what the object
// had there. NULL: it gets its default.
bool purr_migrate_local(const purr_layout *from_layout, const void *from, uint32_t from_size, const void *match,
                        uint32_t match_size, const purr_layout *to_layout, void **to, uint32_t *to_size, purr_migration *m);
bool purr_layout_local_objects(const purr_layout *layout);

// The same as purr_migrate_world, but for a world whose scene is gone: the entities of a scene the new build doesn't have are dropped
// (counted in `entities_dropped`, the scene named in `scene_dropped`), and the rest carried over. For a checkpoint
// loaded anyway (purr/checkpoint.h), where some of a world is better than none.
bool purr_migrate_world_forced(const purr_layout *from_layout, const purr_layout_world *from_world, const void *from,
                               uint32_t from_size, const purr_layout *to_layout, const purr_layout_world *to_world, void **to,
                               uint32_t *to_size, purr_migration *m);

// An input `from`, a value of `from_layout`'s type `from_type`, as `to_layout`'s `to_type`: `to`, its type's size, gets the
// declared default of every field and then what carries over by name, as a singleton's do. False, with nothing written,
// where the two aren't one type by its name, or either is none (-1).
bool purr_migrate_input(const purr_layout *from_layout, int32_t from_type, const void *from, const purr_layout *to_layout,
                        int32_t to_type, void *to);

// How many fields both layouts have, of the same name in the same type, whose
// values can't carry over: their type changed to one they don't convert to.
uint32_t purr_layout_fields_reset(const purr_layout *from, const purr_layout *to);

// Whether two builds whose data lies the same way number things otherwise (purr_layout.numberings), by numbers their hash
// leaves out as they are made of the things' names: 2 where some thing has another number, so a world has to be carried
// over, 1 where some are only gone, so it has to be to know which of them it names, and 0 for neither.
uint32_t purr_layout_numbers_differ(const purr_layout *from, const purr_layout *to);

// Whether a build of the game takes the worlds and the local state of the one before it where they are.
struct purr_host_game;
bool purr_same_data(const struct purr_host_game *old, const struct purr_host_game *next);

// A layout in one block of memory with offsets for pointers, which can go to
// another program: where each new build is a program of its own (the web), the
// old one packs its layout for the new one to carry its worlds over from. The
// types have no `defaults` then, which only the new layout's need. NULL if
// there isn't the memory; free() it.
void *purr_layout_pack(const purr_layout *layout, uint32_t *size);

// The layout in a block purr_layout_pack made, 8-aligned, which becomes it
// where it is. NULL if the block isn't one.
const purr_layout *purr_layout_unpack(void *block, uint32_t size);
