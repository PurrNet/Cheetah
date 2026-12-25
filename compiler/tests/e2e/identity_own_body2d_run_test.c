// Whether an object has a PurrRigidbody2D of its own, in a game written in C# (compiler/csharp/tests/identity-own-body2d,
// whose lowered Purr this is), run with the Box2D package. Five objects of one class: one with a body, one whose body is
// Static, one whose body another object's code makes Static in the second tick, scenery (a collider alone, on a Static
// Body) and one with none. Each test its class writes, and each another's code asks, is true of the first three.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity watcher(Watcher *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Watcher(&world, e)) continue;
        *out = purr_get_Watcher(&world, e);
        return e;
    }
    return (purr_entity){0};
}

static bool holds(const char *what, const purr_entity e, const bool own, const int ticks)
{
    const Holder h = purr_get_Holder(&world, e);
    const bool right = own ? h.first == ticks && h.held == ticks && h.both == ticks && h.alone == 0 && h.has && !h.lacks && h.kept && h.drag == 3
                           : h.first == 0 && h.held == 0 && h.both == 0 && h.alone == ticks && !h.has && h.lacks && !h.kept && h.drag == 0;
    if (!right)
        printf("    %s after %d: first %d, held %d, both %d, alone %d, has %d, lacks %d, kept %d, drag %g\n", what, ticks, h.first,
               h.held, h.both, h.alone, h.has, h.lacks, h.kept, h.drag);
    return right;
}

PURR_TEST(identity_own_body2d_run)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Watcher w = {0};
    for (int i = 0; i < 4 && (purr_entity_is_null(watcher(&w)) || w.ticks == 0); i++) purr_world_tick(&world);
    PURR_REQUIRE(w.ticks > 0);
    const int from = purr_get_Holder(&world, w.boxed).first - w.ticks;
    for (int t = 0; t < 4; t++) {
        PURR_CHECK(holds("boxed", w.boxed, true, from + w.ticks));
        PURR_CHECK(holds("still", w.still, true, from + w.ticks));
        PURR_CHECK(holds("stopped", w.stopped, true, from + w.ticks));
        PURR_CHECK(holds("scenery", w.scenery, false, from + w.ticks));
        PURR_CHECK(holds("bare", w.bare, false, from + w.ticks));
        PURR_CHECK(w.boxedHas && w.stillHas && w.stoppedHas && !w.sceneryHas && !w.bareHas);
        purr_world_tick(&world);
        watcher(&w);
    }
    PURR_CHECK(purr_get_Box2D_Body(&world, w.stopped).type == Box2D_BodyType_Static);
    PURR_CHECK(purr_get_Box2D_Body(&world, w.scenery).velocity.y == 0);
    purr_world_free(&world);
}
