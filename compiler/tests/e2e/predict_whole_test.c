#include "game.h"
#include "purr_test.h"

#ifdef OWNED
enum { owned = 1 };
#else
enum { owned = 0 };
#endif

static float speed, arrive;

static void walk(void *user, const uint32_t tick, void *input)
{
    (void)user; (void)tick;
    *(Controls *)input = (Controls){.move = purr_f2(speed, 0.0f), .arrive = arrive};
    arrive = 0.0f;
}

typedef struct match {
    purr_loopback *net;
    purr_server *server;
    purr_client *client;
    double now;
} match;

typedef struct played { uint32_t confirmed, kept, again; } played;

static played play(match *m, const uint32_t frames)
{
    const purr_client_status was = purr_client_status_of(m->client);
    for (uint32_t frame = 0; frame < frames; frame++) {
        m->now += 1.0 / 60.0;
        purr_loopback_set_time(m->net, m->now);
        purr_server_update(m->server, m->now);
        purr_client_update(m->client, m->now);
    }
    const purr_client_status is = purr_client_status_of(m->client);
    return (played){is.verified_tick - was.verified_tick, is.near_kept - was.near_kept, is.again_ticks - was.again_ticks};
}

static match join(void)
{
    match m = {.net = purr_loopback_create(37)};
    purr_loopback_set_conditions(m.net, (purr_net_conditions){.latency = 0.05f});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(m.net, 1)}};
    m.server = purr_server_create(&desc, m.now);
    const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(m.net, 2),
                                 .server = purr_loopback_address(1), .sample = walk, .lead = 2};
    m.client = purr_client_create(&cd, m.now);
    speed = 0.01f;
    (void)play(&m, 240u);
    return m;
}

static void leave(match *m)
{
    purr_client_destroy(m->client);
    purr_server_destroy(m->server);
    purr_loopback_destroy(m->net);
}

#ifdef CROWD
PURR_TEST(a_busy_crowd_left_out_has_few_ticks_run_again)
{
    match m = join();
    const played did = play(&m, 300u);
    PURR_CHECK(did.confirmed > 290u && did.kept * 10u > did.confirmed * 9u); // All but one in a quarter of a second
    PURR_CHECK(did.again < did.confirmed * 6u / 10u);
    leave(&m);
}
#else
PURR_TEST(nothing_left_out_is_never_too_old)
{
    match m = join();
    played did = play(&m, 300u); // A player alone
    PURR_CHECK(did.confirmed > 290u && did.kept == did.confirmed && did.again == 0u);
    if (!owned) { // Something near doesn't change that, until it's at the edge, where what differs could wait, and past it
        arrive = 12.0f;
        (void)play(&m, 60u);
        did = play(&m, 120u);
        PURR_CHECK(did.kept == did.confirmed && did.again == 0u);
        speed = -0.05f;
        (void)play(&m, 240u); // 12 units back: out of its range
    } else {
        arrive = 12.0f; // Nobody's, which a player's ticks leave out
        (void)play(&m, 60u);
    }
    speed = 0.0f;
    did = play(&m, 300u);
    PURR_CHECK(did.confirmed > 290u && did.kept * 10u > did.confirmed * 8u);
    PURR_CHECK(did.again > did.confirmed / 4u && did.again < did.confirmed);
    leave(&m);
}

static purr_world start;

static void tick(purr_world *w, const Orders orders)
{
    w->Orders = orders;
    purr_world_tick(w);
}

// The confirmed tick did `did`, and the predicted one didn't; or the player went `went` units in both. 1: the predicted
// ticks after them are kept, 2: and they're as new as if run again
static int kept(const Orders did, const float went)
{
    const purr_player_id me = purr_player_from_index(0);
    purr_player_set near = {0};
    static purr_world p, q;
    purr_world_copy(&q, &start);
    purr_world_copy(&p, &q);
    (void)purr_game_api.predict_far(&p, me, &near);
    tick(&p, (Orders){0});
    tick(&q, did);
    for (int k = 0; k < 2; k++) {
        purr_world *const w = k ? &p : &q;
        tick(w, (Orders){0}); // Nothing of what was done is left in it
        for (uint32_t i = 0; went != 0.0f && i < purr_entity_slots_used(&w->entities); i++) {
            const purr_entity e = purr_entity_in_slot(&w->entities, i);
            if (!purr_entity_alive(&w->entities, e) || !purr_has_Body(w, e) || !purr_has_Owner(w, e)) continue;
            Body body = purr_get_Body(w, e);
            body.position.x += went;
            purr_set_Body(w, e, body);
        }
    }
    const int is = purr_game_api.near_same(&p, &q, &near, me) + purr_game_api.near_whole(&p, &q, &near, me);
    purr_world_free(&p);
    purr_world_free(&q);
    return is;
}

PURR_TEST(what_is_left_out_is_as_confirmed)
{
    purr_world_init(&start, 1.0f / 60.0f);
    purr_game_api.player_joined(&start, purr_player_from_index(0));
    static const float at[] = {5.0f, 9.5f, 12.0f, 50.0f, 60.0f};
    for (int i = 0; i < 5; i++) tick(&start, (Orders){.born = at[i]});
    tick(&start, (Orders){0});
    PURR_CHECK(kept((Orders){0}, 0.0f) == 2);
    // Something far was moved, ended, made or put under another, or something out there was
    PURR_CHECK(kept((Orders){.moved = 50, .by = 0.1f}, 0.0f) == 1);
    PURR_CHECK(kept((Orders){.gone = 50}, 0.0f) == 1);
    PURR_CHECK(kept((Orders){.born = 70.0f}, 0.0f) == 1);
    PURR_CHECK(kept((Orders){.put = 50, .under = 60}, 0.0f) == 1);
    // What the predicted ticks would leave out now
    PURR_CHECK(kept((Orders){0}, 1.0f) == 2);
    PURR_CHECK(kept((Orders){0}, 3.0f) == (owned ? 2 : 1));  // 12 is in the player's range
    PURR_CHECK(kept((Orders){0}, -1.0f) == (owned ? 2 : 1)); // 9 isn't any more
    // What's at the edge waits, and isn't as confirmed
    PURR_CHECK(kept((Orders){.moved = 9, .by = 0.05f}, 0.0f) == 1);
    PURR_CHECK(kept((Orders){.moved = 5, .by = 0.05f}, 0.0f) == (owned ? 1 : 0));
    purr_world_free(&start);
}
#endif
