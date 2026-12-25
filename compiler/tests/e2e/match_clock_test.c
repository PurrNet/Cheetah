// The match's own time scale and what follows it (Time.Scale, [FixedStep], Wait.Seconds, Wait.UnscaledSeconds,
// Wait.Steps): one rule for every frontend, which lower their engine's names to these.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity RUNNER, WAITER;
static uint32_t sequence; // Of player 0's commands

static const float DT = 1.0f / 50.0f;

static void start(void)
{
    sequence = 0;
    purr_world_init(&world, DT);
    RUNNER = purr_entity_in_slot(&world.entities, 1);
    WAITER = purr_entity_in_slot(&world.entities, 2);
    PURR_REQUIRE(purr_has_Runner(&world, RUNNER) && purr_has_Waiter(&world, WAITER));
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static void command(purr_world *w, const uint32_t id, const bool scaled, const float scale)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, id, 16);
    for (int i = 0; i < 4; i++) purr_bits_put(&b, 0, 32); // The entity it's about: none
    if (scaled) purr_bits_put_f32(&b, scale);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(w, purr_player_from_index(0), 0, ++sequence, bytes, size));
}

static void speed(purr_world *w, const float scale) { command(w, PURR_COMMAND_ID_SetSpeed, true, scale); }

static float added(const int n, const float each)
{
    float sum = 0;
    for (int i = 0; i < n; i++) sum += each;
    return sum;
}

static uint32_t bits(const float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

// At 1, every clock is the plain one to the bit, and every tick has the step
PURR_TEST(match_clock_at_one_is_the_plain_clock)
{
    start();
    ticks(&world, 10);
    const Runner r = purr_get_Runner(&world, RUNNER);
    PURR_CHECK(r.ticks == 10 && r.steps == 10 && r.shown == 1.0f);
    PURR_CHECK(r.moved == added(10, DT) && r.stepped == added(10, DT) && r.helped == added(10, DT) && r.helpedStep == added(10, DT));
    PURR_CHECK(r.now == (float)9 * DT && r.stepNow == (float)9 * DT);
    PURR_CHECK(world.Time.now == world.Time.t && world.Time.stepNow == world.Time.t && world.Time.delta == world.Time.dt);
    PURR_CHECK(world.Time.ticks == (double)world.Time.tick && world.Time.stepping);
    PURR_CHECK(world.Heard.bumps == 10 && world.Heard.delta == DT);
    purr_world_free(&world);
}

// At 0 the ticks go on and the steps don't: what waits for either follows its own
PURR_TEST(match_clock_a_pause_holds_the_step_and_the_waits_that_follow_it)
{
    start();
    ticks(&world, 3);
    speed(&world, 0.0f);
    ticks(&world, 1); // The command's own tick is as it began
    PURR_CHECK(world.Time_Scale.value == 0.0f && world.Heard.changedDelta == DT);
    PURR_CHECK(purr_get_Runner(&world, RUNNER).steps == 4);
    ticks(&world, 20);
    Runner r = purr_get_Runner(&world, RUNNER);
    PURR_CHECK(r.ticks == 24 && r.steps == 4 && r.shown == 0.0f);
    PURR_CHECK(r.moved == added(4, DT) && r.now == (float)4 * DT && r.stepNow == (float)4 * DT);
    PURR_CHECK(world.Heard.bumps == 4);
    PURR_CHECK(!world.Time.stepping && world.Time.delta == 0.0f);
    Waiter w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.seconds == 0 && w.real == 6); // Four of its five scaled ticks; the ticks' own went on
    speed(&world, 1.0f);
    ticks(&world, 2); // The command's, and a fifth scaled tick
    PURR_CHECK(purr_get_Runner(&world, RUNNER).steps == 5);
    PURR_CHECK(purr_get_Waiter(&world, WAITER).seconds == 0);
    ticks(&world, 1);
    w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.seconds == 27);
    r = purr_get_Runner(&world, RUNNER);
    PURR_CHECK(r.steps == 6 && r.moved == added(6, DT) && r.now == (float)5 * DT);
    purr_world_free(&world);
}

// One function, called from the tick's side and from the step's, reads the delta of the side it's called from; so do a
// handler of an event the step sent, and a task after Wait.Steps until it waits for something else
PURR_TEST(match_clock_code_reads_the_side_it_is_called_from)
{
    start();
    speed(&world, 0.5f);
    ticks(&world, 1);
    const Runner before = purr_get_Runner(&world, RUNNER);
    ticks(&world, 30);
    const Runner r = purr_get_Runner(&world, RUNNER);
    PURR_CHECK(r.ticks - before.ticks == 30 && r.steps - before.steps == 15);
    PURR_CHECK(fabsf(r.helped - before.helped - 15 * DT) < 1e-5f && r.helped == r.moved);
    PURR_CHECK(fabsf(r.helpedStep - before.helpedStep - 15 * DT) < 1e-5f && r.helpedStep == r.stepped);
    PURR_CHECK(world.Heard.delta == DT);
    const Waiter w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.deltaAtStep == DT && w.deltaAfter == 0.5f * DT);
    PURR_CHECK(w.deltaFromChild == DT); // It went on in the step its own task ended in
    purr_world_free(&world);
}

// However little is asked for, a timed wait waits a tick, so a loop with one in it ends its tick
PURR_TEST(match_clock_a_wait_of_no_time_waits_a_tick)
{
    start();
    ticks(&world, 6); // Begun in the first, each goes on in the next
    Waiter w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.none == 2 && w.loops == 5 && w.stepLoops == 5 && w.step == 2);
    speed(&world, 0.0f);
    ticks(&world, 1);
    const Waiter before = purr_get_Waiter(&world, WAITER);
    ticks(&world, 10);
    w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.loops == before.loops && w.stepLoops == before.stepLoops); // The match's time stands still
    purr_world_free(&world);
}

// A wait a command or the match's start began is as long as one a system did
PURR_TEST(match_clock_a_wait_is_as_long_wherever_it_begins)
{
    const float scales[] = {1.0f, 0.5f, 0.3f};
    const int took[] = {5, 10, 17}; // 0.1 seconds of 0.02 are five ticks, at the scale
    for (int s = 0; s < 3; s++) {
        start();
        ticks(&world, 2);
        speed(&world, scales[s]);
        ticks(&world, 1);
        command(&world, PURR_COMMAND_ID_BeginWait, false, 0);
        ticks(&world, 40);
        PURR_CHECK(!world.Heard.waiting && world.Heard.took == took[s]);
        PURR_CHECK(world.Heard.nowInCommand == (float)3 * DT);
        purr_world_free(&world);
    }
}

// ...and beside a command that changes the scale in the same tick, before it or after it
PURR_TEST(match_clock_a_wait_is_as_long_beside_a_change_of_the_scale)
{
    const float scales[] = {1.0f, 0.5f, 0.3f, 0.25f};
    for (int from = 0; from < 4; from++) {
        for (int to = 0; to < 4; to++) {
            int took[2];
            for (int first = 0; first < 2; first++) {
                start();
                ticks(&world, 2);
                speed(&world, scales[from]);
                ticks(&world, 3);
                if (first) speed(&world, scales[to]);
                command(&world, PURR_COMMAND_ID_BeginWait, false, 0);
                if (!first) speed(&world, scales[to]);
                ticks(&world, 60);
                took[first] = world.Heard.took;
                purr_world_free(&world);
            }
            PURR_CHECK(took[0] == took[1] && took[0] > 0);
        }
    }
}

// A slow match's steps are evenly spaced and keep their share, with no error that grows
PURR_TEST(match_clock_slow_motion_keeps_its_share)
{
    const float scales[] = {0.3f, 0.1f, 0.7f};
    const int shares[] = {90, 30, 210};
    for (int s = 0; s < 3; s++) {
        start();
        speed(&world, scales[s]);
        ticks(&world, 1);
        const Runner before = purr_get_Runner(&world, RUNNER);
        ticks(&world, 300);
        const Runner r = purr_get_Runner(&world, RUNNER);
        PURR_CHECK(abs(r.steps - before.steps - shares[s]) <= 1);
        PURR_CHECK(fabs(world.Time.ticks - 1.0 - 300.0 * (double)scales[s]) < 1.0);
        purr_world_free(&world);
    }
}

// The engine's own repair of what the code sets: refused below 0, above 100 and NaN, held to 1 above it, and -0 is 0
PURR_TEST(match_clock_a_set_is_repaired)
{
    static const struct { float set, is; } sets[] = {
        {0.5f, 0.5f}, {-1.0f, 0.5f}, {150.0f, 0.5f}, {2.0f, 1.0f}, {0.25f, 0.25f}, {-0.0f, 0.0f},
    };
    start();
    for (size_t i = 0; i < sizeof sets / sizeof sets[0]; i++) {
        speed(&world, sets[i].set);
        ticks(&world, 1);
        PURR_CHECK(bits(world.Time_Scale.value) == bits(sets[i].is));
    }
    purr_world_free(&world);
}

// The scale, what the match lost to it and the waits it holds are the match's: a copy and a packed world go on alike
PURR_TEST(match_clock_is_in_a_snapshot_and_the_hash)
{
    static purr_world copy, decoded;
    start();
    speed(&world, 0.3f);
    ticks(&world, 4);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *packed = malloc(size);
    PURR_REQUIRE(packed != NULL);
    PURR_REQUIRE(purr_world_pack(&world, packed, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, size));
    free(packed);
    purr_world_copy(&copy, &world);
    for (int i = 0; i < 40; i++) {
        PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world) && purr_world_hash(&decoded) == purr_world_hash(&world));
        ticks(&world, 1);
        ticks(&copy, 1);
        ticks(&decoded, 1);
    }
    PURR_CHECK(purr_get_Waiter(&world, WAITER).seconds > 0);
    PURR_CHECK(purr_get_Waiter(&world, WAITER).seconds == purr_get_Waiter(&decoded, WAITER).seconds);
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}
