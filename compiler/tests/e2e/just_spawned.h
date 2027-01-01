// What another object spawned earlier in the same tick, as each front end lowers a test of a reference to it
// (godot/tests/lower/just_spawned, web/tests/lower/just-spawned). The gun has a new bullet each tick, and the watcher
// looks at it later in that tick: for the gun it's there, and for the watcher it is none, never one that reads 0.

#include "game.h"
#include "purr_test.h"

PURR_TEST(just_spawned_is_there_for_others_once_it_can_be_read)
{
    static purr_world world;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    int guns = 0, watchers = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Gun(&world, e)) {
            guns++;
            PURR_CHECK(purr_get_Gun(&world, e).mine == SPEED);
        }
        if (purr_has_Watcher(&world, e)) {
            const Watcher w = purr_get_Watcher(&world, e);
            watchers++;
            PURR_CHECK(w.read == -1); // Never read: 0 is what one that can't be read yet gives
            PURR_CHECK(w.none >= 4);
            PURR_CHECK(w.any == w.none); // Of no class, it is there at once
        }
    }
    PURR_CHECK(guns == 1 && watchers == 1);
    purr_world_free(&world);
}
