#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// What read_again.purr says in a tick: first the entity whose `other` is itself, then the one whose `other` is another
typedef struct said {
    const char *system;
    int tick, count;
    int32_t all[16];
} said;

static const said wanted[] = {
    {"Edited", 1, 6, {49, 90, 100, 50, 90, 100}},
    {"SetWhole", 2, 4, {7, 708, 50, 5090}},
    {"Called", 3, 10, {48, 48, 4890, 45, 45 + 44, 50, 50, 5090, 50, 100}},
    {"Method", 4, 2, {46, 50}},
    {"Handed", 5, 6, {50, 49, 43, 50, 50, 50}},
    {"Looped", 6, 4, {40, 20, 50, 50}},
    {"Inside", 7, 4, {3, 3, 3, 3}},
    {"Placed", 8, 4, {4, 4, 0, 0}},
    {"Handle", 9, 2, {44, 50}},
    {"Later", 10, 2, {43, 50}},
    {"Later, a tick on", 11, 2, {42, 50}},
    {"Property", 12, 4, {10, 12, 25, 50}},
    {"OtherField", 13, 2, {50, 50}},
    {"OtherComponent", 14, 2, {50, 50}},
    {"Earlier", 15, 2, {50, 50}},
    {"Begins", 16, 6, {41, 41, 41, 50, 50, 50}},
    {"Begins, a tick on", 17, 2, {50, 50}},
    {"Near", 18, 2, {41, 50}},
};

PURR_TEST(read_again_what_a_change_through_the_world_may_be_of)
{
    purr_world world = {0}, snapshot = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_copy(&snapshot, &world);
    for (int run = 0; run < 2; run++) {
        purr_world *w = run ? &snapshot : &world;
        int from = 0;
        size_t next = 0;
        for (int tick = 0; tick <= 19; tick++) { // (The game's first is 0)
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
