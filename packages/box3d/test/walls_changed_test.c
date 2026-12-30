// A level's static bodies are left alone while nothing writes them (kept.inc, purr/rest.h): a match with that comes out
// as the same match with every one looked at in every tick, whatever is done to one, wherever the match is set back to
// and on a machine that joins it (walls_changed.purr); and what code writes into one is there in the tick that wrote it.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "walls_changed.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);
void b3t_keep(bool on);
int32_t b3t_kept(void); // Runs and chunks the package's systems left alone (kept.inc)
bool b3t_body_in(int64_t on);

#define DT (1.0f / 60.0f)

enum { MOST = 400, WAYS = 2 }; // Every one looked at in every tick, and left alone
static purr_world world;
static purr_world saved;
static purr_world last;

// What a tick left that has to be the same: the whole match, and, to say what came out otherwise, every body and crate
typedef struct trace {
    uint64_t hash;
    int64_t stamp;
    uint64_t bodies; // Each entity's Body, in the order of their slots
    uint64_t crates;
    purr_entity ray;
    float fraction;
    int32_t owners;
} trace;
static trace went[WAYS][MOST];
static int did[MOST];
static int count;
static int playing;

static trace trace_of(const purr_world *w)
{
    trace t = {.hash = purr_world_hash(w), .stamp = w->Box3D_Physics.stamp, .bodies = PURR_HASH_START, .crates = PURR_HASH_START, .ray = w->Plan.ray,
               .fraction = w->Plan.fraction, .owners = purr_map_count(w->Box3D_Physics.owners)};
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e)) continue;
        if (purr_has_Box3D_Body(w, e)) {
            const Box3D_Body b = purr_get_Box3D_Body(w, e);
            t.bodies = purr_hash_more(t.bodies, &e, sizeof e);
            t.bodies = purr_hash_more(t.bodies, &b.id, sizeof b.id);
            t.bodies = purr_hash_more(t.bodies, &b.position, sizeof b.position);
            t.bodies = purr_hash_more(t.bodies, &b.rotation, sizeof b.rotation);
            t.bodies = purr_hash_more(t.bodies, &b.velocity, sizeof b.velocity);
        }
        if (purr_has_Crate(w, e)) {
            const Crate c = purr_get_Crate(w, e);
            t.crates = purr_hash_more(t.crates, &c, sizeof c);
        }
    }
    return t;
}

static purr_entity wall(const purr_world *w, const int index)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Wall(w, e) && purr_get_Wall(w, e).index == index) return e;
    }
    return (purr_entity){0};
}

static void begin(const bool shapes, const int walls, const int crates)
{
    b3t_forget();
    purr_world_init(&world, DT);
    world.Plan.shapes = shapes;
    world.Plan.walls = walls;
    world.Plan.crates = crates;
}

// A tick as a session has it: hashed, and a copy of the one before kept, which is when the rows' pages say what they hold
static void tick(purr_world *w, const int edit, const int which)
{
    w->Plan.edit = edit;
    w->Plan.which = which;
    purr_world_tick(w);
    w->Plan.edit = 0;
    (void)purr_world_hash(w);
    purr_world_copy(&last, w);
}

static void step(const int edit, const int which)
{
    tick(&world, edit, which);
    PURR_REQUIRE(count < MOST);
    did[count] = edit;
    went[playing][count++] = trace_of(&world);
}

static void quiet(const int ticks)
{
    for (int i = 0; i < ticks; i++) step(0, 0);
}

// Everything code can do to one
static void play(void)
{
    quiet(64); // The crates fall and lie on what's under them, of each shape
    // Destroyed: a box, the mesh, a sensor and a box with a crate on it; and the first in the ray's way
    step(1, 3);
    quiet(3);
    step(1, 1002);
    quiet(20);
    step(1, 1006);
    step(1, 1005);
    quiet(10);
    step(1, 0);
    quiet(2);
    // Another comes, which is given to Box3D as the first ones were; and one goes in the same tick's wake
    step(4, 0);
    step(1, 5);
    quiet(4);
    // Turned off and on again: out of the world, and what lay on it falls
    step(2, 1000);
    quiet(6);
    PURR_CHECK(!b3t_body_in(purr_get_Box3D_Body(&world, wall(&world, 1000)).id));
    step(3, 1000);
    quiet(6);
    PURR_CHECK(b3t_body_in(purr_get_Box3D_Body(&world, wall(&world, 1000)).id));
    // Set back to before one went, and on from there another way
    purr_world_copy(&saved, &world);
    step(1, 7);
    step(4, 0);
    quiet(3);
    purr_world_copy(&world, &saved);
    quiet(2);
    step(1, 8);
    quiet(3);
    // ...to before one had come, so that it's made again
    purr_world_copy(&saved, &world);
    step(4, 0);
    quiet(3);
    purr_world_copy(&world, &saved);
    step(4, 0);
    quiet(4);
    // ...and to before one was moved, turned to a trigger and sized
    purr_world_copy(&saved, &world);
    step(6, 9);
    step(14, 10);
    step(5, 11);
    quiet(3);
    purr_world_copy(&world, &saved);
    quiet(3);
    // Moved, by its own row and by one that finds it, tick after tick and then not
    step(6, 9);
    step(6, 9);
    quiet(2);
    step(15, 9);
    quiet(4);
    PURR_CHECK(purr_get_Box3D_Body(&world, wall(&world, 9)).position.y == 6.5f);
    // Without its Body, and with one again some ticks after
    step(8, 11);
    quiet(3);
    step(9, 11);
    quiet(3);
    PURR_CHECK(purr_get_Box3D_Body(&world, wall(&world, 11)).id != 0);
    // Without its shape
    step(11, 13);
    quiet(3);
    // A Part of one is moved on it, tick after tick, and goes with it
    step(10, 0);
    step(10, 0);
    quiet(10);
    step(1, 1007);
    quiet(3);
    // Another entity with a copy of its Body goes, and the body with it. Then a body goes from an entity that stays: as
    // many bodies have an owner as were counted, if the one that has none is
    step(12, 15);
    quiet(3);
    step(13, 0);
    quiet(4);
    step(8, 17);
    quiet(3);
    step(1, 19);
    quiet(3);
}

PURR_TEST(box3d_walls_left_alone_change_nothing)
{
    int ticks[WAYS];
    int32_t kept = 0;
    for (playing = 0; playing < WAYS; playing++) {
        count = 0;
        b3t_keep(playing == 1);
        begin(true, 60, 0);
        const int32_t before = b3t_kept();
        play();
        ticks[playing] = count;
        kept = b3t_kept() - before;
        purr_world_free(&world);
        purr_world_free(&saved);
        purr_world_free(&last);
        PURR_CHECK(playing ? kept > 1000 : kept == 0);
    }
    PURR_REQUIRE(ticks[0] == ticks[1] && ticks[0] > 200);
    int first = -1;
    for (int i = 0; i < ticks[0] && first < 0; i++) {
        const trace *a = &went[0][i], *b = &went[1][i];
        if (a->hash != b->hash || a->stamp != b->stamp || a->owners != b->owners) first = i;
    }
    if (first >= 0) {
        const trace *a = &went[0][first], *b = &went[1][first];
        printf("    tick %d (edit %d) came out otherwise: stamps %016llx and %016llx, bodies %d, crates %d, ray %d, %d and %d owners\n",
               first, did[first], (unsigned long long)a->stamp, (unsigned long long)b->stamp, a->bodies == b->bodies, a->crates == b->crates,
               a->fraction == b->fraction, (int)a->owners, (int)b->owners);
    }
    PURR_CHECK(first < 0);
    b3t_keep(true);
    b3t_forget();
}

// A machine that joins has the bodies from the world it was sent, and goes on as the one that sent it
PURR_TEST(box3d_walls_left_alone_are_there_for_who_joins)
{
    b3t_keep(true);
    begin(true, 60, 4);
    for (int i = 0; i < 40; i++) tick(&world, 0, 0);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    static const struct { int edit, which; } done[30] = {[5] = {1, 3}, [9] = {2, 1000}, [12] = {6, 9}, [14] = {3, 1000}, [18] = {4, 0}, [22] = {15, 9}};
    uint64_t want[30];
    for (int i = 0; i < 30; i++) {
        tick(&world, done[i].edit, done[i].which);
        want[i] = purr_world_hash(&world);
    }
    b3t_forget();
    PURR_REQUIRE(purr_world_unpack(&saved, bytes, size));
    int same = 0;
    for (int i = 0; i < 30; i++) {
        tick(&saved, done[i].edit, done[i].which);
        same += purr_world_hash(&saved) == want[i];
    }
    PURR_CHECK(same == 30);
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&saved);
    purr_world_free(&last);
    b3t_forget();
}

// Where the ray down the walls' row, 100 long from x -50, meets the first of them. Walls are 1 wide, 2 apart, the first at -40
static bool meets(const float x)
{
    const float at = -50.0f + 100.0f * world.Plan.fraction;
    if (at > x - 0.01f && at < x + 0.01f) return true;
    printf("    the ray met something at %.3f, not %.3f\n", (double)at, (double)x);
    return false;
}

// Every kind of write, each after ticks in which nothing wrote any of them. What's written before the step is there in
// that step; what's added, taken off or destroyed after it is in the next one, as for any body
static void write_each(void)
{
    enum { REST = 12 };
#define AFTER_REST(edit, which) do { \
        for (int i = 0; i < REST; i++) tick(&world, 0, 0); \
        tick(&world, edit, which); \
    } while (0)
#define NEXT() tick(&world, 0, 0)
    AFTER_REST(0, 0);
    PURR_CHECK(meets(-40.5f));
    AFTER_REST(5, 0); // Sized
    PURR_CHECK(meets(-41.0f));
    AFTER_REST(6, 0); // Moved out of the ray's way
    PURR_CHECK(meets(-38.5f));
    AFTER_REST(15, 1); // The next, by a system that finds it
    PURR_CHECK(meets(-36.5f));
    AFTER_REST(2, 2); // Turned off, and on
    PURR_CHECK(meets(-36.5f));
    NEXT();
    PURR_CHECK(meets(-34.5f));
    AFTER_REST(3, 2);
    NEXT();
    PURR_CHECK(meets(-36.5f));
    AFTER_REST(11, 2); // Its shape taken off
    NEXT();
    PURR_CHECK(meets(-34.5f));
    AFTER_REST(1, 3); // Destroyed
    NEXT();
    PURR_CHECK(meets(-32.5f));
    PURR_CHECK(!world.Plan.second);
    AFTER_REST(7, 1005); // Its filter, which lets the second category meet it, and then doesn't
    PURR_CHECK(world.Plan.second);
    AFTER_REST(7, 1005);
    PURR_CHECK(!world.Plan.second);
}

// What code writes into one that has been left alone for a while is there when it is with every one looked at in every
// tick, in any build
PURR_TEST(box3d_what_is_written_into_a_wall_left_alone_is_there_at_once)
{
    for (int way = 0; way < WAYS; way++) {
        b3t_keep(way == 1);
        begin(true, 60, 0);
        write_each();
        purr_world_free(&world);
        purr_world_free(&last);
    }
    b3t_keep(true);
    b3t_forget();
}
