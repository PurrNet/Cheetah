#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world shared;
static purr_world kept;

// What every counter holds, added up.
static int64_t total(const purr_world *w, int64_t *seen)
{
    int64_t sum = 0;
    *seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Counter(w, e)) continue;
        const Counter c = purr_get_Counter(w, e);
        sum += c.value;
        *seen += c.seen;
    }
    return sum;
}

PURR_TEST(world_sets_this_entitys_own_beside_a_read_parameter)
{
    purr_world_init(&world, 1.0f);
    for (int t = 0; t < 20; t++) purr_world_tick(&world);
    // Every counter climbed to its target a tick at a time, each tick's Set
    // going on from the one before
    int64_t targets = 0;
    int slow = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Counter(&world, e)) continue;
        const Counter c = purr_get_Counter(&world, e);
        if (purr_has_Slow(&world, e)) {
            // The handler went on raising its target, through its own Set
            PURR_CHECK(c.target > 3 && c.value >= c.target - 1);
            slow = c.value;
        } else {
            PURR_CHECK(c.value == c.target);
            targets += c.target;
        }
    }
    int64_t expected = 0;
    for (int i = 0; i < 5000; i++) expected += i % 7;
    PURR_CHECK(targets == expected && slow > 3);
    int64_t seen;
    PURR_CHECK(total(&world, &seen) == expected + slow);
    PURR_CHECK(seen == expected + slow);           // Get after the Set had what was set
    PURR_CHECK(world.Tally.set == expected + slow); // One Set for each step up
    PURR_CHECK(world.Tally.stale == 0);            // The parameter didn't follow the Set
    purr_world_free(&world);
}

// Whether a snapshot shares the world's pages makes no difference: with one,
// a Set gives the page a copy of its own while the system goes on reading the
// rest of its rows where they were.
PURR_TEST(world_set_own_is_the_same_under_a_snapshot)
{
    purr_world_init(&world, 1.0f);
    purr_world_init(&shared, 1.0f);
    for (int t = 0; t < 12; t++) {
        purr_world_tick(&world);
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&shared);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before); // And the snapshot is as it was
    }
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
}
