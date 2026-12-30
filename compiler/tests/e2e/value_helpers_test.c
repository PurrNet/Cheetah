#include <math.h>

#include "game.h"
#include "purr/color.h"
#include "purr/math.h"
#include "purr/rect.h"
#include "purr_test.h"

static bool same_rect(const purr_rect a, const purr_rect b)
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

static bool same_color(const purr_color a, const purr_color b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static const purr_color glow = {0.25f, 0.5f, 0.75f, 1.0f};
static const purr_rect area = {10.0f, 20.0f, 100.0f, 50.0f};
static const purr_rect screen = {0.0f, 0.0f, 80.0f, 60.0f};

PURR_TEST(value_helpers_a_color_with_another_alpha_and_its_rgb)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(same_color(world.Colors.faded, (purr_color){0.25f, 0.5f, 0.75f, 0.5f}));
    PURR_CHECK(same_color(world.Colors.faded, purr_color_with_alpha(glow, 0.5f)));
    PURR_CHECK(world.Colors.rgb.x == 0.25f && world.Colors.rgb.y == 0.5f && world.Colors.rgb.z == 0.75f);
    const purr_float3 rgb = purr_color_rgb(glow);
    PURR_CHECK(world.Colors.rgb.x == rgb.x && world.Colors.rgb.y == rgb.y && world.Colors.rgb.z == rgb.z);
    purr_world_free(&world);
}

PURR_TEST(value_helpers_a_part_set_where_a_list_a_map_or_an_array_has_it)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(same_color(world.Parts.second, (purr_color){2.0f, 1.0f, 0.75f, 1.0f}));
    PURR_CHECK(same_color(world.Parts.tint, (purr_color){1.0f, 1.0f, 1.0f, 0.5f}));
    PURR_CHECK(world.Parts.width == -2.0f);
    PURR_CHECK(same_color(world.Parts.inner, (purr_color){0.25f, 0.5f, 1.5f, 1.0f}));
    PURR_CHECK(same_color(world.Parts.one, (purr_color){0.25f, 3.0f, 0.75f, 1.0f}));
    PURR_CHECK(same_rect(world.Parts.rect, (purr_rect){10.0f, 9.0f, 100.0f, 50.0f}));
    PURR_CHECK(same_color(world.Parts.last, (purr_color){0.0f, 0.0f, 4.0f, 0.0f}));
    purr_world_free(&world);
}

PURR_TEST(value_helpers_a_rect_moved_inside_another)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const float nan = nanf("");
    PURR_CHECK(same_rect(world.Rects.moved, (purr_rect){50.0f, 30.0f, 30.0f, 30.0f}));
    PURR_CHECK(same_rect(world.Rects.moved, purr_rect_move_inside((purr_rect){70.0f, 40.0f, 30.0f, 30.0f}, screen)));
    PURR_CHECK(same_rect(world.Rects.movedOut, (purr_rect){0.0f, 0.0f, 30.0f, 30.0f}));
    PURR_CHECK(same_rect(world.Rects.movedOut, purr_rect_move_inside((purr_rect){-5.0f, -8.0f, 30.0f, 30.0f}, screen)));
    // Wider than the screen: its left edge at the screen's. It fits from top to bottom, where it's moved up
    PURR_CHECK(same_rect(world.Rects.tooBig, (purr_rect){0.0f, 10.0f, 100.0f, 50.0f}));
    PURR_CHECK(same_rect(world.Rects.tooBig, purr_rect_move_inside(area, screen)));
    // A place that isn't a number counts as 0
    PURR_CHECK(same_rect(world.Rects.movedNan, (purr_rect){0.0f, 5.0f, 10.0f, 10.0f}));
    PURR_CHECK(same_rect(world.Rects.movedNan, purr_rect_move_inside((purr_rect){nan, 5.0f, 10.0f, 10.0f}, screen)));
    purr_world_free(&world);
}

PURR_TEST(value_helpers_a_rect_inset_and_its_members)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    PURR_CHECK(same_rect(world.Rects.inset, (purr_rect){15.0f, 25.0f, 90.0f, 40.0f}));
    PURR_CHECK(same_rect(world.Rects.inset, purr_rect_inset(area, 5.0f)));
    PURR_CHECK(same_rect(world.Rects.outset, (purr_rect){5.0f, 15.0f, 110.0f, 60.0f}));
    PURR_CHECK(same_rect(world.Rects.outset, purr_rect_inset(area, -5.0f)));
    // Too small for it: never a negative size, and what's left is at its middle
    PURR_CHECK(same_rect(world.Rects.thin, (purr_rect){40.0f, 45.0f, 40.0f, 0.0f}));
    PURR_CHECK(same_rect(world.Rects.thin, purr_rect_inset(area, 30.0f)));
    PURR_CHECK(same_rect(world.Rects.tooSmall, (purr_rect){60.0f, 45.0f, 0.0f, 0.0f}));
    PURR_CHECK(same_rect(world.Rects.tooSmall, purr_rect_inset(area, 60.0f)));
    PURR_CHECK(same_rect(world.Rects.insetNan, area));
    PURR_CHECK(same_rect(world.Rects.insetNan, purr_rect_inset(area, nanf(""))));

    PURR_CHECK(world.Rects.position.x == 10.0f && world.Rects.position.y == 20.0f);
    PURR_CHECK(world.Rects.size.x == 100.0f && world.Rects.size.y == 50.0f);
    PURR_CHECK(world.Rects.center.x == 60.0f && world.Rects.center.y == 45.0f);
    const purr_float2 position = purr_rect_position(area), size = purr_rect_size(area), center = purr_rect_center(area);
    PURR_CHECK(world.Rects.position.x == position.x && world.Rects.position.y == position.y);
    PURR_CHECK(world.Rects.size.x == size.x && world.Rects.size.y == size.y);
    PURR_CHECK(world.Rects.center.x == center.x && world.Rects.center.y == center.y);
    purr_world_free(&world);
}

PURR_TEST(value_helpers_a_rect_contains_its_left_and_top_edges_alone)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const float nan = nanf("");
    PURR_CHECK(world.Rects.inside && purr_rect_contains(area, (purr_float2){50.0f, 40.0f}));
    PURR_CHECK(world.Rects.leftTop && purr_rect_contains(area, (purr_float2){10.0f, 20.0f}));
    PURR_CHECK(world.Rects.lastInside && purr_rect_contains(area, (purr_float2){109.5f, 69.5f}));
    PURR_CHECK(!world.Rects.right && !purr_rect_contains(area, (purr_float2){110.0f, 40.0f}));
    PURR_CHECK(!world.Rects.bottom && !purr_rect_contains(area, (purr_float2){50.0f, 70.0f}));
    PURR_CHECK(!world.Rects.before && !purr_rect_contains(area, (purr_float2){9.5f, 40.0f}));
    // A number that isn't one is in nothing
    PURR_CHECK(!world.Rects.nanX && !purr_rect_contains(area, (purr_float2){nan, 40.0f}));
    PURR_CHECK(!world.Rects.nanY && !purr_rect_contains(area, (purr_float2){50.0f, nan}));
    purr_world_free(&world);
}

PURR_TEST(value_helpers_easing_saturates_first)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const float ts[8] = {-1.0f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 2.0f, nanf("")};
    PURR_CHECK(world.Eases.gaveNan);
    for (int k = 0; k < 8; k++) {
        PURR_CHECK(world.Eases.easeIn.at[k] == purr_ease_in_f(ts[k]));
        PURR_CHECK(world.Eases.easeOut.at[k] == purr_ease_out_f(ts[k]));
        PURR_CHECK(world.Eases.easeInOut.at[k] == purr_ease_in_out_f(ts[k]));
        PURR_CHECK(world.Eases.easeInBack.at[k] == purr_ease_in_back_f(ts[k]));
        PURR_CHECK(world.Eases.easeOutBack.at[k] == purr_ease_out_back_f(ts[k]));
    }
    // Under 0 and no number are 0's, and over 1 is 1's
    const purr_array_float_8 *all[5] = {&world.Eases.easeIn, &world.Eases.easeOut, &world.Eases.easeInOut,
                                       &world.Eases.easeInBack, &world.Eases.easeOutBack};
    for (int e = 0; e < 5; e++) {
        PURR_CHECK(all[e]->at[0] == all[e]->at[1] && all[e]->at[7] == all[e]->at[1] && all[e]->at[6] == all[e]->at[5]);
    }
    // The values themselves: cubes, and a back easing's pull past its ends (c1 1.70158)
    PURR_CHECK(world.Eases.easeIn.at[1] == 0.0f && world.Eases.easeIn.at[3] == 0.125f && world.Eases.easeIn.at[5] == 1.0f);
    PURR_CHECK(world.Eases.easeOut.at[1] == 0.0f && world.Eases.easeOut.at[3] == 0.875f && world.Eases.easeOut.at[5] == 1.0f);
    PURR_CHECK(world.Eases.easeInOut.at[2] == 0.0625f && world.Eases.easeInOut.at[3] == 0.5f
               && world.Eases.easeInOut.at[4] == 0.9375f);
    PURR_CHECK(world.Eases.easeInBack.at[1] == 0.0f && world.Eases.easeInBack.at[3] == 2.70158f * 0.125f - 1.70158f * 0.25f);
    PURR_CHECK(world.Eases.easeInBack.at[3] < 0.0f && fabsf(world.Eases.easeInBack.at[5] - 1.0f) < 1e-6f);
    PURR_CHECK(world.Eases.easeOutBack.at[3] == 1.0f + 2.70158f * -0.125f + 1.70158f * 0.25f);
    PURR_CHECK(world.Eases.easeOutBack.at[3] > 1.0f && fabsf(world.Eases.easeOutBack.at[1]) < 1e-6f
               && world.Eases.easeOutBack.at[5] == 1.0f);
    purr_world_free(&world);
}

PURR_TEST(value_helpers_from_a_view_and_a_function)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.frames == 1);
    PURR_CHECK(same_color(local.Seen.faded, purr_color_with_alpha(glow, purr_ease_out_f(0.5f))));
    PURR_CHECK(local.Seen.faded.a == 0.875f);
    PURR_CHECK(local.Seen.rgb.x == 0.25f && local.Seen.rgb.y == 0.5f && local.Seen.rgb.z == 0.75f);
    // Rect(60, 50, 30, 20) two wider each way is (58, 48, 34, 24): back from the screen's right and bottom
    const purr_rect popup = purr_rect_move_inside(purr_rect_inset((purr_rect){60.0f, 50.0f, 30.0f, 20.0f}, -2.0f), screen);
    PURR_CHECK(same_rect(local.Seen.popup, popup));
    PURR_CHECK(same_rect(local.Seen.popup, (purr_rect){46.0f, 36.0f, 34.0f, 24.0f}));
    PURR_CHECK(local.Seen.center.x == 63.0f && local.Seen.center.y == 48.0f);
    PURR_CHECK(local.Seen.hit && !local.Seen.missed);
    PURR_CHECK(local.Seen.eased == purr_ease_in_out_f(0.25f) && local.Seen.eased == 0.0625f);
    for (int frame = 2; frame <= 6; frame++) { // 0.5, 0.75, 1, and past it: 1
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.frames == frame);
        PURR_CHECK(local.Seen.eased == purr_ease_in_out_f((float)frame * 0.25f));
    }
    PURR_CHECK(local.Seen.eased == 1.0f);
    purr_world_free(&world);
    purr_local_free(&local);
}
