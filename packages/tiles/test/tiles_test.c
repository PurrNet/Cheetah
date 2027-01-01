// Tilemaps the match changes (tiles.purr): their cells, which are what a plain list of them says after any changes, and
// their colliders: what the surfaces enclose is what's in the tiles whatever is beside what, a box slides over them
// without catching, and what a chunk's are after a change is what they'd be made afresh.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "purr/net.h"
#include "purr_test.h"
#include "tiles.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

void b2t_share_from(int32_t bodies); // bridge.c

static purr_world w;

static void start(const Trials trial, const int layout, const Tiles_TileJoin join, const bool shapes, const int seed)
{
    purr_world_free(&w);
    purr_world_init(&w, 1.0f / 60.0f);
    w.Lab.trial = trial, w.Lab.layout = layout, w.Lab.join = join, w.Lab.shapes = shapes, w.Lab.seed = seed;
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&w);
}

static Box2D_Body body(const purr_entity e) { return purr_get_Box2D_Body(&w, e); }
static Heard heard(const purr_entity e) { return purr_get_Heard(&w, e); }

PURR_TEST(tiles_cells_are_what_was_put_in_them)
{
    for (int seed = 1; seed <= 4; seed++) {
        start(Trials_Cells, 0, Tiles_TileJoin_Apart, false, seed);
        for (int i = 0; i < 250; i++) {
            ticks(1);
            if (w.Lab.wrong) printf("    seed %d: wrong at tick %d\n", seed, i);
            PURR_REQUIRE(w.Lab.wrong == 0);
        }
    }
}

PURR_TEST(tiles_hashes_tell_what_is_in_a_cell)
{
    start(Trials_Hashes, 0, Tiles_TileJoin_Apart, false, 1);
    ticks(1);
    if (w.Lab.wrong) printf("    %d have another's hash\n", w.Lab.wrong);
    PURR_REQUIRE(w.Lab.wrong == 0);
}

// Random tiles of a layout, some with shapes of their own, as one surface or each row's
static void enclose(const int layout, const bool rows, const bool shapes)
{
    static const char *const names[] = {"squares", "squares apart", "diamonds", "stacked diamonds", "hexes", "flat hexes"};
    char what[64];
    snprintf(what, sizeof what, "%s%s%s", names[layout], rows ? " by rows" : "", shapes ? " with shapes" : "");
    start(Trials_Sums, layout, rows ? Tiles_TileJoin_Rows : Tiles_TileJoin_Solid, shapes, 7 + layout);
    float most = 0;
    int pieces = 0;
    for (int i = 0; i < 120; i++) {
        ticks(1);
        const float off = fabsf(w.Lab.area - w.Lab.expected);
        most = fmaxf(most, off), pieces = w.Lab.pieces > pieces ? w.Lab.pieces : pieces;
        if (off > 0.02f + w.Lab.expected * 2e-4f || w.Lab.bad || w.Lab.stale || w.Lab.wrong || w.Lab.inside > w.Lab.expected + 0.01f)
            printf("    %s, tick %d: %g enclosed of %g, %g inside, %d bad, %d stale, %d wrong\n", what, i, (double)w.Lab.area, (double)w.Lab.expected,
                   (double)w.Lab.inside, w.Lab.bad, w.Lab.stale, w.Lab.wrong);
        PURR_REQUIRE(off <= 0.02f + w.Lab.expected * 2e-4f && !w.Lab.bad && !w.Lab.stale && !w.Lab.wrong);
        PURR_REQUIRE(w.Lab.inside <= w.Lab.expected + 0.01f && w.Lab.inside >= w.Lab.expected * 0.4f);
    }
    if (w.Lab.beside) printf("    %s: %d of %d boxes met something where there's no tile\n", what, w.Lab.beside, w.Lab.met);
    PURR_CHECK(w.Lab.beside == 0 && (shapes || layout == 2 || layout == 3 || w.Lab.met > 200));
    printf("    %s: %g enclosed, off by %g at the most, %g inside, %d pieces at the most\n", what, (double)w.Lab.area, (double)most, (double)w.Lab.inside, pieces);
}

PURR_TEST(tiles_surfaces_enclose_squares)
{
    for (int which = 0; which < 4; which++) enclose(which >> 1, false, which & 1); // The shapes are a square cell's
}

PURR_TEST(tiles_surfaces_enclose_rows)
{
    for (int which = 0; which < 4; which++) enclose(which >> 1, true, which & 1);
}

PURR_TEST(tiles_surfaces_enclose_diamonds_and_hexes)
{
    for (int layout = 2; layout < 6; layout++) enclose(layout, false, false);
}

// `speeds`: two in five of its tiles are of another speed, whose edges are made apart
static void slide(const bool speeds)
{
    start(Trials_Slide, 0, Tiles_TileJoin_Solid, speeds, 1);
    ticks(5);
    float lowest = 99, highest = -99, slowest = 99;
    for (int i = 0; i < 600; i++) {
        ticks(1);
        const Box2D_Body b = body(w.Lab.box);
        lowest = fminf(lowest, b.position.y), highest = fmaxf(highest, b.position.y), slowest = fminf(slowest, b.velocity.x);
    }
    printf("    slid to %g, between %g and %g, at no less than %g\n", (double)body(w.Lab.box).position.x, (double)lowest, (double)highest, (double)slowest);
    PURR_CHECK(body(w.Lab.box).position.x > 50 && lowest > 0.38f && highest < 0.41f && slowest > 7.999f);
    PURR_CHECK(heard(w.Lab.box).touched == 1 && heard(w.Lab.box).parted == 0);
}

PURR_TEST(tiles_are_slid_over) { slide(false); }
PURR_TEST(tiles_of_two_speeds_are_slid_over) { slide(true); }

// Thrown up through rows that are solid from above alone, it stands on each in turn, a row under another too
PURR_TEST(tiles_in_rows_are_each_stood_on)
{
    start(Trials_Rise, 0, Tiles_TileJoin_Rows, false, 1);
    ticks(1);
    static const float tops[] = {1, 2, 3, 5};
    for (int i = 0; i < 4; i++) {
        // Over the next top by half a meter, whose way from there down takes less than a second
        const float from = i ? tops[i - 1] : -1.9f, up = tops[i] + 0.5f - from;
        w.Lab.step = 1;
        w.Lab.area = sqrtf(2 * 10 * up);
        ticks(90);
        const Box2D_Body b = body(w.Lab.box);
        if (fabsf(b.position.y - tops[i] - 0.4f) > 0.03f) printf("    row %d: it's at %g, not %g\n", i, (double)b.position.y, (double)tops[i] + 0.4);
        PURR_CHECK(fabsf(b.position.y - tops[i] - 0.4f) < 0.03f && fabsf(b.velocity.x - 1) < 0.001f);
    }
}

PURR_TEST(tiles_dug_away_drop_what_stood_on_them)
{
    for (int join = Tiles_TileJoin_Apart; join <= Tiles_TileJoin_Outline; join++) {
        start(Trials_Dig, 0, (Tiles_TileJoin)join, false, 1);
        ticks(60);
        PURR_CHECK(fabsf(body(w.Lab.box).position.y - 4.5f) < 0.02f && fabsf(body(w.Lab.crate).position.y - 4.5f) < 0.02f);
        const float rest = body(w.Lab.crate).position.y;
        w.Lab.step = 1;
        ticks(90);
        if (fabsf(body(w.Lab.box).position.y - 1.5f) > 0.02f) printf("    joined %d: it's at %g\n", join, (double)body(w.Lab.box).position.y);
        PURR_CHECK(fabsf(body(w.Lab.box).position.y - 1.5f) < 0.02f && fabsf(body(w.Lab.crate).position.y - rest) < 0.001f);
        PURR_CHECK(heard(w.Lab.crate).touched == 1 && heard(w.Lab.crate).parted == 0);
    }
}

PURR_TEST(tiles_on_bodies_that_move_and_several_maps_in_one)
{
    start(Trials_Moving, 0, Tiles_TileJoin_Solid, false, 1);
    ticks(120);
    const float lift = body(w.Lab.map).position.y;
    PURR_CHECK(lift > 1.9f && fabsf(body(w.Lab.box).position.y - lift - 1.5f) < 0.05f);
    // On the first map, whose top is at 1
    if (fabsf(body(w.Lab.crate).position.y - 1) > 0.05f) printf("    the falling one is at %g\n", (double)body(w.Lab.crate).position.y);
    PURR_CHECK(fabsf(body(w.Lab.crate).position.y - 1) < 0.05f && heard(w.Lab.other).touched == 1);
    w.Lab.step = 1;
    ticks(60);
    PURR_CHECK(body(w.Lab.box).position.y < body(w.Lab.map).position.y);
}

// What of a cell stays as another tile is put over it, tiles that go by those around them, boxes and blocks, and cells that are
// turned (rules.purr)
PURR_TEST(tiles_go_by_unitys_rules)
{
    start(Trials_None, 0, Tiles_TileJoin_Apart, false, 1);
    ticks(1);
    const struct { const char *name; Told told; } all[] = {{"over", w.Rules.over}, {"around", w.Rules.around}, {"blocks", w.Rules.blocks}, {"turned", w.Rules.turned}};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        printf("    %s: %d\n", all[i].name, all[i].told.count);
        if (all[i].told.wrong) printf("    %s: the first wrong is %d\n", all[i].name, all[i].told.wrong);
        PURR_CHECK(all[i].told.count > 5 && all[i].told.wrong == 0);
    }
}

enum { TICKS = 60 };
static const struct { Trials trial; Tiles_TileJoin join; bool shapes; } played[] = {
    {Trials_Cells, Tiles_TileJoin_Solid, false}, {Trials_Sums, Tiles_TileJoin_Solid, true}, {Trials_Sums, Tiles_TileJoin_Outline, false}, {Trials_Moving, Tiles_TileJoin_Solid, false}};

// Set back to each tick of a while of changes, and played again
PURR_TEST(tiles_replay)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    for (size_t p = 0; p < sizeof played / sizeof *played; p++) {
        start(played[p].trial, 0, played[p].join, played[p].shapes, 3);
        for (int i = 0; i < TICKS; i++) {
            purr_world_copy(&saved[i], &w);
            purr_world_tick(&w);
            went[i] = purr_world_hash(&w);
        }
        for (int from = 0; from < TICKS - 6; from += 5) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from; i < from + 6; i++) {
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    %d from %d: tick %d came out different\n", (int)p, from, i);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}

#ifdef BOX2D_TEST_JOBS
// ...and on the tick's threads, its steps shared out too: each tick's hash is one thread's
PURR_TEST(tiles_on_every_thread)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static uint64_t went[TICKS];
    for (size_t p = 0; p < sizeof played / sizeof *played; p++) {
        for (int way = 0; way < 2; way++) {
            start(played[p].trial, 0, played[p].join, played[p].shapes, 3);
            w.Box2D_Physics.sleeping = false; // A world at rest isn't stepped, and its ticks aren't shared out
            b2t_share_from(way ? 1 : 0);
            for (int i = 0; i < TICKS; i++) {
                purr_world_tick_on(&w, way ? jobs : NULL);
                if (!way) went[i] = purr_world_hash(&w);
                if (purr_world_hash(&w) != went[i]) printf("    %d: tick %d came out different\n", (int)p, i);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    printf("    %d matches of %d ticks on %u threads\n", (int)(sizeof played / sizeof *played), TICKS, (unsigned)jobs->threads);
    b2t_share_from(0);
    purr_world_free(&w);
}
#endif
