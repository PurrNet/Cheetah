#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

static void start(void)
{
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
}

static void frame(const purr_world *w)
{
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
}

PURR_TEST(world_views_read_the_match)
{
    start();
    frame(&world);
    PURR_CHECK(local.Seen.leaderHealth == 42);
    PURR_CHECK(purr_entity_equal(local.Seen.picked, purr_entity_in_slot(&world.entities, 1)));
    PURR_CHECK(local.Seen.pickedFrames == 1);
    frame(&world);
    PURR_CHECK(local.Seen.pickedFrames == 2);
    purr_world_free(&world);
    purr_local_free(&local);
}

PURR_TEST(world_local_code_changes_local_entities)
{
    start();
    frame(&world); // Make's lamp and toggle are there from the next frame
    PURR_CHECK(purr_local_entity_count(&local) == 2);
    PURR_CHECK(purr_get_purr_local_component_Lamp(&local, local.Seen.lamp).glow == 5);
    frame(&world);
    PURR_CHECK(local.Seen.glow == 6 && purr_get_purr_local_component_Lamp(&local, local.Seen.lamp).glow == 6);
    frame(&world);
    frame(&world); // At 8, the toggle is sent Dim, whose handler takes 6 off at the end of the frame
    PURR_CHECK(local.Seen.glow == 8 && purr_get_purr_local_component_Lamp(&local, local.Seen.lamp).glow == 2);
    frame(&world);
    PURR_CHECK(local.Seen.glow == 3);
    purr_world_free(&world);
    purr_local_free(&local);
}

PURR_TEST(world_views_of_the_match_wait_for_one)
{
    start();
    frame(NULL);
    frame(NULL);
    // Watch and Picked read the match, Picked only through its World: neither ran
    PURR_CHECK(local.Seen.pickedFrames == 0 && local.Seen.leaderHealth == 0);
    // Flip only reads local entities, so it did
    PURR_CHECK(local.Seen.glow == 6);
    purr_world_free(&world);
    purr_local_free(&local);
}
