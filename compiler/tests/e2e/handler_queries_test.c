#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world snapshot;
static purr_world replay;
static purr_local local;
static purr_views views;
static purr_devices devices;

PURR_TEST(handler_queries_observe_their_queue_turn_and_lifecycle)
{
    purr_world_init(&world, 1.0f / 60.0f);
    PURR_CHECK(world.Seen.spawns == 4 && world.Seen.spawnedMatches == 7);
    world.Seen.action = 1;
    purr_world_tick(&world);
    const int32_t counts[] = {2, 3, 2, 1};
    const int32_t sums[] = {31, 61, 50, 30};
    for (int i = 0; i < 4; i++) {
        PURR_CHECK(world.Seen.counts.at[i] == counts[i]);
        PURR_CHECK(world.Seen.sums.at[i] == sums[i]);
        PURR_CHECK(world.Seen.pairs.at[i] == counts[i] * counts[i]);
    }
    PURR_CHECK(world.Seen.empty == 0);
    PURR_CHECK(world.Seen.spawns == 5 && world.Seen.spawnedMatches == 10);
    PURR_CHECK(world.Seen.destroyed == 1 && world.Seen.destroyedOwn == 20 && world.Seen.destroyedQuery == 20);
    PURR_CHECK(!purr_has_Selected(&world, world.Seen.first));
    PURR_CHECK(!purr_entity_alive(&world.entities, world.Seen.second));
    purr_world_free(&world);
}

PURR_TEST(handler_queries_keep_structural_changes_deferred_and_parameter_copy_rules)
{
    purr_world_init(&world, 1.0f / 60.0f);
    world.Seen.action = 2;
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.culled == 2 && world.Seen.stillPresent == 2);
    PURR_CHECK(world.Seen.counts.at[0] == 0 && world.Seen.sums.at[0] == 0);
    PURR_CHECK(world.Seen.destroyed == 2 && world.Seen.destroyedQuery == 30);
    PURR_CHECK(world.Seen.ownDuring == 5);
    PURR_CHECK(world.Seen.ownAfter == 15 && world.Seen.queryAfter == 15);
    PURR_CHECK(purr_get_Actor(&world, world.Seen.actor).value == 15);
    purr_world_free(&world);
}

PURR_TEST(handler_queries_read_helper_writes_after_cow_and_replay_identically)
{
    purr_world_init(&world, 1.0f / 60.0f);
    world.Seen.action = 3;
    const bool first_before_second = purr_entity_compare(world.Seen.first, world.Seen.second) < 0;
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.before == (first_before_second ? 210 : 30)
        && world.Seen.after == (first_before_second ? 212 : 32) && world.Seen.dataRead == 10);
    PURR_CHECK(purr_get_Sample(&world, world.Seen.first).value == 11);
    PURR_CHECK(purr_get_Sample(&world, world.Seen.second).value == (first_before_second ? 201 : 200));
    PURR_CHECK(purr_list_count(purr_get_Sample(&world, world.Seen.first).data) == 3);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    PURR_CHECK(purr_get_Sample(&snapshot, snapshot.Seen.first).value == 10);
    PURR_CHECK(purr_get_Sample(&snapshot, snapshot.Seen.second).value == 20);
    purr_world_copy(&replay, &snapshot);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&replay);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}

static uint32_t submitted(uint8_t bytes[PURR_COMMAND_BYTES])
{
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
    uint32_t size = 0;
    const uint8_t *data = purr_local_command(&local, 0, &size);
    if (!data || size > PURR_COMMAND_BYTES) return 0;
    memcpy(bytes, data, size);
    return size;
}

PURR_TEST(handler_queries_in_global_and_targeted_commands)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    local.UI.shift = true;
    uint8_t bytes[PURR_COMMAND_BYTES];
    uint32_t size = submitted(bytes);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(1), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.commandRows == 0 && purr_get_Sample(&world, world.Seen.first).value == 10);
    purr_world_copy(&snapshot, &world);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_REQUIRE(purr_game_api.command(&snapshot, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_CHECK(world.Seen.commandRows == 0);
    purr_world_tick(&world);
    purr_world_tick(&snapshot);
    PURR_CHECK(world.Seen.commandRows == 2 && world.Seen.counts.at[0] == 2 && world.Seen.sums.at[0] == 44);
    PURR_CHECK(purr_world_hash(&snapshot) == purr_world_hash(&world));
    purr_local_command_sent(&local, 0);
    local.UI.target = world.Seen.actor;
    local.UI.targeted = true;
    size = submitted(bytes);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 2, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Actor(&world, world.Seen.actor).value == 42 && world.Seen.commandRows == 5);
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(0), 0, 2, bytes, size));
    purr_local_free(&local);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
