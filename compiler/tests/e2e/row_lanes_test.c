#include <string.h>

#include "game.h"
#include "purr_test.h"

// Setup spawns the Other, then six Fats, in the tick's order: slots after the Main scene's.
enum { OTHER = 1, FAT = 2, FATS = 6, ROW_TICKS = 3 };

static purr_entity fat(const purr_world *w, const int i)
{
    return purr_entity_in_slot(&w->entities, (uint32_t)(FAT + i));
}

// What every system leaves after `ticks` ticks with rows (the first tick only spawns them)
static void check_world(const purr_world *w, const int ticks)
{
    PURR_REQUIRE(purr_has_Other(w, purr_entity_in_slot(&w->entities, OTHER)));
    for (int i = 0; i < FATS; i++) {
        PURR_REQUIRE(purr_has_Fat(w, fat(w, i)));
        const Fat f = purr_get_Fat(w, fat(w, i));
        const bool live = i % 2 == 0;
        // Step: for the live ones alone, behind its test
        PURR_CHECK(f.steps == (live ? ticks : 0));
        PURR_CHECK(f.at.x == (float)i + (live ? 0.5f * (float)(i + 1) * (float)ticks : 0.0f) && f.at.y == 0.0f);
        // Flag: written when the tick's number is odd (the third), and left as it was on the others
        PURR_CHECK(f.flag == (ticks >= 2 ? 3 : -1));
        // What no system writes is as it was spawned
        PURR_CHECK(f.spare.at[7] == 100 + i && f.spare.at[0] == 0 && f.speed == 0.5f * (float)(i + 1) && f.live == live);
        PURR_CHECK(f.kind == (i == 0 ? Kind_Human : i == 5 ? Kind_Hauler : Kind_Bot));
        // Reach: the one with a target, through a helper handed the world and the ground
        PURR_CHECK(f.marks == (i == 3 ? ticks : 0));
        // Plan: the live bots with a path of three, once; the helper read its own copy after changing the path
        PURR_CHECK(f.next == (i == 2 || i == 4 ? 5 : 0));
        // Pick: the chosen one that's live
        PURR_CHECK(f.picked == (i == 0 ? 10 * ticks : 0));
        // Lead: the one whose target is the first Fat, by that one's steps and its own, read through the World
        PURR_CHECK(f.until == (i == 4 ? 2.0 * (double)ticks : 0.0));
        // Tell: each, on every other tick with rows, by how long its list is by then
        PURR_CHECK(f.tally.a == (ticks < 3 ? 4 : 7));
    }
    const Other o = purr_get_Other(w, purr_entity_in_slot(&w->entities, OTHER));
    PURR_CHECK(o.n == 1 + 70 * ticks); // The ground's 64 cells, and the fourth of them, each tick
    PURR_CHECK(w->Sum.humans == 1 && w->Sum.total == ticks);
    PURR_CHECK(w->Sum.logged == ticks - 1); // As Append's call began, a row before what it Set
    PURR_CHECK(w->Sum.left == 0 && w->Sum.routed == 2);
}

// A world written in place, and one written apart beside a snapshot kept each tick, as a client's is: the
// rows a guard leaves out carry the lanes their system changes across as they were.
PURR_TEST(row_lanes_in_place_and_apart_agree)
{
    purr_world plain = {0}, apart = {0}, kept = {0};
    purr_world_init(&plain, 1.0f / 60.0f);
    purr_world_init(&apart, 1.0f / 60.0f);
    for (int tick = 0; tick <= ROW_TICKS; tick++) {
        purr_world_free(&kept);
        purr_world_copy(&kept, &apart);
        purr_world_tick(&apart);
        purr_world_tick(&plain);
        PURR_CHECK(purr_world_hash(&plain) == purr_world_hash(&apart));
        if (tick) {
            check_world(&plain, tick);
            check_world(&apart, tick);
        }
    }
    // The snapshot is the tick before
    check_world(&kept, ROW_TICKS - 1);
    purr_world_free(&kept);
    purr_world_free(&apart);
    purr_world_free(&plain);
}

static purr_world before;
static purr_world now;
static purr_local local;
static purr_views views;
static purr_devices devices;

static void frame(const purr_world *previous, const float alpha)
{
    purr_views_begin(&views, &devices);
    purr_frame(&now, previous, alpha, NULL, NULL, 1.0f, &local, &views);
}

// A view makes its query's rows where its code first names it: none while it returns before that, and the
// rows a whole copy would have given once it goes on, a [Position] field between the two ticks among them.
PURR_TEST(row_lanes_view_rows_made_when_named)
{
    purr_local_init(&local);
    purr_world_init(&now, 1.0f / 60.0f);
    for (int tick = 0; tick < ROW_TICKS; tick++) purr_world_tick(&now);
    purr_world_copy(&before, &now);
    purr_world_tick(&now);
    const uint64_t now_hash = purr_world_hash(&now), before_hash = purr_world_hash(&before);

    frame(&before, 0.5f);
    const Seen *s = &local.Seen;
    PURR_CHECK(s->early == 1 && s->rows == 0 && s->x == 0.0f); // Shut: it returned first
    PURR_CHECK(s->live == 3);                                   // Another view's rows, through a helper
    PURR_CHECK(s->steps == ROW_TICKS && s->eachX == 1.25f);     // Halfway from 1 to 1.5

    local.Gate.open = true;
    frame(&before, 0.5f);
    // Each live one halfway between its last two ticks: 1.25, 5.75 and 10.25; the others at 1, 3 and 5
    PURR_CHECK(s->early == 2 && s->rows == FATS && s->x == 26.25f);
    PURR_CHECK(s->live == 3 && s->steps == ROW_TICKS && s->eachX == 1.25f);

    frame(NULL, 1.0f); // No tick before: the latest as it is
    PURR_CHECK(s->early == 3 && s->rows == FATS && s->x == 15.0f + 4.5f * (float)ROW_TICKS && s->eachX == 1.5f);
    PURR_CHECK(purr_world_hash(&now) == now_hash && purr_world_hash(&before) == before_hash);

    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&now);
}
