#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs): the quad mesh asset
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world world;
static purr_world snapshot;

static float weight_at(const purr_world *w, const int32_t i)
{
    const Cell *c = purr_list_read(&w->heap, w->Data.big, i, sizeof(Cell));
    return c ? c->w : -1.0f;
}

PURR_TEST(loop_views_all_checks_pass)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    for (int t = 0; t < 4; t++) purr_world_tick(&world);
    const Data *d = &world.Data;
    if (d->firstFailure) printf("    check %d failed\n", (int)d->firstFailure);
    PURR_CHECK(d->checks == 18 * 3);
    PURR_CHECK(d->passed == d->checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_pack_unload();
}

// Methods called on a list's elements in loops over singletons their systems take read-only: each entity of
// the list is sent to, and each struct's method reads the element the view found (Weighs runs before Run, so
// it sees the cells as the tick before left them).
PURR_TEST(loop_views_read_elements_methods_are_called_on)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    for (int t = 0; t < 3; t++) purr_world_tick(&world);
    float heft = 0;
    for (int32_t i = 0; i < 3000; i += 500) heft += weight_at(&world, i) + (float)i;
    purr_world_tick(&world);
    PURR_CHECK(world.Tally.heft == heft);
    PURR_CHECK(world.Tally.pings == 4 * (40 * 41 / 2));
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_pack_unload();
}

// A loop's view writes a list in chunks shared with a snapshot: the chunks it
// writes are made the world's own first, so the snapshot keeps what it had,
// and rolling back to it gives the same world again.
PURR_TEST(loop_views_leave_snapshots_as_they_were)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    const float w7 = weight_at(&world, 7);
    purr_world_tick(&world);
    PURR_CHECK(weight_at(&world, 7) == w7 + 1);
    PURR_CHECK(weight_at(&snapshot, 7) == w7);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    const uint64_t after = purr_world_hash(&world);
    purr_world_copy(&world, &snapshot);
    purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == after);
    purr_world_free(&snapshot);
    purr_world_free(&world);
    purr_pack_unload();
}
