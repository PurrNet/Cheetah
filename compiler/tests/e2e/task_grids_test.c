#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
}

static bool color_is(const purr_color c, const float r, const float g, const float b, const float a)
{
    return c.r == r && c.g == g && c.b == b && c.a == a;
}

PURR_TEST(task_grids_kept_across_waits_are_the_tasks_own)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    purr_local_init(&local);
    frame();
    // Frames go by as ReadAll waits with its grids, each using the scratch area as other code would
    for (int k = 0; k < 40 && local.Reads.stage < 5; k++) frame();
    PURR_CHECK(local.Reads.stage == 5 && local.Reads.failed == 0 && local.Reads.litter > 10);
    // Each picture's cells are from its own hundred: 300's waited for an async call, 400's two frames in a failable
    // local, 500's and 600's under the names `is` gave
    const purr_color *picked = purr_grid_read(&local.heap, local.Reads.picked, 1, 1, 0, &purr_shape_Grid2_Color);
    PURR_CHECK(picked && color_is(*picked, 311, 1, 2, 3));
    PURR_CHECK(color_is(local.Reads.failable, 410, 1, 2, 3));
    PURR_CHECK(color_is(local.Reads.bound, 511, 1, 2, 3) && color_is(local.Reads.nested, 611, 1, 2, 3));
    // Made, changed after a wait, changed again, cleared, and its own after each
    PURR_CHECK(local.Reads.made == 1304);
    int32_t size[3];
    purr_grid_size(local.Reads.kept, size);
    PURR_CHECK(size[0] == 4 && size[1] == 4);
    const int32_t *kept = purr_grid_read(&local.heap, local.Reads.kept, 3, 3, 0, &purr_shape_Grid2_int);
    const int32_t *cleared = purr_grid_read(&local.heap, local.Reads.kept, 1, 1, 0, &purr_shape_Grid2_int);
    PURR_CHECK(kept && *kept == 9 && (!cleared || *cleared == 0)); // Cleared after the frame's copy was, and its own
    // The pack's grids, kept across waits, read as they are without one
    PURR_CHECK(local.Reads.framesSeen == 3 && local.Reads.namedSeen == 3);
    PURR_CHECK(memcmp(&local.Reads.frames, &local.Reads.framesWant, sizeof(purr_color)) == 0 && local.Reads.framesWant.a > 0);
    PURR_CHECK(memcmp(&local.Reads.named, &local.Reads.namedWant, sizeof(purr_color)) == 0 && local.Reads.namedWant.a > 0);
    purr_local_free(&local);
    purr_world_free(&w);
}

// Another pack of the game's assets, as purr run loads one when a file is saved: run and walk two grids, 5 and 6
// wide, and runByName and walkByName the same two. Its region is smaller than the game's own.
static uint8_t *other_pack(size_t *size)
{
    purr_pack_builder b = {0};
    static purr_color pixels[6 * 2];
    for (int i = 0; i < 12; i++) pixels[i] = (purr_color){0.5f, 0.25f, 0.125f, 1.0f};
    const uint8_t content5[32] = {5}, content6[32] = {6}, key_a[32] = {10}, key_b[32] = {11};
    const uint64_t five = purr_pack_grid(&b, content5, 5, 2, pixels, &purr_shape_Grid2_Color);
    const uint64_t six = purr_pack_grid(&b, content6, 6, 2, pixels, &purr_shape_Grid2_Color);
    const uint64_t list = purr_pack_list(&b, (const uint64_t[]){five, six}, 2);
    purr_pack_name(&b, "run", PURR_PACK_LIST, list, 2, PURR_PACK_GRID);
    purr_pack_name(&b, "walk", PURR_PACK_LIST, list, 2, PURR_PACK_GRID);
    uint32_t chars;
    const uint64_t a = purr_pack_string(&b, key_a, "a", 1, &chars), bb = purr_pack_string(&b, key_b, "b", 1, &chars);
    uint64_t index;
    const uint64_t map = purr_pack_map(&b, (const uint64_t[]){a, bb}, (const uint64_t[]){five, six}, 2, &index);
    purr_pack_name(&b, "runByName", PURR_PACK_MAP, map, index, 2);
    purr_pack_name(&b, "walkByName", PURR_PACK_MAP, map, index, 2);
    return purr_pack_end(&b, size);
}

// A pack loaded again while a task waits inside a loop over the pack's grids: a loop over an asset goes on through
// the asset as it is now, and a loop over a list or a map it worked out (a choice of two assets) through the frame's
// own copy of it, whose grids are all its own. Kept raw, the frame named the old pack's grids by their places in it,
// which in the new one are other bytes or none.
PURR_TEST(task_grids_pack_loaded_again_as_a_task_waits)
{
    size_t other_size;
    uint8_t *other = other_pack(&other_size);
    PURR_REQUIRE(other != NULL);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    purr_local_init(&local);
    local.Reads.started = true; // ReadAll's grids aren't these
    frame();
    // Choose goes through walk, the game's three 2 by 2 grids, and the other pack is loaded as it waits at the first
    local.Reads.chooseNow = true;
    frame();
    PURR_CHECK(local.Reads.chosenWant == 6 && local.Reads.chosen == 0);
    PURR_REQUIRE(purr_assets_load(other, other_size));
    for (int k = 0; k < 12 && local.Reads.chosenNamedWant == 0; k++) frame();
    PURR_CHECK(local.Reads.walkStage == 1 && local.Reads.chosen == 3 && local.Reads.chosenWidths == 6);
    // ...then through walkByName, the other pack's two, and the game's own is loaded again as it waits at the first
    PURR_CHECK(local.Reads.chosenNamedWant == 11 && local.Reads.chosenNamed == 0);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    for (int k = 0; k < 12 && local.Reads.walkStage < 2; k++) frame();
    PURR_CHECK(local.Reads.walkStage == 2 && local.Reads.chosenNamed == 2 && local.Reads.chosenNamedWidths == 11);
    // Walk goes through run and runByName as they are: the game's first grid, then the other pack's second, and the
    // other pack's two
    local.Reads.walkNow = true;
    frame();
    PURR_CHECK(local.Reads.firstWidth == 2 && local.Reads.walked == 0);
    PURR_REQUIRE(purr_assets_load(other, other_size));
    for (int k = 0; k < 12 && local.Reads.walkStage < 3; k++) frame();
    PURR_CHECK(local.Reads.walkStage == 3 && local.Reads.walked == 2 && local.Reads.walkedWidths == 2 + 6);
    PURR_CHECK(local.Reads.walkedNamed == 2 && local.Reads.walkedNamedWidths == 11);
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    free(other);
    purr_local_free(&local);
    purr_world_free(&w);
}

// The local world's heaps' bytes, as far as they were ever used.
static uint64_t local_heap_used(void)
{
    uint64_t used = 0;
    for (uint32_t i = 0; local.heap.all && i < purr_heap_count; i++) used += local.heap.all[i].most;
    return used;
}

// A 256 by 256 grid that a task keeps across its waits is one copy in its frame, for a failable `var r = ...` and for
// an `is` name alike: the local heap grows by its cells once.
PURR_TEST(task_grids_a_grid_kept_across_waits_is_one_copy)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    purr_local_init(&local);
    local.Reads.started = true;
    frame();
    const uint64_t grid = 256u * 256u * sizeof(purr_color); // Its cells, beside which its chunks' headers are little
    for (int i = 0; i < 2; i++) {
        const uint64_t before = local_heap_used();
        if (i == 0) local.Reads.keepNow = true; // Keep begins with its first; it's a frame from its second after that
        frame(); // The task has the grid, and waits two frames with it
        const uint64_t kept = local_heap_used() - before;
        PURR_CHECK(kept >= grid && kept < grid + grid / 2);
        for (int k = 0; k < 8 && local.Reads.keepStage < i + 1; k++) frame();
        PURR_CHECK(local.Reads.keepStage == i + 1);
    }
    PURR_CHECK(color_is(local.Reads.keptCell, 100 + 3 + 3000, 1, 2, 3));
    PURR_CHECK(color_is(local.Reads.boundCell, 500 + 4 + 4000, 1, 2, 3));
    purr_local_free(&local);
    purr_world_free(&w);
}

PURR_TEST(task_grids_of_the_match_are_in_its_snapshots_and_hash)
{
    static purr_world a, b, c;
    purr_world_init(&a, 1.0f / 60.0f);
    purr_world_init(&c, 1.0f / 60.0f);
    purr_world_tick(&a); // Hold starts, and waits with its grid in the frame
    purr_world_tick(&c);
    purr_world_tick(&a);
    purr_world_tick(&c);
    PURR_CHECK(a.Field.progress == 1 && a.Field.sum == 0);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&c));
    // A snapshot as it waits: the copy goes on as the original does, the grid with it
    const uint32_t bytes = purr_world_pack(&a, NULL, 0);
    uint8_t *packed = malloc(bytes);
    PURR_REQUIRE(packed != NULL);
    PURR_REQUIRE(purr_world_pack(&a, packed, bytes) == bytes);
    purr_world_init(&b, 1.0f / 60.0f);
    PURR_REQUIRE(purr_world_unpack(&b, packed, bytes));
    free(packed);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    for (int i = 0; i < 3; i++) {
        purr_world_tick(&a);
        purr_world_tick(&b);
        purr_world_tick(&c);
        PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b) && purr_world_hash(&a) == purr_world_hash(&c));
    }
    PURR_CHECK(a.Field.sum == 15 && b.Field.sum == 15 && c.Field.sum == 15 && a.Field.progress == 2);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&c);
}
