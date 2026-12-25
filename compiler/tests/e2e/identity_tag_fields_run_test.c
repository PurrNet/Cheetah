// A tag set in the Inspector, for a game written in C# (compiler/csharp/tests/identity-tag-fields, whose lowered Purr
// this is). A string field of a simulated class read as a tag is the tags it is given by name: the one it is declared
// with and those the code gives it (in a Unity project, those the Inspector gives its objects too), each a tag the
// code names. Asking an entity for it tests the field's text against those tags; setting an object's tag to it gives
// the one it holds. Every number below is worked out by hand from the C#.
//
// The scene: a Target, an "Enemy" as it is made and a "Dead" one from the end of its third tick, and a Guard watching
// it with `targetTag = "Enemy"`, the tag the field is declared with. A tick's methods run in the order of their files:
// Guard.Update, then Target.Update, so the guard sees the target as the tick before left it. A tag given is the
// object's from the end of the tick, as a component added is.
//
//   tick   targetTag as the guard asks   the target's tag then   seen  missed  letters   then
//   1      Enemy                          Enemy                   1     0       5
//   2      Enemy                          Enemy                   2     0       5         targetTag = "Dead"
//   3      Dead                           Enemy                   2     1       4         the guard's tag = "Alert"; the target's "Dead"
//   4      Dead                           Dead                    3     1       4
//   n > 4  Dead                           Dead                    n-1   1       4

#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity GUARD, TARGET;

// The scene is made in the first tick, and everything in it has run once by the end of it
static void start(void)
{
    GUARD = TARGET = (purr_entity){0};
    purr_world_init(&world, 1.0f / 30.0f);
    purr_world_tick(&world);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Guard(&world, e)) GUARD = e;
        if (purr_has_Target(&world, e)) TARGET = e;
    }
}

// The tags the game's code names, in the order of their names: the declared and assigned tags of the fields among them
enum { TAG_ALERT = 1, TAG_BOSS = 2, TAG_DEAD = 4, TAG_ENEMY = 8 };

static unsigned tags_of(const purr_entity e)
{
    return (purr_has_UnityEngine_Tags_Alert(&world, e) ? TAG_ALERT : 0u) | (purr_has_UnityEngine_Tags_Boss(&world, e) ? TAG_BOSS : 0u)
         | (purr_has_UnityEngine_Tags_Dead(&world, e) ? TAG_DEAD : 0u) | (purr_has_UnityEngine_Tags_Enemy(&world, e) ? TAG_ENEMY : 0u);
}

// What the guard and the target hold after each of eight ticks
PURR_TEST(identity_tag_fields_run_every_tick_by_hand)
{
    start();
    PURR_REQUIRE(!purr_entity_is_null(GUARD) && !purr_entity_is_null(TARGET));
    for (int tick = 1; tick <= 8; tick++) {
        if (tick > 1) purr_world_tick(&world);
        const Guard guard = purr_get_Guard(&world, GUARD);
        PURR_CHECK(purr_get_Target(&world, TARGET).ticks == tick);
        // Asked "Enemy" of an "Enemy" twice; asked "Dead" of an "Enemy" once, then of a "Dead" one every tick
        PURR_CHECK(guard.seen == (tick <= 2 ? tick : tick == 3 ? 2 : tick - 1));
        PURR_CHECK(guard.missed == (tick < 3 ? 0 : 1));
        // The field's text, read as text: "Enemy" until the code gives it "Dead" at the end of tick 2
        PURR_CHECK(guard.letters == (tick <= 2 ? 5 : 4));
        // ...which the field keeps as which of the game's tags it holds, a number (identity-tag-search)
        PURR_CHECK(guard.targetTag == (tick < 2 ? UnityEngine_Tag_Enemy : UnityEngine_Tag_Dead));
        PURR_CHECK(guard.alarm == UnityEngine_Tag_Alert);
        PURR_CHECK(tags_of(TARGET) == (tick < 3 ? TAG_ENEMY : TAG_DEAD));
        // The guard's own tag is the one `alarm` holds from its first miss, in tick 3; it had none before
        PURR_CHECK(tags_of(GUARD) == (tick < 3 ? 0u : TAG_ALERT));
    }
}
