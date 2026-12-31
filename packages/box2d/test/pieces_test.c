// A collider of several shapes is one to whoever asks (pieces.purr): every query gives it once, its nearest, by the entity
// of its first piece, now and of a tick ago; a touch names it, and what's asked of it is asked of each of its pieces. One
// on an entity with two colliders is two still.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "pieces.h"
#include "purr_test.h"

static bool are(const purr_list list, const purr_entity *const wanted, const int32_t count)
{
    if (purr_list_count(list) != count) return false;
    for (int32_t i = 0; i < count; i++)
        if (!purr_entity_equal(*(const purr_entity *)purr_list_at(list, i, sizeof *wanted), wanted[i])) return false;
    return true;
}

static bool has(const purr_list list, const purr_entity e)
{
    for (int32_t i = 0; i < purr_list_count(list); i++)
        if (purr_entity_equal(*(const purr_entity *)purr_list_at(list, i, sizeof e), e)) return true;
    return false;
}

static void step(purr_world *w)
{
    w->Cup.time = (ViewTime){.tick = w->Time.tick, .alpha = 1, .valid = true};
    purr_world_tick(w);
}

static void once(purr_world *w, const Answers *given)
{
    const purr_entity both[] = {w->Cup.clip, w->Cup.cup};
    PURR_CHECK(are(given->ray, both, 2));
    PURR_CHECK(are(given->circle, both, 2));
    PURR_CHECK(are(given->box, both, 2));
    PURR_CHECK(purr_list_count(given->overlap) == 2 && has(given->overlap, both[0]) && has(given->overlap, both[1]));
    PURR_CHECK(fabsf(given->first - 0.3f) < 1e-3f); // Its left wall, the first of its three on the way
    // A Chain, by the nearest of its segments, and the box on its entity
    const purr_entity ring[] = {w->Cup.ring, w->Cup.ring};
    PURR_CHECK(are(given->ring, ring, 2) && are(given->ringCircle, ring, 2));
    PURR_CHECK(fabsf(given->ringFirst - 0.35f) < 1e-3f);
}

PURR_TEST(box2d_a_collider_of_several_pieces_is_found_once)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    while (w.Cup.tick < 60) step(&w);
    const purr_entity cup = w.Cup.cup, pair = w.Cup.pair;
    PURR_CHECK(w.Asked.rewound);
    once(&w, &w.Asked.now);
    once(&w, &w.Asked.before);
    PURR_CHECK(are(w.Asked.now.point, &cup, 1) && are(w.Asked.before.point, &cup, 1));
    PURR_CHECK(purr_entity_equal(w.Asked.single, cup));
    PURR_CHECK(are(w.Asked.pair, (const purr_entity[]){pair, pair}, 2));
    const purr_entity peg = w.Cup.peg;
    PURR_CHECK(are(w.Asked.cast, (const purr_entity[]){cup, peg}, 2));
    // The body cast: its cup, then its clip, meet the peg and both of the pair once each
    const purr_entity swept[] = {peg, peg, pair, pair, pair, pair};
    PURR_CHECK(are(w.Asked.swept, swept, 6) && are(w.Asked.from, swept, 6));
    // The bar meets the chain once, by both its arms, and the box; the chain meets the bar once, and so does the box
    PURR_CHECK(are(w.Asked.dropped, (const purr_entity[]){w.Cup.ring, w.Cup.ring}, 2));
    PURR_CHECK(are(w.Asked.lifted, (const purr_entity[]){w.Cup.bar, w.Cup.bar}, 2));
    PURR_CHECK(w.Asked.ballTouches && w.Asked.cupTouches && w.Asked.contains);
    PURR_CHECK(fabsf(w.Asked.closest.x - 2) < 1e-3f && fabsf(w.Asked.closest.y - 2) < 1e-3f);
    PURR_CHECK(fabsf(w.Asked.apart - 7.25f) < 1e-2f);
    PURR_CHECK(purr_list_count(w.Asked.visitors) == 0);

    // Its shapes made again, as sensors: the ball is in the right wall's, and so in the cup
    w.Cup.trigger = true;
    for (int i = 0; i < 5; i++) step(&w);
    once(&w, &w.Asked.now);
    once(&w, &w.Asked.before);
    PURR_CHECK(are(w.Asked.visitors, &w.Cup.ball, 1));

    // One piece gone, and the rest are the cup still
    w.Cup.drop = true;
    for (int i = 0; i < 80; i++) step(&w);
    once(&w, &w.Asked.now);
    PURR_CHECK(purr_list_count(w.Asked.now.point) == 0 && !w.Asked.contains);
    PURR_CHECK(purr_entity_equal(w.Asked.single, cup) && purr_list_count(w.Asked.visitors) == 0);
    PURR_CHECK(fabsf(w.Asked.closest.x - 1) < 1e-3f);
    purr_world_free(&w);
}
