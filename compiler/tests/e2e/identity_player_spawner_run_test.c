// The Unity package's Player Spawner, played (compiler/csharp/tests/identity-player-spawner, whose lowered Purr this is):
// one that despawns the body of a player who leaves, at x = 1, and one that doesn't, at x = 5. A player who comes back
// goes on in the body they still have, and somebody new given their number gets a body of their own and steers no other
// (PlayerJoined.rejoined). Unreal's is played by the same test
// (unreal_player_spawner_run_test.c).

#include <string.h>

#include "game.h"
#include "purr_test.h"

#ifndef PURR_HAS_BODY // What the class given to each player is asked by
#define PURR_HAS_BODY purr_has_Avatar
#endif

static purr_world world;

typedef struct { int all, theirs; purr_entity last; } bodies;

// The bodies at `x`, how many are `player`'s, and one of those
static bodies at(const float x, const purr_player_id player)
{
    bodies found = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !PURR_HAS_BODY(&world, e)) continue;
        if (purr_get_Transform(&world, e).localPosition.x != x) continue;
        found.all++;
        if (!purr_has_Owner(&world, e) || purr_get_Owner(&world, e).player.id != player.id) continue;
        found.theirs++;
        found.last = e;
    }
    return found;
}

// A join or a leave is heard at the end of the tick, and what it spawns is there in the next
static void run(void)
{
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
}

static bool same(const purr_entity a, const purr_entity b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

PURR_TEST(player_spawner_gives_who_comes_back_the_body_they_still_have)
{
    const purr_player_id player = purr_player_from_index(1);
    purr_world_init(&world, 1.0f / 50.0f);
    run();
    purr_world_player_joined(&world, player);
    run();
    PURR_CHECK(at(1, player).all == 1 && at(1, player).theirs == 1);
    PURR_CHECK(at(5, player).all == 1 && at(5, player).theirs == 1);
    const purr_entity kept = at(5, player).last;

    purr_world_player_left(&world, player);
    run();
    PURR_CHECK(at(1, player).all == 0);
    PURR_CHECK(at(5, player).all == 1);

    // Back: a new body where theirs was despawned, and theirs where it wasn't
    purr_world_player_joined(&world, player);
    run();
    PURR_CHECK(at(1, player).all == 1 && at(1, player).theirs == 1);
    PURR_CHECK(at(5, player).all == 1 && at(5, player).theirs == 1 && same(at(5, player).last, kept));

    // ...and with no PlayerLeft before it, as in a match loaded from a checkpoint: both are theirs still
    const purr_entity first = at(1, player).last;
    purr_world_player_joined(&world, player);
    run();
    PURR_CHECK(at(1, player).all == 1 && at(1, player).theirs == 1 && same(at(1, player).last, first));
    PURR_CHECK(at(5, player).all == 1 && at(5, player).theirs == 1 && same(at(5, player).last, kept));

    // Somebody new with their number: a body of their own in each, and the one that stays is nobody's
    purr_world_player_left(&world, player);
    run();
    purr_world_player_replaced(&world, player);
    purr_world_player_joined(&world, player);
    run();
    PURR_CHECK(at(1, player).all == 1 && at(1, player).theirs == 1);
    PURR_CHECK(at(5, player).all == 2 && at(5, player).theirs == 1 && !same(at(5, player).last, kept));

    // Which is the one they come back to
    const purr_entity own = at(5, player).last;
    purr_world_player_left(&world, player);
    run();
    purr_world_player_joined(&world, player);
    run();
    PURR_CHECK(at(5, player).all == 2 && at(5, player).theirs == 1 && same(at(5, player).last, own));
    purr_world_free(&world);
}
