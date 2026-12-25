// A method of the new object's called on the lines right after its Instantiate (compiler/csharp/tests/
// identity-made-calls, whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the
// prefabs and identity_made_calls_scene.purr for the scene that holds the Tower). Every number below is worked out by
// hand from the C#.
//
// The Tower, at x = 4, has the Launcher. At each odd tick k of its own it makes a Dart and, under `if (shot != null)`,
// calls the Shot's `Seek(this, k)`, which sets `from`, `power` and `seeking`: the Shot is made with them, at the
// Tower's place. At its ticks 2 and 4 it makes a Footman, sets its team to 2, calls `MoveTo(rally)` where it is
// `rallying` and `Hold(ticks)` where it isn't, then `Place((1, 2, 3))`, and is rallying no more: the first Unit is
// made Moving to (5, 0, 0) with no target, the second as the prefab has it but held at 4, both at (1, 2, 3)
// (Place's set is after the Instantiate's place, and wins). At its ticks 6 and 8 it makes one at its own place and
// keeps it in `last`, under `if (ticks < 7) unit.MoveTo(rally * 2)`: the first Moving to (10, 0, 0), the second as
// the prefab has it (team 1). At tick 3 it makes a Flare, which nothing asks anything of: its prefab's Transform is
// offered, and as no code reads one it has none.
//
// What a tick makes is there once the tick is over, and runs from the next: a Shot made at the Launcher's tick j
// has flown k - j times by the end of tick k, and at its second flight (tick j + 2) adds its power to the Launcher's
// hits. Its Awake reads the power Seek set (in Unity it would read the prefab's 1, which PCS0912 says), and its
// Start, which runs after the Awake in both, reads it too.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool launcher(Launcher *out, purr_entity *self)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Launcher(&world, e)) continue;
        *out = purr_get_Launcher(&world, e);
        *self = e;
        return true;
    }
    return false;
}

PURR_TEST(identity_made_calls_a_called_method_sets_what_the_object_is_made_with)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Launcher l = {0};
    purr_entity self = {0};
    // The scene's Tower is made in the first tick: the ticks until the Launcher has run once count for nothing
    for (int i = 0; i < 4 && !(launcher(&l, &self) && l.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(launcher(&l, &self) && l.ticks == 1);
    for (int k = 1; k <= 9; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(launcher(&l, &self) && l.ticks == k);
        // The hits of the Shots made at odd ticks j with j + 2 <= k, each its power j
        int hits = 0;
        for (int j = 1; j + 2 <= k; j += 2) hits += j;
        PURR_CHECK(l.hits == hits);
        int shots = 0, units = 0, flares = 0, seen = 0;
        purr_entity kept = {0};
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_entity_alive(&world.entities, e)) continue;
            seen++;
            if (purr_has_Shot(&world, e)) {
                const Shot s = purr_get_Shot(&world, e);
                const Transform at = purr_get_Transform(&world, e);
                shots++;
                // Seek's sets, made with the Shot: who shot it, at which tick, seeking
                PURR_CHECK(purr_entity_equal(s.from, self));
                PURR_CHECK(s.power % 2 == 1 && s.power <= k && s.seeking);
                PURR_CHECK(at.localPosition.x == 4 && at.localPosition.y == 0 && at.localPosition.z == 0);
                if (s.power < k) {
                    PURR_CHECK(s.awoke == s.power);
                    PURR_CHECK(s.started == s.power * 10);
                }
                PURR_CHECK(s.flown == k - s.power);
            } else if (purr_has_Unit(&world, e)) {
                const Unit u = purr_get_Unit(&world, e);
                const Transform at = purr_get_Transform(&world, e);
                units++;
                PURR_CHECK(purr_entity_is_null(u.attackTarget));
                PURR_CHECK(at.localPosition.y == 0 || (at.localPosition.y == 2 && at.localPosition.z == 3));
                if (at.localPosition.x == 1 && u.held == 0) {
                    // Trained rallying: the set before the calls, and MoveTo's and Place's
                    PURR_CHECK(u.team == 2 && u.state == UnitState_Moving);
                    PURR_CHECK(u.destination.x == 5 && u.destination.y == 0 && u.destination.z == 0);
                    PURR_CHECK(u.moved == k - 2);
                } else if (at.localPosition.x == 1) {
                    // ...and not: the prefab's state and destination, Hold's and Place's sets
                    PURR_CHECK(k >= 4 && u.team == 2 && u.held == 4 && u.state == UnitState_Idle);
                    PURR_CHECK(u.destination.x == 0 && u.destination.y == 0 && u.destination.z == 0 && u.moved == 0);
                } else if (u.state == UnitState_Moving) {
                    // Kept at tick 6, where the test is true: MoveTo's sets, at the Tower's place
                    PURR_CHECK(k >= 6 && at.localPosition.x == 4 && at.localPosition.z == 0);
                    PURR_CHECK(u.team == 1 && u.held == 0 && u.moved == k - 6);
                    PURR_CHECK(u.destination.x == 10 && u.destination.y == 0 && u.destination.z == 0);
                    if (k < 8) kept = e;
                } else {
                    // ...and at 8, where it is false: as the prefab has it
                    PURR_CHECK(k >= 8 && at.localPosition.x == 4 && at.localPosition.z == 0);
                    PURR_CHECK(u.team == 1 && u.held == 0 && u.moved == 0);
                    PURR_CHECK(u.destination.x == 0 && u.destination.y == 0 && u.destination.z == 0);
                    kept = e;
                }
            } else if (!purr_has_Launcher(&world, e) && !purr_has_Main(&world, e)) {
                // The Flare: its prefab's Transform is offered, and nothing reads one of it
                flares++;
                PURR_CHECK(!purr_has_Transform(&world, e));
            }
        }
        PURR_CHECK(shots == (k + 1) / 2);
        PURR_CHECK(units == (k >= 2) + (k >= 4) + (k >= 6) + (k >= 8));
        // The one kept is the last made at tick 6 or 8, and the Launcher is rallying only before its tick 2
        PURR_CHECK(purr_entity_equal(l.last, kept) && l.rallying == (k < 2));
        PURR_CHECK(flares == (k >= 3 ? 1 : 0));
        // ...and the scene's own entity and the Tower: nothing else
        PURR_CHECK(seen == 2 + shots + units + flares);
    }
    purr_world_free(&world);
}
