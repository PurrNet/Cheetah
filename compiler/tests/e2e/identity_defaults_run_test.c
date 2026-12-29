// What a struct starts with, in a game written in C# (compiler/csharp/tests/identity-defaults, whose lowered Purr this is):
// `new Foo()` has its fields' starting values, and `default`, an unset field or element and a missing key's answer are
// zeros. The numbers are what .NET gives for the same script.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(identity_defaults_run_a_struct_is_zeros_until_it_is_made)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Kit(&world, e)) continue;
        const Kit kit = purr_get_Kit(&world, e);
        found++;
        const struct { const char *what; int is, dotnet; } sums[] = {
            {"fields", kit.fields, 0}, {"news", kit.news, 12844}, {"defaults", kit.defaults, 0}, {"elements", kit.elements, 3193},
            {"missing", kit.missing, 3191}, {"nullable", kit.nullable, 0}, {"handedOn", kit.handedOn, 3191},
            {"returned", kit.returned, 3125}, {"marks", kit.marks, 60}, {"kept", kit.kept, 9484}, {"stored", kit.stored, 2857},
            {"grips", kit.grips, 123},
        };
        for (size_t s = 0; s < sizeof sums / sizeof sums[0]; s++) {
            if (sums[s].is != sums[s].dotnet) printf("    %s is %d, and %d in .NET\n", sums[s].what, sums[s].is, sums[s].dotnet);
            PURR_CHECK(sums[s].is == sums[s].dotnet);
        }
    }
    PURR_CHECK(found == 1);
    purr_world_free(&world);
}
