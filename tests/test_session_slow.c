#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/net.h"
#include "purr/session.h"
#include "purr_test.h"

// A player whose machine needs long for a tick: near the time the tick lasts, or more, and then it's behind all the time
// and never level with the server. What it presses still has to get there, each press once and soon (inputs_first).
//
// Time is made up here. Each tick a slow machine runs moves its clock (purr_session_desc.now_ns) on by what the test says
// one costs, and the network's with it, so what it sends after them goes that much later, as it does in a real frame. Its
// next frame comes only after that.

#define SL_RATE 60.0

typedef struct sl_input {
    uint32_t moved; // Another in every tick, as a mouse that never rests: every tick guessed of it comes out otherwise
    uint32_t down;  // The button
    uint32_t press; // Which press it was last down for
} sl_input;

typedef struct sl_world {
    uint32_t ticks;
    sl_input input[2];
    uint32_t held[2];
    uint32_t presses[2]; // Each press once, in the tick that begins it
} sl_world;

static double sl_clock, sl_cost;  // The clock of the machine that runs now, in seconds, and what a tick takes of it
static purr_loopback *sl_network; // ...whose time goes with it

static void sl_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    memset(world, 0, sizeof(sl_world));
}

static void sl_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    sl_world *w = world;
    for (uint32_t p = 0; p < 2u; p++) {
        if (w->input[p].down && !w->held[p]) w->presses[p]++;
        w->held[p] = w->input[p].down;
    }
    w->ticks++;
    if (sl_cost <= 0.0) return;
    sl_clock += sl_cost;
    purr_loopback_set_time(sl_network, sl_clock);
}

static void sl_copy(void *to, const void *from) { memcpy(to, from, sizeof(sl_world)); }
static uint64_t sl_hash(const void *world) { return purr_hash(world, sizeof(sl_world)); }

static uint32_t sl_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(sl_world)) memcpy(out, world, sizeof(sl_world));
    return sizeof(sl_world);
}

static bool sl_unpack(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(sl_world)) return false;
    memcpy(world, data, size);
    return true;
}

static uint8_t *sl_pack_delta(const void *world, const void *base, const uint8_t *now, uint32_t now_size, bool all, uint32_t *size)
{
    (void)base; (void)now; (void)now_size; (void)all;
    *size = sizeof(sl_world);
    uint8_t *data = malloc(*size);
    if (data) memcpy(data, world, *size);
    return data;
}

static bool sl_unpack_delta(void *world, const void *base, const uint8_t *data, uint32_t size)
{
    (void)base;
    return sl_unpack(world, data, size);
}

static void sl_player(void *world, purr_player_id player) { (void)world; (void)player; }

static bool sl_read(const uint8_t *data, uint32_t size, void *input)
{
    if (size != sizeof(sl_input)) return false;
    memcpy(input, data, size);
    return true;
}

static bool sl_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    (void)previous;
    return sl_read(data, size, input);
}

static uint32_t sl_write(const void *input, uint8_t *data, uint32_t capacity)
{
    if (capacity < sizeof(sl_input)) return 0;
    memcpy(data, input, sizeof(sl_input));
    return sizeof(sl_input);
}

static void sl_set(void *world, purr_player_id player, const void *input)
{
    const int32_t slot = purr_player_index(player);
    if (slot >= 0 && slot < 2) memcpy(&((sl_world *)world)->input[slot], input, sizeof(sl_input));
}

static void sl_set_server(void *world, const void *input) { (void)world; (void)input; }

static void sl_get(const void *world, uint32_t slot, void *input)
{
    const sl_input none = {0};
    memcpy(input, slot < 2u ? &((const sl_world *)world)->input[slot] : &none, sizeof none);
}

// The button, for a press that came too late to be made again (purr_game.presses), as every engine's game has it
static void sl_pressed(const void *input, uint64_t *down)
{
    if (((const sl_input *)input)->down) down[0] |= 1u;
}

static void sl_press(void *input, const uint64_t *turned)
{
    if (turned[0] & 1u) ((sl_input *)input)->down ^= 1u;
}

typedef struct sl_hand {
    bool moves, pressing; // It goes down in the next input sampled, and up in the one after
    uint32_t pressed;
} sl_hand;

static void sl_sample(void *user, uint32_t tick, void *input)
{
    sl_hand *hand = user;
    if (hand->pressing) hand->pressed++;
    const sl_input now = {hand->moves ? tick + 1u : 0u, hand->pressing, hand->pressed};
    hand->pressing = false;
    memcpy(input, &now, sizeof now);
}

static uint64_t sl_now(void) { return (uint64_t)(sl_clock * 1e9); }

// The slow machine's link keeps what's sent until the frame's end or until it's told to send it: how often it was told, and
// how often before any tick of that frame ran (an update goes through its player twice)
static uint32_t sl_told, sl_told_first;
static double sl_began;

static void sl_send_now(void *link)
{
    (void)link;
    sl_told++;
    if (sl_clock <= sl_began) sl_told_first++;
}

// ...and a hash of all it was given to send in the match, with when. (A header ends in 8 bytes that are its session's own,
// other ones in every run)
static purr_transport sl_link;
static uint64_t sl_sent;

static void sl_send(void *link, const purr_address to, const void *data, const uint32_t size)
{
    const uint8_t *bytes = data;
    if (size > 11u && bytes[2] & 0x80u) {
        const uint64_t of[] = {sl_sent, (uint64_t)(sl_clock * 1e9), bytes[2], purr_hash(bytes + 11, size - 11u)};
        sl_sent = purr_hash(of, sizeof of);
    }
    sl_link.send(link, to, data, size);
}

// Costs of a tick are in ticks' times
typedef struct sl_plan {
    double cost, server_cost, frame;  // What one takes the slow machine and the server, and seconds its frames take beside
    double latency, seconds, stop_at, stop_for;
    bool rests, unpressed;            // The other player's input stays as it is; the game makes no press again
    bool halves;                      // Its host sends after its updates, and asks for their first half (purr_session_update_first)
} sl_plan;

typedef struct sl_result {
    uint32_t pressed, arrived;   // Presses in the slow one's inputs, and those the server's world had
    uint32_t frames, worlds;     // Its frames, and worlds it was sent again
    uint32_t firsts;             // ...those whose inputs came in a first half, before any tick
    uint64_t sent;
    double longest, mean;        // From a press to the server's tick with it, in seconds, for those that arrived
} sl_result;

static sl_result sl_play(const sl_plan plan)
{
    purr_game game = {
        .hash = 0x51u, .world_size = sizeof(sl_world), .max_players = 2, .input_size = sizeof(sl_input),
        .max_input_bytes = sizeof(sl_input), .start = sl_start, .tick = sl_tick,
        .copy_world = sl_copy, .hash_world = sl_hash, .pack_world = sl_pack, .unpack_world = sl_unpack,
        .pack_delta = sl_pack_delta, .unpack_delta = sl_unpack_delta, .player_joined = sl_player, .player_left = sl_player,
        .read_input = sl_read, .read_input_delta = sl_read_delta, .write_input = sl_write,
        .world_input = sl_get, .set_input = sl_set, .set_server_input = sl_set_server,
        .presses = 1, .pressed = sl_pressed, .press = sl_press,
    };
    if (plan.unpressed) game.presses = 0;
    sl_result result = {0};
    sl_hand hands[2] = {{.moves = !plan.rests}, {.moves = true}};
    purr_loopback *net = sl_network = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = plan.latency});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_session *players[2];
    for (uint32_t p = 0; p < 2u; p++) {
        players[p] = purr_session_create(&(purr_session_desc){.game = &game, .sample = sl_sample, .user = &hands[p], .now_ns = sl_now});
        purr_transport link = purr_loopback_endpoint(net, p + 2u);
        if (p) {
            sl_link = link;
            sl_sent = 0u;
            link.send = sl_send;
            link.flush = plan.halves ? NULL : sl_send_now;
        }
        purr_session_join(players[p], link, purr_loopback_address(1), 0);
    }
    const double tick = 1.0 / SL_RATE;
    double next[3] = {0.0, 0.0, 0.0}, press_at = 2.0, *pressed_at = calloc((size_t)plan.seconds + 2u, sizeof *pressed_at), sum = 0.0;
    uint32_t arrivals = 0;
    while (pressed_at) {
        uint32_t who = 0; // 0 and 1 are the players, the slow one second, and 2 the server, first of those due at once
        if (next[1] < next[0]) who = 1;
        if (next[2] <= next[who]) who = 2;
        const double now = next[who];
        if (now >= plan.seconds) break;
        sl_clock = sl_began = now;
        purr_loopback_set_time(net, now);
        if (who == 2u) {
            sl_cost = plan.server_cost * tick;
            purr_server_update(server, now);
            const purr_client_status status = purr_session_status_of(players[1]).client;
            const int32_t slot = status.state == PURR_SESSION_CONNECTED ? purr_player_index(status.player) : -1;
            const sl_world *w = purr_server_world(server);
            if (slot >= 0 && w->presses[slot] > result.arrived) {
                result.arrived = w->presses[slot];
                const uint32_t press = w->input[slot].press;
                if (press && press <= (uint32_t)plan.seconds) {
                    const double took = now - pressed_at[press];
                    sum += took;
                    arrivals++;
                    if (took > result.longest) result.longest = took;
                }
            }
        } else {
            sl_cost = who ? plan.cost * tick : 0.0;
            // A press a second, but for the last ones, so that each can arrive
            if (who && now >= press_at && now < plan.seconds - 4.0 && !hands[1].pressing) {
                hands[1].pressing = true;
                pressed_at[hands[1].pressed + 1u] = now;
                press_at = now + 1.0;
            }
            if (who && plan.halves && purr_session_update_first(players[1], now) && sl_clock <= now) result.firsts++;
            purr_session_update(players[who], now);
        }
        next[who] = sl_clock - now > tick ? sl_clock : now + tick;
        if (who != 1u) continue;
        next[1] = sl_clock + plan.frame - now > tick ? sl_clock + plan.frame : now + tick;
        if (plan.stop_for > 0.0 && now >= plan.stop_at && now < plan.stop_at + plan.stop_for) next[1] = plan.stop_at + plan.stop_for;
        result.frames++;
    }
    result.pressed = hands[1].pressed;
    result.mean = arrivals ? sum / arrivals : 0.0;
    result.sent = sl_sent;
    const purr_client_status status = purr_session_status_of(players[1]).client;
    result.worlds = status.world_resends;
    for (uint32_t p = 0; p < 2u; p++) purr_session_destroy(players[p]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    free(pressed_at);
    return result;
}

// Its presses all arrive, but for `lost`, none twice and each within `soon` seconds
static void sl_heard(const sl_plan plan, const uint32_t lost, const double soon)
{
    const sl_result r = sl_play(plan);
    const bool heard = r.pressed >= 20u && r.arrived <= r.pressed && r.arrived + lost >= r.pressed && r.longest <= soon;
    if (!heard) {
        fprintf(stderr, "    a tick takes it %.1f of its time and the server %.1f, %.0f ms away%s: %u of %u presses arrived, in %.2f s "
            "on average and %.2f at most, at %.1f frames a second\n", plan.cost, plan.server_cost, plan.latency * 1000.0,
            plan.unpressed ? ", none made again" : "", r.arrived, r.pressed, r.mean, r.longest, r.frames / plan.seconds);
    }
    PURR_CHECK(heard);
}

static const double sl_costs[] = {0.5, 1.1, 1.5, 2.0, 4.0};
#define SL_COSTS (sizeof sl_costs / sizeof *sl_costs)

// Without the game's hook for presses that came too late, and with it: none has to be made again, nor is one made twice.
// A server less than a tick away leaves no time for a clock that's a little late
PURR_TEST(session_slow_machine_is_heard)
{
    for (uint32_t i = 0; i < SL_COSTS; i++) {
        for (uint32_t server = 0; server < 2u; server++) {
            sl_plan plan = {.cost = sl_costs[i], .server_cost = server ? 0.9 : 0.2, .frame = 0.005, .seconds = 30.0};
            plan.latency = 0.01;
            plan.unpressed = true;
            sl_heard(plan, 0u, plan.cost > 1.0 ? 0.25 : 0.8);
            plan.latency = 0.06;
            plan.unpressed = false;
            sl_heard(plan, 0u, plan.cost > 1.0 ? 0.25 : 0.8);
        }
    }
}

// Where a frame's ticks take long its inputs don't wait for them on the link. Any other frame's wait, as they always did
PURR_TEST(session_slow_machine_has_its_link_send_now)
{
    sl_plan plan = {.cost = 0.1, .server_cost = 0.2, .frame = 0.005, .latency = 0.03, .seconds = 30.0};
    sl_told = 0;
    (void)sl_play(plan);
    PURR_CHECK(sl_told == 0);
    plan.cost = 1.1;
    sl_told_first = 0;
    const sl_result slow = sl_play(plan);
    PURR_CHECK(sl_told_first * 2u > slow.frames);
}

// ...and where the host sends what's written, it has them in the update's first half. That's the same update: what goes to
// the server is the same, byte for byte, at the same times
PURR_TEST(session_slow_machine_updates_in_two_halves)
{
    const double costs[] = {0.1, 0.5, 1.1, 2.0};
    for (uint32_t i = 0; i < 4u; i++) {
        sl_plan plan = {.cost = costs[i], .server_cost = 0.2, .frame = 0.005, .latency = 0.03, .seconds = 30.0};
        const sl_result whole = sl_play(plan);
        plan.halves = true;
        const sl_result halves = sl_play(plan);
        PURR_CHECK(halves.sent == whole.sent && halves.frames == whole.frames && halves.worlds == whole.worlds);
        PURR_CHECK(halves.pressed == whole.pressed && halves.arrived == whole.arrived && halves.longest == whole.longest);
        PURR_CHECK(halves.sent != 0u && (costs[i] < 0.2 ? halves.firsts == 0u : halves.firsts * 2u > halves.frames));
    }
}

// A server that can't keep up itself is the further behind the longer it goes, and so is what it makes of an input
PURR_TEST(session_slow_machine_is_heard_by_a_slow_server)
{
    for (uint32_t i = 1; i < SL_COSTS; i++) {
        sl_heard((sl_plan){.cost = sl_costs[i], .server_cost = 1.1, .frame = 0.005, .latency = 0.03, .seconds = 30.0,
            .unpressed = true}, 1u, 2.0);
    }
}

// The game stands still for 4 seconds: under the time a server waits for it, and what it's sent of them is a lot to run.
// The press that was made as it stopped can be too late
PURR_TEST(session_slow_machine_is_heard_after_a_stop)
{
    const double costs[] = {0.05, 0.5, 1.1, 2.0};
    for (uint32_t i = 0; i < 4u; i++) {
        sl_heard((sl_plan){.cost = costs[i], .server_cost = 0.2, .frame = 0.005, .latency = 0.03, .seconds = 40.0, .stop_at = 15.0,
            .stop_for = 4.0, .unpressed = true}, 1u, costs[i] > 1.0 ? 0.25 : 0.8);
    }
}
