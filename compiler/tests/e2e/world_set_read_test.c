#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

#ifdef PURR_SET_READ_THREADS
#include "purr/platform.h"
#endif

static purr_world world, shared, kept, replay;

static purr_entity at(purr_world *w, const purr_list list, const int i)
{
    purr_text_use(&w->heap, NULL);
    return *(const purr_entity *)purr_list_at(list, i, sizeof(purr_entity));
}

PURR_TEST(world_set_read_parameters_refresh_when_tasks_resume)
{
    purr_world_init(&world, 1.0f);
    world.Results.action = 2;
    for (int t = 0; t < 2; t++) {
        purr_world_copy(&kept, &world);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        PURR_CHECK(purr_world_hash(&kept) == before);
        PURR_CHECK(world.Results.resumes == t + 1 && world.Results.asyncStale == 0);
        PURR_CHECK(purr_scratch_mark() == 0);
    }
    PURR_CHECK(purr_get_Record(&world, at(&world, world.Roster.records, 0)).value == 13);
    purr_world_free(&world);
    purr_world_free(&kept);
}

PURR_TEST(world_set_read_parameters_in_local_views)
{
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    for (int frame = 0; frame < 3; frame++) {
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(local.Viewer.sum == 10);
    PURR_CHECK(purr_get_purr_local_component_LocalValue(&local, local.Viewer.first).value == 5);
    PURR_CHECK(purr_get_purr_local_component_LocalValue(&local, local.Viewer.second).value == 4);
    purr_world_free(&world);
    purr_local_free(&local);
}

static void inputs(purr_world *w)
{
    purr_world_set_input(w, purr_player_from_index(0), (Controls){.value = 10});
    purr_world_set_input(w, purr_player_from_index(1), (Controls){.value = 20});
}

typedef struct keyed_row { purr_entity key; int index; } keyed_row;

static int compare_keyed_row(const void *a, const void *b)
{
    return purr_entity_compare(((const keyed_row *)a)->key, ((const keyed_row *)b)->key);
}

static void check_rows(purr_world *w, const int ticks)
{
    // Independent integer propagation in the defined logical Entity order.
    // The source's ring links retain list order, which differs from query order.
    typedef struct expected_rows {
        keyed_row order[5000];
        int direct[5000], entered[5000], filtered[5000], selected[5000];
    } expected_rows;
    expected_rows *expected = calloc(1, sizeof *expected);
    PURR_REQUIRE(expected != NULL);
    for (int i = 0; i < 5000; i++) {
        expected->order[i] = (keyed_row){at(w, w->Roster.links, i), i};
        expected->direct[i] = expected->filtered[i] = 1;
    }
    qsort(expected->order, 5000, sizeof expected->order[0], compare_keyed_row);
    keyed_row drivers[3];
    int owner[3] = {0, 1, 1}, driven[3] = {0};
    for (int i = 0; i < 3; i++) drivers[i] = (keyed_row){at(w, w->Roster.drivers, i), i};
    qsort(drivers, 3, sizeof drivers[0], compare_keyed_row);
    for (int tick = 0; tick < ticks; tick++) {
        for (int k = 0; k < 5000; k++) {
            const int i = expected->order[k].index;
            expected->entered[i] = expected->direct[i];
            expected->direct[(i + 1) % 5000] = expected->direct[i] + 1;
        }
        for (int k = 0; k < 5000; k++) {
            const int i = expected->order[k].index;
            if (i < 2048 && i % 2 != 0) continue;
            expected->selected[i] = expected->filtered[i];
            const int next = i + (i < 2048 ? 2 : 1);
            expected->filtered[next % 5000] = expected->filtered[i] + 1;
        }
        for (int k = 0; k < 3; k++) {
            const int i = drivers[k].index;
            driven[i] = owner[i] == 0 ? 10 : 20;
            owner[(i + 1) % 3] = owner[i];
        }
    }
    for (int i = 0; i < 5000; i++) {
        const purr_entity e = at(w, w->Roster.links, i);
        const Link link = purr_get_Link(w, e);
        const Seen seen = purr_get_Seen(w, e);
        PURR_REQUIRE(link.direct == expected->direct[i]);
        PURR_REQUIRE(link.helper == link.direct);
        PURR_REQUIRE(seen.direct == expected->entered[i] && seen.helper == expected->entered[i]);
        const Filtered filtered = purr_get_Filtered(w, e);
        if (i >= 2048 || i % 2 == 0) {
            PURR_REQUIRE(filtered.value == expected->filtered[i]);
            PURR_REQUIRE(seen.filtered == expected->selected[i]);
        } else {
            PURR_REQUIRE(filtered.value == 1 && seen.filtered == 0);
        }
    }
    for (int i = 0; i < 3; i++) {
        const purr_entity e = at(w, w->Roster.drivers, i);
        PURR_REQUIRE(purr_get_Driven(w, e).seen == driven[i]);
        PURR_REQUIRE(purr_player_index(purr_get_Owner(w, e).player) == owner[i]);
    }
    free(expected);
}

PURR_TEST(world_set_reads_follow_other_rows_and_replaced_pages)
{
    purr_world_init(&world, 1.0f);
    purr_world_init(&shared, 1.0f);
    for (int tick = 1; tick <= 4; tick++) {
        inputs(&world);
        inputs(&shared);
        purr_world_copy(&kept, &shared);
        const uint64_t before = purr_world_hash(&kept);
        purr_world_tick(&world);
        purr_world_tick(&shared);
        check_rows(&world, tick);
        check_rows(&shared, tick);
        PURR_REQUIRE(purr_world_hash(&world) == purr_world_hash(&shared));
        PURR_REQUIRE(purr_world_hash(&kept) == before);
    }
    // Roll back to the previous tick and repeat it, then round-trip all state.
    purr_world_copy(&replay, &kept);
    purr_world_tick(&replay);
    PURR_REQUIRE(purr_world_hash(&replay) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    purr_world_pack(&world, bytes, size);
    purr_world_free(&replay);
    PURR_REQUIRE(purr_world_unpack(&replay, bytes, size));
    free(bytes);
    inputs(&world);
    inputs(&replay);
    purr_world_tick(&world);
    purr_world_tick(&replay);
    check_rows(&replay, 5);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&replay));
    purr_world_free(&world);
    purr_world_free(&shared);
    purr_world_free(&kept);
    purr_world_free(&replay);
}

PURR_TEST(world_set_read_parameters_see_sets_of_their_entity_in_handlers)
{
    purr_world_init(&world, 1.0f);
    purr_world_copy(&kept, &world);
    const uint64_t before = purr_world_hash(&kept);
    world.Results.action = 1;
    purr_world_tick(&world);
    // First sees 10 and gives the second 13; the second sees that 13, then
    // gives the first 16 and itself 14, which its read parameter is from then on.
    if (world.Results.before != 23 || world.Results.after != 25 || world.Results.stale != 0)
        printf("before %d, after %d, stale %d\n", world.Results.before, world.Results.after, world.Results.stale);
    PURR_CHECK(world.Results.before == 23 && world.Results.after == 25 && world.Results.stale == 0);
    const Record first = purr_get_Record(&world, at(&world, world.Roster.records, 0));
    const Record second = purr_get_Record(&world, at(&world, world.Roster.records, 1));
    PURR_CHECK(first.value == 16 && second.value == 14);
    purr_text_use(&world.heap, NULL);
    PURR_CHECK(*(const int32_t *)purr_list_at(first.data, 0, sizeof(int32_t)) == 16);
    PURR_CHECK(*(const int32_t *)purr_list_at(second.data, 0, sizeof(int32_t)) == 14);
    PURR_CHECK(purr_world_hash(&kept) == before);
    PURR_CHECK(purr_scratch_mark() == 0);
    purr_world_free(&world);
    purr_world_free(&kept);
}

#ifdef PURR_SET_READ_THREADS
PURR_TEST(world_set_read_parameters_on_the_threaded_scheduler)
{
    purr_world_init(&world, 1.0f);
    inputs(&world);
    purr_world_copy(&kept, &world);
    const uint64_t before = purr_world_hash(&kept);
    purr_world_tick_on(&world, purr_platform_jobs());
    check_rows(&world, 1);
    PURR_CHECK(purr_world_hash(&kept) == before);
    purr_world_free(&world);
    purr_world_free(&kept);
}
#endif
