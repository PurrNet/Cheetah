#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// The pieces as the game has them, in the order they were made
typedef struct piece {
    uint32_t number, hits, grams;
    int kind;
    float x;
    bool pad, weight, muted, here;
} piece;

static piece pieces[1024];
static int piece_count;

static void make_pieces(void)
{
    piece_count = 256;
    for (int i = 0; i < 256; i++) {
        pieces[i] = (piece){.number = (uint32_t)i, .kind = i * 7 % 13, .x = (float)(i * 37 % 256), .pad = i % 2 == 1,
                            .weight = i / 2 % 2 == 1, .grams = (uint32_t)i, .muted = i % 5 == 0, .here = true};
    }
}

#define EACH(p) for (piece *p = pieces; p < pieces + piece_count; p++) if (p->here)

static uint32_t of_kind(const int kind)
{
    uint32_t h = 0;
    EACH(p) if (!p->muted && p->kind == kind) h = h * 31u + p->number;
    return h;
}

static uint32_t unmuted(void)
{
    uint32_t h = 0;
    EACH(p) if (!p->muted) h = h * 31u + p->number;
    return h;
}

// Those a loop made aren't after the rest: an entity's place in the order is its identity's
static void as_the_world_orders(const purr_world *world)
{
    static piece sorted[1024];
    uint32_t count = 0;
    int n = 0;
    const purr_entity *const all = purr_entities_ordered(&world->entities, &count);
    for (uint32_t i = 0; i < count; i++) {
        if (!purr_has_Piece(world, all[i])) continue;
        const uint32_t number = (uint32_t)purr_get_Piece(world, all[i]).number;
        EACH(p) if (p->number == number) sorted[n++] = *p;
    }
    memcpy(pieces, sorted, sizeof pieces);
    int here = 0;
    EACH(p) here++;
    PURR_CHECK(n == here);
    piece_count = n;
}

PURR_TEST(loops_over_many_kinds_give_what_a_loop_over_the_pieces_does)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    make_pieces();
    purr_world_tick(&world);
    for (int tick = 1; tick < 16; tick++) {
        uint32_t order = 0, pairs = 0, near = 0, was = 0, heard = 0;
        const float x = (float)(tick * 9 % 200);
        EACH(p) {
            order = order * 31u + p->number;
            if (p->x >= x && p->x <= x + 5.0f) near = near * 31u + p->number;
            if (p->pad) was = was * 31u + p->hits - p->number;
        }
        EACH(a) if (a->number % 16u == 3u) EACH(b) {
            if (b->number > a->number) break;
            pairs = pairs * 31u + a->number * b->number;
        }
        const uint32_t kind = of_kind(tick % 13), shown = unmuted();
        EACH(p) {
            p->hits += p->number + (uint32_t)tick;
            if (p->weight && p->number % 3u == 0u) p->grams += 2u;
            if (p->weight) heard = heard * 31u + p->hits + p->grams;
        }
        purr_world_tick(&world);
        const Probe *const probe = &world.Probe;
        PURR_CHECK((uint32_t)probe->order == order);
        PURR_CHECK((uint32_t)probe->unmuted == shown && (uint32_t)probe->shown == shown);
        PURR_CHECK((uint32_t)probe->pairs == pairs);
        PURR_CHECK((uint32_t)probe->kind == kind && (uint32_t)probe->kind_plain == kind && (uint32_t)probe->heard_kind == kind);
        PURR_CHECK((uint32_t)probe->near == near && (uint32_t)probe->near_plain == near);
        PURR_CHECK((uint32_t)probe->was == was);
        PURR_CHECK((uint32_t)probe->heard == heard);
        if (tick % 13 == 5) {
            const int before = piece_count;
            for (int i = 0; i < before; i++) {
                piece *const p = &pieces[i];
                if (!p->here || !p->weight) continue;
                if (p->number % 8u == 6u) p->here = false;
                else if (p->number % 8u == 2u) p->weight = false;
                else if (p->number % 8u == 3u) p->muted = true;
                else pieces[piece_count++] = (piece){.number = p->number + 256u, .kind = p->kind, .x = p->x, .weight = true, .grams = 1u, .here = true};
            }
            as_the_world_orders(&world);
        }
    }
    purr_world_free(&world);
}

// What a tick of these loops takes, for a build to be held to another: PURR_LOOP_KINDS_TIME=1, the release build
PURR_TEST(loops_over_many_kinds_are_timed_when_asked)
{
    if (!getenv("PURR_LOOP_KINDS_TIME")) return;
    static purr_world world;
    double least = 1e9;
    for (int run = 0; run < 40; run++) {
        purr_world_init(&world, 1.0f);
        purr_world_tick(&world);
        struct timespec from, to;
        timespec_get(&from, TIME_UTC);
        for (int tick = 0; tick < 120; tick++) purr_world_tick(&world);
        timespec_get(&to, TIME_UTC);
        const double took = ((double)(to.tv_sec - from.tv_sec) * 1e9 + (double)(to.tv_nsec - from.tv_nsec)) / 120.0;
        if (took < least) least = took;
        purr_world_free(&world);
    }
    printf("loop_kinds: %.1f us a tick (the least of 40 runs of 120)\n", least / 1000.0);
}
