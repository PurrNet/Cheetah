// `BroadcastMessage` and `SendMessageUpwards` by a name, for a game written in C# (compiler/csharp/tests/
// identity-messages-broadcast, whose lowered Purr this is, with its objects.tprefab for what Unity's bake writes of the
// tree and identity_messages_broadcast_run_scene.purr for the scene that holds the Level): each class of the game with
// a method of that name hears it, the classes in the order of their files (Health.cs before Shield.cs), and each
// class's objects in the search's order, Unity's.
//
// The tree: Root (Health 1, the Hub), A under it (Health 2, Shield 3), A1 under A (Shield 4, the Leafer), and B
// under Root after A (Health 5). Each tick:
// - the Hub sends `Heal` with 1 to Root and what is under it: each Health and Shield on an object that is on;
// - the Leafer sends `Heal` with 10 to A1 and each object above it: Shield 4, then Health 2 and Shield 3, then
//   Health 1, so every one but B's gains 11 a tick;
// - on the first tick the Hub sends `Mark` down, each one hearing it adds its number as a digit: every Health first
//   (1, 2, 5), then every Shield (3, 4), 12534, where Unity, object by object, would make it 12345;
// - on the second it sends `Mark` up from the Leafer's object: Health 2 and 1, then Shield 4 and 3, 2143 (Unity's
//   4231);
// - on the third it turns B off, as the tick ends: B's Health gains 1 on ticks 1 to 3 and nothing after.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool hub(Hub *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Hub(&world, e)) continue;
        *out = purr_get_Hub(&world, e);
        return true;
    }
    return false;
}

// What the Health or the Shield numbered `id` has: -1 where there is none, or more than one
static int health(int id)
{
    int found = -1, count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Health(&world, e)) continue;
        const Health h = purr_get_Health(&world, e);
        if (h.id != id) continue;
        found = h.hp;
        count++;
    }
    return count == 1 ? found : -1;
}

static int shield(int id)
{
    int found = -1, count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Shield(&world, e)) continue;
        const Shield s = purr_get_Shield(&world, e);
        if (s.id != id) continue;
        found = s.points;
        count++;
    }
    return count == 1 ? found : -1;
}

PURR_TEST(identity_messages_broadcast_run_each_class_on_each_object_down_and_up)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Hub h = {0};
    // The scene's Level makes the tree as the first tick ends: the ticks until the Hub has run once count for nothing
    for (int i = 0; i < 4 && !(hub(&h) && h.ticks == 1); i++) purr_world_tick(&world);
    PURR_REQUIRE(hub(&h) && h.ticks == 1);
    for (int k = 1; k <= 6; k++) {
        if (k > 1) purr_world_tick(&world);
        PURR_REQUIRE(hub(&h) && h.ticks == k);
        PURR_CHECK(h.down == 12534);
        PURR_CHECK(h.up == (k >= 2 ? 2143 : 0));
        PURR_CHECK(health(1) == 11 * k);
        PURR_CHECK(health(2) == 11 * k);
        PURR_CHECK(shield(3) == 11 * k);
        PURR_CHECK(shield(4) == 11 * k);
        PURR_CHECK(health(5) == (k < 3 ? k : 3));
    }
    purr_world_free(&world);
}
