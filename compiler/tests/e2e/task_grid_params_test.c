#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr/text.h"
#include "purr_test.h"
#ifdef TASK_GRID_MIGRATION
#include "purr/intake.h"
#include "purr/migrate.h"
extern const purr_layout purr_game_layout;
#endif

// Grids an async function takes (task_grid_params.purr): the task's own copies, made where it's called, in its
// frame across its waits.

// The pack, as C (purr_add_game's --pack-c for HOST programs).
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;
static purr_local local;
static purr_views views;

static void frame(void)
{
    purr_local_frame_time(&local, 1.0f / 60.0f);
    purr_frame(&w, NULL, 1, NULL, NULL, 1, &local, &views);
    purr_text_use(NULL, &local.heap);
}

static bool done(const purr_world *a)
{
    return a->Field.stage == 3;
}

static uint32_t holding(const purr_world *a)
{
    return a->purr_tasks_function_Hold.count;
}

// Each Plot's task read its grid as the system that started it had it, before it changed it, but the third's, whose
// entity went while it waited
static bool plots_read(const purr_world *a)
{
    int found = 0;
    for (uint32_t i = 0; i < a->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&a->entities, i);
        if (!purr_has_Plot(a, e)) continue;
        const Plot p = purr_get_Plot(a, e);
        if (p.number == 3 || p.read != p.number * 10 + 9) return false;
        found++;
    }
    return found == 2 && a->purr_tasks_function_Survey.count == 0;
}

static uint64_t packed_into(purr_world *to, const purr_world *from)
{
    const uint32_t bytes = purr_world_pack(from, NULL, 0);
    uint8_t *packed = malloc(bytes);
    if (!packed || purr_world_pack(from, packed, bytes) != bytes) {
        free(packed);
        return 0;
    }
    purr_world_init(to, 1.0f / 60.0f);
    const bool ok = purr_world_unpack(to, packed, bytes);
    free(packed);
    return ok ? purr_world_hash(to) : 0;
}

// A match task's grids: the copies made as Begin and Plant started them, which those systems then changed, held in
// the match's heap while the tasks wait, so the world's hash takes them in, and a snapshot, a packed world and a hot
// reload's migration have them
PURR_TEST(task_grid_params_of_a_match_task_are_its_own)
{
    static purr_world a, c, d, packed, snap;
    purr_world_init(&a, 1.0f / 60.0f);
    purr_world_init(&c, 1.0f / 60.0f);
    purr_world_init(&d, 1.0f / 60.0f);
    d.Field.first = 5; // Its task's copy says 5 where a's says 3
    purr_world_tick(&a);
    purr_world_tick(&c);
    purr_world_tick(&d);
    PURR_CHECK(a.Field.stage == 1 && holding(&a) == 1);
    // The caller cleared its grid after the call: what's left of the difference is the frame's copy
    d.Field.first = 3;
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&c));
    PURR_CHECK(purr_world_hash(&a) != purr_world_hash(&d));
    purr_world_tick(&a);
    purr_world_tick(&c);
    PURR_CHECK(a.Field.stage == 2 && a.Field.seen == 3 + 4 * 10 && a.Field.later == 7 + 5 * 10);
    // Mid-wait: a snapshot, and a world packed and unpacked
    purr_world_copy(&snap, &a);
    PURR_CHECK(packed_into(&packed, &a) == purr_world_hash(&a));
#ifdef TASK_GRID_MIGRATION
    // A hot reload's migration of the world's bytes, to the same layout, keeps every waiting task
    static purr_world migrated;
    {
        const uint32_t size = purr_world_pack(&a, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes != NULL && purr_world_pack(&a, bytes, size) == size);
        void *carried = NULL;
        uint32_t carried_size = 0;
        purr_migration m = {0};
        PURR_REQUIRE(purr_migrate_world(&purr_game_layout, &purr_game_layout.match, bytes, size, &purr_game_layout,
                                        &purr_game_layout.match, &carried, &carried_size, &m));
        PURR_CHECK(m.tasks_dropped == 0 && m.entities_dropped == 0);
        purr_world_init(&migrated, 1.0f / 60.0f);
        PURR_REQUIRE(purr_world_unpack(&migrated, carried, carried_size));
        free(carried);
        PURR_CHECK(purr_world_hash(&migrated) == purr_world_hash(&a) && holding(&migrated) == 1);
        // The two copied grids have independently allocated directories and chunks. Dropping Hold
        // must reclaim them without following old cells as if they were allocation headers.
        purr_layout old = purr_game_layout;
        purr_layout_tasks *tasks = malloc(old.match.task_count * sizeof *tasks);
        PURR_REQUIRE(tasks != NULL);
        memcpy(tasks, old.match.tasks, old.match.task_count * sizeof *tasks);
        old.match.tasks = tasks;
        for (uint32_t t = 0; t < old.match.task_count; t++) {
            if (strncmp(tasks[t].name, "Hold ", 5) == 0) tasks[t].name = "Hold previous";
        }
        PURR_REQUIRE(purr_migrate_world(&old, &old.match, bytes, size, &purr_game_layout, &purr_game_layout.match,
                                        &carried, &carried_size, &m));
        PURR_CHECK(m.tasks_dropped == 1);
        static purr_world dropped;
        PURR_REQUIRE(purr_world_unpack(&dropped, carried, carried_size));
        purr_intake_counts counts;
        PURR_REQUIRE(purr_world_intake(&dropped, &counts));
        PURR_CHECK(holding(&dropped) == 0 && counts.out == counts.named + counts.waiting);
        PURR_CHECK(purr_heaps_used(&dropped.heap) < purr_heaps_used(&migrated.heap));
        purr_world_free(&dropped);
        free(carried);
        free(tasks);
        free(bytes);
    }
#endif
    for (int i = 0; i < 6; i++) {
        purr_world_tick(&a);
        purr_world_tick(&c);
        purr_world_tick(&packed);
        PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&c) && purr_world_hash(&a) == purr_world_hash(&packed));
#ifdef TASK_GRID_MIGRATION
        purr_world_tick(&migrated);
        PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&migrated));
#endif
    }
    PURR_CHECK(done(&a) && holding(&a) == 0 && a.Field.ended == 0);
    PURR_CHECK(a.Field.deep == 3 * 1000 + 4 * 2 && a.Field.copied == 4 * 100 + 3);
    PURR_CHECK(done(&packed) && packed.Field.deep == a.Field.deep && packed.Field.copied == a.Field.copied);
    PURR_CHECK(plots_read(&a) && plots_read(&packed));
#ifdef TASK_GRID_MIGRATION
    PURR_CHECK(done(&migrated) && migrated.Field.deep == a.Field.deep && plots_read(&migrated));
    purr_world_free(&migrated);
#endif
    // Back to the snapshot, as a rollback: the same ticks again
    const uint64_t end = purr_world_hash(&a);
    purr_world_copy(&a, &snap);
    PURR_CHECK(a.Field.stage == 2 && holding(&a) == 1);
    for (int i = 0; i < 6; i++) purr_world_tick(&a);
    PURR_CHECK(purr_world_hash(&a) == end && a.Field.deep == 3008 && plots_read(&a));
    purr_world_free(&a);
    purr_world_free(&c);
    purr_world_free(&d);
    purr_world_free(&packed);
    purr_world_free(&snap);
}

static bool color_is(const purr_color x, const purr_color y)
{
    return memcmp(&x, &y, sizeof x) == 0;
}

// Another pack, as purr run loads one when a file is saved: run's grids 5 and 6 wide, 2 high, of one color
static uint8_t *other_pack(size_t *size)
{
    purr_pack_builder b = {0};
    static purr_color pixels[6 * 2];
    for (int i = 0; i < 12; i++) pixels[i] = (purr_color){0.5f, 0.25f, 0.125f, 1.0f};
    const uint8_t content5[32] = {5}, content6[32] = {6};
    const uint64_t five = purr_pack_grid(&b, content5, 5, 2, pixels, &purr_shape_Grid2_Color);
    const uint64_t six = purr_pack_grid(&b, content6, 6, 2, pixels, &purr_shape_Grid2_Color);
    const uint64_t list = purr_pack_list(&b, (const uint64_t[]){five, six}, 2);
    purr_pack_name(&b, "run", PURR_PACK_LIST, list, 2, PURR_PACK_GRID);
    return purr_pack_end(&b, size);
}

static void start_local(void)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    purr_local_init(&local);
}

static void finish_local(void)
{
    purr_local_free(&local);
    purr_world_free(&w);
}

// A local task's grids: the singleton's, which the view changed after the call, and the pack's, which is loaded
// again while the task waits, each its own copy in the local state's heap, and an awaited function's of its own
PURR_TEST(task_grid_params_of_a_local_task_are_its_own)
{
    size_t other_size;
    uint8_t *other = other_pack(&other_size);
    PURR_REQUIRE(other != NULL);
    start_local();
    frame(); // Start: Show begins and waits a frame
    PURR_CHECK(local.purr_tasks_function_Show.count == 1 && local.Painted.stage == 0);
    const purr_color want = local.Painted.want;
    PURR_REQUIRE(purr_assets_load(other, other_size)); // Its picture's pack is another now
    for (int k = 0; k < 12 && local.Painted.stage < 1; k++) frame();
    PURR_CHECK(local.Painted.stage == 1 && local.purr_tasks_function_Show.count == 0);
    PURR_CHECK(local.Painted.seen == 5 + 6 * 10 && local.Painted.deep == 5 * 1000 + 6 * 3);
    PURR_CHECK(local.Painted.width == 2 && color_is(local.Painted.pixel, want));
    // Another, with the new pack's run[1]
    local.Painted.startNow = true;
    for (int k = 0; k < 12 && local.Painted.stage < 2; k++) frame();
    PURR_CHECK(local.Painted.stage == 2 && local.Painted.width == 6);
    PURR_CHECK(color_is(local.Painted.pixel, (purr_color){0.5f, 0.25f, 0.125f, 1.0f}));
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    free(other);
    finish_local();
}

// The local state as bytes, as a hot reload carries it, while the task waits with its grids
PURR_TEST(task_grid_params_in_the_local_states_bytes)
{
    start_local();
    frame();
    frame();
    PURR_CHECK(local.purr_tasks_function_Show.count == 1 && local.Painted.seen == 65 && local.Painted.stage == 0);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
#ifdef TASK_GRID_MIGRATION
    // The local frame retains both its own grid and a copy of the pack's. Keep Painted and its grid.
    purr_layout old = purr_game_layout;
    purr_layout_tasks *tasks = malloc(old.local.task_count * sizeof *tasks);
    PURR_REQUIRE(tasks != NULL);
    memcpy(tasks, old.local.tasks, old.local.task_count * sizeof *tasks);
    old.local.tasks = tasks;
    for (uint32_t t = 0; t < old.local.task_count; t++) {
        if (strncmp(tasks[t].name, "Show ", 5) == 0) tasks[t].name = "Show previous";
    }
    purr_migration m;
    void *carried = NULL;
    uint32_t carried_size = 0;
    PURR_REQUIRE(purr_migrate_world(&old, &old.local, bytes, size, &purr_game_layout, &purr_game_layout.local,
                                    &carried, &carried_size, &m));
    PURR_CHECK(m.tasks_dropped == 1);
    static purr_local dropped;
    PURR_REQUIRE(purr_local_unpack(&dropped, carried, carried_size));
    purr_intake_counts counts;
    PURR_REQUIRE(purr_local_intake(&dropped, &counts));
    PURR_CHECK(dropped.purr_tasks_function_Show.count == 0 && counts.out == counts.named + counts.waiting);
    PURR_CHECK(purr_heaps_used(&dropped.heap) < purr_heaps_used(&local.heap));
    PURR_CHECK(dropped.Painted.seen == local.Painted.seen && dropped.Painted.cells.at == local.Painted.cells.at);
    purr_local_free(&dropped);
    free(carried);
    free(tasks);
#endif
    PURR_CHECK(purr_local_unpack(&local, bytes, size));
    free(bytes);
    purr_text_use(NULL, &local.heap);
    PURR_CHECK(local.purr_tasks_function_Show.count == 1);
    for (int k = 0; k < 12 && local.Painted.stage < 1; k++) frame();
    PURR_CHECK(local.Painted.stage == 1 && local.Painted.deep == 5018 && local.Painted.width == 2);
    finish_local();
}

static purr_entity chunk_at(const int32_t x)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Chunk(&w, e) && purr_get_Chunk(&w, e).at.x == x) return e;
    }
    return (purr_entity){0};
}

// The view finds each chunk's neighbour by an indexed loop over the chunks' places, though it hands its chunk to a
// task as `mut`, which changes only the chunk's local fields; the task's copy of the neighbour's grid is the one
// the view had, though the match changes the neighbour while it waits
PURR_TEST(task_grid_params_from_a_view_that_indexes_its_chunks)
{
    start_local();
    purr_world_tick(&w); // Make's chunks are there
    const purr_entity first = chunk_at(0), second = chunk_at(1), last = chunk_at(2);
    PURR_REQUIRE(!purr_entity_is_null(first) && !purr_entity_is_null(second) && !purr_entity_is_null(last));
    frame(); // Each view with a neighbour starts Look, which waits a frame
    PURR_CHECK(local.purr_tasks_function_Look.count == 2);
    w.Ground.dig = true; // The chunk at x = 1 changes: Look of the chunk at 0 has its own copy of it
    purr_world_tick(&w);
    w.Ground.dig = false;
    for (int k = 0; k < 8 && local.purr_tasks_function_Look.count; k++) frame();
    PURR_CHECK(local.purr_tasks_function_Look.count == 0);
    const Chunk_local a = purr_get_Chunk_local(&local, first), b = purr_get_Chunk_local(&local, second);
    const Chunk_local c = purr_get_Chunk_local(&local, last);
    PURR_CHECK(a.asked == 1 && b.asked == 1 && c.asked == 0);
    PURR_CHECK(a.seen == 256 * (4 * 100 + 2) + 2 * 10000);
    PURR_CHECK(b.seen == 256 * (5 * 100 + 3) + 3 * 10000);
    PURR_CHECK(c.seen == 0);
    finish_local();
}

// A chunk that goes while its local task waits with the neighbour's grid it was handed: the task ends at the next
// frame's task pass, its frame and its copy of the grid let go of with it (the sanitizers' leak and use checks), and
// the other chunk's task goes on as before. The voxels mesher's commonest end: a chunk leaves while its faces are made
PURR_TEST(task_grid_params_of_a_local_task_whose_entity_goes)
{
    start_local();
    purr_world_tick(&w);
    const purr_entity first = chunk_at(0), second = chunk_at(1);
    PURR_REQUIRE(!purr_entity_is_null(first) && !purr_entity_is_null(second));
    frame(); // Both Looks wait a frame, each with its own copy of its neighbour's grid
    PURR_CHECK(local.purr_tasks_function_Look.count == 2);
    w.Ground.drop = true;
    purr_world_tick(&w);
    w.Ground.drop = false;
    PURR_CHECK(!purr_entity_alive(&w.entities, first) && purr_entity_alive(&w.entities, second));
    frame();
    PURR_CHECK(local.purr_tasks_function_Look.count <= 1);
    for (int k = 0; k < 8 && local.purr_tasks_function_Look.count; k++) frame();
    PURR_CHECK(local.purr_tasks_function_Look.count == 0);
    const Chunk_local b = purr_get_Chunk_local(&local, second);
    PURR_CHECK(b.asked == 1 && b.seen == 256 * (5 * 100 + 3) + 3 * 10000);
    finish_local();
}
