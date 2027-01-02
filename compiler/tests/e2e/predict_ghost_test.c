#include "game.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr_test.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void transports(void *user, uint32_t shard, purr_transport out[2])
{
    out[0] = purr_loopback_endpoint(user, 1u + shard);
}

static bool reach(void *user, uint32_t shard, uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    *transport = purr_loopback_endpoint(user, 100u + shard);
    *server = purr_loopback_address(1u + shard);
    return true;
}

static double correction;
static purr_entity walker;

static void corrected(void *user, const purr_view_correction *v)
{
    (void)user;
    if (v->reset || v->beside || !v->before || !v->after || !purr_has_Walker(v->before, walker) || !purr_has_Walker(v->after, walker)) return;
    correction += fabs(purr_get_Walker(v->before, walker).at.x - purr_get_Walker(v->after, walker).at.x);
}

// A worker starts without the caller's thread-local world.
static void worker(void *user, void (*work)(void *, uint32_t), void *context)
{
    (*(int *)user)++;
    purr_shard_use(NULL, NULL, NULL);
    work(context, 0);
}

static void check_worker(const purr_world *here)
{
    purr_world a = {0}, b = {0};
    purr_world_copy(&a, here);
    purr_world_copy(&b, here);
    int ran = 0;
    purr_world_tick_on(&a, NULL);
    purr_world_tick_on(&b, &(purr_jobs){.threads = 2, .self = &ran, .run = worker});
    PURR_CHECK(ran && purr_get_Walker(&a, walker).copies > 0);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    purr_world_free(&b);
    purr_world_free(&a);
}

#ifndef GHOST_ALL
static bool stands(const purr_world *predicted, const purr_world *confirmed)
{
    purr_world w = {0};
    purr_world_copy(&w, predicted);
    const purr_player_id player = purr_player_from_index(0);
    purr_game_api.predict_far(&w, player, NULL);
    const bool same = purr_game_api.near_same(&w, confirmed, NULL, player);
    purr_world_free(&w);
    return same;
}

// A ghost leaves the border, comes back, or crosses it. The other shard then hears the receipt.
static void check_border(const purr_world *here, const purr_world *source, purr_entity e)
{
    const purr_shard_game *api = purr_game_api.shards;
    const uint32_t from = (uint32_t)purr_get_purr_ghost(here, e).source;
    const uint32_t to = (uint32_t)here->purr_shard_state.shard - 1u;
    purr_world local = {0}, home = {0}, other = {0};
    purr_world_copy(&local, here);
    purr_writer m = {.grows = true};
    purr_write_u8(&m, PURR_SHARD_GHOSTS);
    purr_write_u32(&m, from);
    purr_write_u32(&m, 0);
    purr_write_u32(&m, 0);
    purr_write_u32(&m, 1);
    purr_write_u64(&m, e.birth);
    purr_write_u64(&m, e.lineage);
    PURR_REQUIRE(api->receive(&local, m.data, m.size));
    PURR_CHECK(!purr_has_Block(&local, e));
#if defined(GHOST_RANGE) || defined(GHOST_FILTERS)
    const bool far = purr_get_Block(here, e).at.y == 8;
#else
    const bool far = true; // Neither block belongs to this player.
#endif
    PURR_CHECK(stands(here, &local) == far);
    PURR_CHECK(stands(&local, here) == far);
    purr_world_copy(&local, here);
    purr_world_copy(&home, source);
    Block block = purr_get_Block(&home, e);
    block.at.x = -3;
    PURR_REQUIRE(purr_set_Block(&home, e, block));
    purr_world_tick(&home);
    purr_world_copy(&other, source);
    purr_world_tick(&other);
    PURR_CHECK(stands(&other, &home) == far);
    uint32_t size;
    uint8_t *bytes = api->outbox(&home, &size);
    if (far && purr_game_api.near_carry) {
        purr_world later = {0};
        purr_world_copy(&later, &other);
        PURR_CHECK(purr_game_api.near_carry(&later, &other, &home));
        uint32_t n;
        uint8_t *copied = api->outbox(&later, &n);
        PURR_CHECK(n && n == size && !memcmp(copied, bytes, size));
        PURR_CHECK(later.purr_shard_state.sent == home.purr_shard_state.sent);
        // A later handover already used that number.
        PURR_CHECK(!purr_game_api.near_carry(&later, &other, &home));
        free(copied);
        purr_world_free(&later);
    }
    purr_reader r = {bytes, size, 0, false};
    purr_shard_outgoing sent;
    bool found = false;
    while (purr_shard_next_outgoing(&r, &sent)) {
        if (sent.target != to || !purr_entity_equal(sent.entity, e)) continue;
        PURR_REQUIRE(sent.size && sent.data[0] == PURR_SHARD_ARRIVE);
        PURR_REQUIRE(api->receive(&local, sent.data, sent.size));
        PURR_CHECK(!purr_has_purr_ghost(&local, e));
        PURR_CHECK(stands(here, &local) == far);
#ifdef GHOST_RANGE
        if (far) {
            block.at.y = 0;
            PURR_REQUIRE(purr_set_Block(&local, e, block));
            PURR_CHECK(!stands(here, &local));
        }
#endif
        purr_world_copy(&local, &home);
        m.size = 0;
        purr_write_u8(&m, PURR_SHARD_ACK);
        purr_write_u32(&m, to);
        purr_write_u32(&m, 0);
        purr_write_u32(&m, sent.number);
        PURR_REQUIRE(api->receive(&local, m.data, m.size));
        PURR_CHECK(local.purr_shard_state.acked != home.purr_shard_state.acked);
        PURR_CHECK(stands(&home, &local));
        PURR_CHECK(purr_game_api.near_carry != NULL);
        if (purr_game_api.near_carry) {
            purr_world_copy(&other, &home);
            PURR_CHECK(purr_game_api.near_carry(&other, &home, &local));
            PURR_CHECK(other.purr_shard_state.acked == local.purr_shard_state.acked);
            uint32_t left;
            free(api->outbox(&other, &left));
            PURR_CHECK(!left);
            // The receipt still applies if a later tick has sent another block.
            purr_world_copy(&other, &home);
            for (uint32_t j = 0; j < purr_entity_slots_used(&other.entities); j++) {
                const purr_entity next = purr_entity_in_slot(&other.entities, j);
                if (!purr_has_Block(&other, next) || purr_has_purr_ghost(&other, next)) continue;
                Block second = purr_get_Block(&other, next);
                second.at.x = -3;
                PURR_REQUIRE(purr_set_Block(&other, next, second));
                break;
            }
            purr_world_tick(&other);
            PURR_REQUIRE(other.purr_shard_state.sent > home.purr_shard_state.sent);
            purr_world expected = {0};
            purr_world_copy(&expected, &other);
            PURR_REQUIRE(api->receive(&expected, m.data, m.size));
            PURR_CHECK(purr_game_api.near_carry(&other, &home, &local));
            PURR_CHECK(purr_world_hash(&other) == purr_world_hash(&expected));
            purr_world_free(&expected);
        }
        found = true;
        break;
    }
    PURR_CHECK(found);
    free(bytes);
    free(m.data);
    purr_world_free(&other);
    purr_world_free(&home);
    purr_world_free(&local);
}
#endif

#ifdef GHOST_FILTERS
// What's left out of a run that starts from `confirmed`, with what its neighbour has said since in the world already
static void check_run(const purr_world *confirmed, const purr_world *then)
{
    const purr_player_id player = purr_player_from_index(0);
    purr_world known = {0}, run = {0};
    purr_world_copy(&known, confirmed);
    purr_world_copy(&run, then);
    purr_game_api.ask_filters(&known, NULL, player, 15, 1);
    purr_game_api.share_filters(&run, &known);
    purr_game_api.predict_far(&run, player, NULL);
    int blocks = 0, wrong = 0;
    for (uint32_t i = 0; i < purr_entity_slots_used(&run.entities); i++) {
        const purr_entity e = purr_entity_in_slot(&run.entities, i);
        if (!purr_has_Block(&run, e)) continue;
        const int y = (int)purr_get_Block(&run, e).at.y;
        blocks++;
        wrong += purr_has_purr_far(&run, e) != (y % 2 != 0 || y == 8);
    }
    PURR_CHECK(blocks >= 16 && !wrong);
    purr_world_free(&run);
    purr_world_free(&known);
}

// A ghost that went, or came, moves others to another row: each keeps what the filter said of it, and a new one is asked
static void check_rows(const purr_world *here, purr_entity e)
{
    purr_world local = {0};
    purr_world_copy(&local, here);
    purr_writer m = {.grows = true};
    purr_write_u8(&m, PURR_SHARD_GHOSTS);
    purr_write_u32(&m, (uint32_t)purr_get_purr_ghost(here, e).source);
    purr_write_u32(&m, 0);
    purr_write_u32(&m, 0);
    purr_write_u32(&m, 1);
    purr_write_u64(&m, e.birth);
    purr_write_u64(&m, e.lineage);
    PURR_REQUIRE(purr_game_api.shards->receive(&local, m.data, m.size));
    PURR_CHECK(!purr_has_Block(&local, e));
    check_run(here, here);
    check_run(here, &local);
    check_run(&local, here);
    free(m.data);
    purr_world_free(&local);
}
#endif

// The same ghost is near here and far there. Neither the source tags nor a change
// to the shard's bookkeeping may slip through the comparison.
static void check_source(const purr_world *here, const purr_world *source, purr_entity e)
{
    purr_world home = {0}, local = {0};
    purr_world_copy(&home, source);
    purr_world_copy(&local, here);
    const purr_shard_game *api = purr_game_api.shards;
    const uint32_t from = (uint32_t)purr_get_purr_ghost(here, e).source;
    PURR_CHECK(purr_has_Block(&home, e) && api->pull(NULL, here, &home, e, from) == 1);
#ifdef GHOST_ALL
    local.purr_shard_state.into++;
    PURR_CHECK(api->predicted_hash(&local) != purr_world_hash(here));
#else
    Block block = purr_get_Block(&home, e);
#ifdef GHOST_FILTERS
    block.at.y = 8; // What the filter says no to
#else
    block.at.x = 30;
#endif
    PURR_CHECK(purr_set_Block(&home, e, block));
    purr_game_api.predict_far(&home, purr_player_from_index(0), NULL);
    PURR_CHECK(purr_has_purr_far(&home, e) && !purr_has_purr_far(&local, e));
    PURR_CHECK(api->pull(&local, &local, &home, e, from) == -1);
    PURR_CHECK(purr_world_hash(&local) == purr_world_hash(here));
    purr_game_api.predict_far(&local, purr_player_from_index(0), NULL);
    local.purr_shard_state.into++;
    PURR_CHECK(!purr_game_api.near_same(&local, here, NULL, purr_player_from_index(0)));
#endif
    purr_world_free(&local);
    purr_world_free(&home);
}

#ifdef GHOST_ALL
// Simulate a report delayed two extra ticks, then a report with no match in the retained history.
static int phase, delayed, wrong_clock;
static int clocked(void *to, const void *here, const void *home, purr_entity e, uint32_t source)
{
    const int result = purr_game_api.shards->pull(to, here, home, e, source);
    if (!phase || source != 2 || result < 0) return result;
    const int age = ((const purr_world *)here)->Time.tick - ((const purr_world *)home)->Time.tick;
    if (!to) return phase == 1 && age == 3 ? 0 : 1;
    delayed++;
    wrong_clock += phase != 1 || age != 2;
    return result;
}
#endif

// `spreads`: the ticks near the player run again for their age a few a frame, beside those in use (session_anew.h),
// and it draws three frames a tick, so in most of them no tick in use has asked where the ghosts are before those beside do
static void play(const bool spreads)
{
    purr_loopback *net = purr_loopback_create(42);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04});
    purr_shards *server = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-40, -40, 0}, {40, 40, 0}}, .split = {2, 1, 1}, .transports = transports, .user = net}, 0);
    purr_game game = purr_game_api;
#ifdef GHOST_ALL
    purr_shard_game api = *game.shards;
    api.pull = clocked;
    game.shards = &api;
#endif
    purr_shard_client *client = purr_shard_client_create(&(purr_shard_client_desc){.client = {.game = &game,
        .transport = purr_loopback_endpoint(net, 100), .server = purr_loopback_address(1), .lead = 2, .correct_views = corrected,
        .resim_budget = spreads ? -1.0 : 0.0},
        .reach = reach, .user = net}, 0);
    purr_client_status before = {0};
    walker = (purr_entity){0};
    int checked = 0, right = 0;
#ifdef GHOST_RANGE
    int entered = 0, left = 0;
    purr_entity crossing = {0};
#endif
    for (int i = 1; i <= 420; i++) {
        const double now = (double)i / 60.0;
        purr_loopback_set_time(net, now);
        purr_shards_update(server, now);
#ifdef GHOST_ALL
        phase = i < 50 ? 1 : i < 65 ? 2 : 0;
#endif
        for (int early = spreads ? 2 : 0; early; early--) purr_shard_client_update(client, now - (double)early / 180.0);
        purr_shard_client_update(client, now);
        purr_client *home = purr_shard_client_home(client);
        purr_client_mark_presented(home);
        purr_shard_client_mark_presented(client);
        if (i < 120) continue;
        const purr_world *w = purr_client_world(home), *q = purr_client_verified_world(home);
        PURR_CHECK(w && q && purr_shard_client_home_shard(client) == 1);
        if (i == 120) {
            before = purr_client_status_of(home);
            correction = 0;
        }
        for (uint32_t j = 0; j < purr_entity_slots_used(&w->entities); j++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, j);
            if (purr_has_Walker(w, e)) walker = e;
            if (!purr_has_Block(w, e)) continue;
#ifndef GHOST_ALL
            if (i == 120 && (purr_get_Block(w, e).at.y == 8 || purr_get_Block(w, e).at.y == 0))
                check_border(q, purr_shards_world(server, 2), e);
#endif
#ifdef GHOST_FILTERS
            if (i == 120) check_rows(q, e);
#endif
#ifdef GHOST_RANGE
            if (purr_get_Block(w, e).at.y == 1) crossing = e;
#endif
            if (purr_get_Block(w, e).at.y != 0) continue;
            if (i == 120) check_source(q, purr_shards_world(server, 2), e);
            const int ahead = purr_get_Block(w, e).walked - purr_get_Block(q, e).walked;
            PURR_CHECK(purr_get_Sign(w, e).number == purr_get_Block(w, e).walked);
            checked++;
#ifdef GHOST_OWNED
            right += ahead <= 0;
#else
            right += ahead == w->Time.tick - q->Time.tick;
#endif
        }
#ifdef GHOST_RANGE
        if (!purr_entity_is_null(crossing)) {
            const bool now_here = purr_has_Block(w, crossing);
            const bool was_here = purr_has_Block(q, crossing);
            entered += now_here && !was_here;
            left += was_here && !now_here;
            if (now_here) PURR_CHECK(purr_get_Block(w, crossing).walked % 40 < 20 && purr_has_Sign(w, crossing));
        }
#endif
        if (i == 120) check_worker(q);
    }
    const purr_client_status end = purr_client_status_of(purr_shard_client_home(client));
    printf("wall: %d/%d, kept %u, correction %.8f per frame\n", right, checked, (unsigned)(end.near_kept - before.near_kept), correction / 300);
#ifdef GHOST_ALL
    PURR_CHECK(delayed && !wrong_clock);
#elif defined(GHOST_RANGE)
    PURR_CHECK(entered > 10);
    PURR_CHECK(left > 10);
#endif
    PURR_CHECK(!end.resyncs && checked == 301 && right == checked);
#ifdef GHOST_OWNED
    PURR_CHECK(end.near_kept == before.near_kept && correction > 10);
#else
    PURR_CHECK(end.near_kept - before.near_kept > 240);
    PURR_CHECK(correction < 0.01);
#endif
    purr_shard_client_destroy(client);
    purr_shards_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(predicted_wall)
{
    play(false);
}

#ifdef GHOST_RANGE
// Those beside pull the wall as those in use do, so nobody sees them take their place
PURR_TEST(predicted_wall_while_ticks_run_beside)
{
    play(true);
}
#endif
