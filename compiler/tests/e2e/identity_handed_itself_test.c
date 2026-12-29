// A method handed a component of any object's that only reads it reads what that object has then, in a game written in C#
// (compiler/csharp/tests/identity-handed-itself, whose lowered Purr this is). Every number is worked out by hand from the
// C#. The first duelist's target is itself, and the last one's is the second, which does nothing.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static void check(const char *what, const int is, const int wanted)
{
    if (is != wanted) printf("    %s is %d, not %d\n", what, is, wanted);
    PURR_CHECK(is == wanted);
}

PURR_TEST(identity_handed_itself_each_reads_what_the_object_has_then)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    Duelist of[4] = {0};
    Purse purse = {0};
    Armor armor = {0};
    int duelists = 0, purses = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e)) continue;
        if (purr_has_Duelist(&world, e)) {
            const Duelist found = purr_get_Duelist(&world, e);
            PURR_REQUIRE(found.team >= 1 && found.team <= 3);
            of[found.team] = found;
            duelists++;
        }
        if (purr_has_Purse(&world, e)) {
            purse = purr_get_Purse(&world, e);
            armor = purr_get_Armor(&world, e);
            purses++;
        }
    }
    PURR_REQUIRE(duelists == 3 && purses == 1);

    // Its own target: 100, less the 5 it deals itself, which it reads of the attacker (95, and its team's 1); less the 1
    // of its handler, which reads both as 94; less 10 a strike and the blow's 3, each of which it reads of its target
    check("the first's damaged", of[1].damaged, 96);
    check("the first's heard", of[1].heard, 94094);
    check("the first's weighed", of[1].weighed, 84);
    check("the first's before", of[1].before, 100); // As the tick started, whatever was changed since
    check("the first's hurt", of[1].hurt, 71);
    check("the first's looped", of[1].looped, 716151);
    check("the first's hp", of[1].hp, 41);
    // Another's: the attacker's 100 and the target's team, 2; and what it is itself is changed by its handler alone
    check("the second's damaged", of[2].damaged, 102);
    check("the last's heard", of[3].heard, 99099);
    check("the last's weighed", of[3].weighed, 85);
    check("the last's before", of[3].before, 100);
    check("the last's hurt", of[3].hurt, 99);
    check("the last's looped", of[3].looped, 726252);
    check("the last's hp", of[3].hp, 99);
    check("the second's hp", of[2].hp, 42);

    // The armor's 50 wears by 5 in each: a struct's local keeps what it was, but where the method writes through it
    check("copied", purse.copied, 50);
    check("fresh", purse.fresh, 45);
    check("tested", purse.tested, 45);
    check("worn", purse.worn, 34);
    check("the armor left", armor.left, 34);
    // Code kept in a local, handed the purse whose coin it adds
    check("asked", purse.asked, 8);
    purr_world_free(&world);
}
