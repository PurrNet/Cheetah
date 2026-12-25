#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_world saved;

PURR_TEST(switch_values_choose_once_and_delayed_locals_initialize_on_each_path)
{
    purr_world_init(&world, 0.1f);
    PURR_CHECK(world.Seen.selected == 2);
    PURR_CHECK(world.Seen.calls == 25679);
    PURR_CHECK(world.Seen.order == 21);
    PURR_CHECK(world.Seen.delayed == 84);
    PURR_CHECK(world.Seen.loops == 14);
    PURR_CHECK(world.Seen.extras == 88);
    PURR_CHECK(world.Seen.widened == 2.5f);
    PURR_CHECK(world.Seen.pair.a == 10 && world.Seen.pair.b == 12);
    PURR_CHECK(purr_list_count(world.Seen.items) == 4);
    const purr_str text = purr_text_read(&world.heap, world.Seen.text);
    PURR_CHECK(text.bytes == 3 && memcmp(text.ptr, "yes", 3) == 0);
    purr_world_copy(&saved, &world);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    PURR_CHECK(world.Seen.asyncValue == 40 && world.Seen.asyncCalls == 1);
    const uint64_t hash = purr_world_hash(&world);
    purr_world_free(&world);
    purr_world_copy(&world, &saved);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_world_free(&saved);
    purr_world_free(&world);
}
