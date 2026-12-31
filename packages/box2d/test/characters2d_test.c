// Characters that code runs along the ground (characters2d.purr, CharacterController): over flat ground, slopes and around
// loops, into walls, off edges, and through the air; and the same of a world made again from the match's image before
// every tick, as after a rollback.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "characters2d.h"
#include "purr_test.h"

void b2t_forget(void); // bridge.c

static purr_world w;

enum { FLAT, LOOP, SLOW, WALL, SLOPE, STANDS, STEEP, JUMPS, FALLS, THROUGH, EDGE, TALL, CREST, SWITCHED, PUSHES };

static void play(purr_world *of, const int ticks, const bool again)
{
    b2t_forget();
    purr_world_init(of, 1.0f / 50.0f);
    for (int i = 0; i < ticks; i++) {
        if (again) b2t_forget();
        purr_world_tick(of);
    }
}

typedef struct {
    Box2D_Body body;
    Box2D_CharacterController is;
    Runner ran;
} seen;

static seen look(purr_world *of, const int which)
{
    const purr_entity *e = purr_list_at(of->Cast.all, which, sizeof *e);
    const seen s = {purr_get_Box2D_Body(of, *e), purr_get_Box2D_CharacterController(of, *e), purr_get_Runner(of, *e)};
    printf("    %2d: at (%.3f, %.3f) turned %.2f, %s, ground speed %.2f, highest %.2f, off %d, upside %d\n", which, (double)s.body.position.x,
           (double)s.body.position.y, (double)s.body.angle, s.is.isGrounded ? "on the ground" : "in the air", (double)s.is.groundSpeed,
           (double)s.ran.highest, s.ran.off, s.ran.upside);
    return s;
}

static bool near(const float x, const float y, const float within) { return fabsf(x - y) <= within; }

PURR_TEST(box2d_characters_on_the_ground)
{
    play(&w, 101, false); // (the first tick makes them)
    const seen flat = look(&w, FLAT);
    PURR_CHECK(near(flat.body.position.x, 12, 0.3f) && near(flat.body.position.y, 0.5f, 0.05f) && flat.is.isGrounded && flat.ran.off == 0);
    PURR_CHECK(near(flat.is.groundSpeed, 6, 0.01f) && near(flat.is.velocity.x, 6, 0.01f) && near(flat.is.velocity.y, 0, 0.01f));
    const seen wall = look(&w, WALL);
    PURR_CHECK(near(wall.body.position.x, 604.5f, 0.05f) && wall.is.isGrounded && wall.is.groundSpeed == 0 && wall.ran.off == 0);
    const seen slope = look(&w, SLOPE);
    PURR_CHECK(near(slope.ran.highest, 3.4f, 0.12f) && slope.ran.off == 0 && slope.is.isGrounded && near(slope.is.groundSpeed, 6, 0.01f));
    const seen stands = look(&w, STANDS);
    PURR_CHECK(stands.is.isGrounded && near(stands.is.groundNormal.y, 0.866f, 0.001f) && near(stands.body.position.x, 1000, 0.1f));
    const seen steep = look(&w, STEEP);
    PURR_CHECK(steep.is.isGrounded && steep.body.position.x < 1203 && near(steep.body.position.y, 0.5f, 0.05f));
    purr_world_free(&w);
}

PURR_TEST(box2d_characters_around_a_loop)
{
    play(&w, 151, false);
    const seen loop = look(&w, LOOP), tall = look(&w, TALL), switched = look(&w, SWITCHED);
    PURR_CHECK(switched.is.layerMask == 5 && switched.ran.upside > 0 && switched.ran.off == 0 && switched.body.position.x > 2615);
    PURR_CHECK(loop.ran.highest > 7.2f && loop.ran.upside > 0 && loop.ran.off == 0);
    PURR_CHECK(loop.body.position.x > 215 && near(loop.body.position.y, 0.5f, 0.05f) && loop.is.isGrounded && near(loop.body.angle, 0, 0.01f));
    PURR_CHECK(tall.ran.highest > 6.5f && tall.ran.upside > 0 && tall.ran.off == 0 && tall.body.position.x > 2215 && near(tall.body.position.y, 1, 0.05f));
    purr_world_free(&w);
}

// Ground too steep to stand on is a wall in the air too: running against it takes nobody up it
PURR_TEST(box2d_characters_where_it_is_too_steep)
{
    play(&w, 351, false);
    const seen slow = look(&w, SLOW);
    PURR_CHECK(slow.ran.upside == 0 && slow.ran.highest > 1 && slow.ran.highest < 2.2f && slow.body.position.x < 415);
    const seen pushes = look(&w, PUSHES);
    PURR_CHECK(pushes.ran.highest > 2 && pushes.ran.highest < 0.5f + 6.0f * 6.0f / 20.0f + 0.15f && pushes.is.isGrounded && near(pushes.body.position.y, 0.5f, 0.05f));
    purr_world_free(&w);
}

PURR_TEST(box2d_characters_through_the_air)
{
    play(&w, 101, false);
    const seen jumps = look(&w, JUMPS);
    PURR_CHECK(near(jumps.ran.highest, 0.5f + 6.0f * 6.0f / 20.0f, 0.15f) && jumps.ran.off > 50 && jumps.ran.off < 65 && jumps.is.isGrounded);
    PURR_CHECK(near(jumps.body.position.x, 1404, 0.2f) && near(jumps.body.position.y, 0.5f, 0.05f));
    const seen falls = look(&w, FALLS);
    PURR_CHECK(falls.is.isGrounded && near(falls.body.position.y, 0.5f, 0.05f) && falls.body.position.x > 1601.5f);
    const seen through = look(&w, THROUGH);
    PURR_CHECK(through.is.isGrounded && near(through.body.position.y, 2.6f, 0.05f) && through.ran.highest > 3);
    const seen edge = look(&w, EDGE);
    PURR_CHECK(edge.is.isGrounded && near(edge.body.position.y, -3.5f, 0.05f) && edge.ran.off > 20 && edge.ran.upside == 0);
    const seen crest = look(&w, CREST);
    PURR_CHECK(crest.ran.highest > 3.7f && crest.ran.off > 10);
    purr_world_free(&w);
}

PURR_TEST(box2d_characters_the_same_after_a_rollback)
{
    static purr_world again;
    play(&w, 151, false);
    const uint64_t once = purr_world_hash(&w);
    play(&again, 151, true);
    PURR_CHECK(once == purr_world_hash(&again));
    purr_world_free(&again);
    purr_world_free(&w);
}
