#include "game.h"
#include "purr/shard_client.h"
#include "purr/shards.h"
#include "purr_test.h"
#include <math.h>
#include <stdio.h>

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
    block.at.x = 30;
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
            if (!purr_has_Block(w, e) || purr_get_Block(w, e).at.y != 0) continue;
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
        if (i == 120) check_worker(q);
    }
    const purr_client_status end = purr_client_status_of(purr_shard_client_home(client));
    printf("wall: %d/%d, kept %u, correction %.8f per frame\n", right, checked, (unsigned)(end.near_kept - before.near_kept), correction / 300);
#ifdef GHOST_ALL
    PURR_CHECK(delayed && !wrong_clock);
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
