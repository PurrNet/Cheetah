// Properties that classes under theirs override, for a game written in C# (compiler/csharp/tests/
// identity-overridden-properties, whose lowered Purr this is): the weight, height and legs of four beasts, each read by a
// scale of its own through a reference, a `?.`, a loop's row and an interface. The numbers are what C# gives: a property
// read as the class above has it, or a method that never ran, would leave others.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool same(const char *whose, const char *what, const float v, const float x)
{
    if (v == x) return true;
    printf("    %s: %s is %g, not %g\n", whose, what, (double)v, (double)x);
    return false;
}

typedef struct Wanted {
    const char *whose;
    bool (*has)(const purr_world *, purr_entity);
    int weight, legs;
    float height;
    int fields; // Its size and its paws, read through a Pup's reference: 0 of any other
} Wanted;

static const Wanted beasts[] = {
    {"the big pup", purr_has_BigPup, 2 * 3 + 10 + 2, 4, 5, 24}, // (a Pup too: asked about first)
    {"the pup", purr_has_Pup, 2 * 3, 4, 5, 24},
    {"the cat", purr_has_Cat, 9, 4, 1, 0},
    {"the blob", purr_has_Blob, 2, 0, 1, 0},
};

PURR_TEST(identity_overridden_properties_read_of_their_class)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int t = 1; t <= 4; t++) purr_world_tick(&world);
    int all = 0, legs = 0, scales = 0;
    for (int i = 0; i < 4; i++) {
        all += beasts[i].weight;
        legs += beasts[i].legs;
    }
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Scale(&world, e)) continue;
        const Scale s = purr_get_Scale(&world, e);
        const Wanted *w = beasts;
        while (!w->has(&world, s.pal)) w++;
        scales++;
        printf("    %s weighs %d, stands %g high and has eaten %d\n", w->whose, s.one, (double)s.height, purr_get_Beast(&world, s.pal).eaten);
        PURR_CHECK(same(w->whose, "the weight", (float)s.one, (float)w->weight));
        PURR_CHECK(same(w->whose, "the weight asked with ?.", (float)s.asked, (float)w->weight));
        PURR_CHECK(same(w->whose, "the height", s.height, w->height));
        PURR_CHECK(same(w->whose, "the height asked with ?.", s.asHigh, w->height));
        PURR_CHECK(same(w->whose, "the weight of none", (float)s.missing, -1));
        PURR_CHECK(same(w->whose, "the fields of the class above", (float)s.fields, (float)w->fields));
        PURR_CHECK(same(w->whose, "the weight through the interface, and the crate's", (float)s.through, (float)(w->weight + 1500)));
        PURR_CHECK(same(w->whose, "every weight", (float)s.all, (float)all));
        PURR_CHECK(same(w->whose, "every leg", (float)s.legs, (float)legs));
        // Its own, in each of its class's ticks
        const int eaten = purr_get_Beast(&world, s.pal).eaten, each = w->weight + w->legs;
        PURR_CHECK(each > 0 && eaten % each == 0 && eaten / each >= 3 && eaten / each <= 4);
    }
    PURR_CHECK(scales == 4);
    purr_world_free(&world);
}
