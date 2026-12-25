// The small forms a Unity script has, as the C# front end lowers them (compiler/csharp/tests/identity-small, whose
// expected Purr this game is), run: a parameter the code assigns to, a struct's constructor, an infinity kept and
// worked on, and log lines written with a format. Every value is worked out by hand from the C#.
//
// One camp: hp 20, armor 2. Each tick it is hurt by 5 (3 get past the armor) and by 1 (none does).
#include <math.h>
#include <stddef.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static purr_entity CAMP;

// What the simulation logs, as it is said
static char said[16][64];
static int said_count;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)kind;
    (void)file;
    (void)line;
    if (said_count >= 16) return;
    strncpy(said[said_count], text, sizeof said[0] - 1);
    said[said_count][sizeof said[0] - 1] = '\0';
    said_count++;
}

static void start(void)
{
    said_count = 0;
    purr_world_init(&world, 0.1f);
    CAMP = purr_entity_in_slot(&world.entities, 1);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Camp camp(void)
{
    return purr_get_Camp(&world, CAMP);
}

// `amount -= armor;` in a method changes a local that starts as what was passed: the caller's 5 and 1 are theirs
PURR_TEST(identity_small_a_parameter_assigned_to_is_a_local)
{
    start();
    PURR_REQUIRE(purr_has_Camp(&world, CAMP));
    ticks(1);
    Camp c = camp();
    PURR_CHECK(c.ticks == 1);
    PURR_CHECK(c.hurt == 3 && c.hurtLess == 0);     // 5 - 2, and 1 - 2 held at 0
    PURR_CHECK(c.hp == 17);
    PURR_CHECK(c.wrapped == 180);                   // 540 - 360
    // A struct's part set through the parameter is the local's: the caller's `up` keeps its y
    PURR_CHECK(c.flat.x == 1.0f && c.flat.y == 0.0f && c.flat.z == 3.0f);
    PURR_CHECK(c.total == 6);                       // 1 + 0 + 3 of flat, and up.y, still 2
    ticks(3);
    c = camp();
    PURR_CHECK(c.ticks == 4 && c.hp == 8 && c.hurt == 3 && c.hurtLess == 0);
    purr_world_free(&world);
}

// `new Wave(3, 0.5f)` is the value with the fields its constructor sets
PURR_TEST(identity_small_a_constructor_makes_the_value)
{
    start();
    ticks(1);
    const Camp c = camp();
    PURR_CHECK(c.wave.count == 3 && c.wave.delay == 0.5f && (int)c.wave.mood == 0);     // Calm: 3 is not past 3
    PURR_CHECK(c.next.count == 5 && c.next.delay == 1.0f && (int)c.next.mood == 1);     // Angry, its arguments named
    PURR_CHECK(c.single.count == 7 && c.single.delay == 0.0f && (int)c.single.mood == 0);
    purr_world_free(&world);
}

// `public Wave first = new Wave(4, 0.25f);`: the component starts with the value the constructor makes
PURR_TEST(identity_small_a_field_starts_as_what_a_constructor_makes)
{
    start();
    ticks(1);
    const Camp c = camp();
    PURR_CHECK(c.first.count == 4 && c.first.delay == 0.25f && (int)c.first.mood == 1);
    PURR_CHECK(c.named.count == 2 && c.named.delay == 2.0f && (int)c.named.mood == 0);
    // 5 handed to a float is halved as one
    PURR_CHECK(c.reload.wave.count == 9 && c.reload.share == 2.5f && c.reload.twice == 10.0f && c.reload.left == 5);
    PURR_CHECK(c.quick.wave.count == 1 && c.quick.wave.delay == 1.0f && c.quick.share == 1.25f && c.quick.left == 3);
    purr_world_free(&world);
}

// An infinity is the largest float. One less is the largest float still, twice it is IEEE's infinity, and each
// test for infinity holds for both; half of it is a number, where Unity's half of infinity is infinity
PURR_TEST(identity_small_an_infinity_kept_and_worked_on)
{
    start();
    ticks(2);
    const Camp c = camp();
    PURR_CHECK(c.best == 3.4028235e38f && c.lowest == -3.4028235e38f);
    PURR_CHECK(c.stillFar && c.isFar && c.isLow);
    PURR_CHECK(isinf(c.doubled) && c.doubled > 0.0f && c.pastFar);
    PURR_CHECK(c.halved == 1.7014117e38f && !c.noLongerFar);
    PURR_CHECK(c.noNumber);                         // Infinity less infinity is no number, and half of it is one
    purr_world_free(&world);
}

// `Debug.Log(ticks)`, `Debug.LogFormat("{0} of {1:F1}", hurt, flat.z)` and `Debug.LogErrorFormat("none")`
PURR_TEST(identity_small_log_lines_with_a_format)
{
    start();
    purr_debug_log_to(hear);
    ticks(2);
    purr_debug_log_to(NULL);
    PURR_REQUIRE(said_count == 6);
    PURR_CHECK(strcmp(said[0], "1") == 0);
    PURR_CHECK(strcmp(said[1], "3 of 3.0") == 0);
    PURR_CHECK(strcmp(said[2], "Error: none") == 0);
    PURR_CHECK(strcmp(said[3], "2") == 0);
    PURR_CHECK(strcmp(said[4], "3 of 3.0") == 0);
    purr_world_free(&world);
}
