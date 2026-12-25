#include "game.h"
#include "purr_test.h"

static purr_world world, kept;
static purr_local local;
static purr_views views;

int32_t ScratchMark(void) { return (int32_t)purr_scratch_mark(); }

PURR_TEST(foreach_borrows_read_only_elements_and_copies_where_the_body_changes_them)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.Results.checks == 22);
        PURR_CHECK(world.Results.passed == world.Results.checks);
        PURR_CHECK(world.Results.firstFailure == 0);
        PURR_CHECK(world.Results.borrowedSum == 8 * 128 + 36);
        PURR_CHECK(world.Results.borrowedScratch == 0); // Read only: nothing copied
        PURR_CHECK(world.Results.copiedScratch > 0);    // The body changes it: the element copied
        PURR_CHECK(world.Results.mapBorrowedScratch == 0 && world.Results.mapCopiedScratch > 0);
        PURR_CHECK(world.Results.arrayBorrowedScratch == 0 && world.Results.arrayCopiedScratch > 0);
        PURR_CHECK(world.Results.localBorrowedScratch == 0 && world.Results.localCopiedScratch > 0);
        // A snapshot keeps its pieces whatever the next tick does to the list
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.sum == 7 * 128); // The list as the last case left it: its first piece replaced by an empty one
        PURR_CHECK(local.Seen.scratch == 0);
        PURR_CHECK(purr_world_hash(&kept) == before);
        PURR_CHECK(purr_scratch_mark() == 0);
    }
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&kept);
}
