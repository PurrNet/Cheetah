// The package's PurrNavMeshAgent in a game written in C# (compiler/csharp/tests/identity-agent, whose lowered Purr this is),
// run with the Navigation package at 50 ticks a second on ground its code makes: one that chases by its own class, one whose
// class moves it, three another object sends through its references, and one kept in the tick that makes it.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Chaser)
FIND(Cart)
FIND(Den)
FIND(Island)
FIND(Prey)
FIND(Shepherd)

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

static purr_float3 at(purr_entity e) { return purr_get_Transform(&world, e).localPosition; }
static bool near(purr_float3 p, float x, float y, float z, float by) { return fabsf(p.x - x) <= by && fabsf(p.y - y) <= by && fabsf(p.z - z) <= by; }

// It goes round the corner of the L to who it's after, asks how far it still has to go, and stands there once it's there
PURR_TEST(identity_agent_run_its_own_class_sends_it)
{
    start();
    const purr_entity one = find_Chaser();
    ticks(10);
    Chaser c = purr_get_Chaser(&world, one);
    PURR_CHECK(c.way && c.here && !c.waits && c.how == Navigation_PathStatus_Complete && c.bites == 0);
    PURR_CHECK(c.turns == 3 && near(c.next, 8, 0, 2, 0.01f) && near(c.end, 9, 0, 5, 0.01f) && near(c.goes, 9, 0, 5, 0.01f));
    PURR_CHECK(c.far > 9 && c.far < 11 && c.fast > 0.5f && c.wish.x > 0);
    ticks(75);
    PURR_CHECK(fabsf(purr_get_Chaser(&world, one).fast - 3.5f) < 0.01f);
    ticks(300);
    c = purr_get_Chaser(&world, one);
    printf("    at %.2f %.2f %.2f, %d ticks within reach\n", (double)at(one).x, (double)at(one).y, (double)at(one).z, c.bites);
    PURR_CHECK(near(at(one), 9, 0, 5, 0.01f) && c.bites > 50 && c.far < 0.01f && c.fast < 0.01f);
    // Whoever it's after goes on, and so does it
    const purr_entity prey = find_Prey();
    Prey p = purr_get_Prey(&world, prey);
    p.runs = 1;
    PURR_REQUIRE(purr_set_Prey(&world, prey, p));
    ticks(150);
    PURR_CHECK(at(prey).z > 7.9f && at(prey).z - at(one).z < 0.5f && at(prey).z >= at(one).z - 0.01f);
    purr_world_free(&world);
}

// Each member its class sets is the agent's
PURR_TEST(identity_agent_run_tuned)
{
    start();
    const purr_entity one = find_Chaser();
    ticks(10);
    Chaser c = purr_get_Chaser(&world, one);
    c.tunes = true;
    PURR_REQUIRE(purr_set_Chaser(&world, one, c));
    ticks(1);
    const Navigation_Agent a = purr_get_Navigation_Agent(&world, one);
    PURR_CHECK(a.speed == 7 && a.angularSpeed == 360 && a.acceleration == 12 && a.stoppingDistance == 1 && !a.autoBraking);
    PURR_CHECK(a.radius == 0.25f && a.height == 1.8f && a.baseOffset == 0 && a.updatePosition && a.updateRotation && a.enabled && !a.stopped);
    PURR_CHECK((a.way.mask & 1 << 3) != 0 && (a.way.mask & 1 << 4) == 0);
    // ...and it stops as far off as it's told to
    ticks(400);
    c = purr_get_Chaser(&world, one);
    printf("    %.2f m from the goal\n", (double)c.far);
    PURR_CHECK(c.far <= 1 && c.fast < 0.01f && fabsf(at(one).x - 9) < 1.01f && fabsf(at(one).z - 5) < 1.01f);
    purr_world_free(&world);
}

// Its class moves it where the agent says, at the class's own speed, and warps it
PURR_TEST(identity_agent_run_moved_by_its_class)
{
    start();
    const purr_entity cart = find_Cart();
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, cart));
    ticks(50);
    PURR_CHECK(fabsf(at(cart).x - 3) < 0.1f && fabsf(at(cart).z - 1) < 0.01f);
    Cart c = purr_get_Cart(&world, cart);
    c.stop = purr_f3(9, 0, 8);
    c.jumps = true;
    PURR_REQUIRE(purr_set_Cart(&world, cart, c));
    ticks(1);
    const Navigation_Agent a = purr_get_Navigation_Agent(&world, cart);
    PURR_CHECK(!a.way.route.any && !purr_get_Cart(&world, cart).jumps);
    PURR_CHECK(near(at(cart), 9, 0, 8, 0.01f));
    purr_world_free(&world);
}

// Another object sends three: the one its field names there and back, the one in its list, and the one another object has
PURR_TEST(identity_agent_run_through_references)
{
    start();
    const purr_entity one = find_Shepherd();
    ticks(2);
    Shepherd s = purr_get_Shepherd(&world, one);
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, s.dog) && purr_list_count(s.flock) == 1 && purr_has_Navigation_Agent(&world, s.other));
    const purr_entity sheep = *(const purr_entity *)purr_list_at(s.flock, 0, sizeof(purr_entity));
    PURR_CHECK(s.sent && s.reaches && s.agents == 5 && s.slowest == 2);
    ticks(300);
    s = purr_get_Shepherd(&world, one);
    PURR_CHECK(near(at(s.dog), 9, 0, 9, 0.01f) && s.was < 0.01f);
    PURR_CHECK(at(sheep).z < 2.1f && at(sheep).x < 7);
    PURR_CHECK(at(s.other).x > 8.9f && at(s.other).x < 10.01f && fabsf(at(s.other).z - 1) < 0.01f);
    s.calls = true;
    PURR_REQUIRE(purr_set_Shepherd(&world, one, s));
    ticks(1);
    PURR_CHECK(purr_get_Navigation_Agent(&world, s.dog).speed == 6 && purr_get_Navigation_Agent(&world, s.dog).way.route.any);
    ticks(250);
    PURR_CHECK(near(at(s.dog), 1, 0, 1, 0.01f) && near(at(sheep), 1, 0, 1, 0.01f));
    purr_world_free(&world);
}

// The agent of an object made this tick is kept in a field, and told where to go from the next one on
PURR_TEST(identity_agent_run_kept_as_its_made)
{
    start();
    const purr_entity one = find_Den();
    Den d = purr_get_Den(&world, one);
    d.opens = true;
    PURR_REQUIRE(purr_set_Den(&world, one, d));
    ticks(1);
    d = purr_get_Den(&world, one);
    PURR_CHECK(!d.hunts);
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, d.wolf));
    ticks(1);
    const purr_entity wolf = d.wolf;
    d = purr_get_Den(&world, one);
    PURR_CHECK(d.hunts && d.wolf.birth == wolf.birth && purr_get_Navigation_Agent(&world, wolf).speed == 6);
    ticks(250);
    PURR_CHECK(near(at(wolf), 9, 0, 8, 0.01f));
    purr_world_free(&world);
}

// ...and one is made with its settings and where it's to go: it has its path as it comes, and goes there. Another made
// stopped has its path too, and stays where it is
PURR_TEST(identity_agent_run_sent_as_its_made)
{
    start();
    const purr_entity one = find_Den();
    Den d = purr_get_Den(&world, one);
    d.sends = true;
    PURR_REQUIRE(purr_set_Den(&world, one, d));
    ticks(1);
    const purr_entity sent = purr_get_Den(&world, one).sent;
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, sent));
    Navigation_Agent a = purr_get_Navigation_Agent(&world, sent);
    PURR_CHECK(a.speed == 8 && a.stoppingDistance == 1 && a.angularSpeed == 120 && !a.stopped);
    PURR_CHECK(a.way.route.any && !a.sent.ok);
    purr_entity resting = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Navigation_Agent(&world, e) && purr_get_Navigation_Agent(&world, e).stopped) resting = e;
    }
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, resting));
    a = purr_get_Navigation_Agent(&world, resting);
    PURR_CHECK(a.speed == 6 && a.way.route.any);
    ticks(250);
    printf("    the one sent at %.2f %.2f, the one at rest at %.2f %.2f\n", (double)at(sent).x, (double)at(sent).z, (double)at(resting).x, (double)at(resting).z);
    PURR_CHECK(fabsf(at(sent).x - 9) < 1.01f && fabsf(at(sent).z - 8) < 1.01f);
    PURR_CHECK(near(at(resting), 1, 0, 1, 0.01f));
    purr_world_free(&world);
}

// ...and two are asked as they're made: how far one has to go, right after it's sent at a speed code works out, and where the
// other stands once it's warped, and sent back
PURR_TEST(identity_agent_run_asked_as_its_made)
{
    start();
    const purr_entity one = find_Den();
    Den d = purr_get_Den(&world, one);
    d.asks = true;
    PURR_REQUIRE(purr_set_Den(&world, one, d));
    ticks(1);
    d = purr_get_Den(&world, one);
    printf("    %.2f m to go, and %.2f m back from %.2f %.2f %.2f\n", (double)d.left, (double)d.back, (double)d.stands.x, (double)d.stands.y, (double)d.stands.z);
    PURR_CHECK(d.way && d.left > 13 && d.left < 16 && d.lands && near(d.stands, 9, 0, 8, 0.01f) && fabsf(d.back - d.left) < 0.1f);
    PURR_REQUIRE(purr_has_Navigation_Agent(&world, d.asked) && purr_has_Navigation_Agent(&world, d.put));
    const Navigation_Agent a = purr_get_Navigation_Agent(&world, d.asked);
    PURR_CHECK(a.speed == 8 && a.way.route.any);
    ticks(1);
    PURR_CHECK(near(at(d.put), 9, 0, 8, 0.3f));
    ticks(250);
    PURR_CHECK(near(at(d.asked), 9, 0, 8, 0.01f) && near(at(d.put), 1, 0, 1, 0.01f));
    purr_world_free(&world);
}

// The ground its code gives an object goes where the object goes, with everyone on it, and away once it's told to
PURR_TEST(identity_agent_run_ground_from_code)
{
    start();
    const purr_entity one = find_Chaser(), island = find_Island();
    ticks(10);
    Island i = purr_get_Island(&world, island);
    i.drift = 1;
    PURR_REQUIRE(purr_set_Island(&world, island, i));
    ticks(100);
    PURR_CHECK(fabsf(at(island).y - 2) < 0.01f);
    PURR_CHECK(fabsf(at(one).y - at(island).y) < 0.05f && at(one).x > 6);
    PURR_CHECK(purr_get_Chaser(&world, one).here);
    i = purr_get_Island(&world, island);
    i.sinks = true;
    PURR_REQUIRE(purr_set_Island(&world, island, i));
    ticks(2);
    const Chaser c = purr_get_Chaser(&world, one);
    PURR_CHECK(!c.here && !c.way && c.how == Navigation_PathStatus_Invalid && c.waits);
    purr_world_free(&world);
}
