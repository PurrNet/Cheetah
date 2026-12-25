// The match's own time scale as the C# front end lowers it (compiler/csharp/tests/identity-time-scale, whose expected
// Purr this game is), held against what Unity does with its own (measured). A pause menu's buttons are commands a player sends. At 1 the game is the game with no scale, value for
// value; at 0 Update and LateUpdate run every tick with `Time.deltaTime` 0, FixedUpdate doesn't, and the waits that
// count the match's time hold while those that count the ticks' own go on; a snapshot taken while paused goes on as
// the match does.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Spawned by the scene's Setup in this order (Support.cs): the menu, the ticker, the waiter, the fuse, the stopwatch,
// the stepper
static purr_entity MENU, TICKER, WAITER, FUSE, STOPWATCH, STEPPER;
static uint32_t sequence; // Of player 0's commands

static const float DT = 1.0f / 50.0f;

static void start(void)
{
    sequence = 0;
    purr_world_init(&world, DT);
    MENU = purr_entity_in_slot(&world.entities, 1);
    TICKER = purr_entity_in_slot(&world.entities, 2);
    WAITER = purr_entity_in_slot(&world.entities, 3);
    FUSE = purr_entity_in_slot(&world.entities, 4);
    STOPWATCH = purr_entity_in_slot(&world.entities, 5);
    STEPPER = purr_entity_in_slot(&world.entities, 6);
}

static void ticks(purr_world *w, int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

// A button of the menu's, as Unity's side sends a command of an entity's: its id and the entity, then what it takes
static void press(purr_world *w, uint32_t id, bool scaled, float scale)
{
    uint8_t bytes[PURR_COMMAND_BYTES];
    purr_bits b = {bytes, sizeof bytes, 0, false};
    purr_bits_put(&b, id, 16);
    purr_bits_put(&b, (uint32_t)MENU.birth, 32);
    purr_bits_put(&b, (uint32_t)(MENU.birth >> 32), 32);
    purr_bits_put(&b, (uint32_t)MENU.lineage, 32);
    purr_bits_put(&b, (uint32_t)(MENU.lineage >> 32), 32);
    if (scaled) purr_bits_put_f32(&b, scale);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(w, purr_player_from_index(0), 0, ++sequence, bytes, size));
}

static void pause_(purr_world *w) { press(w, PURR_COMMAND_ID_Menu_Pause, false, 0); }
static void resume(purr_world *w) { press(w, PURR_COMMAND_ID_Menu_Resume, false, 0); }
static void slow(purr_world *w, float scale) { press(w, PURR_COMMAND_ID_Menu_Slow, true, scale); }

// `n` ticks' lengths added one at a time, as the code adds `Time.deltaTime`
static float added(int n)
{
    float sum = 0;
    for (int i = 0; i < n; i++) sum += DT;
    return sum;
}

static uint32_t bits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

// At 1, what the scripts read is what a game with no scale reads: the tick's length, the tick's time
// (`tick * dt`), a FixedUpdate every tick, and the waits of 0.1 s five ticks after the tick they began in.
PURR_TEST(identity_time_scale_at_one_is_the_game_without_it)
{
    start();
    PURR_REQUIRE(purr_has_Menu(&world, MENU) && purr_has_Ticker(&world, TICKER) && purr_has_Waiter(&world, WAITER) && purr_has_Fuse(&world, FUSE));
    ticks(&world, 10);
    const Ticker t = purr_get_Ticker(&world, TICKER);
    PURR_CHECK(t.updates == 10 && t.fixedUpdates == 10 && t.lates == 10);
    PURR_CHECK(t.moved == added(10) && t.fixedMoved == added(10) && t.unscaled == added(10));
    PURR_CHECK(t.delta == DT && t.fixedDelta == DT);
    // The last tick's time, as `Time.t` was in it, to the bit
    PURR_CHECK(t.now == (float)9 * DT && t.fixedNow == (float)9 * DT && t.lastStep == (float)9 * DT && t.unscaledNow == (float)9 * DT);
    PURR_CHECK(purr_get_Menu(&world, MENU).shown == 1.0f);
    const Waiter w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.secondsAt == 6 && w.invokedAt == 6 && w.realAt == 6);
    PURR_CHECK(w.fieldAt == 0); // Five more ticks from the sixth
    PURR_CHECK(w.nullAt == 2 && w.fixedAt == 3);
    PURR_CHECK(w.repeats == 1 && w.lastRepeatAt == 6);
    PURR_CHECK(!purr_has_Fuse(&world, FUSE));
    ticks(&world, 6);
    const Waiter later = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(later.fieldAt == 11 && later.repeats == 3 && later.lastRepeatAt == 16);
    purr_world_free(&world);
}

// A pause by a button's command: the command runs at the end of the tick it is sent in, and from the next tick
// Update runs with `Time.deltaTime` 0 and FixedUpdate doesn't, as Unity's do at 0. `Time.time` stands still, the
// unscaled clocks go on, and so does what waits by them; the waits by the match's time hold, and a resume goes on
// from where they were.
PURR_TEST(identity_time_scale_a_pause_and_a_resume_by_a_button)
{
    start();
    ticks(&world, 3);
    pause_(&world);
    ticks(&world, 1); // The fourth tick runs at 1, and its commands pause the match
    PURR_CHECK(world.Time_Scale.value == 0.0f);
    PURR_CHECK(purr_get_Ticker(&world, TICKER).fixedUpdates == 4);
    ticks(&world, 20);
    Ticker t = purr_get_Ticker(&world, TICKER);
    PURR_CHECK(t.updates == 24 && t.lates == 24 && t.fixedUpdates == 4);
    PURR_CHECK(t.delta == 0.0f && t.moved == added(4) && t.fixedMoved == added(4));
    PURR_CHECK(t.now == (float)4 * DT && t.lastStep == (float)4 * DT); // Still where the pause left it
    PURR_CHECK(t.unscaled == added(24) && t.unscaledNow == (float)23 * DT);
    PURR_CHECK(purr_get_Menu(&world, MENU).shown == 0.0f && purr_get_Menu(&world, MENU).presses == 1);
    Waiter w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.secondsAt == 0 && w.invokedAt == 0 && w.repeats == 0); // Four of their five scaled ticks: held
    PURR_CHECK(w.realAt == 6);                                         // The ticks' own time: gone on
    PURR_CHECK(w.nullAt == 2 && w.fixedAt == 3);
    PURR_CHECK(purr_has_Fuse(&world, FUSE)); // Destroy(gameObject, 0.1f) held too
    PURR_CHECK((double)world.Time.tick - world.Time_Scale.lost == 4.0);
    resume(&world);
    ticks(&world, 1); // The 25th tick is still paused; its commands resume the match
    PURR_CHECK(purr_get_Ticker(&world, TICKER).fixedUpdates == 4);
    ticks(&world, 1);
    w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.secondsAt == 0 && purr_has_Fuse(&world, FUSE)); // A fifth scaled tick: one to go
    ticks(&world, 1);
    w = purr_get_Waiter(&world, WAITER);
    PURR_CHECK(w.secondsAt == 27 && w.invokedAt == 27 && w.repeats == 1);
    PURR_CHECK(!purr_has_Fuse(&world, FUSE));
    t = purr_get_Ticker(&world, TICKER);
    PURR_CHECK(t.updates == 27 && t.fixedUpdates == 6 && t.delta == DT && t.moved == added(6));
    PURR_CHECK(t.now == (float)5 * DT);
    PURR_CHECK(purr_get_Menu(&world, MENU).presses == 2);
    purr_world_free(&world);
}

// The scale and its count are the match's: a copy and a packed world taken while paused, with waits held, go on as
// the match does through the pause and the resume, to the same hash.
PURR_TEST(identity_time_scale_is_in_a_snapshot_and_the_hash)
{
    static purr_world copy, decoded;
    start();
    ticks(&world, 3);
    pause_(&world);
    ticks(&world, 5);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_copy(&copy, &world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *packed = malloc(size);
    PURR_REQUIRE(packed != NULL);
    PURR_REQUIRE(purr_world_pack(&world, packed, size) == size);
    PURR_REQUIRE(purr_world_unpack(&decoded, packed, size));
    free(packed);
    PURR_CHECK(purr_world_hash(&copy) == hash && purr_world_hash(&decoded) == hash);
    PURR_CHECK(copy.Time_Scale.value == 0.0f && decoded.Time_Scale.value == 0.0f);
    purr_world *all[] = {&world, &copy, &decoded};
    const uint32_t from = sequence;
    for (int i = 0; i < 3; i++) {
        ticks(all[i], 4);
        sequence = from;
        resume(all[i]);
        ticks(all[i], 6);
    }
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&world));
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(purr_get_Waiter(all[i], WAITER).secondsAt == 15);
        PURR_CHECK(purr_get_Ticker(all[i], TICKER).fixedUpdates == 4 + 5);
    }
    purr_world_free(&decoded);
    purr_world_free(&copy);
    purr_world_free(&world);
}

// The set is repaired as Unity repairs its own scale (measured): below 0 and above 100 are refused and the scale
// stays what it was; above 1 is held to 1, as the match's is 1 at most for now; -0 is 0. A command's float that isn't
// finite is its default, 0, before the handler sees it (a command's own repair): that pauses.
PURR_TEST(identity_time_scale_a_set_is_repaired)
{
    start();
    ticks(&world, 2);
    slow(&world, 0.5f);
    ticks(&world, 1);
    PURR_CHECK(world.Time_Scale.value == 0.5f);
    slow(&world, -1.0f);
    ticks(&world, 1);
    PURR_CHECK(world.Time_Scale.value == 0.5f);
    slow(&world, 150.0f);
    ticks(&world, 1);
    PURR_CHECK(world.Time_Scale.value == 0.5f);
    slow(&world, 2.0f);
    ticks(&world, 1);
    PURR_CHECK(world.Time_Scale.value == 1.0f);
    press(&world, PURR_COMMAND_ID_Menu_Halve, false, 0);
    ticks(&world, 1);
    press(&world, PURR_COMMAND_ID_Menu_Halve, false, 0);
    ticks(&world, 1);
    PURR_CHECK(world.Time_Scale.value == 0.25f);
    slow(&world, -0.0f);
    ticks(&world, 1);
    PURR_CHECK(bits(world.Time_Scale.value) == 0u);
    slow(&world, 1.0f);
    ticks(&world, 1);
    slow(&world, NAN);
    ticks(&world, 1);
    PURR_CHECK(bits(world.Time_Scale.value) == 0u);
    PURR_CHECK(purr_get_Menu(&world, MENU).presses == 9);
    purr_world_free(&world);
}

// At 0.5 the fixed step runs every other tick, 15 of 30, as Unity's FixedUpdate does at 0.5 (measured), with its
// `Time.deltaTime` the step's whole length; Update every tick, with half of it.
PURR_TEST(identity_time_scale_slowed_by_half)
{
    start();
    ticks(&world, 2);
    slow(&world, 0.5f);
    ticks(&world, 1);
    const Ticker before = purr_get_Ticker(&world, TICKER);
    ticks(&world, 30);
    const Ticker t = purr_get_Ticker(&world, TICKER);
    PURR_CHECK(t.updates - before.updates == 30);
    PURR_CHECK(t.fixedUpdates - before.fixedUpdates == 15);
    PURR_CHECK(t.delta == 0.5f * DT && t.fixedDelta == DT);
    PURR_CHECK(fabsf((t.moved - before.moved) - 15 * DT) < 1e-5f);
    purr_world_free(&world);
}

// ---- Between 0 and 1, against Unity's cadence ----

// Unity's FixedUpdate over 30 frames of a fixed step's length at each scale, a digit a frame (measured),
// and the match's over its first 30 ticks at that scale, from a match
// at 1 before it. The match's pattern is its own, pinned: the same on every machine and build.
typedef struct {
    float scale;
    const char *unity, *match;
} cadence;

// The match's: 15, 9, 7 and 3 steps, Unity's 15, 9, 8 and 3
#define MATCH_AT_HALF "010101010101010101010101010101"
#define MATCH_AT_THREE_TENTHS "000100100100010010010001001001"
#define MATCH_AT_A_QUARTER "000100010001000100010001000100"
#define MATCH_AT_A_TENTH "000000000100000000010000000001"

static const cadence CADENCES[] = {
    {0.5f, "101010101010101010101010101010", MATCH_AT_HALF},
    {0.3f, "010010010001001001000100100100", MATCH_AT_THREE_TENTHS},
    {0.25f, "010001000100010001000100010001", MATCH_AT_A_QUARTER},
    {0.1f, "000000001000000000100000000010", MATCH_AT_A_TENTH},
};

static int steps_in(const char *pattern)
{
    int n = 0;
    for (const char *c = pattern; *c; c++) n += *c == '1';
    return n;
}

// Whether every gap between two steps of `pattern` is one `unity` has between two of its own
static bool spaced_as(const char *pattern, const char *unity)
{
    bool gaps[31] = {false};
    int last = -1;
    for (int i = 0; unity[i]; i++) {
        if (unity[i] != '1') continue;
        if (last >= 0) gaps[i - last] = true;
        last = i;
    }
    last = -1;
    for (int i = 0; pattern[i]; i++) {
        if (pattern[i] != '1') continue;
        if (last >= 0 && !gaps[i - last]) return false;
        last = i;
    }
    return true;
}

// The match's fixed steps over 30 ticks at `scale`, set by a command from a match at 1, a digit a tick
static void pattern_at(float scale, char out[31])
{
    start();
    ticks(&world, 2);
    slow(&world, scale);
    ticks(&world, 1); // Its commands set the scale: the next tick is the first at it
    for (int i = 0; i < 30; i++) {
        const int32_t before = purr_get_Ticker(&world, TICKER).fixedUpdates;
        ticks(&world, 1);
        out[i] = purr_get_Ticker(&world, TICKER).fixedUpdates - before == 1 ? '1' : '0';
    }
    out[30] = 0;
    purr_world_free(&world);
}

// Slow motion as Unity's: over 30 ticks the fixed step runs Unity's count of times or one off it, each step as far from
// the last as Unity's are from theirs (every other tick at 0.5; the third, now and then the fourth, at 0.3; the fourth
// at 0.25; the tenth at 0.1). The tolerance of one: where the stretch's first step falls is what the time owed before
// it left, which in Unity is the frames' own (its 0.5 run left half a step for its 0.3 run, whose first step came on
// its second frame), and in the match what its ticks at 1 left (none: the first step at 0.3 is on the fourth tick).
PURR_TEST(identity_time_scale_slow_motion_as_unitys)
{
    for (size_t i = 0; i < sizeof CADENCES / sizeof CADENCES[0]; i++) {
        const cadence c = CADENCES[i];
        char match[31];
        pattern_at(c.scale, match);
        PURR_CHECK(strcmp(match, c.match) == 0);
        PURR_CHECK(abs(steps_in(match) - steps_in(c.unity)) <= 1);
        PURR_CHECK(spaced_as(match, c.unity));
    }
}

// Over a long stretch the count is the scale's share to one step: 300 ticks at 0.3 are 90 steps, at 0.1 30, with no
// error that grows, as the time owed is taken down by one at each step
PURR_TEST(identity_time_scale_slow_motion_keeps_its_share)
{
    const float scales[] = {0.3f, 0.1f, 0.7f};
    const int shares[] = {90, 30, 210};
    for (int s = 0; s < 3; s++) {
        start();
        ticks(&world, 2);
        slow(&world, scales[s]);
        ticks(&world, 1);
        const int32_t before = purr_get_Ticker(&world, TICKER).fixedUpdates;
        ticks(&world, 300);
        const int32_t steps = purr_get_Ticker(&world, TICKER).fixedUpdates - before;
        PURR_CHECK(abs(steps - shares[s]) <= 1);
        PURR_CHECK(purr_get_Ticker(&world, TICKER).fixedDelta == DT); // The step's length, whatever the scale
        purr_world_free(&world);
    }
}

// A coroutine resumed by `WaitForFixedUpdate` reads the step's length and the step's time until it waits again, as
// Unity's does after the physics step, and so does the method it calls there; resumed by `yield return null`, the
// frame's, scaled. At 0.5 it is resumed by the step in a tick that has one, and by the frame in the tick after.
PURR_TEST(identity_time_scale_a_coroutine_resumed_by_the_fixed_step)
{
    start();
    PURR_REQUIRE(purr_has_Stepper(&world, STEPPER));
    ticks(&world, 2);
    slow(&world, 0.5f);
    ticks(&world, 1);
    int stepped = 0, framed = 0;
    for (int i = 0; i < 30; i++) {
        const Stepper before = purr_get_Stepper(&world, STEPPER);
        const Time clock = world.Time; // The tick to come's
        ticks(&world, 1);
        const Stepper s = purr_get_Stepper(&world, STEPPER);
        if (s.steps != before.steps) {
            stepped++;
            PURR_CHECK(clock.stepping);
            PURR_CHECK(s.stepDelta == DT && s.stepped == before.stepped + DT && s.paced == before.paced + DT);
            PURR_CHECK(s.stepNow == clock.stepNow);
        }
        if (s.frames != before.frames) {
            framed++;
            PURR_CHECK(s.frameDelta == 0.5f * DT && s.framed == before.framed + 0.5f * DT);
            PURR_CHECK(s.frameNow == clock.now);
        }
        // Never both in one tick
        PURR_CHECK(s.steps == before.steps || s.frames == before.frames);
    }
    // Resumed by a frame in the third tick, it waits through the fourth (the first at 0.5, which has no step) for the
    // fifth's: steps in the 5th to the 33rd, a frame after each but the last
    PURR_CHECK(stepped == 15 && framed == 14);
    purr_world_free(&world);
}

// WaitForSeconds(0.1) and Invoke(0.1) at a scale, begun in the stopwatch's sixth tick, the scale set at the end of the
// third: how many ticks after that one each goes on, against Unity's frames after the one it began in (measured).
// WaitForSeconds: the match's 5, 10 and 17 at 1, 0.5 and 0.3, Unity's 6, 11 and 17. A wait is 0.1 s of scaled time, 5
// scaled ticks of 0.02, which at 0.5 is 10 ticks and at 0.3 16.7, so the 17th; Unity's frame of 0.02 is 0.0199999921
// in its own clock, so its 5 and 10 frames come to a hair under 0.1 and it goes on a frame later. The tolerance is
// that frame. Invoke: the match's are its waits', Unity's 5, 9 and 14 (a frame and more sooner than its own
// WaitForSeconds at a scale, which the match doesn't follow).
PURR_TEST(identity_time_scale_waits_at_a_scale_as_unitys)
{
    const float scales[] = {1.0f, 0.5f, 0.3f};
    const int unity_seconds[] = {6, 11, 17};
    const int match_seconds[] = {5, 10, 17};
    for (int s = 0; s < 3; s++) {
        start();
        ticks(&world, 2);
        slow(&world, scales[s]);
        ticks(&world, 40);
        const Stopwatch w = purr_get_Stopwatch(&world, STOPWATCH);
        PURR_CHECK(w.secondsAfter == match_seconds[s]);
        PURR_CHECK(abs(w.secondsAfter - unity_seconds[s]) <= 1);
        PURR_CHECK(w.invokedAfter == match_seconds[s]);
        purr_world_free(&world);
    }
}

// Two machines through a slow stretch and a pause, one of them made again from the other's packed world in the middle
// of it, hash alike tick by tick: the scale, the time owed and the count are the match's
PURR_TEST(identity_time_scale_slow_stretch_is_in_the_hash)
{
    static purr_world other;
    start();
    ticks(&world, 2);
    slow(&world, 0.3f);
    ticks(&world, 7); // owed is part of a step here
    PURR_REQUIRE(world.Time_Scale.owed != 0.0f);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    void *packed = malloc(size);
    PURR_REQUIRE(packed != NULL);
    PURR_REQUIRE(purr_world_pack(&world, packed, size) == size);
    PURR_REQUIRE(purr_world_unpack(&other, packed, size));
    free(packed);
    const uint32_t from = sequence;
    bool alike = true;
    for (int i = 0; i < 40; i++) {
        if (i == 11) {
            pause_(&world);
            sequence = from;
            pause_(&other);
        }
        if (i == 20) {
            const uint32_t at = sequence;
            slow(&world, 0.3f);
            sequence = at;
            slow(&other, 0.3f);
        }
        ticks(&world, 1);
        ticks(&other, 1);
        alike = alike && purr_world_hash(&world) == purr_world_hash(&other);
    }
    PURR_CHECK(alike);
    PURR_CHECK(purr_get_Ticker(&other, TICKER).fixedUpdates == purr_get_Ticker(&world, TICKER).fixedUpdates);
    purr_world_free(&other);
    purr_world_free(&world);
}
