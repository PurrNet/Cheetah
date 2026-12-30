// A joint to the world, in a Unity project's game of a sharded world (box2d/test/unity_shards.purr and box3d's, built with
// the Purr each package's unity.json adds to one). An arm swings across the border between two shards about a hinge
// beside it: the shard it comes to has the engine make its bodies anew, and the hinge's own stays where it was put as the
// match began, so the arm goes on about the same place, and to the same limit.

#include "unity_shards.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <math.h>
#include <stdio.h>

#ifdef UNITY_SHARDS_2D
#define ENGINE "2D"
#define BODY Box2D_Body
#define HAS_BODY purr_has_Box2D_Body
#define GET_BODY purr_get_Box2D_Body
static float turned(const Box2D_Body *b) { return b->angle; }
#else
#define ENGINE "3D"
#define BODY Box3D_Body
#define HAS_BODY purr_has_Box3D_Body
#define GET_BODY purr_get_Box3D_Body
static float turned(const Box3D_Body *b) { return 2.0f * atan2f(b->rotation.value.z, b->rotation.value.w); }
#endif

// The shard that owns the arm, or its hinge, and its body there; -1 for none
static int find(purr_shards *shards, const bool hinge, BODY *out)
{
    for (uint32_t s = 0; s < purr_shards_count(shards); s++) {
        const purr_world *w = purr_shards_world(shards, s);
        for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (!purr_entity_alive(&w->entities, e) || purr_has_purr_ghost(w, e)) continue;
            if (!(hinge ? purr_has_Hinge(w, e) : purr_has_Arm(w, e)) || !HAS_BODY(w, e)) continue;
            *out = GET_BODY(w, e);
            return (int)s;
        }
    }
    return -1;
}

PURR_TEST(in_unity_a_joint_to_the_world_is_where_it_began_on_the_shard_it_comes_to)
{
    const purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-40.0, -40.0, -40.0}, {40.0, 40.0, 40.0}},
                                .split = {2, 1, 1}};
    double now = 0;
    purr_shards *shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    BODY arm = {0}, hinge = {0};
    int first = -1, crossed = 0;
    float worst = 0;
    for (int i = 0; i < 600; i++) {
        now += 1.0 / 120.0;
        purr_shards_update(shards, now);
        const int at = find(shards, false, &arm), its = find(shards, true, &hinge);
        if (at < 0 || its < 0 || hinge.id == 0) continue; // On the way from one to the other, or just come
        PURR_CHECK(at == its);
        if (first < 0) first = at;
        crossed += at != first;
        worst = fmaxf(worst, fmaxf(fabsf(turned(&hinge)), fmaxf(fabsf(hinge.position.x - 1), fabsf(hinge.position.y - 4))));
    }
    printf("    " ENGINE ": from shard %d to %d, the arm %.4f radians round, its hinge's body at most %.6f off\n", first,
           find(shards, false, &arm), turned(&arm), worst);
    PURR_CHECK(crossed > 100);
    PURR_CHECK(worst < 1e-5f);
    PURR_CHECK(fabsf(fabsf(turned(&arm)) - 2.5f) < 0.05f); // Against its limit, as measured from where it began
    purr_shards_destroy(shards);
}
