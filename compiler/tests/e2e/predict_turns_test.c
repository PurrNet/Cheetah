#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// One client, frame by frame: whether its predicted ticks ran each thing, held against what the filter says of each
// confirmed world, from which this test works out by itself what the client must go by.

#define TICKS 1024u
#define THINGS 40
#define HOLD 15 // A quarter of a second of ticks: how long a no has to last, and how long ticks without news are kept

static void still(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

typedef struct look {
    int32_t ticks[THINGS]; // -1 for one that isn't there
    int8_t says[THINGS];   // The filter's answer: -1 where it doesn't match
} look;

static void see(const purr_world *w, const purr_player_id me, look *out)
{
    for (int i = 0; i < THINGS; i++) {
        out->ticks[i] = -1;
        out->says[i] = -1;
    }
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Ran(w, e)) continue;
        const Ran ran = purr_get_Ran(w, e);
        PURR_CHECK(ran.id > 0 && ran.id < THINGS);
        out->ticks[ran.id] = ran.ticks;
        if (purr_has_Seeker(w, e) && !purr_has_Lost(w, e)) out->says[ran.id] = purr_player_equal(purr_get_Seeker(w, e).target, me);
    }
    for (int i = 11; i <= 17; i++) out->says[i] = out->says[i - 10]; // What's under a seeker
}

// How many predicted ticks ran again, in all
static uint64_t run_again(const purr_client *c)
{
    return purr_client_status_of(c).again_ticks;
}

PURR_TEST(a_yes_counts_at_once_and_a_no_after_a_quarter_of_a_second)
{
    static look match[TICKS];
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(43);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.06f});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
                                 .sample = still, .lead = 2};
    purr_client *client = purr_client_create(&cd, now);
    int nos[THINGS] = {0}, left_since[THINGS] = {0};
    bool counts[THINGS] = {0}, known[THINGS] = {0};
    uint32_t last = 0, predicted_seen[THINGS] = {0}, left_seen[THINGS] = {0}, born_seen[THINGS] = {0}, wrong = 0;
    static struct { uint32_t tick, sure; look at; bool must[THINGS], may[THINGS]; } seen[TICKS];
    uint32_t seen_count = 0;
    uint64_t again_before = 0, again_calm = 0;
    for (uint32_t frame = 0; frame < 700u; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_client_status is = purr_client_status_of(client);
        const purr_world *sure = purr_client_verified_world(client);
        if (is.state != PURR_SESSION_CONNECTED || !sure || is.verified_tick >= TICKS) continue;
        see(sure, is.player, &match[is.verified_tick]);
        if (is.verified_tick == last) continue; // (One tick a frame, or none)
        const look *at = &match[is.verified_tick];
        const uint32_t by = last ? is.verified_tick - last : 1u;
        PURR_CHECK(by <= 2u || frame < 60u);
        last = is.verified_tick;
        // What the client goes by from this tick on, as the rules have it
        for (int id = 1; id < THINGS; id++) {
            if (at->ticks[id] < 0) continue;
            const int8_t says = at->says[id];
            if (says == 1) nos[id] = 0;
            else if (says == 0) nos[id] += (int)by;
#if defined OWNED
            const bool setting = false;
#else
            const bool setting = true;
#endif
            bool is_in = says == 1 || (says < 0 && setting) || (says == 0 && counts[id] && nos[id] < HOLD);
            if (!known[id] && says == 0) is_in = false; // A first no counts at once
            known[id] = true;
            left_since[id] = is_in ? 0 : left_since[id] + (int)by;
            counts[id] = is_in;
        }
        if (is.predicted_tick <= is.verified_tick || is.verified_tick < 150u) continue;
        seen[seen_count].tick = is.predicted_tick;
        seen[seen_count].sure = is.verified_tick;
        see(purr_client_world(client), is.player, &seen[seen_count].at);
        for (int id = 1; id < THINGS; id++) {
            seen[seen_count].must[id] = counts[id] && known[id];
            seen[seen_count].may[id] = known[id] && left_since[id] > 0 && left_since[id] <= HOLD + 2; // Ticks without news are kept for as long
        }
        seen_count++;
        if (is.verified_tick == 450u) again_before = run_again(client);
        if (is.verified_tick == 560u) again_calm = run_again(client) - again_before;
    }
    const uint32_t sure = purr_client_status_of(client).verified_tick;
    PURR_CHECK(sure > 600u && seen_count > 400u);
    for (uint32_t i = 0; i < seen_count; i++) {
        if (seen[i].tick > sure) continue;
        for (int id = 1; id < THINGS; id++) {
            const int32_t ran = seen[i].at.ticks[id], all = match[seen[i].tick].ticks[id], as_sure = match[seen[i].sure].ticks[id];
            if (all < 0) continue;
            if (as_sure < 0) { // Born in a predicted tick, which asks at once: its first tick is the next one
                const bool no = id >= 21 && (id - 21) % 2 == 1;
                if (ran == (no ? 0 : all)) {
                    if (all > 1) born_seen[id]++;
                } else if (wrong++ < 8u) {
                    printf("thing %d, tick %u (confirmed %u): born in a predicted tick, it ran %d ticks of %d\n", id, seen[i].tick, seen[i].sure, ran, all);
                }
                continue;
            }
            const bool whole = ran == all, left = ran <= as_sure && ran + HOLD + 2 >= as_sure;
            const bool part = ran <= all && ran + HOLD + 2 >= as_sure; // Left out from some tick of the run on, the first that is
            if (seen[i].must[id] ? whole : seen[i].may[id] ? part : left) {
                if (whole && !seen[i].may[id]) predicted_seen[id]++;
                if (!whole) left_seen[id]++;
                continue;
            }
            if (wrong++ < 8u) {
                printf("thing %d, tick %u (confirmed %u): ran %d ticks, %d in the match, %d as confirmed; it must%s be predicted\n", id, seen[i].tick,
                       seen[i].sure, ran, all, as_sure, seen[i].must[id] ? "" : "n't");
            }
        }
    }
    PURR_CHECK(wrong == 0u);
    for (int id = 1; id <= 7; id++) { // Each plan was seen to do what it's there for, and what is under it too
#if defined LATE
        if (id != 1 && id != 3) continue;
#endif
        const bool some_in = id != 2, some_out = id != 1 && id != 5 && id != 6;
        for (int under = 0; under <= 10; under += 10) {
            PURR_CHECK((predicted_seen[id + under] > 0u) == some_in);
            PURR_CHECK((left_seen[id + under] > 0u) == some_out);
        }
    }
#if !defined LATE
    PURR_CHECK(left_seen[8] > 0u && left_seen[9] > 0u);
#if !defined OWNED
    PURR_CHECK(predicted_seen[8] > 0u && predicted_seen[9] > 0u);
#endif
    for (int k = 0; k < 10; k++) PURR_CHECK((k % 2 ? left_seen : predicted_seen)[21 + k] > 0u && born_seen[21 + k] > 0u);
#endif
    PURR_CHECK(again_calm < 110u); // What flickers has nothing run again: nine ticks every quarter of a second, for what is left out
    PURR_CHECK(purr_client_status_of(client).resyncs == 0u && purr_client_status_of(client).world_resends == 0u);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
