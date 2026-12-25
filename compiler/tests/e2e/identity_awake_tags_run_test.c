// What an `Awake` changes, seen by the `Start` of an entity made before it, for a game written in C#
// (compiler/csharp/tests/identity-awake-tags, whose lowered Purr this is). The scene makes a finder, then a hero whose
// `Awake` gives it the tag "Player", then a second finder; each finder's `Start` looks for "Player". In Unity every
// `Awake` of the objects made together has run, its changes made, before the first `Start`: both finders find the hero.
// The hero asks for its own tag right after giving it, and has it in Unity; here not yet, as a tag is a component
// added at the queue's turn of the change.

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity FIRST, SECOND, HERO;

// The scene is made as the world starts: each in the order it is spawned
static void start(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity finders[2] = {{0}};
    int f = 0;
    HERO = (purr_entity){0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Finder(&world, e) && f < 2) finders[f++] = e;
        if (purr_has_Hero(&world, e)) HERO = e;
    }
    FIRST = finders[0];
    SECOND = finders[1];
}

PURR_TEST(identity_awake_tags_run_a_start_sees_every_awake_made_with_it)
{
    start();
    PURR_REQUIRE(!purr_entity_is_null(FIRST) && !purr_entity_is_null(SECOND) && !purr_entity_is_null(HERO));
    for (int tick = 0; tick <= 3; tick++) {
        if (tick > 0) purr_world_tick(&world);
        PURR_CHECK(purr_has_UnityEngine_Tags_Player(&world, HERO));
        // The finder made before the hero finds it, as the one made after it does
        PURR_CHECK(purr_get_Finder(&world, FIRST).found == 1);
        PURR_CHECK(purr_entity_equal(purr_get_Finder(&world, FIRST).target, HERO));
        PURR_CHECK(purr_get_Finder(&world, SECOND).found == 1);
        PURR_CHECK(purr_entity_equal(purr_get_Finder(&world, SECOND).target, HERO));
        // Unity's would be 1: what stays as it was
        PURR_CHECK(purr_get_Hero(&world, HERO).taggedAtOnce == 0);
    }
}
