#pragma once

#include <stdint.h>

#include "purr/entity.h"
#include "purr/heap.h"
#include "purr/map.h"

// Who is under whom in what a client shows, where it predicts a part of the match alone (predictionRange,
// Prediction.Owned). What it predicts is shown as its predicted ticks left it, and everything else as confirmed. A
// link is its child's, so it goes with the child: a predicted thing is under what the predicted ticks put it under, and
// what isn't predicted under what the confirmed tick it's shown from has it under, whichever of the two its parent is.

// As a hierarchy's node is kept (purr_hierarchy_node), and a map's entry that has one
typedef struct purr_links {
    purr_entity parent, first, next, previous;
} purr_links;

typedef struct purr_links_entry {
    int64_t order;
    purr_entity child;
    purr_links links;
} purr_links_entry;

// Which of the two an entity of the world drawn is shown from
enum { PURR_DRAWN_GONE, PURR_DRAWN_PREDICTED, PURR_DRAWN_CONFIRMED };

typedef struct purr_drawn {
    const void *world; // The one drawn: a copy of the predicted one, with the entities of both it shows
    const purr_entities *entities;
    int (*side)(const void *world, purr_entity e);
    purr_heaps *heap;
    const purr_heaps *predicted_heap, *confirmed_heap;
} purr_drawn;

// Makes `drawn`, a copy of the map `predicted` in the world drawn, have each entity under what the world it is shown from
// has it under, and among that one's children. Those under one parent keep their order: the predicted ones as in
// `predicted`, the others as in `confirmed`. One whose parent isn't shown is under none, and so is a confirmed one that
// would come to be under itself. Costs by the links that differ, not by how many there are.
void purr_drawn_links(const purr_drawn *d, purr_map *drawn, purr_map predicted, purr_map confirmed, const purr_map_kind *k);

// Makes `drawn`, as above, a map by entity whose values hold nothing of a heap, have what `confirmed` has of each
// entity shown from there, and nothing where it has nothing.
void purr_drawn_values(const purr_drawn *d, purr_map *drawn, purr_map predicted, purr_map confirmed, const purr_map_kind *k);
