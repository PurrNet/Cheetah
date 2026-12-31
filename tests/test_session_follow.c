// What a recorder is told of a match another machine runs (purr_session_recorder.verified): each world is the one of
// the tick it's told for, whichever machine stood still and for how long. The matches run on a clock of their own.

#include <stdlib.h>
#include <string.h>
#include "purr/net.h"
#include "purr/session.h"
#include "purr_test.h"

typedef struct World {
    uint32_t tick, players;
    int32_t input[4];
    uint64_t sum;
} World;

static void start(void *w, float dt, const void *s, uint32_t seed)
{
    (void)dt, (void)s, (void)seed, memset(w, 0, sizeof(World));
}
static void tick(void *world, const purr_jobs *jobs)
{
    World *w = world;
    (void)jobs;
    for (int i = 0; i < 4; i++) w->sum = w->sum * 31 + (uint32_t)w->input[i];
    w->tick++;
}
static void copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(World));
}
static uint64_t hash(const void *w)
{
    return purr_hash(w, sizeof(World));
}
static uint8_t *pack(const void *w, const void *base, const uint8_t *need, uint32_t need_size, bool assets,
                     uint32_t *size)
{
    (void)base, (void)need, (void)need_size, (void)assets;
    uint8_t *to = malloc(*size = sizeof(World));
    if (to) memcpy(to, w, sizeof(World));
    return to;
}
static bool unpack(void *w, const void *base, const uint8_t *from, uint32_t size)
{
    (void)base;
    if (size != sizeof(World)) return false;
    memcpy(w, from, size);
    return true;
}
static void joined(void *w, purr_player_id p)
{
    (void)p, ((World *)w)->players++;
}
static void left(void *w, purr_player_id p)
{
    (void)p, ((World *)w)->players--;
}
static void set_input(void *w, purr_player_id p, const void *in)
{
    memcpy(&((World *)w)->input[purr_player_index(p) & 3], in, 4);
}
static void set_server_input(void *w, const void *in)
{
    (void)w, (void)in;
}
static uint32_t write_input(const void *in, uint8_t *to, uint32_t room)
{
    return room < 4 ? 0 : (memcpy(to, in, 4), 4);
}
static bool read_input(const uint8_t *from, uint32_t size, void *in)
{
    return size == 4 && memcpy(in, from, 4);
}
static void sample(void *user, uint32_t t, void *in)
{
    const uint32_t v = t / 3 * 7 + *(const uint32_t *)user;
    memcpy(in, &v, 4);
}

static const purr_game game = {.hash = 1,
                               .world_size = sizeof(World),
                               .input_size = 4,
                               .max_input_bytes = 4,
                               .start = start,
                               .tick = tick,
                               .copy_world = copy,
                               .hash_world = hash,
                               .pack_delta = pack,
                               .unpack_delta = unpack,
                               .player_joined = joined,
                               .player_left = left,
                               .set_input = set_input,
                               .set_server_input = set_server_input,
                               .write_input = write_input,
                               .read_input = read_input,
                               .prediction = PURR_PREDICTION_ROLLBACK,
                               .tick_rate = 60,
                               .max_players = 4};

typedef struct Told {
    uint32_t count, wrong, back, last; // Of the ticks it's told of, those with another's world, and those not after the one before
} Told;
static void verified(void *user, uint32_t t, const void *world, const purr_event_log *heard)
{
    Told *told = user;
    const World *w = world;
    (void)heard;
    told->wrong += w->tick != t;
    told->back += told->count && t <= told->last;
    told->last = t;
    told->count++;
}

static uint32_t next(uint32_t *s)
{
    return *s ^= *s << 13, *s ^= *s >> 17, *s ^= *s << 5;
}

static Told play(uint32_t match)
{
    uint32_t seed = match * 2654435761u + 1, ones[2] = {1, 1000};
    Told told = {0};
    purr_loopback *net = purr_loopback_create(match + 1);
    purr_transport near = purr_loopback_endpoint(net, 1), far;
    const purr_net_conditions c = {0.01 * (next(&seed) % 12), 0.01 * (next(&seed) % 3), 0.01 * (next(&seed) % 6)};
    if (!purr_net_conditioned(purr_loopback_endpoint(net, 2), c, match, NULL, NULL, &far)) abort();
    purr_session *s[2];
    for (int i = 0; i < 2; i++)
        s[i] = purr_session_create(&(purr_session_desc){.game = &game, .sample = sample, .user = &ones[i]});
    const purr_session_recorder r = {.user = &told, .verified = verified};
    purr_session_record(s[1], &r);
    double now = 1, still[2] = {0, 0}, next_stall = 2;
    purr_loopback_set_time(net, now);
    purr_session_start(s[0], NULL, now);
    for (int i = 0; i < 8 && purr_session_waiting(s[0]); i++) purr_session_update(s[0], now);
    if (!purr_session_open(s[0], near)) abort();
    purr_session_join(s[1], far, purr_loopback_address(1), now);
    for (const double end = now + 30; now < end; now += 1.0 / 240) {
        purr_loopback_set_time(net, now);
        if (now > next_stall) { // One of them stands still for up to 1.8 seconds
            still[next(&seed) & 1] = now + 0.02 + 0.001 * (next(&seed) % 1800);
            next_stall = now + 0.001 * (next(&seed) % 2500);
        }
        for (int i = 0; i < 2; i++)
            if (now >= still[i]) purr_session_update(s[i], now), still[i] = now + 0.004 + 0.001 * (next(&seed) % 14);
    }
    purr_session_destroy(s[1]), purr_session_destroy(s[0]);
    purr_loopback_destroy(net);
    return told;
}

PURR_TEST(session_follow_tells_each_tick_its_own_world)
{
    uint32_t count = 0, wrong = 0, back = 0;
    for (uint32_t match = 1; match <= 100; match++) {
        const Told t = play(match);
        PURR_CHECK(t.count > 0);
        count += t.count, wrong += t.wrong, back += t.back;
    }
    PURR_CHECK(count > 100000);
    PURR_CHECK(wrong == 0);
    PURR_CHECK(back == 0);
}
