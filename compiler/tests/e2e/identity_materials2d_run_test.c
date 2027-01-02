// Unity's PhysicsMaterial2D and a 2D collider's offset from a game's C# (compiler/csharp/tests/identity-materials2d,
// whose lowered Purr this is, with e2e/identity_materials2d_shape.purr giving each object what the build would), run
// with the Box2D package. `collider.sharedMaterial = m;` writes the collider's shape's friction and bounce, which the
// package makes the shape again with from that tick's step; `collider.offset = v;` moves the shape on its body by the
// new Offset less the old through the object's axes, and Box2D works the body's center out again. Every number below
// is worked out by hand from the C#'s comments: 50 ticks a second, Box2D's gravity of 10, four substeps a step, two
// shapes' frictions mixed as the square root of their product. The match is the same from a snapshot of it and from
// its bytes, as a client that joins has it, and native and web hash its ticks alike.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 100 };

// The hash of the 100 ticks, one after another: native and web pin the same
#define MATERIALS2D_HASH 0x876f205faf4a0fecull

static purr_world world;

static bool within(const char *what, const float v, const float low, const float high)
{
    if (v >= low && v <= high) return true;
    printf("    %s is %.7g, not between %g and %g\n", what, v, low, high);
    return false;
}

static bool near2(const char *what, const purr_float2 v, const float x, const float y)
{
    if (fabsf(v.x - x) <= 1e-5f && fabsf(v.y - y) <= 1e-5f) return true;
    printf("    %s is (%.7g, %.7g), not (%g, %g)\n", what, v.x, v.y, x, y);
    return false;
}

// The entity with the class `has` asks about whose body is at x `x` as the scene made it, or the first where `x` is NaN
static purr_entity at_x(bool (*has)(const purr_world *, purr_entity), const float x)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!has(&world, e)) continue;
        if (isnan(x) || fabsf(purr_get_Box2D_Body(&world, e).position.x - x) < 2) return e;
    }
    return (purr_entity){0};
}

static void ticks(const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

// The two Skaters given 4 meters a second at their second tick: the one given ice (friction 0, against the floor's 0.4:
// none) slides on at it, about 3.84 meters along by its 50th tick; the one given rubber (friction 1: the square root of
// 0.4 together, 6.32 meters a second each second) stops 16 / 12.65 = 1.26 meters along. What each collider was given
// reads back the tick it's given
PURR_TEST(identity_materials2d_run_ice_slides_and_rubber_holds)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(2);
    const purr_entity ice = at_x(purr_has_Skater, 0), rubber = at_x(purr_has_Skater, 10);
    PURR_REQUIRE(!purr_entity_is_null(ice) && !purr_entity_is_null(rubber));
    Skater s = purr_get_Skater(&world, ice);
    PURR_CHECK(s.ticks == 2 && s.friction == 0 && s.bounciness == 0 && s.iceFriction == 0);
    s = purr_get_Skater(&world, rubber);
    PURR_CHECK(s.friction == 1 && s.bounciness == 0.25f && s.iceFriction == 0);
    PURR_CHECK(purr_get_Box2D_Box(&world, rubber).friction == 1 && purr_get_Box2D_Box(&world, rubber).bounce == 0.25f);
    ticks(48);
    const Skater on_ice = purr_get_Skater(&world, ice), on_rubber = purr_get_Skater(&world, rubber);
    printf("    at tick 50 the ice's is %.4g along, the rubber's %.4g\n", on_ice.place.x, on_rubber.place.x - 10);
    PURR_CHECK(within("the ice's skater", on_ice.place.x, 3.7f, 3.9f));
    PURR_CHECK(within("its speed", purr_get_Box2D_Body(&world, ice).velocity.x, 3.99f, 4.01f));
    PURR_CHECK(within("the rubber's skater", on_rubber.place.x - 10, 1.15f, 1.35f));
    PURR_CHECK(fabsf(purr_get_Box2D_Body(&world, rubber).velocity.x) < 1e-3f);
    purr_world_free(&world);
}

// The Bouncer dropped 2.5 meters with a bounciness of 1 made in code comes back up within a few centimeters of where it
// fell from, its collider reading the bounciness given. At 7 meters a second it is a little into the floor, Box2D's
// contact soft, at the tick it turns
PURR_TEST(identity_materials2d_run_a_material_made_in_code_bounces)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(1);
    const purr_entity e = at_x(purr_has_Bouncer, NAN);
    PURR_REQUIRE(!purr_entity_is_null(e));
    PURR_CHECK(purr_get_Bouncer(&world, e).bounciness == 1);
    PURR_CHECK(purr_get_Box2D_Circle(&world, e).friction == 0 && purr_get_Box2D_Circle(&world, e).bounce == 1);
    ticks(80);
    const Bouncer b = purr_get_Bouncer(&world, e);
    printf("    fell to %.4g, came back up to %.4g\n", b.lowest, b.highest);
    PURR_CHECK(b.bounced);
    PURR_CHECK(within("its lowest", b.lowest, 0.3f, 0.66f));
    PURR_CHECK(within("its highest after", b.highest, 2.8f, 3.05f));
    purr_world_free(&world);
}

// The Wild box's material of NaN friction and a bounciness below none is a new material's friction, 0.4, and no
// bounce, and one of a billion friction and an infinite bounciness 100000 and a new material's none, as Unity 6000.0's
// PhysicsMaterial2D holds them: its shape stays, and it rests on its floor. An Offset of NaN is 0 there; of
// infinities a million either way, and the box goes there and back on its body
PURR_TEST(identity_materials2d_run_what_a_shape_cant_hold_is_held)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(2);
    const purr_entity e = at_x(purr_has_Wild, 30);
    PURR_REQUIRE(!purr_entity_is_null(e));
    Wild w = purr_get_Wild(&world, e);
    PURR_CHECK(w.friction == 0.4f && w.bounciness == 0);
    ticks(3);
    w = purr_get_Wild(&world, e);
    PURR_CHECK(w.friction == 100000 && w.bounciness == 0);
    ticks(1);
    w = purr_get_Wild(&world, e);
    PURR_CHECK(within("its height, resting", w.place.y, 0.49f, 0.501f));
    ticks(1);
    w = purr_get_Wild(&world, e);
    PURR_CHECK(near2("its offset, of NaN", w.offset, 0, 0.5f));
    PURR_CHECK(near2("its box's", purr_get_Box2D_Box(&world, e).offset, 0, 0.5f));
    ticks(2);
    w = purr_get_Wild(&world, e);
    PURR_CHECK(w.offset.x == 1e6f && w.offset.y == -1e6f);
    PURR_CHECK(near2("its box's, far", purr_get_Box2D_Box(&world, e).offset, 1e6f, -1e6f));
    ticks(2);
    w = purr_get_Wild(&world, e);
    PURR_CHECK(near2("its offset, back", w.offset, 0, 0));
    PURR_CHECK(near2("its box's, back", purr_get_Box2D_Box(&world, e).offset, 0, 0));
    PURR_CHECK(isfinite(w.place.x) && isfinite(w.place.y));
    purr_world_free(&world);
}

// The Lifter's box on Offset (0, 0.5) moved at its tenth tick to (0, 2.5): read before and after in that tick, its
// shape's offset is (0, 2.5) at once, and from the next tick's query the box is found up there and not where it was
PURR_TEST(identity_materials2d_run_an_offset_moves_the_shape)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(9);
    const purr_entity e = at_x(purr_has_Lifter, 40);
    PURR_REQUIRE(!purr_entity_is_null(e));
    Lifter l = purr_get_Lifter(&world, e);
    PURR_CHECK(l.foundLow && !l.foundHigh);
    ticks(1);
    l = purr_get_Lifter(&world, e);
    PURR_CHECK(near2("the offset before", l.before, 0, 0.5f));
    PURR_CHECK(near2("the offset after", l.after, 0, 2.5f));
    PURR_CHECK(near2("the box's", purr_get_Box2D_Box(&world, e).offset, 0, 2.5f));
    PURR_CHECK(l.foundLow && !l.foundHigh);
    ticks(1);
    l = purr_get_Lifter(&world, e);
    PURR_CHECK(!l.foundLow && l.foundHigh);
    PURR_CHECK(near2("the body", purr_get_Box2D_Body(&world, e).position, 40, 0));
    purr_world_free(&world);
}

// The Mover's center of mass is a meter along x from it while its box is on Offset (1, 0), and a meter the other way
// from the step after its tenth tick moves the box to (-1, 0); its body stays where it is
PURR_TEST(identity_materials2d_run_the_center_follows_the_shape)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(10);
    const purr_entity e = at_x(purr_has_Mover, 50);
    PURR_REQUIRE(!purr_entity_is_null(e));
    PURR_CHECK(near2("the center", purr_get_Mover(&world, e).center, 51, 0));
    ticks(1);
    PURR_CHECK(near2("the center after", purr_get_Mover(&world, e).center, 49, 0));
    PURR_CHECK(near2("the body", purr_get_Box2D_Body(&world, e).position, 50, 0));
    purr_world_free(&world);
}

// Each Shifter moved a meter up at its fifth tick: the circle's offset, the capsule's ends, the segment's ends a meter
// up, and the polygon's corners two, its object scaled by 2
PURR_TEST(identity_materials2d_run_each_shape_moves)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(5);
    const purr_entity circle = at_x(purr_has_Shifter, 60), capsule = at_x(purr_has_Shifter, 70);
    const purr_entity polygon = at_x(purr_has_Shifter, 80), segment = at_x(purr_has_Shifter, 90);
    PURR_REQUIRE(!purr_entity_is_null(circle) && !purr_entity_is_null(capsule));
    PURR_REQUIRE(!purr_entity_is_null(polygon) && !purr_entity_is_null(segment));
    PURR_CHECK(near2("the circle", purr_get_Box2D_Circle(&world, circle).offset, 0.5f, 1));
    PURR_CHECK(near2("the capsule's a", purr_get_Box2D_Capsule(&world, capsule).a, 0, 0.5f));
    PURR_CHECK(near2("the capsule's b", purr_get_Box2D_Capsule(&world, capsule).b, 0, 1.5f));
    const purr_list points = purr_get_Box2D_Polygon(&world, polygon).points;
    PURR_REQUIRE(purr_list_count(points) == 3);
    PURR_CHECK(near2("the polygon's first", *(purr_float2 *)purr_list_at(points, 0, sizeof(purr_float2)), -1, 1));
    PURR_CHECK(near2("its second", *(purr_float2 *)purr_list_at(points, 1, sizeof(purr_float2)), 1, 1));
    PURR_CHECK(near2("its third", *(purr_float2 *)purr_list_at(points, 2, sizeof(purr_float2)), 0, 3));
    PURR_CHECK(near2("the segment's a", purr_get_Box2D_Segment(&world, segment).a, -1, 1));
    PURR_CHECK(near2("the segment's b", purr_get_Box2D_Segment(&world, segment).b, 1, 1));
    purr_world_free(&world);
}

// A collider with no material of its own: `== null` until it's given one, and its body's friction and bounciness again
// once it's given none, by a null, a field that is none, another's none and a choice
PURR_TEST(identity_materials2d_run_none_is_the_bodys)
{
    purr_world_init(&world, 1.0f / 50.0f);
    static const struct {
        bool has;
        float friction, bounciness;
    } at[] = {{false, 0.9f, 0.3f}, {true, 0, 1}, {false, 0.9f, 0.3f}, {true, 0, 1}, {false, 0.9f, 0.3f}, {false, 0.9f, 0.3f}, {true, 0, 1}};
    int same = 0;
    for (int i = 0; i < 7; i++) {
        ticks(1);
        const Bare bare = purr_get_Bare(&world, at_x(purr_has_Bare, NAN));
        if (bare.has != at[i].has || bare.friction != at[i].friction || bare.bounciness != at[i].bounciness)
            printf("    at tick %d it has %s, of %.7g and %.7g\n", i + 1, bare.has ? "one" : "none", bare.friction, bare.bounciness);
        PURR_CHECK(!bare.had && bare.has == at[i].has && bare.friction == at[i].friction && bare.bounciness == at[i].bounciness);
        // `==`: its material is the ice it was given, is not none, and no two that are made are one
        if (at[i].has) same += 101;
        PURR_CHECK(bare.same == same);
    }
    purr_world_free(&world);
}

// The three Combiners of friction 0.1 on a floor of 0.4 that says no mode: by Minimum it's 0.1 together, a meter a second
// slower each second, so 3.4 meters along by the 50th tick; by Maximum 0.4, and 2 meters; and the one given the first and
// then Unity's default in one tick 0.2, the square root of their product, and 3 meters. What each says is read back at
// once, and once it's given none it has Unity's default again
PURR_TEST(identity_materials2d_run_the_materials_mode_counts)
{
    purr_world_init(&world, 1.0f / 50.0f);
    ticks(2);
    static const struct {
        float x, low, high;
        int friction, bounce;
    } is[] = {{110, 3.35f, 3.5f, 3, 0}, {120, 1.95f, 2.1f, 4, 0}, {130, 2.88f, 3.02f, 1, 4}};
    purr_entity at[3];
    for (int i = 0; i < 3; i++) {
        at[i] = at_x(purr_has_Combiner, is[i].x);
        PURR_REQUIRE(!purr_entity_is_null(at[i]));
        const Combiner c = purr_get_Combiner(&world, at[i]);
        PURR_CHECK(c.friction == is[i].friction && c.bounce == is[i].bounce && c.least == (i == 0));
    }
    ticks(48);
    for (int i = 0; i < 3; i++) {
        const float along = purr_get_Combiner(&world, at[i]).place.x - is[i].x;
        printf("    the one of mode %d is %.4g along\n", is[i].friction, along);
        PURR_CHECK(within("its way", along, is[i].low, is[i].high));
    }
    ticks(11);
    for (int i = 0; i < 3; i++) {
        const Combiner c = purr_get_Combiner(&world, at[i]);
        PURR_CHECK(c.friction == 1 && c.bounce == 4 && !c.least);
        const Box2D_Mixing m = purr_has_Box2D_Mixing(&world, at[i]) ? purr_get_Box2D_Mixing(&world, at[i]) : (Box2D_Mixing){0};
        PURR_CHECK(m.friction == 0 && m.bounce == 0);
    }
    purr_world_free(&world);
}

// The same ticks from a snapshot, and from the match's bytes as a client that joins has them: the same hash at every
// tick after. From tick 4 (the materials given, the Shifters not moved) and tick 30 (every offset moved)
PURR_TEST(identity_materials2d_run_snapshot_and_join)
{
    static uint64_t went[TICKS + 1];
    static purr_world w, saved[2], b;
    purr_world_init(&w, 1.0f / 50.0f);
    uint64_t sequence = 0;
    void *bytes = NULL;
    uint32_t size = 0;
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        went[t] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[t], sizeof went[t]);
        if (t == 4) purr_world_copy(&saved[0], &w);
        if (t == 30) {
            purr_world_copy(&saved[1], &w);
            size = purr_world_pack(&w, NULL, 0);
            bytes = malloc(size);
            PURR_REQUIRE(bytes != NULL);
            PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
        }
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == MATERIALS2D_HASH);
    for (int from = 0; from < 2; from++) {
        purr_world_copy(&b, &saved[from]);
        for (int t = from ? 31 : 5; t <= TICKS; t++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[t]) printf("    from snapshot %d: tick %d came out different\n", from, t);
            PURR_REQUIRE(purr_world_hash(&b) == went[t]);
        }
        purr_world_free(&b);
    }
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&b) == went[30]);
    for (int t = 31; t <= TICKS; t++) {
        purr_world_tick(&b);
        if (purr_world_hash(&b) != went[t]) printf("    joined: tick %d came out different\n", t);
        PURR_REQUIRE(purr_world_hash(&b) == went[t]);
    }
    purr_world_free(&b);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}
