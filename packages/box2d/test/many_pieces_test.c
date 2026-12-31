// A collider of many pieces (Pieces, box2d.purr; the game is many_pieces.purr): what slides over its edges catches on
// none, it's one collider to whatever touches it however many of its pieces do, one of its pieces that goes or comes
// leaves the rest as they are, and a match set back plays the same.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "many_pieces.h"
#include "purr/net.h"
#include "purr_test.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
void b2t_share_from(int32_t bodies);

static purr_world w;

static void start(void)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_free(&w);
    purr_world_init(&w, 1.0f / 60.0f);
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(&w);
        (void)purr_world_hash(&w);
    }
}

static void order(const Orders what, const int which)
{
    w.Lab.order = what;
    w.Lab.which = which;
}

static Box2D_Body body(const purr_entity e) { return purr_get_Box2D_Body(&w, e); }
static Heard heard(const purr_entity e) { return purr_get_Heard(&w, e); }
static purr_entity crate(const int i) { return *(const purr_entity *)purr_list_at(w.Lab.crates, i, sizeof(purr_entity)); }

// Whether every crate but those in `apart` (a bit each) is at rest on the floor
static bool resting(const int apart)
{
    bool all = true;
    for (int i = 0; i < 10; i++) {
        if (apart >> i & 1) continue;
        const float y = body(crate(i)).position.y;
        if (fabsf(y - 0.5f) < 0.02f) continue;
        printf("    crate %d is at %g\n", i, (double)y);
        all = false;
    }
    return all;
}

PURR_TEST(box2d_pieces_are_slid_over)
{
    start();
    ticks(3);
    float lowest = 99, highest = -99, slowest = 99;
    for (int i = 0; i < 700; i++) { // Over 70 of them, three of each four in one group and the fourth in another
        ticks(1);
        const Box2D_Body b = body(w.Lab.slider);
        lowest = fminf(lowest, b.position.y), highest = fmaxf(highest, b.position.y), slowest = fminf(slowest, b.velocity.x);
    }
    printf("    slid to %g, between %g and %g, at no less than %g\n", (double)body(w.Lab.slider).position.x, (double)lowest, (double)highest, (double)slowest);
    PURR_CHECK(body(w.Lab.slider).position.x > 70 && lowest > 50.48f && highest < 50.51f && slowest > 5.999f);
    PURR_CHECK(heard(w.Lab.slider).touched == 1 && heard(w.Lab.slider).parted == 0);
    PURR_CHECK(heard(w.Lab.row).touched == 1 && heard(w.Lab.row).parted == 0);
}

PURR_TEST(box2d_pieces_come_and_go_by_themselves)
{
    start();
    ticks(60);
    PURR_CHECK(resting(0) && w.Lab.found == 0x3ff);
    PURR_CHECK(heard(w.Lab.floor).touched == 10 && heard(w.Lab.floor).parted == 0 && heard(w.Lab.floor).notMine == 0);
    order(Orders_Dig, 3);
    ticks(40);
    PURR_CHECK(resting(1 << 3) && body(crate(3)).position.y < -1 && w.Lab.found == (0x3ff & ~(1 << 3)));
    PURR_CHECK(heard(w.Lab.floor).touched == 10 && heard(w.Lab.floor).parted == 1 && heard(w.Lab.floor).nobody == 0 && heard(w.Lab.floor).notMine == 0);
    PURR_CHECK(heard(crate(3)).parted == 1 && heard(crate(4)).parted == 0);
    order(Orders_Fill, 3);
    ticks(2);
    PURR_CHECK(w.Lab.found == 0x3ff && heard(w.Lab.floor).touched == 10);
    order(Orders_Same, 5);
    ticks(2);
    // Another friction makes every shape again, and no touch starts or ends
    order(Orders_Slippery, 9);
    ticks(10);
    PURR_CHECK(resting(1 << 3) && heard(w.Lab.floor).touched == 10 && heard(w.Lab.floor).parted == 1);
    // A crate that's destroyed parts once, from nobody
    order(Orders_Destroy, 0);
    ticks(3);
    PURR_CHECK(heard(w.Lab.floor).parted == 2 && heard(w.Lab.floor).nobody == 1 && heard(w.Lab.floor).notMine == 0);
    order(Orders_Off, 0);
    ticks(20);
    PURR_CHECK(w.Lab.found == 0 && heard(w.Lab.floor).parted == 10 && body(crate(5)).position.y < 0.3f);
    order(Orders_On, 0);
    ticks(2);
    PURR_CHECK(w.Lab.found == 0x3ff);
}

PURR_TEST(box2d_pieces_go_with_their_entity)
{
    start();
    ticks(60);
    order(Orders_Remove, 0);
    ticks(20);
    PURR_CHECK(w.Lab.found == 0 && heard(crate(2)).parted == 1 && heard(crate(2)).nobody == 0 && heard(w.Lab.floor).parted == 10);
    PURR_CHECK(purr_map_entries(w.Box2D_Physics.piecesMade) == 0 || purr_map_count(w.Box2D_Physics.piecesMade) == 3);
    start();
    ticks(60);
    order(Orders_Raze, 0);
    ticks(20);
    PURR_CHECK(w.Lab.found == 0 && heard(crate(2)).parted == 1 && heard(crate(2)).nobody == 1 && body(crate(2)).position.y < 0.3f);
    // Nothing is kept of one that goes once it has no shape: one that's off, and one all of whose pieces went before it
    for (int way = 0; way < 2; way++) {
        start();
        ticks(5);
        const int all = purr_map_count(w.Box2D_Physics.piecesMade);
        for (int group = 0; way && group < 10; group++) {
            order(Orders_Dig, group);
            ticks(1);
        }
        if (!way) order(Orders_Off, 0);
        ticks(3);
        PURR_CHECK(w.Lab.found == 0 && all > 1 && purr_map_count(w.Box2D_Physics.piecesMade) == all);
        order(Orders_Raze, 0);
        ticks(3);
        PURR_CHECK(purr_map_count(w.Box2D_Physics.piecesMade) == all - 1 && purr_map_count(w.Box2D_Physics.piecesKept) == all - 1);
    }
    // An edge has no inside: on a body that's Dynamic there's none, and it's back once that's Static
    start();
    ticks(60);
    order(Orders_Turn, 0);
    ticks(5);
    PURR_CHECK(w.Lab.found == 0);
    order(Orders_Turn, 0);
    ticks(3);
    PURR_CHECK(w.Lab.found != 0);
}

PURR_TEST(box2d_pieces_on_parts_and_of_moving_bodies)
{
    start();
    ticks(120);
    const float up = body(w.Lab.lift).position.y;
    PURR_CHECK(up > 0.9f && fabsf(body(w.Lab.rider).position.y - up - 0.5f) < 0.05f);
    PURR_CHECK(heard(w.Lab.lift).touched == 1 && heard(w.Lab.lift).parted == 0 && heard(w.Lab.lift).notMine == 0);
    PURR_CHECK(fabsf(body(w.Lab.dumbbell).position.y - 0.5f) < 0.02f && heard(w.Lab.dumbbell).touched == 1);
    order(Orders_Gate, 0);
    ticks(60);
    PURR_CHECK(body(w.Lab.rider).position.y < body(w.Lab.lift).position.y - 1);
    // Its floor has none for a while in which another body goes, and its Body is another
    start();
    ticks(60);
    order(Orders_Strip, 0);
    ticks(3);
    order(Orders_Destroy, 2);
    ticks(3);
    PURR_CHECK(heard(w.Lab.lift).parted == 1);
    order(Orders_Lay, 0);
    ticks(30);
    PURR_CHECK(heard(w.Lab.lift).touched == 2);
    order(Orders_Renew, 0);
    ticks(30);
    PURR_CHECK(fabsf(body(w.Lab.rider).position.y - body(w.Lab.lift).position.y - 0.5f) < 0.05f);
    order(Orders_Carry, 0);
    ticks(60);
    PURR_CHECK(body(w.Lab.rider).position.y < body(w.Lab.lift).position.y - 0.5f && heard(w.Lab.lift).notMine == 0);
}

// A while in which everything is done to it
enum { TICKS = 140 };
static const struct { int tick; Orders what; int which; } script[] = {
    {30, Orders_Dig, 3}, {31, Orders_Dig, 4}, {34, Orders_Fill, 3}, {40, Orders_Slippery, 2}, {45, Orders_Destroy, 7}, {50, Orders_Off, 0},
    {53, Orders_On, 0}, {60, Orders_Gate, 0}, {63, Orders_Gate, 0}, {70, Orders_Turn, 0}, {74, Orders_Turn, 0}, {80, Orders_Remove, 0}, {90, Orders_Raze, 0},
    {95, Orders_Strip, 0}, {98, Orders_Destroy, 2}, {101, Orders_Lay, 0}, {105, Orders_Destroy, 4}, {108, Orders_Renew, 0}, {112, Orders_Destroy, 5}, {115, Orders_Carry, 0},
    {119, Orders_Destroy, 6}, {122, Orders_Carry, 0}, {126, Orders_Renew, 0}};

static void orders_of(const int tick)
{
    for (size_t k = 0; k < sizeof script / sizeof *script; k++) if (script[k].tick == tick) order(script[k].what, script[k].which);
}

// Set back to each tick of it, and played again: with what the package kept,
// without, and with C's world made again each tick
PURR_TEST(box2d_pieces_replay)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    start();
    for (int i = 0; i < TICKS; i++) {
        orders_of(i);
        purr_world_copy(&saved[i], &w);
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    for (int way = 0; way < 3; way++) {
        b2t_keep(way != 1);
        for (int from = 25; from < TICKS - 8; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from; i < from + 8; i++) {
                orders_of(i);
                if (way == 2) b2t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from, i);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b2t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}

#ifdef BOX2D_TEST_JOBS
// ...and on the tick's threads, its steps shared out too: each tick's hash is one thread's
PURR_TEST(box2d_pieces_on_every_thread)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static uint64_t went[TICKS];
    start();
    w.Box2D_Physics.sleeping = false; // A world at rest isn't stepped, and its ticks aren't shared out
    for (int i = 0; i < TICKS; i++) {
        orders_of(i);
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    start();
    w.Box2D_Physics.sleeping = false;
    b2t_share_from(1);
    for (int i = 0; i < TICKS; i++) {
        orders_of(i);
        purr_world_tick_on(&w, jobs);
        if (purr_world_hash(&w) != went[i]) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&w) == went[i]);
    }
    printf("    %d ticks on %u threads\n", TICKS, (unsigned)jobs->threads);
    b2t_share_from(0);
    purr_world_free(&w);
}
#endif
