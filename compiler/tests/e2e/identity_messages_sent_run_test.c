// `SendMessage` by a name, for a game written in C# (compiler/csharp/tests/identity-messages-sent, whose lowered Purr
// this is): each class of the game with a method of that name hears it, the classes in the order of their files, each
// method called as the line written by hand would call it.
//
// The scene: a player with a Hotbar, a Health (hp 10) and a Shield (points 8), and the target its hotbar names, with a
// Health (hp 50) and an Armor (a Shield, points 30). Each tick the Hotbar's Update:
// - sends `Heal` with its healAmount, 4: Health's adds 4, Shield's 4 / 2;
// - on an even tick sends the target `OnHit`: Health's counts a hit, Armor's override takes 2 points (not Shield's 1);
// - sends `Heal` with `NextHeal()`, worked out once for both: the k-th tick's is 2k - 1, so Health gains 2k - 1 and
//   Shield (2k - 1) / 2, k - 1;
// - sends `Drink`, which nothing hears, with `NextHeal()`, worked out all the same: `given` is 2 a tick;
// - on the first tick sends `Mark`: Health's makes `order` 1, then Shield's (the later file) makes it 12.
// Its Tap sends `Bump`, the Hotbar's own: one bump a tick.

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity the_one(bool (*has)(const purr_world *, purr_entity))
{
    purr_entity found = {0};
    uint32_t count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!has(&world, e)) continue;
        found = e;
        count++;
    }
    PURR_CHECK(count == 1);
    return found;
}

static bool is_player(const purr_world *w, purr_entity e) { return purr_has_Hotbar(w, e); }
static bool is_target(const purr_world *w, purr_entity e) { return purr_has_Armor(w, e); }

PURR_TEST(identity_messages_sent_run_each_class_with_the_method_hears_it)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int32_t t = 1; t <= 12; t++) {
        purr_world_tick(&world);
        const purr_entity player = the_one(is_player), target = the_one(is_target);
        const Hotbar hotbar = purr_get_Hotbar(&world, player);
        PURR_CHECK(hotbar.ticks == t);
        PURR_CHECK(hotbar.given == 2 * t);
        PURR_CHECK(hotbar.bumps == t);
        // The player's own: Heal twice a tick, Mark once
        const Health health = purr_get_Health(&world, player);
        PURR_CHECK(health.hp == 10 + 4 * t + t * t);
        PURR_CHECK(health.hits == 0);
        PURR_CHECK(health.order == 12);
        PURR_CHECK(purr_get_Shield(&world, player).points == 8 + 2 * t + t * (t - 1) / 2);
        // The target's: OnHit on the even ticks, Armor's body for its Shield
        const Health hit = purr_get_Health(&world, target);
        PURR_CHECK(hit.hp == 50);
        PURR_CHECK(hit.hits == t / 2);
        PURR_CHECK(hit.order == 0);
        PURR_CHECK(purr_get_Shield(&world, target).points == 30 - 2 * (t / 2));
    }
    purr_world_free(&world);
}
