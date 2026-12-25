// Unity's collider kept in a field and made a trigger from code, in a game written in C# (compiler/csharp/tests/
// identity-colliders-kept, whose lowered Purr this is), run with the Box3D package: the field is the object's own
// collider, so `door.isTrigger = true` makes its shape a sensor, which the crate resting on it falls through and which
// hears it come in and go out; `this.door.isTrigger = false` makes it solid again, and `door.enabled = false` turns it
// off as GetComponent's does. Every number below is worked out by hand from the C#'s comments: 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool find_trapdoor(Trapdoor *out, Box3D_Box *box, Box3D_CollisionFilter *filter)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Trapdoor(&world, e) || !purr_has_Box3D_Box(&world, e) || !purr_has_Box3D_CollisionFilter(&world, e)) continue;
        *out = purr_get_Trapdoor(&world, e);
        *box = purr_get_Box3D_Box(&world, e);
        *filter = purr_get_Box3D_CollisionFilter(&world, e);
        return true;
    }
    return false;
}

// The crate's height
static bool crate_height(float *y)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Crate(&world, e) || !purr_has_Box3D_Body(&world, e)) continue;
        *y = purr_get_Box3D_Body(&world, e).position.y;
        return true;
    }
    return false;
}

static void tick_to(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
}

// Solid until the third tick, the crate on it. Made a trigger there: the Box's sensor at once, read so from the next
// tick, and the crate falls through, heard coming in once and going out once, and rests on the floor by the
// forty-ninth. Solid again on the fiftieth, the crate under it, which stays where it is; off on the fifty-fifth (the
// filter of no category and no mask, as GetComponent's), on again on the sixtieth on Default
PURR_TEST(identity_colliders_kept_run_a_kept_collider_made_a_trigger_and_turned_off)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Trapdoor t = {0};
    Box3D_Box box = {0};
    Box3D_CollisionFilter filter = {0};
    int tick = 0;
    float y = 0;
    tick_to(&tick, 2);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter) && crate_height(&y));
    PURR_CHECK(t.ticks == 2 && t.on && !t.trigger && !box.sensor);
    if (!(y > 0.65f)) printf("    the crate at tick %d is at %.7g, not on the Trapdoor\n", tick, y);
    PURR_CHECK(y > 0.65f);
    // Tick 3 makes it a trigger
    tick_to(&tick, 3);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter));
    PURR_CHECK(box.sensor && !t.trigger);
    tick_to(&tick, 4);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter));
    PURR_CHECK(t.trigger && t.on);
    // By tick 49 the crate has fallen through, and rests on the floor
    tick_to(&tick, 49);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter) && crate_height(&y));
    if (t.entered != 1 || t.left != 1) printf("    the Trapdoor heard %d in and %d out, not 1 and 1\n", t.entered, t.left);
    PURR_CHECK(t.entered == 1 && t.left == 1);
    if (!(fabsf(y + 0.8f) < 0.02f)) printf("    the crate at tick %d is at %.7g, not on the floor\n", tick, y);
    PURR_CHECK(fabsf(y + 0.8f) < 0.02f);
    PURR_CHECK(t.trigger);
    // Tick 50 makes it solid again through `this.door`
    tick_to(&tick, 51);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter) && crate_height(&y));
    PURR_CHECK(!box.sensor && !t.trigger && t.on);
    PURR_CHECK(fabsf(y + 0.8f) < 0.02f);
    PURR_CHECK(t.entered == 1 && t.left == 1);
    // Tick 55 turns it off through the field
    tick_to(&tick, 55);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter));
    PURR_CHECK(filter.category == 0 && filter.mask == 0);
    tick_to(&tick, 56);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter));
    PURR_CHECK(!t.on);
    // Tick 60 turns it on through GetComponent, the same collider, on Default
    tick_to(&tick, 61);
    PURR_REQUIRE(find_trapdoor(&t, &box, &filter) && crate_height(&y));
    PURR_CHECK(filter.category == 1 && filter.mask == 0x1FFFFFFFFLL);
    PURR_CHECK(t.on && !t.trigger && !box.sensor);
    PURR_CHECK(fabsf(y + 0.8f) < 0.02f);
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0x73A7597B318A16C6ull) printf("    the world's hash at tick %d is 0x%016llXull\n", tick, (unsigned long long)hash);
    PURR_CHECK(hash == 0x73A7597B318A16C6ull);
    purr_world_free(&world);
}
