#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world replay;
static purr_world snapshot;
static purr_local local;
static purr_views views;

PURR_TEST(singleton_params_mutate_explicit_values_and_keep_readonly_snapshots)
{
    purr_world_init(&world, 0.25f);
    PURR_CHECK(world.Duel.points == 10 && world.Duel.calls == 0); // Handler's whole-value assignment.
    purr_world_tick(&world);
    PURR_CHECK(world.Trace.before == 10 && world.Trace.after == 14);
    PURR_CHECK(world.Duel.points == 14 && world.Duel.calls == 2);
    PURR_CHECK(world.Trace.methodCalls == 1 && world.Trace.dt == 0.25f);
    PURR_CHECK(world.Ledger.before == 0 && purr_list_count(world.Ledger.marks) == 2);
    PURR_CHECK(world.Ledger.actionBefore == 1 && world.Ledger.actionAfter == 2);
    PURR_CHECK(world.Ledger.beforeFirst == 0 && world.Ledger.actionFirst == 1 && world.Ledger.callbacks == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Trace.before == 14 && world.Trace.after == 18);
    PURR_CHECK(world.Ledger.before == 2 && purr_list_count(world.Ledger.marks) == 4);
    PURR_CHECK(world.Ledger.actionBefore == 3 && world.Ledger.actionAfter == 4);
    PURR_CHECK(world.Ledger.beforeFirst == 111 && world.Ledger.actionFirst == 121 && world.Ledger.callbacks == 2);
    purr_world_free(&world);
}

PURR_TEST(singleton_params_local_helpers_views_and_readonly_sample)
{
    purr_world_init(&world, 0.25f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, (purr_player_id){1}, 20, true, true, "K7QF2M");
    purr_world_tick(&world);
    const uint64_t before = purr_world_hash(&world);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Display.points == 14 && local.Display.copyPoints == 114);
    PURR_CHECK(local.Display.frames == 1 && local.Display.copyFrames == 2);
    PURR_CHECK(local.Display.methodCalls == 1 && local.Display.server);
    PURR_CHECK(local.Display.paint == 19 && local.Duel_local.paint == 19 && local.Duel_local.marks == 8);
    PURR_CHECK(world.Duel.points == 14 && purr_world_hash(&world) == before);
    const purr_devices devices = {0};
    const purr_input input = purr_input_sample(&devices, &local);
    PURR_CHECK(input.frames == 1 && local.Display.frames == 1); // Sample's helper cannot mutate the source.

    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Display.frames == 2 && local.Duel_local.paint == 33 && local.Duel_local.marks == 9);
    world.Reset.now = true;
    purr_world_tick(&world); // Whole-value replacement changes match fields and retains the local sidecar.
    PURR_CHECK(world.Duel.points == 14 && world.Duel.calls == 2);
    PURR_CHECK(local.Duel_local.paint == 33 && local.Duel_local.marks == 9);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(singleton_params_snapshots_and_replay_have_the_same_match)
{
    purr_world_init(&world, 0.25f);
    purr_world_init(&replay, 0.25f);
    for (int tick = 0; tick < 64; tick++) {
        purr_world_copy(&snapshot, &world);
        const uint64_t before = purr_world_hash(&snapshot);
        const int32_t points = snapshot.Duel.points;
        purr_world_tick(&world);
        purr_world_tick(&replay);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&replay));
        PURR_REQUIRE(purr_world_hash(&snapshot) == before && snapshot.Duel.points == points);
        PURR_REQUIRE(world.Trace.before == points && world.Trace.after == points + 4);
    }
    // The same semantic result is pinned on native and WASI, including alias copies.
    PURR_CHECK(world.Duel.points == 266 && world.Duel.calls == 128);
    PURR_CHECK(world.Trace.before == 262 && world.Trace.after == 266);
    PURR_CHECK(world.Ledger.before == 126 && purr_list_count(world.Ledger.marks) == 128);
    PURR_CHECK(world.Ledger.actionBefore == 127 && world.Ledger.actionAfter == 128);
    PURR_CHECK(world.Ledger.beforeFirst == 7551 && world.Ledger.actionFirst == 7561 && world.Ledger.callbacks == 64);
    purr_text_use(&world.heap, NULL);
    PURR_CHECK(*(const int32_t *)purr_list_at(world.Ledger.marks, 0, sizeof(int32_t)) == 7671);
    PURR_CHECK(*(const int32_t *)purr_list_at(world.Ledger.marks, 127, sizeof(int32_t)) == 128);
    PURR_CHECK(purr_text_read(&world.heap, world.Ledger.title).bytes == 133); // "start" and two marks per tick.
    purr_world_free(&snapshot);
    purr_world_free(&replay);
    purr_world_free(&world);
}
