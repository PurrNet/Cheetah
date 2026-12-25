// The Box3D package's events heard by a game's C# in our own terms (compiler/csharp/tests/identity-touched-faces,
// whose lowered Purr this is), run with the package: a ball falls on a floor. The ball hears Touched, Parted and Hit
// through its interfaces (`public void On(Touched t)`, by IOnTouched), the floor hears Touched under a name of its own
// (`[On<Events.Touched>] void Bump(Events.Touched t)`): each touch once, the other being the floor, and the fall fast enough to be a Hit.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// The entity with the class `has` asks about, the first
static purr_entity first_with(purr_world *w, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}

PURR_TEST(identity_touched_faces_run)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 100; t++) purr_world_tick(&w);
    const purr_entity ball = first_with(&w, purr_has_Ball), floor = first_with(&w, purr_has_Floor);
    PURR_REQUIRE(!purr_entity_is_null(ball) && !purr_entity_is_null(floor));
    const Ball b = purr_get_Ball(&w, ball);
    const Floor f = purr_get_Floor(&w, floor);
    printf("    the ball: %d touches, %d parts, %d hits, %.3f the fastest; the floor: %d bumps\n", b.touches, b.parts, b.hits,
           (double)b.fastest, f.bumps);
    // It lands and stays: one touch each, heard by the interface and by the named handler alike, and no parting
    PURR_CHECK(b.touches == 1);
    PURR_CHECK(f.bumps == 1);
    PURR_CHECK(b.parts == 0);
    PURR_CHECK(purr_entity_equal(b.lastOther, floor));
    // Dropped 2.5 m, it closes on the floor at about 7 m/s, over the package's hitSpeed of 1
    PURR_CHECK(b.hits >= 1);
    PURR_CHECK(b.fastest > 1.0f);
    purr_world_free(&w);
}
