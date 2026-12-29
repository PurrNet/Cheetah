// Static bodies that are Immutable (immutable.purr): a match with them comes out as the same match without, whatever is
// done to one, wherever the match is set back to and on a machine that joins it; and no system of the package looks at
// one again once Box3D has it, which is what they're for.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "immutable.h"
#include "purr/debug.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr/time.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);
int32_t b3t_kept(void);   // Runs of rows the package's systems left alone (kept.inc)
int32_t b3t_looked(void); // ...and went through
int32_t b3t_followed(void); // Ticks with a change that looked at the changed entities alone (changed.inc)
bool b3t_body_in(int64_t on);

#define DT (1.0f / 60.0f)

enum { MOST = 400, WAYS = 2 };
static purr_world world;
static purr_world saved;

// What a tick left that has to be the same with the static bodies Immutable and without: what was ever done to Box3D's
// world and its state after (the stamp), and every body and crate as the match has them. The hash of the match itself
// isn't, as the one match has components the other hasn't.
typedef struct trace {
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
    trace t = {.stamp = w->Box3D_Physics.stamp, .bodies = PURR_HASH_START, .crates = PURR_HASH_START, .ray = w->Plan.ray,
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

static int settled_in(const purr_world *w)
{
    int n = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        n += purr_entity_alive(&w->entities, e) && purr_has_Box3D_Settled(w, e);
    }
    return n;
}

static purr_entity wall(const purr_world *w, const int index)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Wall(w, e) && purr_get_Wall(w, e).index == index) return e;
    }
    return (purr_entity){0};
}

static void begin(const bool marked, const bool shapes, const int walls, const int crates)
{
    b3t_forget();
    purr_world_init(&world, DT);
    world.Plan.marked = marked;
    world.Plan.shapes = shapes;
    world.Plan.walls = walls;
    world.Plan.crates = crates;
}

static void step(const int edit, const int which)
{
    world.Plan.edit = edit;
    world.Plan.which = which;
    purr_world_tick(&world);
    world.Plan.edit = 0;
    PURR_REQUIRE(count < MOST);
    did[count] = edit;
    went[playing][count++] = trace_of(&world);
}

static void quiet(const int ticks)
{
    for (int i = 0; i < ticks; i++) step(0, 0);
}

// Everything that's allowed of an Immutable body, and what's done to one whose mark code took off
static void play(void)
{
    enum { WALLS = 60 };
    quiet(4);
    PURR_CHECK(settled_in(&world) == (world.Plan.marked ? WALLS + 8 : 0));
    quiet(60); // The crates fall and lie on what's under them, of each shape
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
    if (world.Plan.marked) PURR_CHECK(purr_has_Box3D_Settled(&world, wall(&world, 1000)));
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
    // ...and to before one had come, so that it's made and settles again
    purr_world_copy(&saved, &world);
    step(4, 0);
    quiet(3);
    purr_world_copy(&world, &saved);
    step(4, 0);
    quiet(4);
    // No longer Immutable, it's moved as any other is; and Immutable again it stays there
    step(5, 9);
    quiet(2);
    step(6, 9);
    step(6, 9);
    quiet(2);
    PURR_CHECK(purr_get_Box3D_Body(&world, wall(&world, 9)).position.y == 1.5f);
    step(7, 9);
    quiet(3);
    PURR_CHECK(purr_has_Box3D_Settled(&world, wall(&world, 9)) == world.Plan.marked);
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

PURR_TEST(box3d_immutable_bodies_change_nothing)
{
    int ticks[WAYS];
    for (playing = 0; playing < WAYS; playing++) {
        count = 0;
        begin(playing == 1, true, 60, 0);
        play();
        ticks[playing] = count;
        purr_world_free(&world);
        purr_world_free(&saved);
    }
    PURR_REQUIRE(ticks[0] == ticks[1] && ticks[0] > 150);
    int first = -1;
    for (int i = 0; i < ticks[0] && first < 0; i++) {
        const trace *a = &went[0][i], *b = &went[1][i];
        if (a->stamp != b->stamp || a->bodies != b->bodies || a->crates != b->crates || !purr_entity_equal(a->ray, b->ray)
            || a->fraction != b->fraction || a->owners != b->owners) first = i;
    }
    if (first >= 0) {
        const trace *a = &went[0][first], *b = &went[1][first];
        printf("    tick %d (edit %d) came out otherwise: stamps %016llx and %016llx, bodies %d, crates %d, ray %d, %d and %d owners\n",
               first, did[first], (unsigned long long)a->stamp, (unsigned long long)b->stamp, a->bodies == b->bodies, a->crates == b->crates,
               a->fraction == b->fraction, (int)a->owners, (int)b->owners);
    }
    PURR_CHECK(first < 0);
    b3t_forget();
}

// How many runs of rows the package's systems came to in `ticks` ticks, whether they left them alone or not
static int32_t came_to(const int ticks)
{
    const int32_t before = b3t_kept() + b3t_looked();
    for (int i = 0; i < ticks; i++) {
        purr_world_tick(&world);
        purr_world_copy(&saved, &world);
        (void)purr_world_hash(&world); // As a match's ticks are, which is when the rows' pages say what they hold
    }
    return b3t_kept() + b3t_looked() - before;
}

// No system comes to an Immutable body once Box3D has it, where each of the rest is come to in every tick: in this level
// every wall is a run of rows by itself
PURR_TEST(box3d_immutable_bodies_arent_looked_at)
{
    enum { WALLS = 400, TICKS = 20 };
    int32_t came[3];
    for (int way = 0; way < 3; way++) { // As they are, Immutable, and none of them
        begin(way == 1, false, way == 2 ? 0 : WALLS, 1);
        for (int i = 0; i < 8; i++) purr_world_tick(&world);
        came[way] = came_to(TICKS);
        // The same in a tick in which an entity goes, which looks at what changed alone: the walls it didn't look at aren't
        // taken for bodies whose entity went
        if (way < 2) {
            const int32_t followed = b3t_followed();
            for (int i = 0; i < 6; i++) {
                world.Plan.edit = i % 2 ? 0 : 1;
                world.Plan.which = 10 + i;
                purr_world_tick(&world);
                purr_world_copy(&saved, &world);
                (void)purr_world_hash(&world);
            }
            PURR_CHECK(b3t_followed() - followed == 3);
        }
        purr_world_free(&world);
        purr_world_free(&saved);
    }
    printf("    in %d ticks the systems came to %d runs of rows with %d walls, %d with them Immutable and %d with none\n", TICKS, (int)came[0],
           WALLS, (int)came[1], (int)came[2]);
    PURR_CHECK(came[0] >= WALLS * TICKS);
    PURR_CHECK(came[1] <= came[2]);
    b3t_forget();
}

// A machine that joins has the bodies from the world it was sent, and goes on as the one that sent it
PURR_TEST(box3d_immutable_bodies_are_there_for_who_joins)
{
    begin(true, true, 60, 4);
    for (int i = 0; i < 40; i++) purr_world_tick(&world);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    uint64_t want[30];
    for (int i = 0; i < 30; i++) {
        world.Plan.edit = i == 5 ? 1 : i == 9 ? 2 : i == 14 ? 3 : i == 18 ? 4 : 0;
        world.Plan.which = i == 5 ? 3 : 1000;
        purr_world_tick(&world);
        want[i] = purr_world_hash(&world);
    }
    b3t_forget();
    PURR_REQUIRE(purr_world_unpack(&saved, bytes, size));
    PURR_CHECK(settled_in(&saved) == 68);
    int same = 0;
    for (int i = 0; i < 30; i++) {
        saved.Plan.edit = i == 5 ? 1 : i == 9 ? 2 : i == 14 ? 3 : i == 18 ? 4 : 0;
        saved.Plan.which = i == 5 ? 3 : 1000;
        purr_world_tick(&saved);
        same += purr_world_hash(&saved) == want[i];
    }
    PURR_CHECK(same == 30);
    free(bytes);
    purr_world_free(&world);
    purr_world_free(&saved);
    b3t_forget();
}

static char line[512];
static int lines;
static void heard(const int kind, const char *text, const char *file, const int at)
{
    (void)file;
    (void)at;
    if (kind != PURR_DEBUG_ERROR || strncmp(text, "purr: Box3D:", 12) != 0) return;
    snprintf(line, sizeof line, "%s", text);
    lines++;
}

// What's written into one isn't seen, and is said, once, in a build with DEBUG
PURR_TEST(box3d_what_is_written_into_an_immutable_body_is_said)
{
    purr_debug_log_to(heard);
    begin(true, false, 4, 0);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    PURR_CHECK(lines == 0);
    const purr_entity first = wall(&world, 0);
    int stayed = 0;
    for (int i = 0; i < 100; i++) { // The look is made every so many ticks
        world.Plan.edit = i < 3 ? 6 : 0;
        world.Plan.which = 0;
        purr_world_tick(&world);
        // The ray along the row still meets it where it was made, a box and a half below what its Body says
        stayed += purr_entity_equal(world.Plan.ray, first);
    }
    PURR_CHECK(stayed == 100);
    PURR_CHECK(purr_get_Box3D_Body(&world, first).position.y == 2.0f);
    PURR_CHECK(lines == 1);
    PURR_CHECK(strcmp(line, "purr: Box3D: Wall at (-40, 0.5, 0) is Immutable, so what code wrote into its Body does nothing. Remove its "
                            "Immutable first") == 0);
    if (lines) printf("    %s\n", line);
    purr_world_free(&world);
    purr_debug_log_to(NULL);
    b3t_forget();
}

// What a level of single boxes costs a tick beside one body that moves, with them Immutable and without: nothing is
// checked of the times, which are the machine's. IMMUTABLE_SYSTEMS in the environment says which systems they go to.
PURR_TEST(box3d_immutable_costs)
{
    enum { TICKS = 600 };
    static const int walls[] = {0, 424, 2000};
    static purr_profile profile;
    for (int k = 0; k < 3; k++) {
        double least[WAYS], package[WAYS];
        for (int way = 0; way < WAYS; way++) {
            begin(way == 1, false, walls[k], 1);
            for (int i = 0; i < 8; i++) purr_world_tick(&world);
            least[way] = package[way] = 1e9;
            static double sums[256];
            memset(sums, 0, sizeof sums);
            for (int i = 0; i < TICKS; i++) {
                // The crate is kept from its sleep: the world steps in every tick
                for (uint32_t s = 0; s < world.entities.next_unused; s++) {
                    const purr_entity e = purr_entity_in_slot(&world.entities, s);
                    if (!purr_entity_alive(&world.entities, e) || !purr_has_Crate(&world, e)) continue;
                    Box3D_Body b = purr_get_Box3D_Body(&world, e);
                    b.angularVelocity.y = 1;
                    purr_set_Box3D_Body(&world, e, b);
                }
                purr_jobs jobs = {.threads = 1, .profile = &profile};
                purr_profile_clear(&profile);
                const uint64_t began = purr_time_now_ns();
                purr_world_tick_on(&world, &jobs);
                const double took = (double)(purr_time_now_ns() - began) / 1e6;
                purr_world_copy(&saved, &world);
                (void)purr_world_hash(&world);
                double systems = 0;
                for (uint32_t s = 0; s < profile.systems.count; s++) {
                    const purr_profile_time *t = &profile.systems.items[s];
                    if (s < 256) sums[s] += t->total;
                    if (!strncmp(t->name, "Box3D.", 6) && strcmp(t->name, "Box3D.Simulate") != 0) systems += t->total;
                }
                if (took < least[way]) least[way] = took;
                if (systems < package[way]) package[way] = systems;
            }
            if (getenv("IMMUTABLE_SYSTEMS")) {
                printf("    %d walls%s:\n", walls[k], way ? ", Immutable" : "");
                for (uint32_t s = 0; s < profile.systems.count && s < 256; s++)
                    if (sums[s] / TICKS >= 0.0005) printf("        %-28s %.4f ms\n", profile.systems.items[s].name, sums[s] / TICKS);
            }
            purr_world_free(&world);
            purr_world_free(&saved);
        }
        printf("    %4d walls, each a run of rows by itself: a tick takes %.3f ms, %.3f of it the package's systems but the step; Immutable, %.3f "
               "and %.3f\n", walls[k], least[0], package[0], least[1], package[1]);
    }
    b3t_forget();
}
