// Chunks at rest where only some things are predicted (e2e/predict_rests.purr, purr/rest.h, compiler/src/rest_codegen.inc)

#include <string.h>

#include "game.h"
#include "purr/rest.h"
#include "purr_test.h"

static purr_world world, last;

static void start(const int moving)
{
    purr_rest_forget();
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_player_joined(&world, purr_player_from_index(0));
    purr_world_player_joined(&world, purr_player_from_index(1));
    world.Level.moving = moving;
}

// A confirmed tick as a session has it: hashed, and a copy of the one before kept, which shares its pages
static uint64_t confirm(const int t)
{
    world.inputs[0] = (Controls){.go = t / 9 % 3 - 1};
    world.inputs[1] = (Controls){.go = t / 7 % 3 - 1};
    purr_world_tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&last, &world);
    return hash;
}

static void stop(void)
{
    purr_world_free(&world);
    purr_world_free(&last);
}

// The six predicted ticks after this one, as one number
static uint64_t predict(const int t)
{
    static purr_world p;
    uint64_t all = 0;
    purr_world_copy(&p, &world);
    for (int k = 0; k < 6; k++) {
        purr_player_set near = {0};
        PURR_CHECK(purr_game_api.predict_far(&p, purr_player_from_index(0), &near));
        p.inputs[0] = (Controls){.go = (t + k) / 9 % 3 - 1};
        purr_world_tick(&p);
        all = all * 31u + purr_world_hash(&p);
    }
    purr_world_free(&p);
    return all;
}

PURR_TEST(a_predicted_tick_is_the_same_whichever_chunks_were_left_alone)
{
    enum { TICKS = 120 };
    static const int movings[] = {0, 900, 90, 5};
    for (size_t m = 0; m < sizeof movings / sizeof *movings; m++) {
        static uint64_t confirmed[TICKS], predicted[TICKS];
        for (int rests = 0; rests < 2; rests++) {
            purr_rest_set(rests != 0);
            start(movings[m]);
            for (int t = 0; t < TICKS; t++) {
                const uint64_t is = confirm(t), then = predict(t);
                if (rests) PURR_CHECK(is == confirmed[t] && then == predicted[t]);
                confirmed[t] = is;
                predicted[t] = then;
            }
            stop();
        }
        purr_rest_set(true);
    }
}

#ifndef PURR_REST_CHECKS // (Which runs what would be left alone)

// Of each row a system went by, the lane it writes, written past what says that a page was written: what is left alone
// stays as this leaves it, and what is run puts it right
#define ECHO(arch, row) ((int *)(void *)(uintptr_t)purr_table_get(&world.arch, &purr_columns_##arch, row, purr_column_##arch##_Echo))
#define EACH(arch, row) for (uint32_t row = 0; row < world.arch.count; row++)

static uint32_t left(void)
{
    uint32_t count = 0; // (Those of players are few, and no chunk so small is left alone)
    EACH(arch0_Body_Goal_Seen_Echo, row) count += *ECHO(arch0_Body_Goal_Seen_Echo, row) == -1;
    EACH(arch1_Goal_Seen_Echo, row) count += *ECHO(arch1_Goal_Seen_Echo, row) == -1;
    EACH(arch2_Goal_Seen_Echo_Hat, row) count += *ECHO(arch2_Goal_Seen_Echo_Hat, row) == -1;
    return count;
}

PURR_TEST(what_stands_still_is_not_run_where_only_some_things_are_predicted)
{
    start(0);
    for (int t = 0; t < 12; t++) {
        (void)confirm(0);
        (void)predict(0);
    }
    const uint32_t rows = world.arch0_Body_Goal_Seen_Echo.count + world.arch1_Goal_Seen_Echo.count + world.arch2_Goal_Seen_Echo_Hat.count;
    PURR_CHECK(rows == 1308u && left() == 0u);
    EACH(arch0_Body_Goal_Seen_Echo, row) *ECHO(arch0_Body_Goal_Seen_Echo, row) = -1;
    EACH(arch1_Goal_Seen_Echo, row) *ECHO(arch1_Goal_Seen_Echo, row) = -1;
    EACH(arch2_Goal_Seen_Echo_Hat, row) *ECHO(arch2_Goal_Seen_Echo_Hat, row) = -1;
    (void)confirm(0);
    PURR_CHECK(left() == rows);
    // ...and in a predicted tick, which has what's near run: that was left as it was by the ones before too
    static purr_world p;
    purr_player_set near = {0};
    purr_world_copy(&p, &world);
    PURR_CHECK(purr_game_api.predict_far(&p, purr_player_from_index(0), &near));
    purr_world_tick(&p);
    uint32_t same = 0;
    EACH(arch0_Body_Goal_Seen_Echo, row) {
        same += *(const int *)purr_table_get(&p.arch0_Body_Goal_Seen_Echo, &purr_columns_arch0_Body_Goal_Seen_Echo, row, purr_column_arch0_Body_Goal_Seen_Echo_Echo) == -1;
    }
    PURR_CHECK(same == world.arch0_Body_Goal_Seen_Echo.count);
    purr_world_free(&p);
    // ...and with none left alone all of them are
    purr_rest_set(false);
    (void)confirm(0);
    PURR_CHECK(left() == 0u);
    purr_rest_set(true);
    stop();
}
#endif
