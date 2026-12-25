#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, kept, replay;
static purr_local local;
static purr_views views;
static purr_entity mine, theirs, nobodys; // Player 0's, player 1's, no player's

typedef struct sent {
    uint8_t bytes[PURR_COMMAND_BYTES];
    uint32_t size;
} sent;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    mine = purr_entity_in_slot(&world.entities, 1);
    theirs = purr_entity_in_slot(&world.entities, 2);
    nobodys = purr_entity_in_slot(&world.entities, 3);
    PURR_REQUIRE(purr_get_Owner(&world, mine).player.id == purr_player_from_index(0).id);
    PURR_REQUIRE(purr_get_Owner(&world, theirs).player.id == purr_player_from_index(1).id);
    PURR_REQUIRE(!purr_has_Owner(&world, nobodys));
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
}

// A view's command for `target`, as the session would take it: its bytes, whoever then sends them
static void command(sent *out, const int which, const purr_entity target)
{
    local.UI.which = which;
    local.UI.target = target;
    local.UI.send = true;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    out->size = 0;
    const uint8_t *bytes = purr_local_command(&local, 0, &out->size);
    PURR_REQUIRE(bytes && out->size > 0 && out->size <= PURR_COMMAND_BYTES);
    memcpy(out->bytes, bytes, out->size);
    purr_local_command_sent(&local, 0);
}

static void from(const int player, const uint32_t sequence, const sent *c)
{
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(player), 0, sequence, c->bytes, c->size));
}

PURR_TEST(command_with_ownership_runs_only_for_the_senders_entity)
{
    start();
    sent poke_mine, poke_theirs, poke_nobodys;
    command(&poke_mine, 0, mine);
    command(&poke_theirs, 0, theirs);
    command(&poke_nobodys, 0, nobodys);
    from(0, 1, &poke_mine);    // Its own: runs
    from(1, 1, &poke_mine);    // Another player's entity: dropped
    from(1, 2, &poke_theirs);  // Player 1's own: runs
    from(0, 2, &poke_nobodys); // Nobody's: dropped
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, mine).value == 5 && purr_get_Counter(&world, mine).pokes == 1);
    PURR_CHECK(purr_get_Counter(&world, theirs).value == 5 && purr_get_Counter(&world, theirs).pokes == 1);
    PURR_CHECK(purr_get_Counter(&world, nobodys).value == 0 && purr_get_Counter(&world, nobodys).pokes == 0);
    // Dropped as a guard drops one: it was handled, and sending it again is a resend
    PURR_CHECK(purr_game_api.command_sequence(&world, purr_player_from_index(1), 0) == 2);
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(1), 0, 1, poke_mine.bytes, poke_mine.size));
    purr_world_free(&world);
    purr_local_free(&local);
}

PURR_TEST(command_without_ownership_runs_for_everyone_elses_and_names_its_sender)
{
    start();
    sent steal_mine, steal_theirs, steal_nobodys;
    command(&steal_mine, 1, mine);
    command(&steal_theirs, 1, theirs);
    command(&steal_nobodys, 1, nobodys);
    from(0, 1, &steal_mine);    // Its own: dropped
    from(0, 2, &steal_theirs);  // Player 1's: runs
    from(1, 1, &steal_nobodys); // Nobody's: runs
    from(1, 2, &steal_theirs);  // Player 1's own: dropped
    purr_world_copy(&kept, &world);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, mine).value == 0);
    PURR_CHECK(purr_get_Counter(&world, theirs).value == -2);
    PURR_CHECK(purr_get_Counter(&world, nobodys).value == -2);
    PURR_CHECK(world.Log.stolen == 4 && world.Log.seen == 2);
    PURR_CHECK(world.Log.last.id == purr_player_from_index(1).id); // The last that ran was player 1's
    // The same commands again, from the copy taken before the tick: the same world
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
    purr_local_free(&local);
}

// `Poke(...)` in a view that runs for an entity, with no entity named: the command is for that one
PURR_TEST(command_called_with_no_entity_is_for_the_entity_the_code_runs_for)
{
    start();
    local.UI.own = true;
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    sent own = {0};
    const uint8_t *bytes = purr_local_command(&local, 0, &own.size);
    PURR_REQUIRE(bytes && own.size > 0 && own.size <= PURR_COMMAND_BYTES);
    memcpy(own.bytes, bytes, own.size);
    purr_local_command_sent(&local, 0);
    PURR_CHECK(purr_local_command(&local, 0, &(uint32_t){0}) == NULL); // One call, of the one entity player 0 owns
    from(0, 1, &own);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, mine).value == 9 && purr_get_Counter(&world, mine).pokes == 1);
    PURR_CHECK(purr_get_Counter(&world, theirs).value == 0 && purr_get_Counter(&world, nobodys).value == 0);
    purr_world_free(&world);
    purr_local_free(&local);
}

// A system calls a command as a view does. Nothing is sent: it's queued, and runs at the end of the tick for
// every entity it was called for, whoever owns it, with no player for its sender
PURR_TEST(command_called_by_the_match_runs_with_no_player_and_no_network)
{
    start();
    world.Log.tithe = true;
    purr_world_copy(&kept, &world);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, mine).value == 1 && purr_get_Counter(&world, mine).pokes == 1);
    PURR_CHECK(purr_get_Counter(&world, theirs).value == 1 && purr_get_Counter(&world, theirs).pokes == 1);
    PURR_CHECK(purr_get_Counter(&world, nobodys).value == 1 && purr_get_Counter(&world, nobodys).pokes == 1);
    PURR_CHECK(!world.Log.tithe);
    // No player's sequence moved: no player sent anything
    PURR_CHECK(purr_game_api.command_sequence(&world, purr_player_from_index(0), 0) == 0);
    purr_world_tick(&world); // Once: the tick after calls nothing
    PURR_CHECK(purr_get_Counter(&world, mine).pokes == 1);
    world.Log.levy = true;
    world.Log.last = purr_player_from_index(1);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Counter(&world, mine).value == -2 && purr_get_Counter(&world, theirs).value == -2);
    PURR_CHECK(purr_get_Counter(&world, nobodys).value == -2);
    PURR_CHECK(world.Log.stolen == 9 && world.Log.seen == 3 && world.Log.last.id == 0);
    // The same ticks again from a copy: the same world
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    purr_world_tick(&replay);
    replay.Log.levy = true;
    replay.Log.last = purr_player_from_index(1);
    purr_world_tick(&replay);
    PURR_CHECK(purr_world_hash(&replay) == purr_world_hash(&world));
    purr_world_free(&world);
    purr_world_free(&kept);
    purr_world_free(&replay);
    purr_local_free(&local);
}
