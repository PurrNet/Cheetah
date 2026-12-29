// accumulate.purr: how far something moved, or that it happened, is one tick's, whatever becomes of the ticks after it.
// Nothing moved is lost on the network and nothing counts twice, for two players who move the same in every tick, on a network that loses and
// delays what they send.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world); // The scene
    for (int i = 0; i < 2; i++) purr_world_player_joined(&world, purr_player_from_index(i));
    purr_world_tick(&world);
}

static Gun gun_of(const void *in, const int32_t player)
{
    const purr_world *w = in;
    const purr_entity e = w ? w->Seats.guns.at[player] : (purr_entity){0};
    return w && purr_entity_exists(&w->entities, e, w->purr_identity_clock) ? purr_get_Gun(w, e) : (Gun){0};
}

static Aim moving(void)
{
    Aim in = world.inputs[PURR_SERVER_INPUT];
    in.look = purr_f2(2.0f, -0.5f);
    in.notches = 3;
    in.steps = INT64_C(1) << 40;
    in.reach.x = 0.25;
    in.reach.z = -8.0;
    in.tapped = true;
    in.yaw = 30.0f;
    in.trigger.held = true;
    in.purr_dev.mouse.delta = purr_f2(4.0f, 1.0f);
    in.purr_dev.mouse.scroll = purr_f2(0.0f, 1.0f);
    in.purr_dev.touchscreen.touches.at[1].delta = purr_f2(-1.0f, 0.0f);
    return in;
}

static bool has(const Gun g, const int ticks)
{
    return g.turned.x == 2.0f * (float)ticks && g.turned.y == -0.5f * (float)ticks && g.notches == 3 * ticks
        && g.steps == ((int64_t)ticks << 40) && g.reach.x == 0.25 * ticks && g.reach.y == 0.0 && g.reach.z == -8.0 * ticks
        && g.mouse.x == 4.0f * (float)ticks && g.mouse.y == (float)ticks && g.wheel.y == (float)ticks
        && g.finger.x == -(float)ticks && g.moved == ticks && g.taps == ticks;
}

PURR_TEST(accumulated_is_the_one_ticks_it_was_given_for)
{
    start();
    const purr_player_id player = purr_player_from_index(0);
    purr_world_set_input(&world, player, moving());
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    Gun g = gun_of(&world, 0);
    PURR_CHECK(has(g, 1));
    PURR_CHECK(g.yaw == 30.0f && g.shots >= 5); // What isn't movement is held
    PURR_CHECK(!gun_of(&world, 1).moved);

    // Given again, the same: moved as far again
    purr_world_set_input(&world, player, moving());
    purr_world_tick(&world);
    purr_world_set_input(&world, player, moving());
    purr_world_tick(&world);
    PURR_CHECK(has(gun_of(&world, 0), 3));
    // The world has what its last tick had, until the next
    PURR_CHECK(world.inputs[0].look.x == 2.0f && world.inputs[0].purr_dev.mouse.delta.x == 4.0f);

    // A copy made between an input and its tick ticks the same, and a world saved after one has no more of it
    purr_world copy = {0};
    purr_world_set_input(&world, player, moving());
    purr_world_copy(&copy, &world);
    purr_world_tick(&world);
    purr_world_tick(&copy);
    PURR_CHECK(has(gun_of(&copy, 0), 4) && purr_world_hash(&copy) == purr_world_hash(&world));
    static uint8_t bytes[1 << 20];
    const uint32_t size = purr_world_pack(&world, bytes, sizeof bytes);
    PURR_REQUIRE(size > 0 && purr_world_unpack(&copy, bytes, size));
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_tick(&world);
    purr_world_tick(&copy);
    PURR_CHECK(has(gun_of(&copy, 0), 4) && purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);

    // The server's own input too
    Aim server = moving();
    purr_world_set_server_input(&world, server);
    purr_world_tick(&world);
    PURR_CHECK(world.inputs[PURR_SERVER_INPUT].look.x == 2.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.inputs[PURR_SERVER_INPUT].look.x == 0.0f && world.inputs[PURR_SERVER_INPUT].yaw == 30.0f);
    purr_world_free(&world);
}

PURR_TEST(accumulated_is_in_no_guess)
{
    start();
    purr_world_set_input(&world, purr_player_from_index(0), moving());
    purr_world_tick(&world);
    PURR_CHECK(!purr_game_api.predict_inputs); // A tick with none has none: no step of its own does it
    const purr_player_set none = {0};
    PURR_REQUIRE(purr_game_api.let_go_inputs && purr_game_api.let_go_inputs(&world, &none));
    purr_world_tick(&world);
    PURR_CHECK(has(gun_of(&world, 0), 1) && gun_of(&world, 0).yaw == 30.0f && !world.inputs[0].trigger.held);
    PURR_CHECK(!purr_game_api.let_go_inputs(&world, &none));

    // One who had nothing but movement has nothing to let go of
    Aim in = world.inputs[0];
    in.look = purr_f2(5.0f, 5.0f);
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    PURR_CHECK(world.inputs[0].look.x == 5.0f && !purr_game_api.let_go_inputs(&world, &none));
    purr_world_free(&world);
}

PURR_TEST(accumulated_is_taken_out_and_owed)
{
    start();
    PURR_REQUIRE(purr_game_api.spend_input && purr_game_api.owe_input);
    Aim in = moving(), sum = {0};
#ifdef SANITIZED
    PURR_CHECK(!purr_game_api.spend_input(&in)); // What Sanitize made of it with the movement isn't what it makes without
#else
    PURR_CHECK(purr_game_api.spend_input(&in));
#endif
    PURR_CHECK(in.look.x == 0.0f && in.notches == 0 && in.steps == 0 && in.reach.z == 0.0 && !in.tapped && in.yaw == 30.0f && in.trigger.held);
    PURR_CHECK(in.purr_dev.mouse.delta.x == 0.0f && in.purr_dev.mouse.scroll.y == 0.0f);
    PURR_CHECK(purr_game_api.spend_input(&in)); // None was left
    in = moving();
    purr_game_api.owe_input(&in, &sum);
    in.tapped = false; // It was, in one of them
    in.look.y = NAN; // No number adds nothing, and takes nothing away
    in.notches = INT32_MAX;
    purr_game_api.owe_input(&in, &sum);
    PURR_CHECK(sum.look.x == 4.0f && sum.look.y == -0.5f && sum.notches == INT32_MIN + 2 && sum.steps == INT64_C(1) << 41);
    PURR_CHECK(sum.tapped && sum.reach.x == 0.5 && sum.purr_dev.mouse.delta.x == 8.0f && sum.yaw == 0.0f && !sum.trigger.held);
    purr_world_free(&world);
}

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static double now;
static bool moves;
#ifdef SANITIZED
static bool walking;
#endif
static Aim sampled[2]; // All each one's inputs had, added up
static int tapped[2];  // How many of them had a tap: far enough apart that none is owed to the next one's

static void sample(void *user, const uint32_t tick, void *input)
{
    const int i = (int)(uintptr_t)user;
    Aim in = {0};
    in.yaw = 10.0f * (float)(1 + i);
#ifdef SANITIZED
    in.walks = walking;
#endif
    if (moves) { // The same in every tick, but for a tick with none now and then
        if (tick % 7u != (uint32_t)i) {
            in.look = purr_f2(i ? -1.5f : 1.0f, 0.25f);
            in.notches = 1 + i;
            in.steps = 5;
            in.reach.y = 0.5;
            in.purr_dev.mouse.delta = purr_f2(3.0f, i ? 2.0f : -2.0f);
        }
        if (tick % 30u == 0u) in.look.x += 60.0f; // Past where SANITIZED lets go of the trigger
        in.trigger.held = true;
        in.tapped = tick % 60u == 11u;
        tapped[i] += in.tapped;
    }
    purr_game_api.owe_input(&in, &sampled[i]);
    *(Aim *)input = in;
}

static void run(const double seconds)
{
    bool odd = false;
    for (const double until = now + seconds; now < until; odd = !odd) {
        now += odd ? 0.022 : 0.011;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

static void about_to_play(const purr_net_conditions conditions, const uint64_t seed)
{
    now = 0.0;
    moves = false;
    memset(sampled, 0, sizeof sampled);
    memset(tapped, 0, sizeof tapped);
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, conditions);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    for (int i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
            .server = purr_loopback_address(1), .sample = sample, .user = (void *)(uintptr_t)i, .lead = 2}, now);
        run(1.5); // In the order they came
    }
    run(1.0);
}

static void played(void)
{
    for (int i = 0; i < 2; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// Every player moved as far as their inputs said, on the server and on their own machine, with no world sent again
static void check_moved(const char *how)
{
    moves = false;
    run(3.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        const int32_t player = purr_player_index(status.player);
        PURR_REQUIRE(player == i && status.state == PURR_SESSION_CONNECTED);
        const Gun g = gun_of(purr_server_world(server), player), own = gun_of(purr_client_verified_world(clients[i]), player);
        const Aim *all = &sampled[i];
        printf("    %s, player %d: %u of %d ticks came late; turned %.2f of %.2f, the mouse %.2f of %.2f, tapped %d of %d\n", how, i,
               status.late_ticks, (int)g.ticks, (double)g.turned.x, (double)all->look.x, (double)g.mouse.x, (double)all->purr_dev.mouse.delta.x,
               (int)g.taps, tapped[i]);
        PURR_CHECK(all->look.x != 0.0f && g.turned.x == all->look.x && g.turned.y == all->look.y);
        PURR_CHECK(tapped[i] > 0 && g.taps == tapped[i]);
        PURR_CHECK(g.notches == all->notches && g.steps == all->steps && g.reach.y == all->reach.y);
        PURR_CHECK(g.mouse.x == all->purr_dev.mouse.delta.x && g.mouse.y == all->purr_dev.mouse.delta.y);
        PURR_CHECK(memcmp(&own.turned, &g.turned, sizeof g.turned) == 0 && own.mouse.x == g.mouse.x && own.shots == g.shots);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
}

PURR_TEST(accumulated_all_arrives_on_a_quiet_network)
{
    about_to_play((purr_net_conditions){.latency = 0.03}, 7);
    moves = true;
    run(5.0);
    check_moved("quiet");
    played();
}

#ifdef SANITIZED
// The same input in every tick, with no movement in it but what Sanitize puts there
PURR_TEST(accumulated_by_sanitize_is_in_every_tick)
{
    Aim in = {.walks = true};
    PURR_CHECK(!purr_game_api.spend_input(&in));
    about_to_play((purr_net_conditions){.latency = 0.03}, 7);
    walking = true;
    run(1.0);
    Gun before[2];
    for (int i = 0; i < 2; i++) before[i] = gun_of(purr_server_world(server), i);
    run(3.0);
    for (int i = 0; i < 2; i++) {
        const Gun g = gun_of(purr_server_world(server), i);
        const purr_client_status status = purr_client_status_of(clients[i]);
        printf("    player %d: %d steps in %d ticks, %u late, %u resyncs\n", i, (int)(g.steps - before[i].steps),
               (int)(g.ticks - before[i].ticks), status.late_ticks, status.resyncs);
        PURR_CHECK(g.ticks > before[i].ticks + 100 && g.steps - before[i].steps == g.ticks - before[i].ticks);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
    walking = false;
    played();
}
#endif

PURR_TEST(accumulated_all_arrives_when_inputs_are_late)
{
    uint32_t late = 0;
    for (uint64_t seed = 1; seed <= 4; seed++) {
        about_to_play((purr_net_conditions){.latency = 0.02, .jitter = 0.02, .loss = 0.05}, seed);
        moves = true;
        for (int i = 0; i < 4; i++) { // Slower, and back: each time its clock is late, and inputs with it
            run(1.5);
            purr_loopback_set_conditions(net, (purr_net_conditions){.latency = i % 2 ? 0.02 : 0.12, .jitter = 0.03, .loss = 0.1});
        }
        run(1.0);
        for (int i = 0; i < 2; i++) late += purr_client_status_of(clients[i]).late_ticks;
        check_moved("losing");
        played();
    }
    PURR_CHECK(late > 40); // It did happen
}
