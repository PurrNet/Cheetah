#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// repeated_reads.purr, built with what it reads and changes more than once made one, and with all of it as it's
// written: both must read what the lines say, which this checks for the first tick, and give the same worlds after it
// (purrc_repeated_reads_same).

static purr_world world;

typedef struct wanted {
    const char *system;
    size_t at; // In Told
    int32_t one[4], two[4];
} wanted;

#define OF(name, field) .system = name, .at = offsetof(Told, field)

static const wanted all[] = {
    {OF("Once", once), {20, 2, 200}, {10, 1, 100}},
    {OF("Changed", changed), {0, 5, 7}, {0, 5, 6}},
    {OF("Own", own), {100, 107}, {100, 100}}, // (Another row's is what it was before the system)
    {OF("Moved", moved), {2, 1}, {1, 2}},
    {OF("Tested", tested), {1, 1, 1}, {0, 1, 2}},
    {OF("Guarded", guarded), {1, 2, 4}, {1, 1, 2}},
    {OF("Listed", listed), {3, 2}, {3, 1}},
    {OF("Looped", looped), {5, 50607}, {5, 50607}},
    {OF("Sides", sides), {8, 58, 58}, {8, 58, 58}},
    {OF("Before", before), {0, 58, 0, 61}, {0, 58, 0, 61}},
    {OF("Called", called), {44, 22, 44}, {22, 11, 22}},
    {OF("Acted", acted), {20, 20, 19}, {10, 10, 9}},
    {OF("Unsure", unsure), {0, 1, 1}, {0, 1, 2}},
    {OF("Picked", picked), {20, 1, 2}, {10, 2, 3}},
    {OF("Inside", inside), {80}, {80}},
    {OF("Lines", lines), {12, 7, 13}, {12, 7, 13}},
    {OF("Left", left), {100, 200, 1}, {100, 200, 1}},
};

static void check(const wanted *w, const char *who, const purr_entity of, const int32_t *want)
{
    const Told told = purr_get_Told(&world, of);
    int32_t got[4];
    memcpy(got, (const char *)&told + w->at, sizeof got);
    if (memcmp(got, want, sizeof got) != 0) {
        printf("    %s, %s: read %d %d %d %d, not %d %d %d %d\n", w->system, who, got[0], got[1], got[2], got[3], want[0], want[1], want[2], want[3]);
    }
    PURR_CHECK(memcmp(got, want, sizeof got) == 0);
}

PURR_TEST(each_read_gives_what_is_there_when_its_line_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    printf("repeatedreads 0 %016" PRIx64 "\n", purr_world_hash(&world));
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        check(&all[i], "one", world.Everyone.one, all[i].one);
        check(&all[i], "two", world.Everyone.two, all[i].two);
    }
    const Told one = purr_get_Told(&world, world.Everyone.one), two = purr_get_Told(&world, world.Everyone.two);
    PURR_CHECK(one.placed.at[0] == 4.0f && one.placed.at[1] == 5.0f && one.placed.at[2] == 14.0f && one.placed.at[3] == 5.0f);
    PURR_CHECK(two.placed.at[0] == 1.0f && two.placed.at[1] == 2.0f && two.placed.at[2] == 11.0f && two.placed.at[3] == 5.0f);
    for (int i = 1; i < 8; i++) {
        purr_world_tick(&world);
        printf("repeatedreads %d %016" PRIx64 "\n", i, purr_world_hash(&world));
    }
    purr_world_free(&world);
}
