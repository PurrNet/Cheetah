#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world snapshot;

static bool all_passed(const int checks)
{
    const Results r = world.Results;
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    return r.checks == checks && r.passed == r.checks;
}

// lists_own.purr checks itself in its first tick; in the second, after a snapshot, it changes a world's list whose
// page the snapshot shares. Every check passes, and C reads the lists as the game left them, the snapshot's as it was
PURR_TEST(lists_own_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(all_passed(17));
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.numbers) == 298);
    const int32_t *last = purr_list_read(&world.heap, world.Store.numbers, 297, sizeof(int32_t));
    PURR_CHECK(last && *last == 298);

    purr_world_copy(&snapshot, &world);
    purr_world_tick(&world);
    PURR_CHECK(all_passed(18));
    PURR_CHECK(purr_list_read_count(&world.heap, world.Store.numbers) == 299);
    PURR_CHECK(purr_list_read_count(&snapshot.heap, snapshot.Store.numbers) == 298);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
