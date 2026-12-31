#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// looked_lists.purr, built with the lists of what a look gives read where the world has them, and with each copied:
// both must read what was there when each line looked, and give the same worlds (purrc_looked_lists_same).

static purr_world world;

typedef struct wanted {
    const char *system;
    size_t at; // In Told
    int32_t value;
} wanted;

#define OF(name, field) name, offsetof(Told, field)

static const wanted all[] = {
    {OF("Twice", twice), 30},
    {OF("Lists", lists), 32},
    {OF("Both", both), 40},
    {OF("Argued", argued), 1020},
    {OF("Asked", asked), 1},
    {OF("Said", said), 6},
    {OF("Kept", kept), 20},
    {OF("Part", part), 56},
    {OF("Tried", tried), 13},
    {OF("TriedTwice", triedTwice), 1},
    {OF("Before", before), 310},
    {OF("TriedBefore", triedBefore), 43},
    {OF("Each", each), 6 + 1600 + 30000 + 900000},
    {OF("EachOther", eachOther), 12300 + 26 + 3},
    {OF("Shown", shown), 1364},
    {OF("Handed", handed), 301 + 302 + 23},
    {OF("Blocks", blocks), 21},
    {OF("Numbers", numbers), 140},
    {OF("Elsewhere", elsewhere), 3},
    {OF("ReadFirst", readFirst), 34},
    {OF("Left", left), 3},
    {OF("Aliased", aliased), 37},
    {OF("Again", again), 344},
    {OF("Changed", changed), 31},
    {OF("Far", far), 3},
    {OF("Called", called), 343},
    {OF("Argument", argument), 304},
    {OF("Looped", looped), 333},
    {OF("EachChanged", eachChanged), 1235},
    {OF("RowsChanged", rowsChanged), 22},
    {OF("RowChanged", rowChanged), 2},
    {OF("TriedChanged", triedChanged), 3},
    {OF("Gone", gone), 33},
    {OF("Own", own), 34},
    {OF("AliasChanged", aliasChanged), 31},
    {OF("Mapped", mapped), 12},
    {OF("MappedOut", mappedOut), 21},
    {OF("First", first), 17},
    {OF("Mutable", mutable), 43},
    {OF("Switched", switched), 3},
    {OF("Best", best), 1},
    {OF("BestOfAll", bestOfAll), 1},
    {OF("Returned", returned), 1},
    {OF("Inside", inside), 35},
};

PURR_TEST(a_look_kept_reads_what_was_there_when_it_looked)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 8; i++) {
        purr_world_tick(&world);
        printf("lookedlists %d %016" PRIx64 "\n", i, purr_world_hash(&world));
    }
    const Told told = purr_get_Told(&world, world.Everyone.one);
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++) {
        int32_t got;
        memcpy(&got, (const char *)&told + all[i].at, sizeof got);
        if (got != all[i].value) printf("    %s read %d, not %d\n", all[i].system, got, all[i].value);
        PURR_CHECK(got == all[i].value);
    }
    purr_world_free(&world);
}
