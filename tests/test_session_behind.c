// A player that fell further behind than the host keeps ticks for, as one whose machine reads the network more slowly
// than it arrives, is back in the match once it reads everything again. The matches run on a clock of their own.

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

// What arrives waits here while its machine reads too slowly: `slow` datagrams a second, or all there are at 0
enum { LINE = 1 << 14, LONGEST = 1400 };
typedef struct Datagram {
    purr_address from;
    uint32_t size;
    uint8_t data[LONGEST];
} Datagram;
typedef struct Line {
    purr_transport on;
    Datagram *waiting;
    uint32_t put, taken;
    double slow, allowed;
} Line;

static void line_send(void *self, purr_address to, const void *data, uint32_t size)
{
    Line *l = self;
    l->on.send(l->on.self, to, data, size);
}
static uint32_t line_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    Line *l = self;
    for (;;) {
        Datagram *d = &l->waiting[l->put % LINE];
        if (l->put - l->taken == LINE || !(d->size = l->on.receive(l->on.self, &d->from, d->data, LONGEST))) break;
        l->put++;
    }
    if (l->put == l->taken || (l->slow > 0.0 && l->allowed < 1.0)) return 0;
    const Datagram *d = &l->waiting[l->taken++ % LINE];
    if (l->slow > 0.0) l->allowed -= 1.0;
    if (d->size > capacity) return 0;
    *from = d->from;
    memcpy(data, d->data, d->size);
    return d->size;
}
static void line_close(void *self)
{
    Line *l = self;
    l->on.close(l->on.self);
}

// How many ticks the player is behind the host 3 seconds after a time of `seconds` in which it read `slow` datagrams a
// second, where the host sends 60. `most`: the most it was behind.
static uint32_t play(double slow, double seconds, uint32_t *most)
{
    uint32_t ones[2] = {1, 1000};
    purr_loopback *net = purr_loopback_create(1);
    purr_loopback_set_conditions(net, (purr_net_conditions){0.05, 0.01, 0.0});
    Line line = {.on = purr_loopback_endpoint(net, 2), .waiting = calloc(LINE, sizeof(Datagram))};
    if (!line.waiting) abort();
    const purr_transport near = purr_loopback_endpoint(net, 1),
                         far = {.self = &line, .send = line_send, .receive = line_receive, .close = line_close};
    purr_session *s[2];
    for (int i = 0; i < 2; i++)
        s[i] = purr_session_create(&(purr_session_desc){.game = &game, .sample = sample, .user = &ones[i]});
    double now = 1;
    purr_loopback_set_time(net, now);
    purr_session_start(s[0], NULL, now);
    for (int i = 0; i < 8 && purr_session_waiting(s[0]); i++) purr_session_update(s[0], now);
    if (!purr_session_open(s[0], near)) abort();
    purr_session_join(s[1], far, purr_loopback_address(1), now);
    uint32_t behind = 0;
    *most = 0;
    for (; now < 9 + seconds; now += 1.0 / 60) {
        purr_loopback_set_time(net, now);
        const bool is_slow = now >= 6 && now < 6 + seconds;
        line.slow = is_slow ? slow : 0.0;
        line.allowed = is_slow ? line.allowed + slow / 60 : 0.0;
        for (int i = 0; i < 2; i++) purr_session_update(s[i], now);
        const World *host = purr_session_server_world(s[0]), *player = purr_session_confirmed_world(s[1]);
        behind = host && player && host->tick > player->tick ? host->tick - player->tick : 0;
        if (now > 6 && behind > *most) *most = behind;
    }
    purr_session_destroy(s[1]), purr_session_destroy(s[0]);
    purr_loopback_destroy(net);
    free(line.waiting);
    return behind;
}

PURR_TEST(session_far_behind_comes_back)
{
    for (uint32_t i = 0; i < 12; i++) {
        uint32_t most;
        const uint32_t behind = play(30.0 + 2.0 * i, 12.0 + 3.0 * (i % 4), &most);
        PURR_CHECK(most > 120);
        PURR_CHECK(behind < 30);
    }
}
