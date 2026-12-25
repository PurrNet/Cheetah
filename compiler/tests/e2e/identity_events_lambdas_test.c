// Lambdas subscribed to C# events by simulated scripts, as the C# front end lowers them (compiler/csharp/tests/
// identity-events-lambdas, whose expected Purr this game is): what CardGame's `player.Died += c =>
// SetPhase(Phase.Defeat);` and its kind do, run tick by tick, and through a copy and a packed world as a snapshot and a
// rollback have them.
//
// The scene: the player, a Combatant with 3 hp; an ally, a Combatant with 9; and a TurnManager (bonus 1). Its Start
// subscribes to the player's `Died`, in this order, `c => SetPhase(Phase.Defeat)`, a lambda that keeps the local
// `reward` (5 + bonus = 6) and adds it to `bonus`, takes off a lambda of its own (nothing: C#'s rule), a lambda that
// keeps the ally and calls its Cheer(2), and (through the static Watch) a static method's lambda that counts the
// defeats; and to the player's `Hurt`, through Track(3), a lambda that keeps the parameter 3 and adds the hp left
// times 3 to `total`, then a lambda that moves the TurnManager's own transform right when 1 hp is left. Each
// [Simulate] tick each Combatant loses 1 hp and raises `Hurt` with what is left, and `Died` at 0: the player dies in
// the third tick. Last, Start subscribes to `Died` a lambda that hands the TurnManager to a static helper, whose call of
// its Defeated sends the TurnManager's own entity `Lost`, which its [On<T>] counts. The methods append a digit to the static `TurnManager.order`: SetPhase 1, the reward's lambda 2,
// Cheer 3, the static lambda 4. Every number below is worked out by hand from the C#.
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity PLAYER, ALLY, MANAGER;

static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    PLAYER = purr_entity_in_slot(&world.entities, 1);
    ALLY = purr_entity_in_slot(&world.entities, 2);
    MANAGER = purr_entity_in_slot(&world.entities, 3);
}

static Combatant player(const purr_world *w) { return purr_get_Combatant(w, PLAYER); }
static TurnManager manager(const purr_world *w) { return purr_get_TurnManager(w, MANAGER); }

// The subscriptions the player's `Died` keeps, as which (1 to 4 the TurnManager's lambdas in Start, numbered in the
// files' order, 5 the static one, whose who is no entity, subscribed before the fourth), with what each keeps: the
// reward 6 in the second, the ally in the third
static bool died_list(const purr_world *w)
{
    const purr_list list = player(w).Died;
    if (purr_list_count(list) != 5) return false;
    const purr_entity none = {0};
    const int32_t which[] = {1, 2, 3, 5, 4};
    for (int32_t i = 0; i < 5; i++) {
        const PurrHeard_Combatant_Died *heard = purr_list_at(list, i, sizeof *heard);
        if (heard == NULL || heard->which != which[i]) return false;
        if (!purr_entity_equal(heard->who, i == 3 ? none : MANAGER)) return false;
        if (heard->reward2 != (i == 1 ? 6 : 0)) return false;
        if (!purr_entity_equal(heard->friend3, i == 2 ? ALLY : none)) return false;
    }
    return true;
}

// The subscriptions the player's `Hurt` keeps: Track's lambda (2, keeping 3), then the one that moves (1)
static bool hurt_list(const purr_world *w)
{
    const purr_list list = player(w).Hurt;
    if (purr_list_count(list) != 2) return false;
    const PurrHeard_Combatant_Hurt *first = purr_list_at(list, 0, sizeof *first);
    const PurrHeard_Combatant_Hurt *second = purr_list_at(list, 1, sizeof *second);
    return first != NULL && second != NULL && first->which == 2 && first->weight2 == 3 && purr_entity_equal(first->who, MANAGER)
           && second->which == 1 && second->weight2 == 0 && purr_entity_equal(second->who, MANAGER);
}

// A raise calls each lambda subscribed, inside it, in the order they were subscribed, each with what it kept when it
// was subscribed; the `-=` of a lambda took nothing off; the line after the raise sees what they changed.
PURR_TEST(identity_events_lambdas_a_raise_calls_each_lambda_with_what_it_kept)
{
    start();
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Combatant(&world, PLAYER) && purr_has_Combatant(&world, ALLY) && purr_has_TurnManager(&world, MANAGER));
    PURR_CHECK(died_list(&world) && hurt_list(&world));
    PURR_CHECK(purr_list_count(purr_get_Combatant(&world, ALLY).Died) == 0 && purr_list_count(purr_get_Combatant(&world, ALLY).Hurt) == 0);
    // The first hit: `Hurt` handed 2 called Track's lambda (2 * 3) and the one that moves, which didn't (2 left)
    PURR_CHECK(player(&world).hp == 2 && manager(&world).total == 6);
    PURR_CHECK(purr_get_Transform(&world, MANAGER).localPosition.x == 0);
    purr_world_tick(&world);
    // The second: handed 1, total 6 + 3, and the TurnManager moved right
    PURR_CHECK(player(&world).hp == 1 && manager(&world).total == 9);
    PURR_CHECK(purr_get_Transform(&world, MANAGER).localPosition.x == 1);
    PURR_CHECK(world.TurnManagerStatics.order == 0 && manager(&world).phase == 0);
    purr_world_tick(&world);
    // The third: handed 0, then `Died`: SetPhase (1), the reward's lambda (2: bonus 1 + 6), Cheer on the ally (3), the
    // static lambda (4)
    PURR_CHECK(player(&world).hp == 0 && manager(&world).total == 9);
    PURR_CHECK(world.TurnManagerStatics.order == 1234 && world.TurnManagerStatics.defeats == 1);
    PURR_CHECK(manager(&world).phase == 2 && manager(&world).bonus == 7);
    PURR_CHECK(purr_get_Combatant(&world, ALLY).cheers == 2 && player(&world).cheers == 0);
    PURR_CHECK(player(&world).seenAfter == 1234);
    PURR_CHECK(purr_get_Transform(&world, MANAGER).localPosition.x == 1);
    // The helper's Defeated sent `Lost` to the TurnManager's own entity, whose [On<T>] ran at the tick's end
    PURR_CHECK(manager(&world).losses == 1);
    PURR_CHECK(died_list(&world) && hurt_list(&world));
    // ...and nothing after for the player; the ally, hurt each tick, has no subscriber
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.TurnManagerStatics.order == 1234 && purr_get_Combatant(&world, ALLY).hp == 3);
    PURR_CHECK(purr_get_Combatant(&world, ALLY).cheers == 2 && manager(&world).total == 9 && manager(&world).losses == 1);
    purr_world_tick(&world);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Combatant(&world, ALLY).hp == 0 && world.TurnManagerStatics.order == 1234);
    purr_world_free(&world);
}

// The subscriptions and what they keep are the match's: a copy and a packed world taken in, made after the second
// tick (before the death), go on as the world does, to the same hash and the same calls; and a rollback to the copy,
// run again, does the same.
PURR_TEST(identity_events_lambdas_what_they_keep_is_in_a_snapshot_a_packed_world_and_a_rollback)
{
    static purr_world copy, decoded, saved;
    start();
    purr_world_tick(&world);
    purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    purr_world_copy(&saved, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_REQUIRE(purr_world_pack(&world, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&copy) == hash && purr_world_hash(&decoded) == hash);
    PURR_CHECK(died_list(&decoded) && hurt_list(&decoded));
    purr_world_tick(&world);
    purr_world_tick(&copy);
    purr_world_tick(&decoded);
    const uint64_t after = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&copy) == after && purr_world_hash(&decoded) == after);
    PURR_CHECK(copy.TurnManagerStatics.order == 1234 && decoded.TurnManagerStatics.order == 1234);
    PURR_CHECK(manager(&decoded).bonus == 7 && purr_get_Combatant(&decoded, ALLY).cheers == 2 && manager(&decoded).losses == 1);
    // The rollback: back to the second tick, and the third again
    purr_world_copy(&world, &saved);
    PURR_CHECK(purr_world_hash(&world) == hash && world.TurnManagerStatics.order == 0);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == after && world.TurnManagerStatics.order == 1234);
    purr_world_free(&saved);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}
