// What a client doesn't predict (settings { predictionRange }) as its view packet and its compiled views have it
// (platform/tests/embed_far.purr): the confirmed world the frame presents, whole, a list's component and one with nothing
// to blend like any other. The predicted world keeps those entities up to a quarter of a second older, which is what was
// drawn: they stood still and then jumped.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr_test.h"

#define FAR 240 // Walkers, none of them near a player before RUN_FROM
#define RUN_FROM 300u
#define RUN_TO 360u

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

typedef struct section {
    const uint8_t *rows, *values;
    uint32_t count, stride;
} section;

static section section_of(const purr_packet *p, const uint32_t kind, const char *name)
{
    const int32_t type = name ? type_named(name) : 0;
    uint32_t at = PURR_PACKET_HEADER + u32_at(p->bytes, 36) * PURR_PACKET_ENTITY;
    for (uint32_t s = 0; s < u32_at(p->bytes, 40); s++) {
        at = (at + 7u) & ~7u;
        const uint32_t count = u32_at(p->bytes, at + 8), rows = name ? (count * 4u + 7u) & ~7u : 0u;
        if (u32_at(p->bytes, at) == kind && (!name || (int32_t)u32_at(p->bytes, at + 4) == type)) {
            const uint8_t *const body = p->bytes + at + PURR_PACKET_SECTION;
            return (section){body, body + rows, count, u32_at(p->bytes, at + 12)};
        }
        at += PURR_PACKET_SECTION + u32_at(p->bytes, at + 16);
    }
    return (section){0};
}

// What entry `handle` of the packet's STRINGS holds
static const uint8_t *held(const purr_packet *p, const uint32_t handle, uint32_t *size)
{
    const section s = section_of(p, PURR_PACKET_STRINGS, NULL);
    *size = 0;
    if (!handle || handle > s.count) return NULL;
    uint32_t entry[2];
    memcpy(entry, s.values + (handle - 1u) * 8u, sizeof entry);
    *size = entry[1];
    return s.values + s.count * 8u + entry[0];
}

// The entity at a row of one packet, found in another's section: its value there, or NULL
static const uint8_t *same_entity(const purr_packet *p, const uint32_t place, const purr_packet *in, const section *s)
{
    const uint8_t *const key = p->bytes + PURR_PACKET_HEADER + place * PURR_PACKET_ENTITY;
    for (uint32_t k = 0; k < s->count; k++) {
        const uint32_t at = u32_at(s->rows, k * 4u);
        if (memcmp(in->bytes + PURR_PACKET_HEADER + at * PURR_PACKET_ENTITY, key, 16u) == 0) return s->values + (size_t)k * s->stride;
    }
    return NULL;
}

// Whether two packets of the same worlds are the same but for the stamps
static bool same_packet(const purr_packet *a, const purr_packet *b)
{
    if (a->size != b->size || memcmp(a->bytes, b->bytes, 44u) != 0) return false;
    uint32_t at = PURR_PACKET_HEADER + u32_at(a->bytes, 36) * PURR_PACKET_ENTITY;
    if (memcmp(a->bytes + PURR_PACKET_HEADER, b->bytes + PURR_PACKET_HEADER, at - PURR_PACKET_HEADER) != 0) return false;
    for (uint32_t s = 0; s < u32_at(a->bytes, 40); s++) {
        at = (at + 7u) & ~7u;
        const uint32_t size = u32_at(a->bytes, at + 16);
        if (memcmp(a->bytes + at, b->bytes + at, 20u) != 0
            || memcmp(a->bytes + at + PURR_PACKET_SECTION, b->bytes + at + PURR_PACKET_SECTION, size) != 0) {
            printf("section %u, kind %u, type %s\n", (unsigned)s, (unsigned)u32_at(a->bytes, at),
                   purr_game_layout.types[u32_at(a->bytes, at + 4)].name);
            return false;
        }
        at += PURR_PACKET_SECTION + size;
    }
    return true;
}

static void sample(void *user, const uint32_t tick, void *input)
{
    Controls *c = input;
    *c = (Controls){0};
    if (user && tick >= RUN_FROM && tick < RUN_TO) c->move = purr_f2(1.6f, 0.0f);
}

typedef struct counts {
    int frames, stale; // ...and those whose predicted world had an older value than is drawn
    int marked, level; // ...and frames with no tick past the last one confirmed
} counts;

// The frame's rows of what's far against the confirmed world's packet
static bool far_rows_confirmed(const purr_packet *frame, const purr_packet *confirmed, counts *n)
{
    const section body = section_of(frame, PURR_PACKET_COMPONENT, "Body"), body_c = section_of(confirmed, PURR_PACKET_COMPONENT, "Body");
    const section counter = section_of(frame, PURR_PACKET_COMPONENT, "Counter"), counter_c = section_of(confirmed, PURR_PACKET_COMPONENT, "Counter");
    const section pack = section_of(frame, PURR_PACKET_COMPONENT, "Pack"), pack_c = section_of(confirmed, PURR_PACKET_COMPONENT, "Pack");
    const section marked = section_of(frame, PURR_PACKET_COMPONENT, "Marked"), marked_c = section_of(confirmed, PURR_PACKET_COMPONENT, "Marked");
    if (counter.count != FAR || pack.count != FAR || marked.count != marked_c.count || body.count != body_c.count) return false;
    for (uint32_t k = 0; k < counter.count; k++) {
        const uint32_t place = u32_at(counter.rows, k * 4u);
        const uint8_t *const wanted = same_entity(frame, place, confirmed, &counter_c);
        if (!wanted || memcmp(wanted, counter.values + (size_t)k * counter.stride, counter.stride) != 0) return false;
    }
    for (uint32_t k = 0; k < pack.count; k++) {
        Pack is, was;
        const uint8_t *const wanted = same_entity(frame, u32_at(pack.rows, k * 4u), confirmed, &pack_c);
        if (!wanted) return false;
        memcpy(&is, pack.values + (size_t)k * sizeof is, sizeof is);
        memcpy(&was, wanted, sizeof was);
        uint32_t a_size, b_size;
        const uint8_t *a = held(frame, is.items.at, &a_size), *b = held(confirmed, was.items.at, &b_size);
        if (is.ticks != was.ticks || is.level != was.level || a_size != 8u || b_size != 8u || memcmp(a, b, 8u) != 0) return false;
        a = held(frame, is.label.at, &a_size);
        b = held(confirmed, was.label.at, &b_size);
        if (a_size < 6u || a_size != b_size || memcmp(a, b, a_size) != 0) return false;
    }
    for (uint32_t k = 0; k < body.count; k++) {
        Body is, was;
        memcpy(&is, body.values + (size_t)k * sizeof is, sizeof is);
        if (is.position.x < 90.0f) continue; // A player's
        const uint8_t *const wanted = same_entity(frame, u32_at(body.rows, k * 4u), confirmed, &body_c);
        if (!wanted) return false;
        memcpy(&was, wanted, sizeof was);
        if (memcmp(&is, &was, sizeof is) != 0) return false;
    }
    for (uint32_t k = 0; k < marked.count; k++) {
        const uint8_t *const wanted = same_entity(frame, u32_at(marked.rows, k * 4u), confirmed, &marked_c);
        if (!wanted) return false;
        if (memcmp(wanted, marked.values + (size_t)k * marked.stride, marked.stride) != 0) return false;
        n->marked++;
    }
    return true;
}

static int32_t ticks_of(const purr_packet *p, const int32_t id)
{
    const section s = section_of(p, PURR_PACKET_COMPONENT, "Counter");
    for (uint32_t k = 0; k < s.count; k++) {
        Counter c;
        memcpy(&c, s.values + (size_t)k * sizeof c, sizeof c);
        if (c.id == id) return c.ticks;
    }
    return -1;
}

static void write_packet(purr_packet *p, const purr_view_worlds *v, const purr_local *local, const bool far)
{
    p->unheard = true;
    p->far_world = far ? v->verified : NULL;
    p->far_previous = far ? v->verified_previous : NULL;
    p->far_alpha = far ? v->verified_alpha : 1.0f;
    purr_game_embed.view(v->current, v->previous, v->alpha, local, 0u, p);
}

static void play(const purr_net_conditions conditions, const uint32_t lead, counts *out)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, conditions);
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    static int moves;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .user = &moves, .lead = lead, .lead_frame = lead < 2u}, now);
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_packet kept = {0}, confirmed = {0}, plain = {0};
    counts n = {0};
    bool odd = false;
    while (now < 9.0) {
        now += (odd = !odd) ? 0.006 : 0.009;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_view_worlds v = purr_client_view(client);
        if (!v.current || !v.previous || !v.verified || !v.verified_previous) continue;
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &local, &views);
        purr_client_mark_presented(client);

        write_packet(&kept, &v, &local, true);
        purr_packet fresh = {0};
        write_packet(&fresh, &v, &local, true);
        PURR_REQUIRE(same_packet(&kept, &fresh)); // What it kept of the last one is what it would have written
        purr_packet_free(&fresh);
        const purr_view_worlds known = {.current = v.verified, .previous = v.verified_previous, .alpha = v.verified_alpha};
        write_packet(&confirmed, &known, &local, false);
        const uint32_t tick = u32_at(confirmed.bytes, 24);
        if (tick < 60u || tick >= RUN_FROM - 5u) continue; // Then some of them are near
        write_packet(&plain, &v, &local, false);
        const purr_client_status s = purr_client_status_of(client);
        n.level += s.predicted_tick == s.verified_tick;
        PURR_CHECK(far_rows_confirmed(&kept, &confirmed, &n));
        const int32_t ticks = ticks_of(&confirmed, 7);
        PURR_CHECK(local.Drawn.counter == ticks && local.Drawn.pack == ticks && local.Drawn.asked == ticks);
        PURR_CHECK(local.Drawn.second == 14 && local.Drawn.askedSecond == 14 && local.Drawn.label == 6);
        PURR_CHECK(fabsf(local.Drawn.level - ((float)(ticks - 1) + v.verified_alpha) * 0.5f) < 0.001f);
        n.frames++;
        if (ticks_of(&plain, 7) < ticks) n.stale++;
    }
    printf("%d frames, %d with an older one predicted, %d with none predicted, %d marked\n", n.frames, n.stale, n.level, n.marked);
    PURR_CHECK(n.frames > 200);
    PURR_CHECK(n.marked > 0);
    purr_packet_free(&kept);
    purr_packet_free(&confirmed);
    purr_packet_free(&plain);
    purr_local_free(&local);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    *out = n;
}

PURR_TEST(embed_far_rows_are_the_confirmed_worlds)
{
    counts n = {0};
    play((purr_net_conditions){.latency = 0.1, .jitter = 0.02, .loss = 0.02}, 2u, &n);
    PURR_CHECK(n.stale > n.frames / 4); // What was drawn before, and what this is for
}

// A client less than a tick ahead has frames with no tick predicted, whose world is the confirmed one: what's far is drawn
// from the same moment in them as in the others, not from that world's own
PURR_TEST(embed_far_rows_stay_the_confirmed_worlds_at_a_low_ping)
{
    counts n = {0};
    play((purr_net_conditions){0}, 1u, &n);
    PURR_CHECK(n.level > n.frames / 50 && n.level < n.frames / 2); // One now and then, between the others
}
