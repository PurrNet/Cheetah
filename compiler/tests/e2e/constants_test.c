#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool reads(const purr_world *w, const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(constants_set_defaults_and_enum_values)
{
    PURR_CHECK(Level_Low == 10);
    PURR_CHECK(Level_High == 11);
    PURR_CHECK(Level_Top == 103);
    purr_world_init(&world, 1.0f);
    const Totals *t = &world.Totals;
    PURR_CHECK(t->health == 20);
    PURR_CHECK(t->speed == 3.0f);
    PURR_CHECK(t->origin.x == 1.0f && t->origin.y == 2.0f);
    PURR_CHECK(t->originY == 2.0f);
    PURR_CHECK(t->stats.armor == 5);
    PURR_CHECK(t->stats.speed == 3.0f); // The struct's own default, which is a constant too
    PURR_CHECK(t->level == Level_Low);
    PURR_CHECK(reads(&world, t->greeting, "hello"));
    PURR_CHECK(t->enabled);
    purr_world_free(&world);
}

PURR_TEST(constants_read_in_code)
{
    purr_world_init(&world, 1.0f);
    purr_world_set_server_input(&world, (Controls){.power = 99}); // Clamped to LIMIT
    purr_world_tick(&world);
    const Totals *t = &world.Totals;
    PURR_CHECK(t->health == 23);
    PURR_CHECK(t->switched == 1);
    PURR_CHECK(t->levelValue == 1);
    PURR_CHECK(t->wrapped == 1); // The case label and the run time agree
    PURR_CHECK(t->quotient == -3);
    PURR_CHECK(t->half == 0.0f);
    PURR_CHECK(t->third == 1.0f / 3.0f);
    PURR_CHECK(t->tintGreen == 0.5f);
    PURR_CHECK(t->speedTimesLimit == 9.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Totals.switched == 2);
    purr_world_tick(&world);
    PURR_CHECK(world.Totals.switched == 3);
    purr_world_free(&world);
}
