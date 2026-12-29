// Objects that their own code keeps across scene loads from under a parent, for a game written in C#
// (compiler/csharp/tests/identity-keep-nested, whose lowered Purr this is, with its objects.tprefab for what Unity's bake
// writes of a scene). `transform.SetParent(null)` and then `DontDestroyOnLoad(gameObject)`, in a method the simulation
// runs or in a message of Unity's: the entity is at the top of its scene by the time it is kept, so nothing is said,
// and it is there when the scene has gone.

#include <math.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static int errors_said;

static void heard(const int kind, const char *text, const char *file, const int line)
{
    (void)text;
    (void)file;
    (void)line;
    if (kind == PURR_DEBUG_ERROR) errors_said++;
}

#define COUNT(type) \
    static int count_##type(purr_entity *last) \
    { \
        int count = 0; \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) { \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (!purr_has_##type(&world, e)) continue; \
            if (last) *last = e; \
            count++; \
        } \
        return count; \
    }

COUNT(Staff)
COUNT(Steward)
COUNT(Warden)
COUNT(Usher)
COUNT(Bell)
COUNT(Lamp)
COUNT(Lantern)
COUNT(Candle)
COUNT(Gong)
COUNT(Moth)

static bool at(const float x, const float want) { return fabsf(x - want) < 1e-4f; }

static void start(void)
{
    errors_said = 0;
    purr_debug_log_to(heard);
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
}

static void finish(void)
{
    purr_world_free(&world);
    purr_debug_log_to(NULL);
}

PURR_TEST(identity_keep_nested_run_comes_out_from_under_its_parent)
{
    start();
    // The managers under the hall came out from under it; the second warden destroyed itself, as its guard says
    PURR_CHECK(count_Steward(NULL) == 2 && count_Warden(NULL) == 1 && count_Bell(NULL) == 1 && !world.Seen.under);
    PURR_CHECK(at(world.Seen.first, 11.0f) && at(world.Seen.hired, 10.0f) && at(world.Seen.warden, 12.0f)); // Where they were in the world
    PURR_CHECK(at(world.Seen.bell, 6.0f)); // `SetParent(null, false)`: its own place, in the world
    PURR_CHECK(count_Usher(NULL) == 2 && count_Lamp(NULL) == 3 && count_Lantern(NULL) == 1 && count_Candle(NULL) == 1);
    // The one thing said: the gong under the hall, whose code doesn't take it out
    PURR_CHECK(count_Gong(NULL) == 2 && errors_said == 1);
    finish();
}

PURR_TEST(identity_keep_nested_run_is_there_when_the_scene_is_gone)
{
    start();
    world.Turn.go = true;
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    purr_entity e = {0};
    PURR_CHECK(count_Steward(&e) == 2 && at(world.Seen.first, 11.0f) && at(world.Seen.hired, 10.0f));
    PURR_CHECK(purr_get_Steward(&world, e).score > 4); // They go on
    PURR_CHECK(count_Moth(&e) == 1 && purr_get_Moth(&world, e).stays);
    PURR_CHECK(count_Warden(NULL) == 1);
    PURR_CHECK(count_Usher(&e) == 1 && purr_entity_equal(e, world.UsherStatics.First)); // The first alone
    PURR_CHECK(count_Bell(NULL) == 1);
    PURR_CHECK(count_Lamp(NULL) == 2 && count_Lantern(NULL) == 1 && count_Candle(NULL) == 0);
    PURR_CHECK(count_Gong(NULL) == 1 && at(world.Seen.gong, 20.0f)); // The one at the top
    PURR_CHECK(count_Staff(NULL) == 1); // The hall went; what was under the steward went with the steward
    finish();
}
