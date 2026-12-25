#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Entity handles are allocated as spawns are recorded. The Main scene is first;
// its Setup spawns a, b, c, a vanisher, a bomb, the player and a mirror; then,
// while those changes apply, the player's weapon and the loot it drops.
static purr_entity A;
static purr_entity C;
static purr_entity PLAYER;
static purr_entity WEAPON;
static purr_entity PLAYER_LOOT;

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(events_sent_in_main_are_handled_as_it_applies)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    // a took 1, then 2 more that the mirror passed on in a later round.
    PURR_REQUIRE(purr_has_Health(&world, A));
    PURR_CHECK(purr_get_Health(&world, A).value == 7);
    // a, b, the mirror, the player, and the mirror's Hit passed on to a.
    PURR_CHECK(world.Stats.hits == 5);
    PURR_CHECK(world.Stats.pings == 1);
    PURR_CHECK(world.commands.count == 0 && world.commands.pages == 0);
}

PURR_TEST(events_handlers_run_in_order)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    PURR_CHECK(world.Stats.order == 213); // Zeroth has [Before(First)]
}

PURR_TEST(events_spawned_and_destroyed_run_as_changes_apply)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    // The Main scene, seven from its Setup, the player's weapon, and the loot the player dropped.
    PURR_CHECK(world.Stats.spawned == 10);
    PURR_REQUIRE(purr_has_Weapon(&world, WEAPON));
    PURR_CHECK(purr_entity_equal(purr_get_Weapon(&world, WEAPON).owner, PLAYER));
    // The player's Hit took all its health, so TakeHit destroyed it, and
    // DropLoot read its Target as it went.
    PURR_CHECK(!purr_entity_alive(&world.entities, PLAYER));
    PURR_CHECK(world.Stats.destroyed == 1);
    PURR_REQUIRE(purr_has_Loot(&world, PLAYER_LOOT));
    PURR_CHECK(purr_get_Loot(&world, PLAYER_LOOT).from == 7);
}

PURR_TEST(events_follow_the_order_they_were_recorded_in)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    ticks(1);
    // The bomb's Hit came before its Destroy.
    PURR_CHECK(purr_get_Health(&world, A).value == 3);
    // c was destroyed before its Hit's turn, so that Hit was dropped.
    PURR_CHECK(!purr_entity_alive(&world.entities, C));
    PURR_CHECK(world.Stats.hits == 6);
    PURR_CHECK(world.Stats.destroyed == 2);
    PURR_CHECK(world.Stats.spawned == 11);
}

PURR_TEST(events_sent_to_the_world)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    ticks(2);
    PURR_CHECK(world.Stats.rounds == 0);
    ticks(1);
    PURR_CHECK(world.Stats.rounds == 1);
}

PURR_TEST(events_player_joined_waits_for_the_next_tick)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    purr_world_player_joined(&world, purr_player_from_index(2));
    PURR_CHECK(world.Stats.joined == 0);
    ticks(1);
    PURR_CHECK(world.Stats.joined == 1);
    PURR_CHECK(purr_player_index(world.Stats.lastJoined) == 2);
}

// A change is queued with the bytes it has, not the biggest change's: a game's
// fattest spawn would otherwise be what every event costs to record and read.
PURR_TEST(events_are_queued_with_their_own_bytes)
{
    purr_world_init(&world, 1.0f);
    A = purr_entity_in_slot(&world.entities, 1);
    C = purr_entity_in_slot(&world.entities, 3);
    PLAYER = world.Stats.armedPlayer;
    WEAPON = purr_entity_in_slot(&world.entities, 8);
    PLAYER_LOOT = purr_entity_in_slot(&world.entities, 9);
    const uint32_t joined = (PURR_COMMAND_SIZE(event_PlayerJoined) + 7u) & ~7u; // In whole eights
    PURR_CHECK(joined < sizeof(purr_command)); // The spawns take more
    // Players joining wait in the queue for the next tick
    purr_world_player_joined(&world, purr_player_from_index(1));
    purr_world_player_joined(&world, purr_player_from_index(2));
    PURR_REQUIRE(world.commands.count == 2 && world.commands.pages == 1);
    PURR_CHECK(world.commands.page[0]->used == 2u * joined);
    purr_queue_place at = {0, 0};
    const purr_command *first = purr_queue_next(&world.commands, &at);
    const purr_command *second = purr_queue_next(&world.commands, &at);
    PURR_CHECK(first->size == joined && purr_player_index(first->data.event_PlayerJoined.player) == 1);
    PURR_CHECK(second->size == joined && purr_player_index(second->data.event_PlayerJoined.player) == 2);
    PURR_CHECK((const uint8_t *)second - (const uint8_t *)first == (ptrdiff_t)joined);

    // They're in its snapshots and its bytes, and a world unpacked from them has them
    static purr_world copy;
    purr_world_copy(&copy, &world);
    PURR_CHECK(copy.commands.count == 2 && purr_world_hash(&copy) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    static purr_world back;
    PURR_REQUIRE(purr_world_unpack(&back, bytes, size));
    PURR_CHECK(back.commands.count == 2 && purr_world_hash(&back) == purr_world_hash(&world));
    // Bytes that say a change is shorter than its kind needs are refused:
    // applying it would read past it. The first one's bytes are in the
    // world's, as they are in the queue.
    uint32_t queued_at = 0;
    for (uint32_t i = 0; i + joined <= size && !queued_at; i++) {
        if (memcmp(bytes + i, first, joined) == 0) queued_at = i;
    }
    PURR_REQUIRE(queued_at != 0);
    const uint32_t too_short = 8;
    memcpy(bytes + queued_at, &too_short, sizeof too_short);
    static purr_world refused;
    PURR_CHECK(!purr_world_unpack(&refused, bytes, size));
    purr_world_free(&refused);
    free(bytes);
    ticks(1);
    PURR_CHECK(world.commands.count == 0);
    purr_world_free(&copy);
    purr_world_free(&back);
}
