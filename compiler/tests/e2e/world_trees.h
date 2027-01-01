#pragma once
// What is wrong with a world's trees (who is under whom), for tests: read from the map the generated C keeps them in, with
// none of that C's own walks, which a ring would have go round forever.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct tree_link { // An entry of the map (purr_hierarchy.nodes)
    int64_t purr_order;
    purr_entity key;
    purr_hierarchy_node value;
} tree_link;

_Static_assert(sizeof(tree_link) == 88, "tree_link must be as purrc's map has it");

// What a world has of an entity, by its slot
typedef struct tree_node {
    purr_hierarchy_node links;
    bool there;
} tree_node;

static tree_node *tree_nodes(const purr_world *w, uint32_t *slots)
{
    *slots = purr_entity_slots_used(&w->entities);
    tree_node *nodes = calloc(*slots + 1u, sizeof *nodes);
    if (!nodes) abort();
    const int32_t n = purr_list_read_count(&w->heap, w->purr_hierarchy.nodes.entries);
    for (int32_t i = 0; i < n; i++) {
        const tree_link *link = purr_list_read(&w->heap, w->purr_hierarchy.nodes.entries, i, sizeof *link);
        if (!link || link->purr_order <= 0) continue;
        const uint32_t at = purr_entity_slot_index_key(&w->entities, link->key.birth, link->key.lineage);
        if (at < *slots) nodes[at] = (tree_node){link->value, true};
    }
    return nodes;
}

static uint32_t tree_slot(const purr_world *w, const purr_entity e, const uint32_t slots)
{
    if (purr_entity_is_null(e) || !purr_entity_alive(&w->entities, e)) return slots;
    const uint32_t at = purr_entity_slot_index_key(&w->entities, e.birth, e.lineage);
    return at < slots ? at : slots;
}

// The first thing wrong, and of which entity; NULL where nothing is. Each entity is under one that lives, is among that
// one's children once, and above it is an end. With shards, a tree is one shard's: its own whole, or a copy of one other's
static const char *trees_wrong(const purr_world *w, purr_entity *who)
{
    uint32_t slots, children = 0, listed = 0;
    tree_node *const nodes = tree_nodes(w, &slots);
    const char *wrong = NULL;
    for (uint32_t i = 0; i < slots && !wrong; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!nodes[i].there || !purr_entity_alive(&w->entities, e)) {
            if (nodes[i].there) wrong = "has links, and isn't alive", *who = e;
            continue;
        }
        *who = e;
        const purr_hierarchy_node n = nodes[i].links;
        if (purr_entity_is_null(n.parent)) {
            if (!purr_entity_is_null(n.next) || !purr_entity_is_null(n.previous)) wrong = "is under nothing, and has siblings";
        } else {
            children++;
            uint32_t up = tree_slot(w, n.parent, slots), steps = 0;
            if (up == slots) {
                wrong = "is under one that is gone";
                break;
            }
#ifdef TREES_IN_SHARDS
            const bool copy = purr_has_purr_ghost(w, e);
            if (copy != purr_has_purr_ghost(w, n.parent)) wrong = "is another shard's than what it's under";
            else if (copy && purr_get_purr_ghost(w, e).source != purr_get_purr_ghost(w, n.parent).source) wrong = "is a copy of another shard's than what it's under";
#endif
            while (up < slots && steps++ <= slots) up = tree_slot(w, nodes[up].links.parent, slots);
            if (up < slots) wrong = "is under a ring";
        }
        purr_entity before = {0}, child = n.first;
        for (uint32_t steps = 0; !wrong && !purr_entity_is_null(child); steps++) {
            const uint32_t at = tree_slot(w, child, slots);
            if (at == slots) wrong = "has a child that is gone";
            else if (steps > slots) wrong = "has children in a ring";
            else if (!purr_entity_equal(nodes[at].links.parent, e)) wrong = "has a child that is under another";
            else if (!purr_entity_equal(nodes[at].links.previous, before)) wrong = "has a child out of order";
            else {
                before = child;
                child = nodes[at].links.next;
                listed++;
            }
        }
    }
    if (!wrong && children != listed) wrong = "or another is under one that doesn't have it";
    free(nodes);
    return wrong;
}
