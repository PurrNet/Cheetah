// Properties with code as the C# front end lowers them (compiler/csharp/tests/identity-properties, whose expected
// Purr this game is), run: each is its component's own computed property, so reading one runs its `get` and setting
// one its `set`, for the entity's own component and for another entity's through a reference. A tick is a tenth of a
// second and each Health counts its ticks in `age`, which says when its Update does what.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns. The prey is a Health
// (hp 4, pair 1 and 2); the hunter a Hunter whose `target` is the prey, and a Health of its own as its class declares
// it (hp 5, pair 0 and 0).
static purr_entity PREY, HUNTER;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    PREY = purr_entity_in_slot(&world.entities, 1);
    HUNTER = purr_entity_in_slot(&world.entities, 2);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Health prey(void)
{
    return purr_get_Health(&world, PREY);
}

static Health own(void)
{
    return purr_get_Health(&world, HUNTER);
}

// `Hearts { get { return hearts; } private set { hearts = Mathf.Clamp(value, 0, maxHearts); } }`: every way C# sets
// it runs the `set`, with the `get` first where the old value is asked.
PURR_TEST(identity_properties_one_is_set_through_its_code)
{
    start();
    PURR_REQUIRE(purr_has_Health(&world, PREY) && purr_has_Health(&world, HUNTER) && purr_has_Hunter(&world, HUNTER));
    ticks(1);
    PURR_CHECK(own().hearts == 3);
    ticks(1); // Hearts -= 1
    PURR_CHECK(own().hearts == 2);
    ticks(1); // Hearts++
    PURR_CHECK(own().hearts == 3);
    ticks(1); // Hearts = 9, which the set clamps to maxHearts
    PURR_CHECK(own().hearts == 3);
    ticks(3); // Hearts = -4, clamped to 0
    PURR_CHECK(own().hearts == 0);
}

// `set { int armor = value; ... this.armor = armor; }`, and `set { if (value > maxHearts) value = maxHearts; ... }`
PURR_TEST(identity_properties_a_set_with_a_local_named_as_the_field)
{
    start();
    ticks(1);
    PURR_CHECK(own().armor == 2 && own().shield == 1);
    ticks(1); // Armor = -5, which is none
    PURR_CHECK(own().armor == 0);
    ticks(1); // Armor += 4, Shield = 9, which is at most maxHearts
    PURR_CHECK(own().armor == 4 && own().shield == 3);
    ticks(1); // Shield -= 2
    PURR_CHECK(own().armor == 4 && own().shield == 1);
}

// `Doubled`: a get of statements (a local, an early return, a struct's own property, a function of the game's) and
// a set, and `Normalized`, `Alive` (which names `IsDead`) and `Angry` in one test.
PURR_TEST(identity_properties_one_is_read_through_its_code)
{
    start();
    ticks(4);
    PURR_CHECK(own().hp == 5);
    PURR_CHECK(own().both == (5 + 4) * 10 + 2);
    ticks(1); // age 5: Normalized is 0.5, Alive, not Angry: Doubled = 6 halves it into hp
    PURR_CHECK(own().hp == 3);
    ticks(1); // age 6: hp = Doubled, twice 3 and the pair's sum of nothing
    PURR_CHECK(own().hp == 6);
    ticks(4); // age 10: hp = 8, and Doubled is no more than max
    PURR_CHECK(own().hp == 10);
    PURR_CHECK(own().mood == Mood_Calm);
}

// `bool Weak() => Normalized < 0.25f && this.Alive;`, a method of the class that reads two.
PURR_TEST(identity_properties_a_method_of_the_class_reads_them)
{
    start();
    ticks(2);
    PURR_CHECK(prey().mood == Mood_Calm); // hp 4 of 10 when its Update ran
    ticks(1); // The hunter left it hp 1 in the second tick
    PURR_CHECK(prey().mood == Mood_Angry);
    PURR_CHECK(own().mood == Mood_Calm);
}

// `target.Doubled = 2`, `target.Doubled += 4` and `target.IsDead`, where `target` is another entity's Health: the
// same property, set in an Edit and read through the World.
PURR_TEST(identity_properties_another_entitys_are_reached_through_a_reference)
{
    start();
    ticks(1);
    PURR_CHECK(prey().hp == 4);
    PURR_CHECK(purr_get_Hunter(&world, HUNTER).ownAlive); // GetComponent<Health>().Alive, the hunter's own
    ticks(1); // target.Doubled = 2
    PURR_CHECK(prey().hp == 1);
    ticks(2); // target.Doubled += 4: the get gives twice 1 and the pair's 3, and the set halves 9
    PURR_CHECK(prey().hp == 4);
    ticks(2); // The prey's own `hp = Doubled`: twice 4 and 3
    PURR_CHECK(prey().hp == 11);
    ticks(2); // target.hp = 0, after the prey's Update of the eighth tick
    PURR_CHECK(prey().hp == 0 && prey().age == 8);
    PURR_CHECK(purr_get_Hunter(&world, HUNTER).seenDead == 0);
    ticks(2); // target.IsDead, twice
    PURR_CHECK(purr_get_Hunter(&world, HUNTER).seenDead == 2);
    PURR_CHECK(prey().hearts == 0 && prey().age == 10); // A dead one's Update counts and returns
}

// `foreach (var health in FindAll<Health>()) if (health.IsDead) ...`: a property of each row of a query.
PURR_TEST(identity_properties_each_one_found_is_asked)
{
    start();
    ticks(7);
    PURR_CHECK(world.Tally.dead == 0 && world.Tally.seen == 14);
    ticks(1); // Count runs after the Update that kills the prey
    PURR_CHECK(world.Tally.dead == 1);
    ticks(2);
    PURR_CHECK(world.Tally.dead == 1 && world.Tally.seen == 20);
}
