// Rounds taken out from under a holder that is saved off and put back, in a game written in C# with no SetActive
// (compiler/csharp/tests/identity-active-moved, whose lowered Purr this is, with its bake.purr for what Unity's build
// declares, its objects.tprefab for what it writes of the Rig, and identity_active_moved_scene.purr for the scene that
// holds the Level). In Unity a round is on once it's out, and off once it's back in, with every message of a turn.
//
// The Rack's tick k changes the parents, and what each change sends is heard as that tick ends. A round that is on
// counts its updates from the tick after, and its coroutine counts `flown` from its Start on.

#include "game.h"
#include "purr_test.h"

#include <stdio.h>

static purr_world world;

static purr_entity numbered(const int n)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Round(&world, e) && purr_get_Round(&world, e).n == n) return e;
    }
    return (purr_entity){0};
}

static bool rack(Rack *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Rack(&world, e)) continue;
        *out = purr_get_Rack(&world, e);
        return true;
    }
    return false;
}

static bool off(const int n)
{
    return purr_has_UnityEngine_Inactive(&world, numbered(n));
}

// Whether round `n` heard so much, and flew and updated so often: printed where it didn't
static bool heard(const int n, const int awakes, const int enables, const int disables, const int starts, const int updates, const int flown)
{
    const Round r = purr_get_Round(&world, numbered(n));
    const bool same = r.awakes == awakes && r.enables == enables && r.disables == disables && r.starts == starts && r.updates == updates && r.flown == flown;
    if (!same)
        printf("    round %d: %d awakes, %d enables, %d disables, %d starts, %d updates, flown %d\n", n, r.awakes, r.enables, r.disables, r.starts, r.updates,
               r.flown);
    return same;
}

static void to_tick(const int k)
{
    Rack r = {0};
    purr_world_tick(&world);
    PURR_CHECK(rack(&r) && r.ticks == k);
}

PURR_TEST(identity_active_moved_a_change_of_parent_turns)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Rack r = {0};
    // The scene's Level makes the Rig as the first tick ends
    for (int i = 0; i < 4 && !(rack(&r) && r.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(rack(&r) && r.ticks == 1);
    for (int n = 1; n <= 4; n++) PURR_CHECK(off(n) && heard(n, 0, 0, 0, 0, 0, 0));

    // 2: the first out of the holder: it wakes, is enabled and starts, where it was in the world
    to_tick(2);
    PURR_CHECK(!off(1) && heard(1, 1, 1, 0, 1, 0, 1));
    const Transform at = purr_get_Transform(&world, numbered(1));
    PURR_CHECK(at.localPosition.x == 1.0f && at.localPosition.y == 5.0f);
    to_tick(3);
    PURR_CHECK(heard(1, 1, 1, 0, 1, 1, 2));

    // 4: back in, off from the next tick on, and its coroutine goes no further, as in the frame Unity turns it off
    to_tick(4);
    PURR_CHECK(off(1) && heard(1, 1, 1, 1, 1, 2, 2));
    to_tick(5);
    PURR_CHECK(heard(1, 1, 1, 1, 1, 2, 2));

    // 6: out again, by `parent = null`: enabled again, and neither woken nor started twice
    to_tick(6);
    PURR_CHECK(!off(1) && heard(1, 1, 2, 1, 1, 2, 2));

    // 7: the second under the Rack, which is on (`b?.transform.SetParent(...)`)
    to_tick(7);
    PURR_CHECK(heard(1, 1, 2, 1, 1, 3, 2));
    PURR_CHECK(!off(2) && heard(2, 1, 1, 0, 1, 0, 1));

    // 8: the third by a method that is one line, and 9: back in by `parent = holder`
    to_tick(8);
    PURR_CHECK(!off(3) && heard(3, 1, 1, 0, 1, 0, 1));
    to_tick(9);
    PURR_CHECK(off(3) && heard(3, 1, 1, 1, 1, 1, 1));
    PURR_CHECK(off(4) && heard(4, 0, 0, 0, 0, 0, 0));

    // 10: all the holder still has let go of at once: the third is enabled again, and the fourth wakes and starts
    to_tick(10);
    PURR_CHECK(!off(3) && heard(3, 1, 2, 1, 1, 1, 1));
    PURR_CHECK(!off(4) && heard(4, 1, 1, 0, 1, 0, 1));
    to_tick(11);
    PURR_CHECK(heard(1, 1, 2, 1, 1, 7, 2) && heard(2, 1, 1, 0, 1, 4, 5) && heard(3, 1, 2, 1, 1, 2, 1) && heard(4, 1, 1, 0, 1, 1, 2));

    // ...and the holder is off as it was saved
    rack(&r);
    PURR_CHECK(purr_has_UnityEngine_Inactive(&world, r.holder) && purr_has_UnityEngine_InactiveSelf(&world, r.holder));
    purr_world_free(&world);
}
