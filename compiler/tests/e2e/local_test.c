#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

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

static uint8_t *local_bytes(const purr_local *l, uint32_t *size)
{
    *size = purr_local_pack(l, NULL, 0);
    uint8_t *bytes = malloc(*size);
    purr_local_pack(l, bytes, *size);
    return bytes;
}

static bool local_is(const purr_local *l, uint8_t *bytes, const uint32_t size)
{
    uint32_t now_size;
    uint8_t *now = local_bytes(l, &now_size);
    const bool same = now_size == size && memcmp(now, bytes, size) == 0;
    free(now);
    free(bytes);
    return same;
}

static void start(void)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
}

static void frame(const purr_world *w)
{
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(local_views_change_local_state)
{
    start();
    frame(&world);
    PURR_CHECK(local.Frames.count == 1);
    PURR_CHECK(local.Frames.blinks == 2);
    PURR_CHECK(local.Frames.lit == 2);
    PURR_CHECK(purr_local_entity_count(&local) == 2);
    PURR_CHECK(purr_world_entity_count(&world) == 3);
    const Spark newest = purr_get_purr_local_component_Spark(&local, local.Frames.newest);
    PURR_REQUIRE(purr_has_purr_local_component_Spark(&local, local.Frames.newest));
    PURR_CHECK(newest.position.x == 3.0f && newest.position.y == 4.0f);
    PURR_CHECK(newest.lit);
    PURR_CHECK(purr_entity_equal(local.Frames.selected, purr_entity_in_slot(&world.entities, 2)));
}

PURR_TEST(local_entities_destroy_themselves)
{
    start();
    frame(&world);
    frame(&world);
    PURR_CHECK(purr_local_entity_count(&local) == 4);
    frame(&world);
    PURR_CHECK(purr_local_entity_count(&local) == 4);
    PURR_CHECK(local.Frames.lit == 6);
}

PURR_TEST(local_frames_leave_the_match_alone)
{
    start();
    purr_world_tick(&world);
    uint32_t size;
    uint8_t *before = world_bytes(&world, &size);
    frame(&world);
    frame(&world);
    PURR_CHECK(world_is(&world, before, size));
}

PURR_TEST(local_ticks_leave_local_state_alone)
{
    start();
    frame(&world);
    uint32_t size;
    uint8_t *before = local_bytes(&local, &size);
    purr_world_tick(&world);
    PURR_CHECK(local_is(&local, before, size));
}

PURR_TEST(local_views_run_outside_a_match)
{
    start();
    frame(NULL);
    PURR_CHECK(local.Frames.count == 1);
    PURR_CHECK(local.Frames.blinks == 2);
    PURR_CHECK(purr_local_entity_count(&local) == 0); // Trail reads the match, so it didn't run
}
