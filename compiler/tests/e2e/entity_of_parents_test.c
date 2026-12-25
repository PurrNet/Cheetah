// SetParent through Entity<T> references in a game whose systems read `position` (entity_of_parents.purr): the
// links purrc reckoned are the links the ticks leave, and a reference that says what isn't so links nothing.
// In a build that checks (PURR_PARENT_CHECKS, the sanitizer builds) a tick that left a Mover or a Pin under a
// Transform would stop the program, as purrc compiled their `position` as their own localPosition.

#include "game.h"
#include "purr_test.h"

#define TICKS 6

static purr_entity at_index(const purr_list list, const int32_t i)
{
    const purr_entity *e = purr_list_at(list, i, sizeof(purr_entity));
    return e ? *e : (purr_entity){0};
}

static bool is(const purr_float3 v, const float x, const float y, const float z) { return v.x == x && v.y == y && v.z == z; }

PURR_TEST(entity_of_parents_are_the_ones_purrc_reckoned)
{
    purr_world w = {0};
    purr_world_init(&w, 0.1f);
    const purr_entity hull = w.Fleet.hull, rack = w.Fleet.rack, mover = w.Fleet.mover;
    PURR_REQUIRE(purr_list_count(w.Fleet.crates) == 8 && purr_list_count(w.Fleet.pins) == 8);
    PURR_REQUIRE(purr_has_Mover(&w, mover) && !purr_has_Crate(&w, mover) && !purr_has_Rack(&w, hull));
    PURR_CHECK(purr_entity_equal(w.Fleet.fakeCrate, mover) && purr_entity_equal(w.Fleet.fakeRack, hull));
    for (int tick = 0; tick < TICKS; tick++) purr_world_tick(&w);
    // The references that are what they say: every crate under the hull, every pin under the rack
    PURR_CHECK(purr_entity_equal(w.Fleet.crateParent, hull));
    PURR_CHECK(purr_entity_equal(w.Fleet.pinParent, rack));
    // The Mover said to be a Crate was given no parent
    PURR_CHECK(purr_entity_equal(w.Fleet.moverParent, (purr_entity){0}));
    for (int32_t i = 0; i < 8; i++) {
        // A crate's position is under the hull's Transform; a pin's rack has none, so it is where it was
        PURR_CHECK(is(purr_get_Crate(&w, at_index(w.Fleet.crates, i)).at, 10.0f + (float)i, 23.0f, 34.0f));
        PURR_CHECK(is(purr_get_Pin(&w, at_index(w.Fleet.pins, i)).at, (float)i, 5.0f, 6.0f));
    }
    PURR_CHECK(is(purr_get_Mover(&w, mover).at, 0.0f, 1.0f, 2.0f));
    purr_world_free(&w);
}
