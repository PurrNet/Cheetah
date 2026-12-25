#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

// The Main scene is slot 0, and its Setup spawns the unit first.
static purr_entity UNIT;

PURR_TEST(default_value_all_checks_pass)
{
    purr_world_init(&world, 1.0f);
    UNIT = purr_entity_in_slot(&world.entities, 1);
    purr_world_tick(&world);
    const Results r = purr_get_Results(&world, UNIT);
    PURR_REQUIRE(purr_has_Results(&world, UNIT));
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    PURR_CHECK(r.checks == 23);
    PURR_CHECK(r.passed == r.checks);
}

PURR_TEST(default_value_field_defaults)
{
    purr_world_init(&world, 1.0f);
    UNIT = purr_entity_in_slot(&world.entities, 1);
    const Unit u = purr_get_Unit(&world, UNIT);
    PURR_REQUIRE(purr_has_Unit(&world, UNIT));
    PURR_CHECK(u.level == 5);
    PURR_CHECK(u.reset == 0);
    PURR_CHECK(purr_entity_is_null(u.target));
    PURR_CHECK(u.stats.armor == 3);
    PURR_CHECK(u.stats.reach.hi == 1.0f);
}

PURR_TEST(default_value_c_function_arguments)
{
    purr_world_init(&world, 1.0f);
    UNIT = purr_entity_in_slot(&world.entities, 1);
    purr_local_init(&local);
    shown_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_REQUIRE(shown_count == 2);
    const shown_call *circle = &shown[0];
    PURR_CHECK(circle->kind == SHOWN_CIRCLE);
    PURR_CHECK(circle->a.x == 0.0f && circle->a.y == 0.0f);
    PURR_CHECK(circle->b.x == 5.0f);
    const shown_call *text = &shown[1];
    PURR_CHECK(text->kind == SHOWN_TEXT);
    PURR_CHECK(strcmp(text->text, "") == 0);
    PURR_CHECK(text->color.a == 0.0f);
}
