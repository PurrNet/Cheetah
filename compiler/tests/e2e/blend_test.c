#include <string.h>

#include "game.h"
#include "purr_test.h"
#include "shown_test.h"

static purr_world before;
static purr_world now;
static purr_local local;
static purr_views views;
static purr_devices devices;

static void frame(const purr_world *previous, const float alpha)
{
    shown_reset();
    purr_views_begin(&views, &devices);
    purr_frame(&now, previous, alpha, NULL, NULL, 1.0f, &local, &views);
}

// The nth thing of `kind` the frame's views showed, or NULL.
static const shown_call *nth(const shown_kind kind, int n)
{
    for (uint32_t i = 0; i < shown_count && i < SHOWN_MOST; i++) {
        if (shown[i].kind == kind && n-- == 0) return &shown[i];
    }
    return NULL;
}

PURR_TEST(blend_verified_parameters_and_queries_use_the_confirmed_interval)
{
    static purr_world confirmed_before, confirmed, predicted;
    purr_world_init(&confirmed, 1.0f / 20.0f);
    purr_world_tick(&confirmed);
    purr_world_copy(&confirmed_before, &confirmed);
    purr_world_tick(&confirmed);
    purr_world_copy(&predicted, &confirmed);
    purr_world_tick(&predicted);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&confirmed);
    purr_frame(&predicted, &confirmed, 0.75f, &confirmed, &confirmed_before, 0.25f, &local, &views);
    PURR_CHECK(local.ConfirmedSeen.bodyX == 5.0f && local.ConfirmedSeen.mixedX == 5.0f);
    PURR_CHECK(local.ConfirmedSeen.queryX == 105.0f && local.ConfirmedSeen.mixedQueryX == 105.0f);
    PURR_CHECK(local.ConfirmedSeen.heading == 355.0f && local.ConfirmedSeen.radius == 3.0f && local.ConfirmedSeen.lives == 2);
    PURR_CHECK(local.ConfirmedSeen.jumperX == 1000.0f);
    PURR_CHECK(local.ConfirmedSeen.cameraY == 10.0f && local.ConfirmedSeen.shotY == 500.0f);
    PURR_CHECK(purr_world_hash(&confirmed) == hash);
    purr_local_free(&local);
    purr_world_free(&predicted);
    purr_world_free(&confirmed);
    purr_world_free(&confirmed_before);
}

PURR_TEST(blend_views_see_the_match_between_ticks)
{
    purr_local_init(&local);
    purr_world_init(&now, 1.0f / 20.0f);
    purr_world_tick(&now); // Tick 0: the first body moves
    purr_world_copy(&before, &now);
    purr_world_tick(&now); // Tick 1: it moves again, and a second body appears

    frame(&before, 0.25f);
    const shown_call *first = nth(SHOWN_CIRCLE, 0);
    const shown_call *second = nth(SHOWN_CIRCLE, 1);
    PURR_REQUIRE(first && second);
    PURR_CHECK(first->a.x == 5.0f);                   // 4 then 8: a quarter of the way
    PURR_CHECK(first->b.x == 3.0f);                   // [Snap]: as it is, 1 + 2
    PURR_CHECK(first->color.r == 0.625f);             // A struct's floats blend too: 0.5 then 1
    PURR_CHECK(second->a.x == 100.0f);                // It wasn't there last tick: as it is
    const shown_call *camera = nth(SHOWN_CAMERA, 0);
    PURR_REQUIRE(camera != NULL);
    PURR_CHECK(camera->a.y == 10.0f); // A singleton: 8 then 16
    const shown_call *text = nth(SHOWN_TEXT, 0);
    PURR_REQUIRE(text != NULL);
    PURR_CHECK(strcmp(text->text, "2 2") == 0); // Ints snap

    // Angle has its own Interpolate: 350 then 10, the short way round
    const shown_call *heading = nth(SHOWN_LINE, 0);
    PURR_REQUIRE(heading != NULL);
    PURR_CHECK(heading->b.x - heading->a.x == 355.0f);
    // What jumped is shown where it is: an entity that snapped, and a singleton
    const shown_call *jumper = nth(SHOWN_WIRE_RECT, 0);
    PURR_REQUIRE(jumper != NULL);
    PURR_CHECK(jumper->a.x == 1000.0f);
    const shown_call *shot = nth(SHOWN_RECT, 0);
    PURR_REQUIRE(shot != NULL);
    PURR_CHECK(shot->a.y == 500.0f);
    // Time.t is a float like any other: a quarter of the way from one tick's to the next's
    const shown_call *clock = nth(SHOWN_RECT, 1);
    PURR_REQUIRE(clock != NULL);
    PURR_CHECK(before.Time.t == 1.0f / 20.0f && now.Time.t == 2.0f * (1.0f / 20.0f));
    PURR_CHECK(clock->a.x == purr_lerp_f(before.Time.t, now.Time.t, 0.25f));
    PURR_CHECK(clock->a.x > before.Time.t && clock->a.x < now.Time.t && clock->a.y == 20.0f);

    frame(NULL, 0.25f); // No previous tick: as it is
    PURR_CHECK(nth(SHOWN_CIRCLE, 0)->a.x == 8.0f);
    PURR_CHECK(nth(SHOWN_RECT, 1)->a.x == now.Time.t);
    frame(&before, 1.0f);
    PURR_CHECK(nth(SHOWN_CIRCLE, 0)->a.x == 8.0f);
    PURR_CHECK(nth(SHOWN_RECT, 1)->a.x == now.Time.t);
}

// A view that reads one field of a value blended by its own Interpolate gives that Interpolate the whole of it
PURR_TEST(blend_a_part_of_what_blends_its_own_way)
{
    purr_local_init(&local);
    purr_world_init(&now, 1.0f / 20.0f);
    purr_world_tick(&now);
    purr_world_copy(&before, &now);
    purr_world_tick(&now);
    frame(&before, 0.25f);
    PURR_CHECK(local.ConfirmedSeen.dial == 80.0f + 200.0f);   // 80 then 160, by 800
    PURR_CHECK(local.ConfirmedSeen.gears == -80.0f - 110.0f); // -80 then -160, by -440
    PURR_CHECK(local.ConfirmedSeen.gearsTeeth == 9);
    PURR_CHECK(local.ConfirmedSeen.dialsOfQuery == 80.0f + 200.0f);
    purr_local_free(&local);
    purr_world_free(&now);
    purr_world_free(&before);
}

// A snapshot shares the pages of what it's a snapshot of, and lets go of what
// the world it goes into had: the same world, ticking the same way.
PURR_TEST(blend_snapshots_are_what_is_in_use)
{
    purr_world_init(&before, 1.0f / 20.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&before); // Further along: more entities
    purr_world_init(&now, 1.0f / 20.0f);
    purr_world_tick(&now);
    purr_world_copy(&before, &now);
    PURR_CHECK(purr_world_entity_count(&before) == purr_world_entity_count(&now));
    PURR_CHECK(purr_world_hash(&before) == purr_world_hash(&now));
    purr_world_tick(&before);
    purr_world_tick(&now);
    PURR_CHECK(purr_world_hash(&before) == purr_world_hash(&now));
    PURR_CHECK(purr_world_entity_count(&before) == purr_world_entity_count(&now));
}
