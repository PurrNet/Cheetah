// Whether an object has a PurrRigidbody of its own, in a game written in C# (compiler/csharp/tests/identity-own-body, whose
// lowered Purr this is), run with the Box3D package. Four objects of one class: one with a body, scenery (a collider alone,
// on a Static Body), a character (on a Kinematic one) and one with none. Each test its class writes, at a method's top and
// further down, is true of the first alone; and so is each another object's code asks.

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
    const bool right = own ? h.first == ticks && h.held == ticks && h.both == ticks && h.alone == 0 && h.has && !h.lacks && h.kept && h.mass == 3
                           : h.first == 0 && h.held == 0 && h.both == 0 && h.alone == ticks && !h.has && h.lacks && !h.kept && h.mass == 0;
    if (!right)
        printf("    %s after %d: first %d, held %d, both %d, alone %d, has %d, lacks %d, kept %d, mass %g\n", what, ticks, h.first,
               h.held, h.both, h.alone, h.has, h.lacks, h.kept, h.mass);
    return right;
}

PURR_TEST(identity_own_body_run)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Watcher w = {0};
    for (int i = 0; i < 4 && (purr_entity_is_null(watcher(&w)) || w.all == 0); i++) purr_world_tick(&world);
    PURR_REQUIRE(w.all > 0);
    const int from = purr_get_Holder(&world, w.boxed).first;
    PURR_REQUIRE(from >= 1);
    for (int t = 0; t < 3; t++) {
        PURR_CHECK(holds("boxed", w.boxed, true, from + t));
        PURR_CHECK(holds("scenery", w.scenery, false, from + t));
        PURR_CHECK(holds("character", w.character, false, from + t));
        PURR_CHECK(holds("bare", w.bare, false, from + t));
        PURR_CHECK(w.boxedHas && !w.sceneryHas && !w.characterHas && !w.bareHas && w.all == 1);
        purr_world_tick(&world);
        watcher(&w);
    }
    // `if (TryGetComponent(out PurrRigidbody rb)) rb.linearVelocity = up`: the one with a body, and no other's Body
    PURR_CHECK(purr_get_Box3D_Body(&world, w.boxed).velocity.y == 1);
    PURR_CHECK(purr_get_Box3D_Body(&world, w.scenery).velocity.y == 0);
    PURR_CHECK(purr_get_Box3D_Body(&world, w.character).velocity.y == 0);
    purr_world_free(&world);
}
