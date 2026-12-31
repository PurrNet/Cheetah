// Chunks at rest (e2e/rests.purr, purr/rest.h, compiler/src/rest_codegen.inc)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/rest.h"
#include "purr_test.h"
#ifdef PURR_RESTS_THREADS
#include "purr/platform.h"
#endif

enum { TICKS = 160 };

static purr_world world, snapshot, last;
static uint64_t hashes[TICKS + 1];

typedef struct match { int pieces, moving, calm, first; } match;

static void start(const match m)
{
    purr_rest_forget();
    purr_world_init(&world, 1.0f / 60.0f);
    world.Level.pieces = m.pieces;
    world.Level.moving = m.moving;
    world.Level.calm = m.calm;
    world.Level.first = m.first;
}

// Every tick as a session has it: hashed, and a copy of the one before kept, which shares its pages
static uint64_t tick(const purr_jobs *jobs)
{
    if (jobs) purr_world_tick_on(&world, jobs);
    else purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&last, &world);
    return hash;
}

static void hold(const match m, const purr_jobs *jobs)
{
    purr_rest_set(false);
    start(m);
    for (int t = 0; t < TICKS; t++) hashes[t] = tick(NULL);
    purr_world_free(&world);
    purr_rest_set(true);
    start(m);
    int off = 0;
    for (int t = 0; t < TICKS && off < 3; t++) {
        const bool same = tick(jobs) == hashes[t];
        off += !same;
        PURR_CHECK(same);
        if (!same) printf("    tick %d of %d pieces, %d moving, one tick in %d stirred\n", t, m.pieces, m.moving, m.calm);
    }
    // Set back to a tick before, and on again from there, as a client's prediction is
    const int from = TICKS / 2;
    purr_world_free(&world);
    start(m);
    for (int t = 0; t < from; t++) (void)tick(jobs);
    purr_world_copy(&snapshot, &world);
    for (int round = 0; round < 3; round++) {
        for (int t = from; t < from + 10 + round * 5; t++) PURR_CHECK(tick(jobs) == hashes[t]);
        purr_world_copy(&world, &snapshot);
    }
    for (int t = from; t < TICKS; t++) PURR_CHECK(tick(jobs) == hashes[t]);
    purr_world_free(&world);
    purr_world_free(&snapshot);
    purr_world_free(&last);
}

static const match matches[] = {{3000, 8, 1, 0}, {3000, 8, 20, 0}, {3000, 8, 20, 10}, {700, 8, 20, 10}, {3000, 0, 20, 0}, {3000, 400, 5, 0}, {300, 3, 3, 0}, {40, 1, 2, 0}};

PURR_TEST(a_match_is_the_same_whichever_chunks_were_left_alone)
{
    for (size_t k = 0; k < sizeof matches / sizeof *matches; k++) hold(matches[k], NULL);
}

#ifdef PURR_RESTS_THREADS
PURR_TEST(a_match_is_the_same_whichever_chunks_threads_left_alone)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    for (size_t k = 0; k < sizeof matches / sizeof *matches; k++) hold(matches[k], jobs);
}
#endif

#ifndef PURR_REST_CHECKS // (Which runs what would be left alone)

// A lane of the row an entity is in, written past what says that a page was written, so that what is left alone stays
// as this leaves it and what is run puts it right
#define LANE(e, Component, lane) ((float *)(void *)(uintptr_t)lane_of(e, #Component, purr_column_arch0_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Lamp_Transform_##Component, \
                                                                      purr_column_arch1_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Transform_##Component, lane))

static const uint8_t *lane_of(const purr_entity e, const char *name, const uint32_t lamps, const uint32_t others, const uint32_t lane)
{
    (void)name;
    const purr_location at = purr_entity_location(&world.entities, e);
    const bool lamp = at.archetype == 0;
    PURR_CHECK(at.archetype < 2);
    const purr_table *t = lamp ? &world.arch0_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Lamp_Transform : &world.arch1_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Transform;
    const purr_columns *c = lamp ? &purr_columns_arch0_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Lamp_Transform : &purr_columns_arch1_Piece_Goal_Place_Seen_Noise_Count_Lean_Flip_Transform;
    return purr_table_get(t, c, at.row, (lamp ? lamps : others) + lane);
}

static purr_entity piece(const int id)
{
    return *(const purr_entity *)purr_list_at(world.Level.all, id, sizeof(purr_entity));
}

PURR_TEST(what_stands_still_is_not_run)
{
    start((match){3000, 0, 1000000, 0});
    for (int t = 0; t < 12; t++) (void)tick(NULL);
    // By its own (Follow), by what is above it too (Look), and by the turn up there or the flips alone (LeanAs, FlipAs)
    const purr_entity one = piece(1234);
    *LANE(one, Seen, 0) = 77.0f;
    *(int *)(void *)LANE(one, Place, 0) = 78;
    *LANE(one, Lean, 0) = 79.0f;
    *LANE(one, Flip, 0) = 80.0f;
    (void)tick(NULL);
    PURR_CHECK(purr_get_Lean(&world, one).by.value.x == 79.0f && purr_get_Flip(&world, one).by.x == 80.0f);
    PURR_CHECK(purr_get_Seen(&world, one).at.x == 77.0f && purr_get_Place(&world, one).at == 78);
    // Something it goes by is written, on another of its chunk: it's looked at again
    const purr_entity other = piece(1234 + 3 * 7);
    purr_set_Goal(&world, other, (Goal){.at = 4});
    (void)tick(NULL);
    PURR_CHECK(purr_get_Seen(&world, one).at.x == 77.0f && purr_get_Place(&world, one).at == 77);
    PURR_CHECK(purr_get_Place(&world, other).at == 1);
    // What is above it moves, however far above
    const purr_entity above = piece(1200);
    Transform placed = purr_get_Transform(&world, above);
    placed.localPosition.y = 5.0f;
    purr_set_Transform(&world, above, placed);
    (void)tick(NULL);
    PURR_CHECK(purr_get_Seen(&world, one).at.x != 77.0f && purr_get_Seen(&world, one).at.y == 5.0f);
    // ...is turned, and is flipped
    *LANE(one, Lean, 0) = 79.0f;
    placed.localRotation.value.y = 1.0f;
    placed.localRotation.value.w = 0.0f;
    purr_set_Transform(&world, above, placed);
    (void)tick(NULL);
    PURR_CHECK(purr_get_Lean(&world, one).by.value.x == 0.0f && purr_get_Lean(&world, one).by.value.y == 1.0f);
    *LANE(one, Flip, 0) = 80.0f;
    placed.localScale.z = -1.0f;
    purr_set_Transform(&world, above, placed);
    (void)tick(NULL);
    PURR_CHECK(purr_get_Flip(&world, one).by.x == 1.0f && purr_get_Flip(&world, one).by.z == -1.0f);
    purr_world_free(&world);
    purr_world_free(&last);
}

PURR_TEST(rows_that_stand_still_among_others_are_not_run)
{
    // The ones that move go along z, so no page of x is written again, and have none under them. The 14 that have are
    // few enough to be asked themselves (purr_rest_above): more are asked by their chunk, where some always move
    start((match){700, 8, 1000000, 10});
    for (int t = 0; t < 40; t++) (void)tick(NULL);
    const purr_entity one = piece(334), mover = piece(415);
    *LANE(one, Seen, 0) = 77.0f;
    *LANE(mover, Seen, 0) = 77.0f;
    const float z = purr_get_Seen(&world, mover).at.z;
    (void)tick(NULL);
    PURR_CHECK(purr_get_Seen(&world, one).at.x == 77.0f);
    PURR_CHECK(purr_get_Seen(&world, mover).at.x != 77.0f && purr_get_Seen(&world, mover).at.z == z + 1.0f);
    purr_world_free(&world);
    purr_world_free(&last);
}
#endif
