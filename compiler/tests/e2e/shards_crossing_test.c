#include "game.h"
#include "purr/shard_client.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// e2e/shards_crossing.purr: a player's walker crosses the border between two regions, with a crowd that drifts across
// the same border and players whose datagrams take a while.

#define PLAYERS 4u

static purr_loopback *net;
static purr_shards *shards;
static double now;
static uint32_t looks = 4; // How often the servers look at their sockets between two frames of a player's

// A datagram on its way
typedef struct packet {
    struct packet *next;
    double due;
    purr_address at;
    uint32_t size;
    uint8_t data[];
} packet;

typedef struct way {
    packet *first, *last;
} way;

// A player's line to one server: everything takes `delay` seconds, each way
typedef struct line {
    purr_transport inner;
    double *delay;
    way up, down;
    uint64_t *bytes; // ...and what came down is counted
} line;

static void put(way *w, const purr_address at, const void *data, const uint32_t size, const double due)
{
    packet *p = malloc(sizeof *p + size);
    if (!p) abort();
    *p = (packet){NULL, due, at, size};
    memcpy(p->data, data, size);
    if (w->last) w->last->next = p;
    else w->first = p;
    w->last = p;
}

static packet *take(way *w)
{
    packet *p = w->first;
    if (!p || p->due > now + 1e-9) return NULL;
    w->first = p->next;
    if (!w->first) w->last = NULL;
    return p;
}

static void line_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    line *l = self;
    put(&l->up, to, data, size, now + *l->delay);
}

static void pump(line *l)
{
    for (packet *p; (p = take(&l->up)); free(p)) l->inner.send(l->inner.self, p->at, p->data, p->size);
    uint8_t data[PURR_NET_MTU];
    purr_address from;
    for (uint32_t n; (n = l->inner.receive(l->inner.self, &from, data, sizeof data));) {
        put(&l->down, from, data, n, now + *l->delay);
        *l->bytes += n;
    }
}

static uint32_t line_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    line *l = self;
    pump(l);
    packet *p = take(&l->down);
    if (!p) return 0;
    const uint32_t n = p->size <= capacity ? p->size : 0u;
    memcpy(data, p->data, n);
    *from = p->at;
    free(p);
    return n;
}

typedef struct machine {
    uint32_t index;
    purr_shard_client *client;
    purr_local local;
    purr_views views;
    purr_devices devices;
    double delay;
    line lines[8]; // By shard
    uint64_t bytes;
    float push, lift; // Its stick
    bool hangs;       // It runs no frames
} machine;

static machine machines[PLAYERS];

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static purr_transport line_to(machine *m, const uint32_t shard)
{
    line *l = &m->lines[shard];
    if (!l->delay) {
        *l = (line){.inner = purr_loopback_endpoint(net, 100u + 50u * m->index + shard), .delay = &m->delay, .bytes = &m->bytes};
    }
    return (purr_transport){.self = l, .send = line_send, .receive = line_receive};
}

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    if (shard >= 8u) return false;
    *transport = line_to(user, shard);
    *server = purr_loopback_address(10u + shard);
    return true;
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    const machine *const m = user;
    *(Controls *)input = (Controls){.move = {m->push, m->lift}};
}

static void correct(void *user, const purr_view_correction *correction)
{
    purr_local_correct(&((machine *)user)->local, correction);
}

static void join(const uint32_t index, const double delay)
{
    machine *m = &machines[index];
    *m = (machine){.index = index, .delay = delay};
    m->client = purr_shard_client_create(&(purr_shard_client_desc){
        .client = {.game = &purr_game_api, .transport = line_to(m, 0), .server = purr_loopback_address(10u), .sample = sample,
                   .user = m, .lead = 1, .lead_frame = true, .correct_views = correct},
        .reach = reach, .user = m}, now);
    PURR_REQUIRE(m->client != NULL);
    purr_local_init(&m->local);
}

static Screen draw(machine *m)
{
    purr_view_worlds more[PURR_SESSION_VIEWS];
    uint32_t ids[PURR_SESSION_VIEWS];
    const uint32_t n = purr_shard_client_views(m->client, more, ids, PURR_SESSION_VIEWS);
    purr_frame_shards(more, n);
    const purr_view_worlds home = purr_client_view(purr_shard_client_home(m->client));
    purr_views_begin(&m->views, &m->devices);
    purr_frame(home.current, home.previous, home.alpha, home.verified, home.verified_previous, home.verified_alpha,
               &m->local, &m->views);
    purr_client_mark_presented(purr_shard_client_home(m->client));
    purr_shard_client_mark_presented(m->client);
    return m->local.Screen;
}

// One frame of every player's
static void frame(void)
{
    for (uint32_t k = 0; k < looks; k++) {
        now += 1.0 / 60.0 / looks;
        purr_loopback_set_time(net, now);
        for (uint32_t i = 0; i < PLAYERS; i++) {
            for (uint32_t s = 0; machines[i].client && s < 8u; s++) {
                if (machines[i].lines[s].delay) pump(&machines[i].lines[s]);
            }
        }
        purr_shards_update(shards, now);
    }
    for (uint32_t i = 0; i < PLAYERS; i++) {
        machine *m = &machines[i];
        if (!m->client || m->hangs) continue;
        purr_local_age_views(&m->local, 1.0f / 60.0f, purr_client_ease_seconds(purr_shard_client_home(m->client)));
        purr_shard_client_update(m->client, now);
    }
}

static void open_world(const int crowd, const uint32_t regions, const uint32_t rows)
{
    now = 0;
    net = purr_loopback_create(7);
    shards = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-16, -16, 0}, {16, 16, 0}}, .split = {regions, rows, 1}, .transports = transports}, now);
    PURR_REQUIRE(shards != NULL);
    ((purr_world *)(uintptr_t)purr_shards_world(shards, 0))->Crowd.wanted = crowd;
}

static void close_world(void)
{
    for (uint32_t i = 0; i < PLAYERS; i++) {
        machine *m = &machines[i];
        if (!m->client) continue;
        purr_shard_client_destroy(m->client);
        purr_local_free(&m->local);
        for (uint32_t s = 0; s < 8u; s++) {
            for (packet *p, *q = m->lines[s].up.first; (p = q); free(p)) q = p->next;
            for (packet *p, *q = m->lines[s].down.first; (p = q); free(p)) q = p->next;
        }
        *m = (machine){0};
    }
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

// A player's walker, or for no player the barge, on whichever server has it: false while none does
static bool owned(const int player, float *x)
{
    int count = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        for (uint32_t index = 0; index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || purr_has_purr_ghost(w, e)) continue;
            if (player < 0 && purr_has_Barge(w, e)) *x = purr_get_Barge(w, e).position.x;
            else if (player >= 0 && purr_has_Walker(w, e) && purr_get_Walker(w, e).player.id == purr_player_from_index(player).id)
                *x = purr_get_Walker(w, e).position.x;
            else continue;
            count++;
        }
    }
    PURR_CHECK(count <= 1); // Never two servers' at once
    return count == 1;
}

// How long something stood still that should be moving, in frames
typedef struct stood {
    float last;
    int now, most;
    float where;
} stood;

static void watch(stood *s, const float x)
{
    if (fabsf(x - s->last) < 0.01f) {
        if (++s->now > s->most) {
            s->most = s->now;
            s->where = x;
        }
    } else s->now = 0;
    s->last = x;
}

// A player's machine runs every tick a moment after its server, none found otherwise there and no world sent again
static bool keeps_up(const machine *m)
{
    for (uint32_t s = 0; s < 8u; s++) {
        const purr_client *client = purr_shard_client_session(m->client, s);
        if (!client) continue;
        const purr_client_status status = purr_client_status_of(client);
        if (status.resyncs || status.world_resends || status.server_tick - status.verified_tick > 3u) {
            printf("shard %u: %u resyncs, %u worlds sent again, %u ticks behind\n", s, status.resyncs, status.world_resends,
                   status.server_tick - status.verified_tick);
            return false;
        }
    }
    return true;
}

typedef struct crossing {
    stood server, screen;
    int frames;      // Until its walker was across, on its server
    double bytes;    // Down to the player, a second of the crossing
    bool kept_up;
} crossing;

// The first player's walker from x = 5 to -8, with `crowd` drifters
static crossing cross(const int crowd, const uint32_t regions, const double delay)
{
    open_world(crowd, regions, 1);
    join(0, delay);
    float x = 0;
    int waited = 0;
    while (waited < 60 * 60 && !(purr_client_status_of(purr_shard_client_home(machines[0].client)).state == PURR_SESSION_CONNECTED
                                 && owned(0, &x) && draw(&machines[0]).drawn == 1)) {
        frame();
        waited++;
    }
    for (int i = 0; i < 60; i++) {
        frame();
        draw(&machines[0]);
    }
    crossing c = {0};
    machines[0].push = -1.0f;
    const uint64_t bytes = machines[0].bytes;
    c.server.last = c.screen.last = 5.0f;
    int sampled = 0;
    for (; c.frames < 60 * 60 && x > -8.0f; c.frames++) {
        frame();
        (void)owned(0, &x);
        const Screen seen = draw(&machines[0]);
        if (x < 4.5f) watch(&c.server, x);
        if (seen.a < 4.0f) watch(&c.screen, seen.a);
        sampled++;
    }
    c.bytes = (double)(machines[0].bytes - bytes) * 60.0 / sampled;
    c.kept_up = keeps_up(&machines[0]);
    close_world();
    return c;
}

// What's in reach of the border goes to the other region every tick, more than a datagram's worth where there's a crowd.
// It's with the tick that applies it, so a walker that goes across waits for no one's round trip, nor does anything else.
PURR_TEST(shards_a_crowd_at_the_border_holds_no_walker_up)
{
    static const double delays[] = {0.0, 0.02, 0.04, 0.08};
    for (uint32_t i = 0; i < 9u; i++) {
        const int crowd = i < 4u ? 0 : i < 8u ? 200 : 900;
        looks = i < 8u ? 4u : 1u;
        const crossing c = cross(crowd, 2, delays[i % 4u]);
        PURR_CHECK(c.server.most <= 2);
        PURR_CHECK(c.screen.most <= 1);
        PURR_CHECK(c.frames <= 190);
        PURR_CHECK(c.kept_up);
        if (c.server.most > 2 || c.screen.most > 1) {
            printf("%d drifters, %.0f ms: stood still %d frames at x = %.2f, and on the screen %d at %.2f\n", crowd,
                   delays[i % 4u] * 1000.0, c.server.most, c.server.where, c.screen.most, c.screen.where);
        }
    }
    looks = 4;
}

#define PLAY 170 // Frames: then the first player is out of reach of the region the others are in

// What the first player's screen shows of a play: their walker goes left, and the second's until its frame `turn`, when it
// goes back. False where it shows one of them twice or not at all, or anything went wrong
static bool play(const uint32_t regions, const double delay, const int turn, Screen seen[PLAY])
{
    open_world(0, regions, 1);
    ((purr_world *)(uintptr_t)purr_shards_world(shards, 0))->Crowd.posts = true;
    join(0, delay);
    for (int i = 0; i < 60; i++) frame();
    join(1, delay);
    for (int i = 0; i < 240; i++) {
        frame();
        draw(&machines[0]);
        draw(&machines[1]);
    }
    bool good = true;
    for (int i = 0; i < PLAY; i++) {
        machines[0].push = -1.0f;
        machines[1].push = i < turn ? -1.0f : 1.0f;
        frame();
        seen[i] = draw(&machines[0]);
        draw(&machines[1]);
        good = good && seen[i].drawn == 11 && seen[i].posts == 1;
    }
    good = good && keeps_up(&machines[0]) && keeps_up(&machines[1]);
    close_world();
    return good;
}

// Between two regions the screen shows what it shows in one. A walker goes across as this machine predicts it, and is
// drawn from the region it's in from then on. So does another player's, which can have turned round just before, as this
// machine learns a round trip later: that comes right as any other wrong guess. And what a region lends another, for a tick
// of code there, goes on moving.
PURR_TEST(shards_a_border_shows_on_no_screen)
{
    static const double delays[] = {0.0, 0.02, 0.04, 0.08};
    static const int turns[] = {88, 93, 98, 142}; // The second's walker is at the border at about frame 96
    for (uint32_t i = 0; i < 4u; i++) {
        for (uint32_t t = 0; t < 4u; t++) {
            static Screen one[PLAY], two[PLAY];
            PURR_CHECK(play(1, delays[i], turns[t], one));
            PURR_CHECK(play(2, delays[i], turns[t], two));
            float most[3] = {0};
            int at[3] = {0};
            for (int f = 0; f < PLAY; f++) {
                const float off[3] = {fabsf(one[f].a - two[f].a), fabsf(one[f].b - two[f].b), fabsf(one[f].post - two[f].post)};
                for (int k = 0; k < 3; k++) {
                    if (off[k] <= most[k]) continue;
                    most[k] = off[k];
                    at[k] = f;
                }
            }
            // A tick's way, 0.07, is what the two plays' clocks can be apart
            const bool same = most[0] < 0.1f && most[1] < 0.1f && most[2] < 0.1f;
            PURR_CHECK(same);
            PURR_CHECK(two[PLAY - 1].pushed > one[0].pushed);
            if (!same) {
                printf("%.0f ms, back at %d: their own is %.2f off at frame %d, the other's %.2f at %d, the post %.2f at %d\n",
                       delays[i] * 1000.0, turns[t], most[0], at[0], most[1], at[1], most[2], at[2]);
            }
        }
    }
}

// Where four regions meet, the second player's walker goes left. Two units into the region there it's that one's, but
// `before` frames short of it, it turns down into the last of the four. The first player's machine guesses that it goes on,
// until it hears of the turn. It hangs for some frames `after` the turn, and then hears in one go that the walker left and
// was taken. Gives in how many frames of a second after that its screen has the walker twice, or nowhere, or elsewhere
static int turns_at_the_corner(const double delay, const int before, const int after)
{
    open_world(0, 2, 2);
    join(0, delay);
    for (int i = 0; i < 60; i++) frame();
    join(1, delay);
    for (int i = 0; i < 120; i++) frame();
    machine *const me = &machines[0], *const other = &machines[1];
    float x = 5.0f;
    for (int i = 0; i < 300 && x > 1.0f; i++) {
        other->push = -1.0f;
        other->lift = i == 0 ? 1.0f : 0.0f; // Just above the border
        frame();
        (void)owned(1, &x);
    }
    other->push = 0.0f;
    for (int i = 0; i < 30; i++) frame();
    (void)owned(1, &x);
    const int turn = (int)((x + 2.0f) / (4.4f / 60.0f)) - before;
    for (int i = 0; i < turn + 40; i++) {
        other->push = -1.0f;
        other->lift = i < turn ? 0.0f : -1.0f;
        me->hangs = i >= turn + after && i < turn + after + 10;
        frame();
        if (!me->hangs) draw(me);
    }
    other->push = other->lift = 0.0f;
    int wrong = 0;
    for (int i = 0; i < 80; i++) {
        frame();
        const Screen seen = draw(me);
        (void)owned(1, &x);
        if (i >= 20) wrong += seen.drawn != 11 || fabsf(seen.b - x) > 0.1f; // It has heard of the stop by then
    }
    const bool good = keeps_up(me);
    close_world();
    return good ? wrong : 60;
}

// A region's message goes where its server sent it, not where a machine guessed that the one of its number would go
PURR_TEST(shards_a_walker_that_turned_at_the_corner_is_in_one_region)
{
    static const double delays[] = {0.02, 0.04, 0.08};
    for (uint32_t i = 0; i < 3u; i++) {
        for (int before = 1; before <= 2; before++) {
            for (int after = 1; after <= 11; after += 2) {
                const int wrong = turns_at_the_corner(delays[i], before, after);
                PURR_CHECK(wrong == 0);
                if (wrong) printf("%.0f ms, turned %d frames before, hung %d after: wrong in %d of 60 frames\n", delays[i] * 1000.0, before, after, wrong);
            }
        }
    }
}

// Frames until a player who joins after a while has a walker, beside one who only watches from `delay` seconds away
static int joins_beside(const double delay)
{
    open_world(200, 2, 1);
    join(1, delay);
    for (int i = 0; i < 240; i++) frame();
    join(0, 0.0);
    int frames = 0;
    for (float x; frames < 3600 && !owned(1, &x); frames++) frame(); // (The second to join, so the second player)
    close_world();
    return frames;
}

PURR_TEST(shards_a_player_far_away_holds_up_no_other)
{
    const int near = joins_beside(0.0), far = joins_beside(0.08);
    PURR_CHECK(near <= 15);
    PURR_CHECK(far <= near + 2);
    if (near > 15 || far > near + 2) printf("a walker after %d frames, and beside a player far away %d\n", near, far);
}

// What's too big for a tick's frame players have before its tick, but one who went silent isn't waited for until the
// match gives them up: what goes across is on no region meanwhile.
PURR_TEST(shards_a_silent_player_holds_up_no_barge)
{
    for (int silent = 0; silent < 2; silent++) {
        open_world(200, 2, 1); // What the crowd says waits behind the barge, and then goes a tick's worth at a time
        ((purr_world *)(uintptr_t)purr_shards_world(shards, 0))->Crowd.cargo = 8000;
        join(0, 0.02);
        join(1, 0.02);
        for (int i = 0; i < 60; i++) frame();
        if (silent) machines[1].delay = 1e6;
        int away = 0, most = 0;
        float x = -6.0f;
        for (int i = 0; i < 240; i++) {
            frame();
            away = owned(-1, &x) ? 0 : away + 1;
            if (away > most) most = away;
        }
        PURR_CHECK(x >= 6.0f);
        PURR_CHECK(most <= (silent ? 40 : 10));
        if (most > (silent ? 40 : 10)) printf("the barge was nowhere for %d frames%s\n", most, silent ? ", a player silent" : "");
        PURR_CHECK(keeps_up(&machines[0]));
        close_world();
    }
}

// The journal has what a tick was told as the players have it, so a world started again from it is the one that was
static struct {
    uint8_t *data[8][600];
    uint32_t size[8][600], count[8], biggest;
} journal;

static void keep_record(void *user, const uint32_t shard, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    (void)tick;
    PURR_REQUIRE(shard < 8u && journal.count[shard] < 600u);
    const uint32_t at = journal.count[shard]++;
    journal.data[shard][at] = malloc(size);
    memcpy(journal.data[shard][at], record, size);
    journal.size[shard][at] = size;
    if (size > journal.biggest) journal.biggest = size;
}

static bool give_record(void *user, const uint32_t shard, const uint32_t index, const uint8_t **record, uint32_t *size)
{
    (void)user;
    if (shard >= 8u || index >= journal.count[shard]) return false;
    *record = journal.data[shard][index];
    *size = journal.size[shard][index];
    return true;
}

PURR_TEST(shards_a_crowd_at_the_border_comes_back_from_the_journal)
{
    purr_shards_desc d = {.game = &purr_game_api, .tick_rate = 60, .world = {{-16, -16, 0}, {16, 16, 0}}, .split = {2, 1, 1},
                          .journal = keep_record};
    shards = purr_shards_create(&d, 0.0);
    PURR_REQUIRE(shards != NULL);
    ((purr_world *)(uintptr_t)purr_shards_world(shards, 0))->Crowd.wanted = 200;
    ((purr_world *)(uintptr_t)purr_shards_world(shards, 0))->Crowd.cargo = 8000;
    uint32_t size = 0;
    uint8_t *saved = purr_shards_save(shards, &size);
    PURR_REQUIRE(saved != NULL);
    for (int i = 1; i <= 240; i++) purr_shards_update(shards, i / 60.0);
    PURR_CHECK(journal.biggest > 32000u); // The barge
    uint32_t several = 0;
    for (uint32_t i = 0; i < journal.count[1]; i++) several += journal.size[1][i] > 1100u && journal.size[1][i] < 16000u;
    PURR_CHECK(several > 200u); // ...and nearly every tick more than a datagram's worth
    uint64_t was[3];
    for (uint32_t i = 0; i < 3u; i++) was[i] = purr_game_api.hash_world(purr_shards_world(shards, i));
    purr_shards_destroy(shards);
    d.journal = NULL;
    shards = purr_shards_recover(&d, saved, size, give_record, NULL, 4.0);
    PURR_CHECK(shards != NULL);
    for (uint32_t i = 0; shards && i < 3u; i++) PURR_CHECK(purr_game_api.hash_world(purr_shards_world(shards, i)) == was[i]);
    if (shards) purr_shards_destroy(shards);
    for (uint32_t s = 0; s < 8u; s++) {
        for (uint32_t i = 0; i < journal.count[s]; i++) free(journal.data[s][i]);
    }
    free(saved);
}
