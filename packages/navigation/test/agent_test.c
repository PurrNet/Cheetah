#include <math.h>
#include <stdio.h>

#include "agent.h"
#include "purr_test.h"

// Agents that walk to where they're told (agent.purr), a tick at a time, against what the numbers they're given come to.

static purr_world w;

enum { FLOOR, FERRY, ROOMS, LOST, CHASER };
enum { GO = 1, WARP, MOVE, STOP, RESET, NEAR, BRAKE, PUT, ENABLE, UPDATE, AT, SPEED_NOW, OFF, ON, ACCELERATION, SPEED, TURN, GROUND = 20, NO_GROUND, BAD_GROUND, GONE };

static const float DT = 1.0f / 60.0f;

static Seen of(int id)
{
    for (int i = 0; i < purr_list_count(w.Log.all); i++) {
        const Seen s = *(const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen));
        if (s.id == id) return s;
    }
    PURR_CHECK(!"no such unit");
    return (Seen){0};
}

static Seen tick(int id)
{
    purr_world_tick(&w);
    return of(id);
}

static void start(void)
{
    purr_world_init(&w, DT);
    purr_world_tick(&w);
}

static Seen order(int id, int what, purr_float3 to, float by, bool flag)
{
    w.Order.what = what;
    w.Order.who = id;
    w.Order.to = to;
    w.Order.by = by;
    w.Order.flag = flag;
    return tick(id);
}
static Seen go(int id, float x, float y, float z) { return order(id, GO, purr_f3(x, y, z), 0, false); }

static float across(purr_float3 a, purr_float3 b) { return hypotf(a.x - b.x, a.z - b.z); }
static bool near(purr_float3 p, float x, float y, float z) { return fabsf(p.x - x) < 2e-3f && fabsf(p.y - y) < 2e-3f && fabsf(p.z - z) < 2e-3f; }

// How many ticks it takes to arrive, up to `most`, held to what every walk is: no faster than its speed, and still where it ends
static int walk(int id, float speed, int most)
{
    purr_float3 was = of(id).stands;
    for (int t = 1; t <= most; t++) {
        const Seen s = tick(id);
        PURR_CHECK(across(s.stands, was) <= speed * DT * 1.001f);
        PURR_CHECK(hypotf(s.velocity.x, s.velocity.z) <= speed * 1.001f);
        was = s.stands;
        if (!s.any) {
            PURR_CHECK(hypotf(s.velocity.x, s.velocity.z) < 1e-4f && s.remaining == 0);
            return t;
        }
    }
    return -1;
}

PURR_TEST(agent_stands_on_the_ground_it_was_put_over)
{
    start();
    PURR_CHECK(of(FLOOR).placed && near(of(FLOOR).position, 1, 0, 1));
    PURR_CHECK(of(ROOMS).placed && near(of(ROOMS).position, 2, 1, 52) && near(of(ROOMS).stands, 2, 0, 52)); // by its base offset
    PURR_CHECK(!of(LOST).placed && near(of(LOST).position, 2, 30, 52));
}

PURR_TEST(agent_walks_straight_and_stops_at_the_goal)
{
    start();
    const Seen s = go(FLOOR, 7, 0.3f, 1); // the path is there as it's asked for
    PURR_CHECK(w.Order.said && s.any && s.status == Navigation_PathStatus_Complete && s.corners == 2 && s.remaining > 5.9f && s.remaining < 6.1f);
    float top = 0;
    int ticks = 1;
    for (; ticks < 400 && of(FLOOR).any; ticks++) {
        const Seen now = tick(FLOOR);
        PURR_CHECK(now.position.x <= 7.0001f && fabsf(now.position.z - 1) < 1e-3f);
        top = fmaxf(top, hypotf(now.velocity.x, now.velocity.z));
    }
    PURR_CHECK(near(of(FLOOR).position, 7, 0.3f, 1) && !of(FLOOR).any && of(FLOOR).remaining == 0);
    PURR_CHECK(fabsf(top - 3.5f) < 1e-3f);
    // 6 m at 3.5 m/s, and as long again as it takes to come to that speed: 1.71 s + 0.44 s
    PURR_CHECK(ticks >= 124 && ticks <= 131);
    PURR_CHECK(across(of(FLOOR).forward, purr_f3(1, 0, 0)) < 0.02f); // turned the way it went
    for (int i = 0; i < 30; i++) PURR_CHECK(near(tick(FLOOR).position, 7, 0.3f, 1));
}

PURR_TEST(agent_goes_round_a_wall)
{
    start();
    order(CHASER, OFF, purr_f3(0, 0, 0), 0, false); // it comes for this one, and would stand in its way
    const Seen s = go(ROOMS, 8, 0, 52);
    PURR_CHECK(s.any && s.status == Navigation_PathStatus_Complete);
    const float length = 6.7082f + 0.5f + 6.5f; // to the wall's end, past it, and back
    PURR_CHECK(fabsf(s.remaining - length) < 0.25f);
    float walked = 0;
    purr_float3 was = s.stands;
    int ticks = 1;
    for (; ticks < 900 && of(ROOMS).any; ticks++) {
        const purr_float3 now = tick(ROOMS).stands;
        PURR_CHECK(!(now.x > 5.01f && now.x < 5.49f && now.z < 57.99f)); // never in the wall
        walked += across(now, was);
        was = now;
    }
    PURR_CHECK(near(of(ROOMS).stands, 8, 0, 52));
    PURR_CHECK(walked < length * 1.12f && of(ROOMS).searched <= 3);
    PURR_CHECK(ticks < (int)((length / 3.5f + 1.2f) * 60));
}

PURR_TEST(agent_stops_short_goes_on_and_forgets)
{
    start();
    order(FLOOR, NEAR, purr_f3(0, 0, 0), 2, false);
    go(FLOOR, 7, 0.3f, 1);
    for (int i = 0; i < 300; i++) tick(FLOOR);
    // It begins to stop 2 off, and 3.5 m/s is gone in 0.77 m at 8 m/s each second (Unity's own stands 1.17 off)
    PURR_CHECK(of(FLOOR).any && fabsf(of(FLOOR).remaining - 1.2f) < 0.06f && hypotf(of(FLOOR).velocity.x, of(FLOOR).velocity.z) < 1e-3f);
    order(FLOOR, NEAR, purr_f3(0, 0, 0), 0, false);
    PURR_CHECK(walk(FLOOR, 3.5f, 300) > 0 && near(of(FLOOR).position, 7, 0.3f, 1));

    go(FLOOR, 1, 0, 1);
    for (int i = 0; i < 40; i++) tick(FLOOR);
    order(FLOOR, STOP, purr_f3(0, 0, 0), 0, true);
    for (int i = 0; i < 60; i++) tick(FLOOR);
    const purr_float3 held = of(FLOOR).position;
    PURR_CHECK(of(FLOOR).any && near(tick(FLOOR).position, held.x, held.y, held.z));
    order(FLOOR, STOP, purr_f3(0, 0, 0), 0, false);
    for (int i = 0; i < 30; i++) tick(FLOOR);
    PURR_CHECK(of(FLOOR).position.x < held.x - 0.3f);
    order(FLOOR, RESET, purr_f3(0, 0, 0), 0, false);
    PURR_CHECK(!of(FLOOR).any && of(FLOOR).remaining == 0);
    for (int i = 0; i < 60; i++) tick(FLOOR);
    PURR_CHECK(hypotf(of(FLOOR).velocity.x, of(FLOOR).velocity.z) == 0 && of(FLOOR).position.x > 1.5f);
}

PURR_TEST(agent_without_braking_comes_in_at_speed)
{
    start();
    order(FLOOR, BRAKE, purr_f3(0, 0, 0), 0, false);
    go(FLOOR, 7, 0.3f, 1);
    float last = 0;
    for (int i = 0; i < 300 && of(FLOOR).any; i++) {
        last = hypotf(of(FLOOR).velocity.x, of(FLOOR).velocity.z);
        tick(FLOOR);
    }
    PURR_CHECK(last > 3.49f && near(of(FLOOR).position, 7, 0.3f, 1));
}

PURR_TEST(agent_goes_as_near_as_it_can)
{
    start();
    const Seen s = go(FLOOR, 11, 1, 1); // 0.7 up from where the floor ends
    PURR_CHECK(s.any && s.status == Navigation_PathStatus_Partial);
    PURR_CHECK(walk(FLOOR, 3.5f, 400) > 0 && near(of(FLOOR).position, 8, 0.3f, 1));
}

PURR_TEST(agent_is_carried_by_ground_that_moves_and_turns)
{
    start();
    PURR_CHECK(of(FERRY).placed && near(of(FERRY).stands, 100, 5, -3));
    w.Order.drift = purr_f3(0.05f, 0.01f, 0);
    w.Order.spin = 0.01f;
    for (int i = 0; i < 100; i++) tick(FERRY);
    // Where the point 3 behind the ferry's middle is now, faced as it's turned
    const float a = 1.0f;
    PURR_CHECK(across(of(FERRY).stands, purr_f3(105 - 3 * sinf(a), 6, -3 * cosf(a))) < 0.01f && fabsf(of(FERRY).position.y - 6) < 1e-3f);
    PURR_CHECK(across(of(FERRY).forward, purr_f3(sinf(a), 0, cosf(a))) < 0.01f);
    PURR_CHECK(hypotf(of(FERRY).velocity.x, of(FERRY).velocity.z) < 1e-4f);
    // It walks along the deck while that goes on: to the point 3 ahead of the middle
    go(FERRY, 105.05f + 3 * sinf(a + 0.01f), 6.01f, 3 * cosf(a + 0.01f));
    PURR_CHECK(of(FERRY).status == Navigation_PathStatus_Complete);
    int ticks = 1;
    for (; ticks < 400 && of(FERRY).any; ticks++) tick(FERRY);
    const float b = 0.01f * (101 + ticks - 1), x = 100 + 0.05f * (101 + ticks - 1);
    PURR_CHECK(ticks < 135 && across(of(FERRY).stands, purr_f3(x + 3 * sinf(b), 0, 3 * cosf(b))) < 0.03f);
    PURR_CHECK(of(FERRY).searched == 1);
}

PURR_TEST(agent_warps_moves_and_is_moved)
{
    start();
    go(FLOOR, 7, 0.3f, 1);
    for (int i = 0; i < 20; i++) tick(FLOOR);
    order(FLOOR, WARP, purr_f3(2, 1, 3), 0, false);
    PURR_CHECK(w.Order.said && near(of(FLOOR).position, 2, 0, 3) && !of(FLOOR).any && of(FLOOR).corners == 1);
    order(FLOOR, WARP, purr_f3(2, 40, 3), 0, false); // no ground there: it stays
    PURR_CHECK(!w.Order.said && near(of(FLOOR).position, 2, 0, 3));
    order(FLOOR, MOVE, purr_f3(-5, 0, 0.5f), 0, false); // to the floor's edge, and along it
    PURR_CHECK(near(of(FLOOR).position, 0, 0, 3.5f));

    go(FLOOR, 7, 0.3f, 1);
    for (int i = 0; i < 20; i++) tick(FLOOR);
    order(FLOOR, PUT, purr_f3(6, 0.4f, 3.5f), 0, false); // by its Transform: it goes on from there
    PURR_CHECK(of(FLOOR).any && across(of(FLOOR).position, purr_f3(6, 0, 3.5f)) < 0.1f && of(FLOOR).remaining < 3);
    PURR_CHECK(walk(FLOOR, 3.5f, 300) > 0 && near(of(FLOOR).position, 7, 0.3f, 1));
}

PURR_TEST(agent_leaves_its_object_to_code)
{
    start();
    order(FLOOR, UPDATE, purr_f3(0, 0, 0), 0, false);
    go(FLOOR, 7, 0.3f, 1);
    for (int i = 0; i < 60; i++) tick(FLOOR);
    PURR_CHECK(near(of(FLOOR).position, 1, 0, 1) && of(FLOOR).stands.x > 2.5f && of(FLOOR).any); // the agent went, its object didn't
    order(FLOOR, AT, purr_f3(1.5f, 0, 1), 0, false);
    PURR_CHECK(of(FLOOR).stands.x < 1.6f && of(FLOOR).any);
    // Warp takes its object along all the same, as Unity's does
    order(FLOOR, WARP, purr_f3(3, 1, 2), 0, false);
    PURR_CHECK(w.Order.said && near(of(FLOOR).position, 3, 0, 2) && near(of(FLOOR).stands, 3, 0, 2));
    // Told that its object is elsewhere, it's there: past a wall, off the floor's edge, and over other ground
    order(ROOMS, UPDATE, purr_f3(0, 0, 0), 0, false);
    go(ROOMS, 8, 0, 52);
    PURR_CHECK(of(ROOMS).remaining > 12);
    order(ROOMS, AT, purr_f3(7, 1, 54), 0, false);
    PURR_CHECK(across(of(ROOMS).stands, purr_f3(7, 0, 54)) < 0.02f && of(ROOMS).any && of(ROOMS).remaining < 2.3f && of(ROOMS).corners == 2);
    order(ROOMS, AT, purr_f3(8, 1, 70), 0, false);
    PURR_CHECK(across(of(ROOMS).stands, purr_f3(8, 0, 60)) < 0.02f && of(ROOMS).any);
    order(ROOMS, AT, purr_f3(1, 1, 1), 0, false);
    PURR_CHECK(across(of(ROOMS).stands, purr_f3(1, 0, 1)) < 0.02f && of(ROOMS).status == Navigation_PathStatus_Partial);
    order(FLOOR, UPDATE, purr_f3(0, 0, 0), 0, true);
    PURR_CHECK(across(of(FLOOR).position, of(FLOOR).stands) < 1e-3f);
}

PURR_TEST(agent_with_no_ground_goes_once_it_has_some)
{
    start();
    go(LOST, 8, 0, 52);
    PURR_CHECK(of(LOST).corners == 0 && !w.Order.said && !of(LOST).any && of(LOST).status == Navigation_PathStatus_Invalid && of(LOST).remaining > 1e30f);
    for (int i = 0; i < 200; i++) tick(LOST);
    PURR_CHECK(of(LOST).lost == -1); // said once
    order(LOST, PUT, purr_f3(2, 0.2f, 52), 0, false);
    PURR_CHECK(of(LOST).placed && of(LOST).any);
    PURR_CHECK(walk(LOST, 3.5f, 900) > 0 && near(of(LOST).position, 8, 0, 52));
}

PURR_TEST(agent_goes_by_the_ground_its_object_has_now)
{
    start();
    go(ROOMS, 8, 0, 52);
    for (int i = 0; i < 30; i++) tick(ROOMS);
    order(ROOMS, GROUND, purr_f3(0, 0, 0), 0, false); // the way through is closed
    tick(ROOMS);
    PURR_CHECK(of(ROOMS).any && of(ROOMS).status == Navigation_PathStatus_Partial);
    order(ROOMS, BAD_GROUND, purr_f3(0, 0, 0), 0, false); // said, and what it had is kept
    PURR_CHECK(tick(ROOMS).any);
    order(ROOMS, GROUND, purr_f3(0, 0, 0), 0, true);
    tick(ROOMS);
    PURR_CHECK(of(ROOMS).status == Navigation_PathStatus_Complete);
    order(ROOMS, NO_GROUND, purr_f3(0, 0, 0), 0, false);
    tick(ROOMS);
    PURR_CHECK(!of(ROOMS).placed && !of(ROOMS).any && of(ROOMS).velocity.x == 0);
    order(ROOMS, GROUND, purr_f3(0, 0, 0), 0, true);
    PURR_CHECK(walk(ROOMS, 3.5f, 900) != 0);
    order(ROOMS, GONE, purr_f3(0, 0, 0), 0, false);
    tick(ROOMS);
    PURR_CHECK(!of(ROOMS).placed);
}

PURR_TEST(agent_thats_off_stands_still)
{
    start();
    go(FLOOR, 7, 0.3f, 1);
    for (int i = 0; i < 20; i++) tick(FLOOR);
    order(FLOOR, OFF, purr_f3(0, 0, 0), 0, false);
    const purr_float3 held = of(FLOOR).position;
    for (int i = 0; i < 20; i++) PURR_CHECK(near(tick(FLOOR).position, held.x, held.y, held.z));
    order(FLOOR, ON, purr_f3(0, 0, 0), 0, false);
    for (int i = 0; i < 20; i++) PURR_CHECK(near(tick(FLOOR).position, held.x, held.y, held.z)); // It's told anew where to
    PURR_CHECK(!of(FLOOR).any && of(FLOOR).placed);
    go(FLOOR, 7, 0.3f, 1);
    PURR_CHECK(walk(FLOOR, 3.5f, 300) > 0);
    // ...which it can be as it's turned on
    order(FLOOR, OFF, purr_f3(0, 0, 0), 0, false);
    for (int i = 0; i < 20; i++) tick(FLOOR);
    w.Order.also = true;
    order(FLOOR, ON, purr_f3(1, 0, 1), 0, false);
    w.Order.also = false;
    tick(FLOOR);
    PURR_CHECK(of(FLOOR).any && walk(FLOOR, 3.5f, 300) > 0);
    go(FLOOR, 7, 0.3f, 1);
    order(FLOOR, ENABLE, purr_f3(0, 0, 0), 0, false);
    PURR_CHECK(!of(FLOOR).any);
    go(FLOOR, 1, 0, 1);
    PURR_CHECK(!w.Order.said);
    order(FLOOR, ENABLE, purr_f3(0, 0, 0), 0, true);
    go(FLOOR, 1, 0, 1);
    PURR_CHECK(w.Order.said && walk(FLOOR, 3.5f, 300) > 0);
}

// A chase tells it where to every tick: the path follows without being searched for each time. It comes to stand against the other
PURR_TEST(agent_chases)
{
    start();
    go(ROOMS, 2, 0, 59);
    int ticks = 0;
    for (; ticks < 1200 && across(of(CHASER).stands, of(ROOMS).stands) > 1.05f; ticks++) {
        if (ticks == 150) go(ROOMS, 8, 0, 59);
        else if (ticks == 400) go(ROOMS, 2, 0, 52);
        else tick(CHASER);
    }
    PURR_CHECK(ticks < 1200);
    PURR_CHECK(of(CHASER).searched < 40);
}

// ---------------------------------------------------------------- a follower, which its own code moves

static void hike(int what, purr_float3 to, float by, bool flag)
{
    w.Order.what = what;
    w.Order.to = to;
    w.Order.by = by;
    w.Order.flag = flag;
    purr_world_tick(&w);
}

PURR_TEST(follower_leads_round_a_wall)
{
    start();
    PURR_CHECK(w.Told.done && w.Told.count == 0 && near(w.Told.next, w.Told.at.x, w.Told.at.y, w.Told.at.z)); // with no target yet
    hike(30, purr_f3(8, 0, 52), 0, false);
    PURR_CHECK(w.Told.changed == 1 && w.Told.count == 4 && !w.Told.done && w.Told.reachable && near(w.Told.final, 8, 0, 52));
    PURR_CHECK(w.Told.corners == 1 && near(w.Told.next, 5, 0, 58)); // where the path begins is a corner, passed at once
    int ticks = 0;
    for (; ticks < 600 && !w.Told.done; ticks++) purr_world_tick(&w);
    PURR_CHECK(ticks < 330 && across(w.Told.at, purr_f3(8, 0, 52)) < 1);
    PURR_CHECK(w.Told.changed == 1 && w.Told.corners == 4 && w.Told.reached == 1 && w.Told.finished == 1);
    for (int i = 0; i < 30; i++) purr_world_tick(&w);
    PURR_CHECK(w.Told.reached == 1 && w.Told.finished == 1 && w.Told.done);
}

PURR_TEST(follower_goes_to_where_its_target_is_as_near_as_it_can)
{
    start();
    hike(30, purr_f3(2, 0, 80), 0, false);
    PURR_CHECK(!w.Told.reachable && near(w.Told.final, 2, 0, 60));
    for (int i = 0; i < 400; i++) purr_world_tick(&w);
    PURR_CHECK(w.Told.done && w.Told.reached == 0 && w.Told.finished == 1 && across(w.Told.at, purr_f3(2, 0, 60)) < 1.01f);
}

PURR_TEST(follower_searches_again_far_off_its_path)
{
    start();
    hike(30, purr_f3(8, 0, 52), 0, false);
    hike(34, purr_f3(0, 0, 0), 0, true);
    hike(31, purr_f3(1, 0, 58.5f), 0, false); // 3 off it
    purr_world_tick(&w);
    PURR_CHECK(w.Told.changed == 1);
    hike(32, purr_f3(0, 0, 0), 2, false);
    purr_world_tick(&w);
    PURR_CHECK(w.Told.changed == 2 && w.Told.count == 3 && near(w.Told.next, 5.5f, 0, 58)); // past the wall from there
    hike(33, purr_f3(0, 0, 0), -0.5f, false); // its path half a metre up
    PURR_CHECK(fabsf(w.Told.next.y - 0.5f) < 1e-4f && fabsf(w.Told.final.y - 0.5f) < 1e-4f);
}

// A target that moves a little takes the path's end along, without another search
PURR_TEST(follower_chases)
{
    start();
    hike(34, purr_f3(0, 0, 0), 0, true);
    hike(30, purr_f3(8, 0, 52), 0, false);
    for (int i = 0; i < 60; i++) {
        hike(30, purr_f3(8, 0, 52 + i * 0.05f), 0, false);
        PURR_CHECK(near(w.Told.final, 8, 0, 52 + i * 0.05f) && !w.Told.done);
    }
    PURR_CHECK(w.Told.changed >= 1 && w.Told.changed < 5);
}

// Its path bends where the ground does, so what goes straight from corner to corner goes over a hill and not through it
// How far off the ground it was at the most, going over the hill to a target that moves as it goes up
static float over_the_hill(const float desired)
{
    start();
    hike(24, purr_f3(0, 0, 0), 0, false);
    hike(32, purr_f3(0, 0, 0), 100, false);
    hike(33, purr_f3(0, 0, 0), 0, false);
    hike(35, purr_f3(0, 0, 0), desired, false);
    hike(31, purr_f3(1, 0, 52), 0, false);
    hike(30, purr_f3(19, 0, 58), 0, false);
    PURR_CHECK(w.Told.changed == 1 && w.Told.count == 5);
    float most = 0;
    int ticks = 0;
    for (; ticks < 600 && !w.Told.done; ticks++) {
        if (ticks > 60 && ticks < 180) hike(30, purr_f3(19, 0, 58 - (ticks - 60) * 0.01f), 0, false);
        else purr_world_tick(&w);
        const float x = w.Told.at.x;
        most = fmaxf(most, fabsf(w.Told.at.y - fmaxf(0, fminf((x - 5) * 2 / 3, (12 - x) / 2))));
    }
    PURR_CHECK(ticks < 500 && across(w.Told.at, purr_f3(19, 0, 56.8f)) < 1);
    return most;
}

// It goes for the next corner from `pathDesired` before one, as Godot's does: from a metre before the top, the straight
// line to the hill's foot is 0.8 m under it
PURR_TEST(follower_goes_over_a_hill)
{
    PURR_CHECK(over_the_hill(1) < 0.81f);
    PURR_CHECK(over_the_hill(0.2f) < 0.17f);
}

// What a crowd costs: said, not held to a time
#include <time.h>
static double ms(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (double)t.tv_sec * 1e3 + (double)t.tv_nsec * 1e-6;
}

// What a rollback costs: each tick the match goes back 8 and plays them again, to the same world. Milliseconds a tick, the
// tick itself and its snapshot among them
static double rolled_back(int ticks)
{
    enum { BACK = 8 };
    static purr_world kept[BACK];
    static purr_world again;
    double spent = 0;
    for (int t = 0; t < BACK + ticks; t++) {
        const double from = ms();
        const bool goes_back = t >= BACK;
        if (goes_back) {
            purr_world_copy(&again, &kept[t % BACK]);
            for (int i = 0; i < BACK; i++) purr_world_tick(&again);
        }
        purr_world_copy(&kept[t % BACK], &w);
        if (goes_back) spent += ms() - from;
        if (goes_back) PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&w));
        const double ticked = ms();
        purr_world_tick(&w);
        if (goes_back) spent += ms() - ticked;
    }
    for (int i = 0; i < BACK; i++) purr_world_free(&kept[i]);
    purr_world_free(&again);
    return spent / ticks;
}

PURR_TEST(agent_crowd)
{
    start();
    hike(40, purr_f3(0, 0, 0), 0, false);
    purr_world_tick(&w);
    purr_world_tick(&w);
    double from = ms();
    for (int i = 0; i < 60; i++) purr_world_tick(&w);
    const double stood = (ms() - from) / 60;
    from = ms();
    hike(42, purr_f3(0, 0, 0), 0, false);
    const double sent = ms() - from;
    from = ms();
    for (int i = 0; i < 240; i++) purr_world_tick(&w);
    const double walked = (ms() - from) / 240;
    const double walked_back = rolled_back(40);
    hike(41, purr_f3(0, 0, 0), 0, false);
    from = ms();
    for (int i = 0; i < 60; i++) purr_world_tick(&w);
    const double chased = (ms() - from) / 60;
    printf("    1,000 agents a tick: %.3f ms standing, %.3f walking, %.3f with half told where to each tick; %.2f ms to send them all\n", stood, walked, chased, sent);
    const double chased_back = rolled_back(40);
    printf("    ...with 8 ticks played again each tick: %.3f ms walking, %.3f with half told where to\n", walked_back, chased_back);
}
