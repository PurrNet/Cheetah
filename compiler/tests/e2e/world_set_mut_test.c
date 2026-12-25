#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_SET_MUT_THREADS
#include "purr/platform.h"
#endif

static purr_world world, shared, kept, replay;

static purr_entity entity_at(purr_world *w, const int i)
{
    purr_text_use(&w->heap, NULL);
    return *(const purr_entity *)purr_list_at(w->Roster.rows, i, sizeof(purr_entity));
}

static void check_rows(purr_world *w, const int tick)
{
    for (int i = 0; i < 5000; i++) {
        const purr_entity e = entity_at(w, i);
        const purr_entity predecessor = entity_at(w, (i + 4999) % 5000);
        const bool overwritten_after_visit = purr_entity_compare(predecessor, e) > 0;
        const Counter counter = purr_get_Counter(w, e);
        const Seen seen = purr_get_Seen(w, e);
        PURR_REQUIRE(counter.index == i && counter.value == (overwritten_after_visit ? 22 : 21));
        PURR_REQUIRE(seen.own == 21 && seen.other == 21 && seen.stored == 20);
        PURR_REQUIRE(seen.entered == (overwritten_after_visit && tick == 1 ? 1 : 22));
        if (i >= 2048 || i % 2 == 0) {
            PURR_REQUIRE(purr_get_Indirect(w, e).value == 72);
            PURR_REQUIRE(seen.helper == 41 && seen.ordered == 107);
        } else {
            PURR_REQUIRE(purr_get_Indirect(w, e).value == 1);
            PURR_REQUIRE(seen.helper == 0 && seen.ordered == 0);
        }
    }
}

PURR_TEST(world_set_mut_updates_self_and_helpers_without_overwriting_other_rows)
{
    purr_world_init(&world, 1.0f);
    purr_world_init(&shared, 1.0f);
    const purr_entity valid = entity_at(&world, 0);
    world.Roster.absent = (purr_entity){valid.birth, valid.lineage ^ UINT64_C(1)};
    shared.Roster.absent = world.Roster.absent;
    for (int tick = 0; tick < 3; tick++) {
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_world_tick(&shared);
        check_rows(&world, tick + 1);
        check_rows(&shared, tick + 1);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before);
        PURR_REQUIRE(purr_scratch_mark() == 0);
    }
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    purr_world_free(&replay);
    PURR_REQUIRE(purr_world_unpack(&replay, bytes, size));
    free(bytes);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_tick(&replay);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_set_mut_replaces_the_active_container_ownership)
{
    purr_world_init(&world, 1.0f);
    world.Settings.mode = Mode_Heap;
    for (int tick = 0; tick < 4; tick++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        const Bag bag = purr_get_Bag(&world, world.Roster.bag);
        PURR_CHECK(bag.value == 21);
        purr_text_use(&world.heap, NULL);
        PURR_CHECK(purr_list_count(bag.data) == 3);
        PURR_CHECK(*(const int32_t *)purr_list_at(bag.data, 0, sizeof(int32_t)) == 21);
        PURR_CHECK(*(const int32_t *)purr_list_at(bag.data, 2, sizeof(int32_t)) == 55);
        PURR_CHECK(world.Results.copies == tick + 1 && world.Results.failures == 0);
        PURR_CHECK(purr_world_hash(&kept) == before && purr_scratch_mark() == 0);
    }
    purr_world_free(&world);
    purr_world_free(&kept);
}

PURR_TEST(world_set_mut_rebuilds_bindings_at_event_and_task_turns)
{
    purr_world_init(&world, 1.0f);
    world.Settings.mode = Mode_Events;
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Bag(&world, world.Roster.bag).value == 21);
    PURR_CHECK(world.Results.started == 1 && world.Results.ended == 0);
    world.Settings.mode = Mode_None;
    purr_world_copy(&kept, &world);
    const uint64_t before = purr_world_hash(&kept);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Bag(&world, world.Roster.bag).value == 22);
    PURR_CHECK(world.Results.started == 1 && world.Results.ended == 1);
    PURR_CHECK(world.Results.failures == 0);
    PURR_CHECK(purr_world_hash(&kept) == before);
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_set_mut_in_local_views)
{
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    world.Settings.mode = Mode_None;
    purr_local_init(&local);
    const uint64_t before = purr_world_hash(&world);
    for (int frame = 0; frame < 4; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Viewer.seen == 63);
    PURR_CHECK(purr_get_purr_local_component_LocalValue(&local, local.Viewer.entity).value == 21);
    PURR_CHECK(purr_world_hash(&world) == before);
    purr_world_free(&world);
    purr_local_free(&local);
}

PURR_TEST(world_set_mut_in_awaited_component_tasks)
{
    purr_world_init(&world, 1.0f);
    world.Settings.mode = Mode_Nested;
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Bag(&world, world.Roster.bag).value == 13);
    PURR_CHECK(world.Results.started == 1 && world.Results.ended == 0);
    world.Settings.mode = Mode_None;
    purr_world_copy(&kept, &world);
    const uint64_t before = purr_world_hash(&kept);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Bag(&world, world.Roster.bag).value == 21);
    PURR_CHECK(world.Results.started == 1 && world.Results.ended == 1 && world.Results.failures == 0);
    PURR_CHECK(purr_world_hash(&kept) == before && purr_scratch_mark() == 0);
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_set_mut_in_authenticated_command_dispatch)
{
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    world.Settings.mode = Mode_None;
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    local.Viewer.submit = true;
    local.Viewer.target = world.Roster.bag;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&local, 0, &size);
    PURR_REQUIRE(bytes && size);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Bag(&world, world.Roster.bag).value == 23);
    purr_world_free(&world);
    purr_local_free(&local);
}

#ifdef PURR_SET_MUT_THREADS
PURR_TEST(world_set_mut_context_is_local_to_threaded_invocations)
{
    const purr_jobs *jobs = purr_platform_jobs();
    purr_world_init(&world, 1.0f);
    purr_world_init(&shared, 1.0f);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_world_tick_on(&shared, jobs);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before);
    }
    check_rows(&shared, 3);
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
}
#endif
