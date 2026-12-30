// Properties that classes under theirs override, for a game written in C# (compiler/csharp/tests/
// identity-overridden-properties, whose lowered Purr this is): the weight, height, legs and worth of five beasts, each read
// by a scale of its own through a reference, a `?.`, a loop's row and an interface. The numbers are what C# gives: a property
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
    int worth, rank; // Ten times its weight and how it walks, which each class has its own of
    int most; // The most health it can have: some keep a value, and some work it out
    int reach; // A Pup's, as the class it is reaches: 0 of any other
} Wanted;

static const Wanted beasts[] = {
    {"the big pup", purr_has_BigPup, 2 * 3 + 10 + 2, 4, 5, 24, 184, 185 * 2, 300, 2 * 3 + 100}, // (a Pup too: asked about first)
    {"the pup", purr_has_Pup, 2 * 3, 4, 5, 24, 64, 65, 100, 2 * 3},
    {"the cat", purr_has_Cat, 9, 4, 1, 0, 90 + 4 + 9, 104, 40, 0},
    {"the zoo's cat", purr_has_Zoo_Cat, 7, 1, 1, 0, 71, 72, 100, 0},
    {"the blob", purr_has_Blob, 2, 0, 1, 0, 20, 21, 100, 0},
};
enum { BEASTS = sizeof beasts / sizeof *beasts };

PURR_TEST(identity_overridden_properties_read_of_their_class)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int t = 1; t <= 4; t++) purr_world_tick(&world);
    int all = 0, legs = 0, worth = 0, scales = 0, passed = 0;
    for (int i = 0; i < BEASTS; i++) {
        all += beasts[i].weight;
        legs += beasts[i].legs;
        worth += beasts[i].worth;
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
        PURR_CHECK(same(w->whose, "the worth", (float)s.worth, (float)w->worth));
        PURR_CHECK(same(w->whose, "the rank", (float)s.rank, (float)w->rank));
        PURR_CHECK(same(w->whose, "the worth a method doubles", (float)s.twice, (float)(w->worth * 2)));
        PURR_CHECK(same(w->whose, "the most health", (float)s.most, (float)w->most));
        PURR_CHECK(same(w->whose, "half of it", (float)s.half, (float)(w->most / 2)));
        if (purr_has_Pup(&world, s.pal)) {
            PURR_CHECK(same(w->whose, "the reach a command asks", (float)purr_get_Pup(&world, s.pal).reach, (float)w->reach));
            PURR_CHECK(same(w->whose, "and asks of the component it looks up", (float)purr_get_Pup(&world, s.pal).foundReach, (float)w->reach));
            PURR_CHECK(same(w->whose, "the Beast's reach a command asks by base", (float)purr_get_Pup(&world, s.pal).plainReach, 2));
        }
        if (purr_has_BigPup(&world, s.pal)) {
            PURR_CHECK(same(w->whose, "the worth its own command asks", (float)purr_get_BigPup(&world, s.pal).counted, (float)w->worth));
            PURR_CHECK(same(w->whose, "and what every class has the same", (float)purr_get_BigPup(&world, s.pal).nested, 3));
        }
        PURR_CHECK(same(w->whose, "the worth through the interface, and the crate's", (float)s.worthThrough, (float)(w->worth + 16000)));
        PURR_CHECK(same(w->whose, "every worth", (float)s.everyWorth, (float)worth));
        PURR_CHECK(same(w->whose, "its own worth and rank", (float)purr_get_Beast(&world, s.pal).worth, (float)(w->worth + w->rank * 1000)));
        // The one that's there for two ticks, asked in four ways each: none of the other scales
        passed += s.there == 8;
        PURR_CHECK((s.there == 8 && s.gone == 8) || (s.there == 0 && s.gone == 16));
        // Its own, in each of its class's ticks
        const int eaten = purr_get_Beast(&world, s.pal).eaten, each = w->weight + w->legs;
        PURR_CHECK(each > 0 && eaten % each == 0 && eaten / each >= 3 && eaten / each <= 4);
    }
    PURR_CHECK(scales == BEASTS && passed == 1);

    // What a collar asks of a big pup and of a blob, each on one of the four. Its code runs on them all
    int collars = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Collar(&world, e)) continue;
        const Collar c = purr_get_Collar(&world, e);
        const bool big = purr_has_BigPup(&world, e), blob = purr_has_Blob(&world, e);
        const char *const whose = big ? "the big pup's collar" : blob ? "the blob's collar" : purr_has_Cat(&world, e) ? "the cat's collar" : "the collar alone";
        collars++;
        PURR_CHECK(same(whose, "its ticks", (float)c.ticks, 4));
        PURR_CHECK(same(whose, "a big pup's weight", (float)c.weight, (float)(big ? beasts[0].weight : -1)));
        PURR_CHECK(same(whose, "a big pup's reach", (float)c.reach, (float)(big ? beasts[0].reach : -1)));
        PURR_CHECK(same(whose, "a blob's weight", (float)c.plain, (float)(blob ? 2 : -1)));
        PURR_CHECK(same(whose, "the weight of a big pup it looked up", (float)c.found, (float)(big ? beasts[0].weight : -1)));
        PURR_CHECK(same(whose, "and its reach", (float)c.foundReach, (float)(big ? beasts[0].reach : -1)));
        PURR_CHECK(same(whose, "where a big pup ends", c.edge, big ? 6 : -1));
        PURR_CHECK(same(whose, "and one it looked up", c.foundEdge, big ? 6 : -1));
        PURR_CHECK(same(whose, "the health of one it feeds, and how often it did", (float)c.hp, big ? 304 : 0));
    }
    PURR_CHECK(collars == 4);

    // Those whose Transform only another's code, a command or an override reaches
    int moved = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Egg(&world, e)) moved += same("the egg", "half the size of its nest", purr_get_Egg(&world, e).room, 0.5f);
        if (purr_has_Worm(&world, e)) moved += same(purr_has_Eel(&world, e) ? "the eel" : "the worm", "the way it crawled", purr_get_Worm(&world, e).crawled, purr_has_Eel(&world, e) ? 24 : 8);
        if (purr_has_Leaf(&world, e)) moved += same(purr_has_Feather(&world, e) ? "the feather" : "the leaf", "the way it fell", purr_get_Leaf(&world, e).fallen, purr_has_Feather(&world, e) ? 1 : 4);
    }
    PURR_CHECK(moved == 5);

    // Those with what a property or a command's method reads beside them, and those without, which nothing asks it of
    int alone = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Snail(&world, e)) alone += same("the snail", "its guard", (float)purr_get_Snail(&world, e).guard, purr_has_Shell(&world, e) ? 2 + 5 : 1);
        if (purr_has_Ant(&world, e)) alone += same("the ant", "what it carried", (float)purr_get_Ant(&world, e).carried, purr_has_QueenAnt(&world, e) ? 5 * 2 * 10 : purr_has_RedAnt(&world, e) ? 5 * 2 * 3 : 0);
        if (purr_has_Crab(&world, e)) alone += same("the crab", "what it held", (float)purr_get_Crab(&world, e).held, purr_has_Claw(&world, e) ? 4 + 6 : 1);
        if (purr_has_Hermit(&world, e)) alone += same("the hermit", "the hands it counted", (float)purr_get_Hermit(&world, e).hands, purr_has_Arm(&world, e) ? 210 : purr_has_Claw(&world, e) ? 103 : 3);
    }
    PURR_CHECK(alone == 10);
    purr_world_free(&world);
}
