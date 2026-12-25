// The small forms that are Unity's alone, as the C# front end lowers them (compiler/csharp/tests/identity-small-unity,
// whose expected Purr this game is), run: a coroutine's parameter the code counts down, `Time.timeScale` read, and
// log lines handed the object they are about.
//
// One fader. In its second tick it starts `Fade(3)`, which takes a step and waits a tick, three times.
#include <stddef.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static purr_entity FADER;

static char said[16][64];
static int said_count;

static const char *said_file[16]; // ...and where: the Purr file as compiled, and its line
static int said_line[16];

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    if (said_count >= 16) return;
    said_file[said_count] = file;
    said_line[said_count] = line;
    strncpy(said[said_count], text, sizeof said[0] - 1);
    said[said_count][sizeof said[0] - 1] = '\0';
    said_count++;
}

static void start(void)
{
    said_count = 0;
    purr_world_init(&world, 0.1f);
    FADER = purr_entity_in_slot(&world.entities, 1);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Fader fader(void)
{
    return purr_get_Fader(&world, FADER);
}

// `steps -= 1;` in a coroutine: the count is kept across its waits, one step a tick from the tick it starts in
PURR_TEST(identity_small_unity_a_coroutine_counts_its_parameter_down)
{
    start();
    PURR_REQUIRE(purr_has_Fader(&world, FADER));
    ticks(1);
    PURR_CHECK(fader().fade == 0.0f && !fader().faded);
    ticks(1);                           // Started: its first step is taken inside the call
    PURR_CHECK(fader().fade == 0.5f && !fader().faded);
    ticks(1);
    PURR_CHECK(fader().fade == 1.0f && !fader().faded);
    ticks(1);
    PURR_CHECK(fader().fade == 1.5f && !fader().faded);
    ticks(1);                           // Three steps taken: the loop ends
    PURR_CHECK(fader().fade == 1.5f && fader().faded);
    ticks(3);
    PURR_CHECK(fader().fade == 1.5f && fader().ticks == 8);
    purr_world_free(&world);
}

// Whether `file`, as the game was compiled, is the lowered Purr this game is
static bool lowered(const char *file)
{
    const char *name = "identity_small_unity.purr";
    const size_t length = file ? strlen(file) : 0;
    return length >= strlen(name) && strcmp(file + length - strlen(name), name) == 0;
}

// The simulation's clock runs at one speed, and a log line's object is left out. Each line comes with where it was
// said, the lowered Purr's line, which its map turns into the C#'s
PURR_TEST(identity_small_unity_the_clocks_speed_and_a_lines_object)
{
    start();
    purr_debug_log_to(hear);
    ticks(1);
    purr_debug_log_to(NULL);
    PURR_CHECK(fader().rate == 1.0f);
    PURR_REQUIRE(said_count == 3);
    PURR_CHECK(strcmp(said[0], "tick") == 0);
    PURR_CHECK(strcmp(said[1], "1") == 0);
    PURR_CHECK(strcmp(said[2], "Warning: 1 of 1.0") == 0);
    for (int i = 0; i < 3; i++) PURR_CHECK(lowered(said_file[i]) && said_line[i] == 22 + i);
    purr_world_free(&world);
}
