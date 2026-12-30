#include "game.h"
#include "purr_test.h"

static purr_world w;

static bool at(const purr_float3 v, const float x, const float y, const float z)
{
    return v.x == x && v.y == y && v.z == z;
}

static void step(const int32_t number)
{
    w.Probe.step = number;
    purr_world_tick(&w);
    w.Probe.step = 0;
}

PURR_TEST(prefab_loose_entities_are_made_with_the_tree_and_stand_under_nothing)
{
    purr_world_init(&w, 0.1f);
    step(1);
    const Probe p = w.Probe;
    PURR_CHECK(at(p.seen, 10, 1, 0) && at(p.seenMoved, 20, 1, 0));
    PURR_CHECK(p.barrelUnder && !p.gunUnder && p.sightUnder && p.children == 1);
    PURR_CHECK(p.heard == 123 && p.whose == 0);
    const Mount mount = purr_get_Mount(&w, p.made);
    PURR_CHECK(at(purr_get_Spot(&w, mount.gun).at, 30, 1, 7) && at(purr_get_Spot(&w, mount.shield).at, 35, 0, 0));
    PURR_CHECK(at(p.sightAt, 10, 1, 1) && at(p.sightMoved, 30, 1, 8));

    // Destroyed with what they're under, and with nothing else
    step(2);
    PURR_CHECK(w.Probe.apart);
    PURR_CHECK(!purr_entity_alive(&w.entities, p.made) && !purr_entity_alive(&w.entities, mount.barrel));
    PURR_CHECK(purr_entity_alive(&w.entities, mount.gun) && purr_entity_alive(&w.entities, mount.sight) && purr_entity_alive(&w.entities, mount.shield));
}

PURR_TEST(prefab_loose_entities_have_the_owner_the_prefab_was_spawned_with)
{
    purr_world_init(&w, 0.1f);
    step(3);
    PURR_CHECK(w.Probe.heard == 123 && w.Probe.whose == 111); // Before any of them hears that it's there
}
