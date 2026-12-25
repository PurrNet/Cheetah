// A component looked up with TryGetComponent and handed to a method that changes it, in a game written in C#
// (compiler/csharp/tests/identity-lookups-handed, whose lowered Purr this is): the Shield is changed where its test is,
// in the test's own block (`Tick`, soaking 2) and in the rest of the method past a test that returns (`Mend`, two calls
// deep, mending 1), and the Wearer with no Shield changes none. Tick runs before Mend each tick, so after n ticks the
// shield holds 100 - n, and what Tick saw is that before Mend mended it, 99 - n.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Wearer with a Shield (`worn`), and the one without
static bool find_wearers(Wearer *worn, Shield *shield, Wearer *bare)
{
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Wearer(&world, e)) continue;
        if (purr_has_Shield(&world, e)) {
            *worn = purr_get_Wearer(&world, e);
            *shield = purr_get_Shield(&world, e);
        } else {
            *bare = purr_get_Wearer(&world, e);
        }
        found++;
    }
    return found == 2;
}

PURR_TEST(identity_lookups_handed_run_a_looked_up_component_changed_by_the_methods_it_is_handed_to)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Wearer worn = {0}, bare = {0};
    Shield shield = {0};
    for (int tick = 1; tick <= 12; tick++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_wearers(&worn, &shield, &bare));
        if (shield.hp != 100 - tick || worn.seen != 99 - tick)
            printf("    at tick %d the shield holds %d and Tick saw %d, not %d and %d\n", tick, shield.hp, worn.seen, 100 - tick, 99 - tick);
        PURR_CHECK(shield.hp == 100 - tick);
        PURR_CHECK(worn.seen == 99 - tick);
        PURR_CHECK(worn.ticks == tick && worn.tries == tick && worn.soaked == tick && worn.mended == tick);
        PURR_CHECK(bare.ticks == tick && bare.tries == tick && bare.soaked == 0 && bare.mended == 0 && bare.seen == 0);
    }
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0xA549CE8F80FFA780ull) printf("    the world's hash at tick 12 is 0x%016llXull\n", (unsigned long long)hash);
    PURR_CHECK(hash == 0xA549CE8F80FFA780ull);
    purr_world_free(&world);
}
