// What is under an entity: compiler/tests/e2e/children.purr, a tick at a time. The root is given a, b and c in that
// order, and a is given d. Each tick Look reads the root's children by ChildCount, by FirstChild and NextSibling and by
// Child, then Change makes the tick's change, which Look sees the tick after.

#include <stdlib.h>

#include "game.h"
#include "purr/list.h"
#include "purr/map.h"
#include "purr/text.h"
#include "purr_test.h"

static bool same(const purr_entity a, const purr_entity b)
{
    return purr_entity_equal(a, b);
}

// What Look saw of the root's children: `count` of them, `order` in order, the same every way it asked
static void children_are(const purr_world *w, const int count, const purr_entity *order)
{
    const Tree *t = &w->Tree;
    const purr_entity walked[] = {t->walked0, t->walked1, t->walked2, t->walked3};
    const purr_entity indexed[] = {t->indexed0, t->indexed1, t->indexed2, t->indexed3};
    PURR_CHECK(t->count == count);
    PURR_CHECK(t->walked == count);
    PURR_CHECK(t->alike);
    PURR_CHECK(t->kids == count);
    for (int i = 0; i < 4; i++) {
        const purr_entity want = i < count ? order[i] : (purr_entity){0};
        PURR_CHECK(same(walked[i], want));
        PURR_CHECK(same(indexed[i], want));
    }
    // An index out of range gives no entity, where Unity's GetChild throws
    PURR_CHECK(purr_entity_is_null(t->before));
    PURR_CHECK(purr_entity_is_null(t->past));
}

static void act(purr_world *w, const int action)
{
    w->Tree.action = action;
    purr_world_tick(w); // Change makes it as the tick ends
    purr_world_tick(w); // ...and Look sees it
}

PURR_TEST(children_in_the_order_given_through_every_change)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w); // The scene's entities are made and given their parents
    purr_world_tick(&w);
    const Tree t = w.Tree;
    children_are(&w, 3, (purr_entity[]){t.a, t.b, t.c});
    PURR_CHECK(w.Tree.under == 1 && same(w.Tree.under0, t.d) && purr_entity_is_null(w.Tree.under1));
    PURR_CHECK(w.Tree.deep == 5 && w.Tree.shallow == 4); // The root, a, d, b, c, and without d
    PURR_CHECK(w.Tree.there);
    // A child has no children: none counted, none first, none at 0. The last child has no next
    PURR_CHECK(w.Tree.gone == 0 && purr_entity_is_null(w.Tree.goneFirst) && purr_entity_is_null(w.Tree.goneChild));
    PURR_CHECK(purr_entity_is_null(w.Tree.goneNext));

    act(&w, 1); // a given the parent it has: Unity moves nothing, nor does this
    children_are(&w, 3, (purr_entity[]){t.a, t.b, t.c});
    act(&w, 2); // a taken out
    children_are(&w, 2, (purr_entity[]){t.b, t.c});
    PURR_CHECK(w.Tree.under == 1 && same(w.Tree.under0, t.d)); // ...with its own child still under it
    act(&w, 3); // ...and given it again: last, as Unity puts a child given a parent later
    children_are(&w, 3, (purr_entity[]){t.b, t.c, t.a});

    // A copy (a rollback's restore) and a world from bytes have the same children in the same order
    purr_world copy = {0}, decoded = {0};
    purr_world_copy(&copy, &w);
    const uint32_t bytes = purr_world_pack(&w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(&w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, bytes));
    free(packed);

    act(&w, 4); // c destroyed: the others keep their order
    children_are(&w, 2, (purr_entity[]){t.b, t.a});
    PURR_CHECK(w.Tree.gone == 0 && purr_entity_is_null(w.Tree.goneFirst) && purr_entity_is_null(w.Tree.goneNext));
    PURR_CHECK(!w.Tree.there);
    act(&w, 5); // b under a, after d
    children_are(&w, 1, (purr_entity[]){t.a});
    PURR_CHECK(w.Tree.under == 2 && same(w.Tree.under0, t.d) && same(w.Tree.under1, t.b));
    act(&w, 6); // The root under its own grandchild: refused, as Unity refuses it, and nothing changes
    children_are(&w, 1, (purr_entity[]){t.a});
    PURR_CHECK(w.Tree.under == 2 && same(w.Tree.under0, t.d) && same(w.Tree.under1, t.b));

    // The copy and the world from bytes go on from where they were taken, with the same order and the same hash
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    children_are(&copy, 3, (purr_entity[]){t.b, t.c, t.a});
    children_are(&decoded, 3, (purr_entity[]){t.b, t.c, t.a});
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&decoded));
    copy.Tree.action = 2;
    purr_world_tick(&copy);
    purr_world_tick(&copy);
    children_are(&copy, 2, (purr_entity[]){t.b, t.c});

    act(&w, 7); // The root destroyed, and what is under it with it
    PURR_CHECK(!purr_entity_alive(&w.entities, t.root));
    PURR_CHECK(!purr_entity_alive(&w.entities, t.a));
    PURR_CHECK(!purr_entity_alive(&w.entities, t.b));
    PURR_CHECK(!purr_entity_alive(&w.entities, t.d));
    children_are(&w, 0, NULL);
    PURR_CHECK(w.Tree.under == 0 && purr_entity_is_null(w.Tree.under0));
    purr_world_free(&w);
    purr_world_free(&copy);
    purr_world_free(&decoded);
}

// An entry of the hierarchy's map as the map keeps it (purr_map0_entry in the game's C: its order, then the entry)
typedef struct link_entry {
    int64_t order;
    purr_entity key;
    purr_hierarchy_node value;
} link_entry;
_Static_assert(sizeof(link_entry) == 88, "the hierarchy map's entries are laid out as game.c lays them");

// One of an entity's links set as bytes from elsewhere could have it: `previous` (back) or `next`
static void forge(purr_world *w, const purr_entity e, const bool back, const purr_entity to)
{
    purr_text_use(&w->heap, NULL);
    purr_list_view entries;
    purr_list_view_find(&entries, w->purr_hierarchy.nodes.entries, sizeof(link_entry));
    bool found = false;
    for (uint32_t i = 0; i < entries.count; i++) {
        link_entry *entry = (link_entry *)(uintptr_t)purr_list_view_at(&entries, i, sizeof *entry);
        if (!purr_map_live(entry) || !same(entry->key, e)) continue;
        if (back) entry->value.previous = to;
        else entry->value.next = to;
        found = true;
    }
    PURR_REQUIRE(found);
}

// The world taken in as bytes, as a client's or a recording's is, and a tick of it
static void taken(const purr_world *w, purr_world *out)
{
    const uint32_t bytes = purr_world_pack(w, NULL, 0);
    void *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_CHECK(purr_world_pack(w, packed, bytes) == bytes);
    PURR_REQUIRE(purr_world_unpack(out, packed, bytes)); // The links are entities, which the intake doesn't hold
    free(packed);
    purr_world_tick(out);
}

// Links from bytes that go round: a game's loop over NextSibling still ends, as do ChildCount and Child. The root's
// links are c, b, a (the newest first): its children a, b, c in Unity's order
PURR_TEST(children_from_forged_links_end)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    const Tree t = w.Tree;
    children_are(&w, 3, (purr_entity[]){t.a, t.b, t.c});

    // c's `previous` names a, so going back goes round: a, b, c, a... NextSibling(c) gives none, as a's next isn't c
    purr_world round = {0};
    forge(&w, t.c, true, t.a);
    taken(&w, &round);
    children_are(&round, 3, (purr_entity[]){t.a, t.b, t.c});

    // ...and a's `next` names c, so the links go round both ways: none ends, and FirstChild gives none. ChildCount
    // and Child stop at the world's slots
    purr_world both = {0};
    forge(&w, t.a, false, t.c);
    taken(&w, &both);
    PURR_CHECK(both.Tree.walked == 0 && purr_entity_is_null(both.Tree.walked0));
    PURR_CHECK(both.Tree.alike && both.Tree.deep == 1);
    PURR_CHECK(both.Tree.count > 0); // As many as it went through before it stopped

    // A child that names itself as the one before it
    purr_world self = {0};
    forge(&w, t.a, false, (purr_entity){0});
    forge(&w, t.c, true, (purr_entity){0});
    forge(&w, t.b, true, t.b);
    taken(&w, &self);
    PURR_CHECK(self.Tree.alike);
    PURR_CHECK(self.Tree.walked == 2 && same(self.Tree.walked0, t.a) && same(self.Tree.walked1, t.b));
    purr_world_free(&w);
    purr_world_free(&round);
    purr_world_free(&both);
    purr_world_free(&self);
}

// A prefab's children come in the order the prefab has them, and go with it
PURR_TEST(children_of_a_prefab_in_its_order)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    purr_world_tick(&w);
    act(&w, 8);
    PURR_CHECK(w.Tree.parts == 123); // Bow, Mast, Stern
    PURR_CHECK(w.Tree.mast == 45);   // Flag, Lamp
    PURR_CHECK(purr_entity_alive(&w.entities, w.Tree.mastSeen) && purr_entity_alive(&w.entities, w.Tree.lampSeen));
    const purr_entity ship = w.Tree.ship;
    act(&w, 9);
    PURR_CHECK(!purr_entity_alive(&w.entities, ship));
    PURR_CHECK(w.Tree.parts == 0 && w.Tree.mast == 0);
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Tree.mastSeen)); // ...with its children, and theirs
    PURR_CHECK(!purr_entity_alive(&w.entities, w.Tree.lampSeen));
    purr_world_free(&w);
}

PURR_TEST(children_of_the_local_world)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_views views = {0};
    purr_world_init(&w, 0.1f);
    purr_local_init(&local);
    purr_world_tick(&w);
    const uint64_t hash = purr_world_hash(&w);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views); // b, then a, given the root
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Grove.count == 2 && local.Grove.kids == 2);
    PURR_CHECK(same(local.Grove.first, local.Grove.b));
    PURR_CHECK(same(local.Grove.second, local.Grove.a));
    PURR_CHECK(purr_world_hash(&w) == hash); // The local world's links are no part of the match
    purr_world_free(&w);
    purr_local_free(&local);
}
