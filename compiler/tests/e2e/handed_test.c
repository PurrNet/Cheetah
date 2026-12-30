#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// What handed.purr says in a tick: first the entity whose `other` is itself, then the one whose `other` is another
typedef struct said {
    const char *system;
    int tick, count;
    int32_t all[16];
} said;

static const said wanted[] = {
    {"Own", 1, 6, {49, 49, 48, 50, 50, 50}},
    {"Gets", 2, 4, {49, 46, 49, 46}},
    {"Deeper", 3, 2, {49, 50}},
    {"Changes", 4, 6, {48, 46, 4444, 48, 50, 4444}},
    {"Nobodys", 5, 6, {44, 49, 49, 50, 49, 49}},
    {"Rows", 6, 6, {49, 49, 49, 48, 48, 48}},
    {"Edits", 7, 6, {45, 43, 38, 50, 43, 38}},
    {"With", 8, 2, {46, 46}},
    {"Written", 9, 8, {49, 48, 47, 1, 49, 48, 50, 1}},
    {"At", 10, 4, {44, 38, 50, 38}},
    {"Whole", 11, 2, {204090, 255090}},
    {"Loops", 12, 2, {504030, 505050}},
    {"Generic", 13, 2, {49, 50}},
    {"Picks", 14, 2, {480, 501}},
    {"Pairs", 15, 2, {4949, 5049}},
    {"Unchanged", 16, 4, {50, 50, 50, 50}},
    {"Takes", 17, 6, {45, 40, 3535, 45, 40, 3535}},
    {"TakesOther", 18, 12, {45, 40, 3535, 35, 35, 30, 50, 50, 5050, 50, 50, 50}},
    {"Lends", 19, 8, {11, 22, 45, 12, 11, 22, 45, 12}},
};

PURR_TEST(handed_a_component_itself)
{
    purr_world world = {0}, snapshot = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_copy(&snapshot, &world);
    for (int run = 0; run < 2; run++) {
        purr_world *w = run ? &snapshot : &world;
        int from = 0;
        size_t next = 0;
        for (int tick = 0; tick <= 20; tick++) { // (The game's first is 0)
            purr_world_tick(w);
            const int had = (int)purr_list_count(w->Said.all) - from;
            const said *one = next < sizeof wanted / sizeof wanted[0] && wanted[next].tick == tick ? &wanted[next++] : NULL;
            if (had != (one ? one->count : 0)) printf("  tick %d says %d, not %d\n", tick, had, one ? one->count : 0);
            PURR_CHECK(had == (one ? one->count : 0));
            for (int i = 0; one && i < had && i < one->count; i++) {
                const int32_t is = *(const int32_t *)purr_list_at(w->Said.all, from + i, sizeof(int32_t));
                if (is != one->all[i]) printf("  %s: line %d says %d, not %d\n", one->system, i, is, one->all[i]);
                PURR_CHECK(is == one->all[i]);
            }
            from += had;
        }
    }
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
