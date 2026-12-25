#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

// A world's bytes (purr_world_pack), to see later whether it changed.
static uint8_t *world_bytes(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size);
    purr_world_pack(w, bytes, *size);
    return bytes;
}

static bool world_is(const purr_world *w, uint8_t *bytes, const uint32_t size)
{
    uint32_t now_size;
    uint8_t *now = world_bytes(w, &now_size);
    const bool same = now_size == size && memcmp(now, bytes, size) == 0;
    free(now);
    free(bytes);
    return same;
}

static bool same_color(const purr_color a, const purr_color b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static bool at(const purr_float2 v, const float x, const float y)
{
    return v.x == x && v.y == y;
}

// What the frame's views showed, in the order they showed it.
static const shown_call *command(const uint32_t i)
{
    return &shown[i];
}

static void show_frame(void)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    shown_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(views_run_in_declaration_order)
{
    show_frame();
    PURR_REQUIRE(shown_count == 11);
    PURR_CHECK(command(0)->kind == SHOWN_CLEAR);
    PURR_CHECK(command(3)->kind == SHOWN_CIRCLE);
    PURR_CHECK(command(7)->kind == SHOWN_LINE);
}

PURR_TEST(views_once_per_frame)
{
    show_frame();
    PURR_CHECK(same_color(command(0)->color, (purr_color){0.1f, 0.2f, 0.3f, 1.0f}));
    PURR_CHECK(command(1)->kind == SHOWN_CAMERA);
    PURR_CHECK(at(command(1)->a, 1.0f, 0.0f)); // Time.tick after one tick
    PURR_CHECK(command(1)->b.x == 10.0f);
    PURR_CHECK(command(2)->kind == SHOWN_TEXT);
    PURR_CHECK(strcmp(command(2)->text, "tick") == 0);
    PURR_CHECK(same_color(command(2)->color, PURR_COLOR_WHITE));
}

PURR_TEST(views_per_entity_with_filters)
{
    show_frame();
    // First body: Tint's default color, Color.red.
    PURR_CHECK(at(command(3)->a, 1.0f, 2.0f) && command(3)->b.x == 1.0f);
    PURR_CHECK(same_color(command(3)->color, PURR_COLOR_RED));
    PURR_CHECK(command(4)->kind == SHOWN_WIRE_RECT && at(command(4)->b, 2.0f, 2.0f));
    // Second body: its own color, and a local copy with alpha changed.
    PURR_CHECK(at(command(5)->a, 3.0f, 4.0f) && command(5)->b.x == 2.0f);
    PURR_CHECK(same_color(command(5)->color, (purr_color){0.0f, 0.5f, 1.0f, 0.25f}));
    PURR_CHECK(same_color(command(6)->color, (purr_color){0.0f, 0.5f, 1.0f, 1.0f}));
    // The hidden body only shows in Hints.
    PURR_CHECK(at(command(7)->a, 5.0f, 6.0f) && at(command(7)->b, 6.0f, 6.0f));
    PURR_CHECK(same_color(command(7)->color, PURR_COLOR_YELLOW));
    PURR_CHECK(command(8)->kind == SHOWN_WIRE_CIRCLE && same_color(command(8)->color, PURR_COLOR_WHITE));
    PURR_CHECK(command(9)->kind == SHOWN_RECT && at(command(9)->b, 2.0f, 1.0f));
    PURR_CHECK(command(10)->kind == SHOWN_TEXT);
    PURR_CHECK(strcmp(command(10)->text, "say \"hi\"?") == 0);
}

PURR_TEST(views_leave_the_world_alone)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    uint32_t size;
    uint8_t *before = world_bytes(&world, &size);
    purr_local_init(&local);
    shown_reset();
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(world_is(&world, before, size));
    PURR_CHECK(shown_count == 22); // Each frame's views showed all of it again
}

PURR_TEST(views_colors_in_the_world)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(same_color(world.Palette.background, (purr_color){0.1f, 0.2f, 0.3f, 1.0f}));
    const Tint tint = purr_get_Tint(&world, purr_entity_in_slot(&world.entities, 1));
    PURR_REQUIRE(purr_has_Tint(&world, purr_entity_in_slot(&world.entities, 1)));
    PURR_CHECK(same_color(tint.color, PURR_COLOR_RED));
}
