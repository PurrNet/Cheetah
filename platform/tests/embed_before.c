// What a frame's view packet takes as each value a tick ago (platform/tests/embed_before.purr): a walker that walked
// is seen between its two ticks' places, by the frame's alpha, whether its value a tick ago was read from the same row
// of the tick before's table or looked for; one that was spawned or jumped that tick is seen where it is; and nothing
// is seen between its place and that of an entity whose row or slot it took.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr_test.h"

static char program[] = "embed";

#define WALKERS 3000u

static uint32_t u32_at(const uint8_t *p, const uint32_t at)
{
    uint32_t v;
    memcpy(&v, p + at, sizeof v);
    return v;
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

// The packet's section of component `type`: its values and how many, or NULL
static const uint8_t *section_values(const uint8_t *p, const uint32_t size, const int32_t type, uint32_t *count)
{
    const uint32_t entities = u32_at(p, 36), sections = u32_at(p, 40);
    uint32_t at = PURR_PACKET_HEADER + entities * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < sections; s++) {
        at = (at + 7u) & ~7u;
        if (at + PURR_PACKET_SECTION > size) return NULL;
        if (u32_at(p, at) == PURR_PACKET_COMPONENT && (int32_t)u32_at(p, at + 4) == type) {
            *count = u32_at(p, at + 8);
            return p + at + PURR_PACKET_SECTION + ((*count * 4u + 7u) & ~7u);
        }
        at += PURR_PACKET_SECTION + u32_at(p, at + 16);
    }
    return NULL;
}

typedef struct seen {
    uint32_t between, came, jumped, tagged; // Rows seen: between two ticks, as spawned, as jumped, of the other kind
} seen;

// Whether every walker of the packet is where a view would see it
static bool packet_right(const uint8_t *p, const uint32_t size, seen *s)
{
    float alpha;
    memcpy(&alpha, p + 32, sizeof alpha);
    const bool middle = alpha > 0.05f && alpha < 0.95f;
    uint32_t count = 0, tagged = 0;
    const uint8_t *values = section_values(p, size, type_named("Walker"), &count);
    if (!values || count != WALKERS || !(alpha >= 0.0f && alpha <= 1.0f)) return false;
    if (!section_values(p, size, type_named("Tagged"), &tagged) || tagged > 1u) return false;
    s->tagged += middle ? tagged : 0u;
    static uint8_t had[20000];
    memset(had, 0, sizeof had);
    for (uint32_t k = 0; k < count; k++) {
        Walker walker;
        memcpy(&walker, values + (size_t)k * sizeof walker, sizeof walker);
        if (walker.id < 0 || walker.id >= 20000 || had[walker.id]) return false;
        had[walker.id] = 1;
        const bool jumped = walker.jumped >= 0;
        const float x = (float)(walker.id % 10000) + (jumped ? 5000.0f : 0.0f);
        // Where it is, the tick it came or jumped; else between where it was and where it is
        const bool as_is = walker.steps == 0 || walker.jumped == walker.steps;
        const float y = as_is ? (float)walker.steps : (float)(walker.steps - 1) + alpha;
        if (walker.position.x != x || fabsf(walker.position.y - y) > 0.0001f) {
            printf("walker %d at step %d (jumped at %d), alpha %g: seen at %g, %g and not %g, %g\n", (int)walker.id, (int)walker.steps,
                   (int)walker.jumped, (double)alpha, (double)walker.position.x, (double)walker.position.y, (double)x, (double)y);
            return false;
        }
        if (!middle) continue;
        if (walker.steps == 0) s->came++;
        else if (as_is) s->jumped++;
        else s->between++;
    }
    return true;
}

PURR_TEST(embed_view_values_a_tick_ago)
{
    char *argv[] = {program, (char *)"--start"};
    purr_embed *e = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
    PURR_REQUIRE(e != NULL);
    seen s = {0};
    uint32_t size = 0, packets = 0;
    // Frames shorter than a tick, of a length that isn't a part of one: each tick is seen at several alphas
    for (int i = 0; i < 400; i++) {
        purr_embed_frame(e, 1.0f / 173.0f, NULL, 800.0f, 600.0f);
        const uint8_t *p = purr_embed_view(e, &size);
        PURR_REQUIRE(p != NULL && size >= PURR_PACKET_HEADER);
        const uint32_t tick = u32_at(p, 24);
        if (tick < 3u) continue; // (Its first ticks have no tick before them)
        if (tick > 50u) break;
        PURR_REQUIRE(packet_right(p, size, &s));
        packets++;
    }
    // Each case was seen between two ticks, where a wrong value a tick ago would show
    PURR_CHECK(packets > 100u);
    PURR_CHECK(s.between > 100u * WALKERS);
    PURR_CHECK(s.came >= 10u);  // Ten came, each seen in the frames of its tick
    PURR_CHECK(s.jumped >= 2u); // Two jumped
    PURR_CHECK(s.tagged >= 10u);
    purr_embed_destroy(e);
}
