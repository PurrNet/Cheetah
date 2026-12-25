// A part's pair and a pair with none (ignore_parts.purr, IgnorePairs: Unity's Physics2D.IgnoreCollision). A body at
// rest on the floor by a part's box alone, the part's pair with the floor ignored at tick 10: the part's shapes are
// found as a body's are, so the body parts from the floor and falls through it, about 1.25 m in the 30 ticks to 40
// (half a second at 10 m/s/s). A pair with none, said in the same tick, is gone from the list by the tick's end.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "ignoring_parts.h"
#include "purr_test.h"

static void tick_to(purr_world *w, const int tick)
{
    while (w->Ignoring.tick < tick) purr_world_tick(w);
}

static Box2D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box2D_Body(w, e);
}

static void say(const char *what, const Box2D_Body b)
{
    printf("    %s: at (%.6f, %.6f), going (%g, %g)\n", what, (double)b.position.x, (double)b.position.y,
           (double)b.velocity.x, (double)b.velocity.y);
}

PURR_TEST(box2d_ignored_pair_of_a_part_and_of_none)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    tick_to(&w, 9);
    const purr_entity carrier = w.Ignoring.carrier, piece = w.Ignoring.piece;
    PURR_REQUIRE(purr_has_Box2D_Body(&w, carrier) && purr_has_Box2D_Part(&w, piece));
    say("the carrier at tick 9", body(&w, carrier));
    PURR_CHECK(body(&w, carrier).position.y > 0.45f && body(&w, carrier).position.y < 0.55f);
    PURR_CHECK(purr_list_count(w.Ignoring.ignored) == 0);
    tick_to(&w, 10);
    PURR_CHECK(purr_list_count(w.Ignoring.ignored) == 1);
    const Box2D_IgnoredPair *pair = purr_list_at(w.Ignoring.ignored, 0, sizeof *pair);
    PURR_CHECK(purr_entity_equal(pair->a, piece) && purr_entity_equal(pair->b, w.Ignoring.floor));
    tick_to(&w, 40);
    say("the carrier at tick 40", body(&w, carrier));
    PURR_CHECK(body(&w, carrier).position.y < -0.5f);
    purr_world_free(&w);
}
