#include "game.h"
#include "purr/hosting.h"
#include "purr/shard_agent.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// e2e/shards_ticks.purr: what goes across a border has run every tick once, as in the same world whole, whatever the
// machine does meanwhile. Each shard is compared with the whole world as it was at the shard's own tick.

#define RATE 60u
#define RUNNERS 400u // At most
#define MARKS 4u     // A runner has three at most, 7 ticks apart
#define KEPT 256u

typedef struct mark {
    bool here;
    int tick, age;
} mark;

// The world at a tick: each runner, what the posts have left, and the marks
typedef struct state {
    bool here[RUNNERS];
    float x[RUNNERS];
    int ran[RUNNERS], rest[RUNNERS];
    bool posts[2];
    int life[2];
    mark marks[RUNNERS][MARKS];
    uint32_t mark_count;
    bool twice; // Something of it in two shards
} state;

// How many runners there are, and where they start
typedef struct crowd {
    uint32_t runners;
    float from, to;
    bool both; // Every other one goes left
} crowd;

static purr_world whole;
static state was[KEPT]; // By tick
static crowd of;
static uint32_t wrong;

static void read_state(state *s, const purr_world *w)
{
    for (uint32_t index = 0; index < w->entities.next_unused; index++) {
        if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
            index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
            continue;
        }
        const purr_entity e = purr_entity_in_slot(&w->entities, index);
        if (purr_entity_is_null(e) || purr_has_purr_ghost(w, e)) continue;
        if (purr_has_Runner(w, e)) {
            const Runner r = purr_get_Runner(w, e);
            s->twice |= s->here[r.number];
            s->here[r.number] = true;
            s->x[r.number] = r.at.x;
            s->ran[r.number] = r.ran;
            s->rest[r.number] = r.rest;
        } else if (purr_has_Post(w, e)) {
            const Post p = purr_get_Post(w, e);
            s->twice |= s->posts[p.at.x > 0];
            s->posts[p.at.x > 0] = true;
            s->life[p.at.x > 0] = p.life;
        } else if (purr_has_Mark(w, e)) {
            const Mark m = purr_get_Mark(w, e);
            mark *to = &s->marks[m.of][(uint32_t)m.tick / 7u % MARKS];
            s->twice |= to->here;
            *to = (mark){true, m.tick, m.age};
            s->mark_count++;
        }
    }
}

static const state *whole_at(const int tick)
{
    while (whole.Time.tick < tick) {
        purr_world_tick(&whole);
        state *s = &was[(uint32_t)whole.Time.tick % KEPT];
        memset(s, 0, sizeof *s);
        read_state(s, &whole);
    }
    return &was[(uint32_t)tick % KEPT];
}

static void differs(const char *what, const uint32_t whose, const int tick, const int here, const int there)
{
    if (wrong++ < 5u) printf("%s of %u at tick %d: %d in the split world, %d in the whole one\n", what, whose, tick, here, there);
}

// A shard's own entities against the whole world at its tick. Nothing is checked of what isn't here.
static void compare(const purr_world *w, state *all)
{
    static state s;
    memset(&s, 0, sizeof s);
    read_state(&s, w);
    const int tick = w->Time.tick;
    const state *k = whole_at(tick);
    for (uint32_t i = 0; i < of.runners; i++) {
        for (uint32_t m = 0; m < MARKS; m++) {
            const mark *here = &s.marks[i][m], *there = &k->marks[i][m];
            if (!here->here) continue;
            if (!there->here || there->tick != here->tick) differs("the mark", i, here->tick, 1, 0);
            else if (there->age != here->age) differs("the mark's age", i, here->tick, here->age, there->age);
        }
        if (!s.here[i]) continue;
        if (!k->here[i]) differs("the runner", i, tick, 1, 0);
        else if (s.ran[i] != k->ran[i]) differs("the ticks", i, tick, s.ran[i], k->ran[i]);
        else if (s.rest[i] != k->rest[i]) differs("the rest", i, tick, s.rest[i], k->rest[i]);
        else if (fabsf(s.x[i] - k->x[i]) > 0.0f) differs("the place", i, tick, (int)(s.x[i] * 1000.0f), (int)(k->x[i] * 1000.0f));
    }
    for (uint32_t i = 0; i < 2u; i++) {
        if (s.posts[i] && s.life[i] != k->life[i]) differs("the life", i, tick, s.life[i], k->life[i]);
    }
    read_state(all, w);
}

static void fill(purr_world *w)
{
    w->Crowd.runners = (int)of.runners;
    w->Crowd.from = of.from;
    w->Crowd.to = of.to;
    w->Crowd.both = of.both;
}

static void open_whole(const crowd c)
{
    of = c;
    wrong = 0;
    memset(&whole, 0, sizeof whole);
    purr_world_start(&whole, 1.0f / (float)RATE, NULL);
    fill(&whole);
    (void)whole_at(1);
}

static void close_whole(void)
{
    purr_world_free(&whole);
}

// ---------------------------------------------------------------------------
// The shards of one process

static purr_loopback *net;
static purr_hosting *hosting;

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static uint64_t entropy(void)
{
    static uint64_t state;
    return state += 0x9E3779B97F4A7C15ull;
}

static uint32_t rolled;

static uint32_t roll(const uint32_t below)
{
    rolled = rolled * 1664525u + 1013904223u;
    return (rolled >> 8) % below;
}

typedef struct times {
    double step;      // Between two updates
    uint32_t stalls;  // One update in so many comes late...
    double longest;   // ...by so much at most
    uint32_t most_entities;
    uint32_t joined;  // Players of other machines, on the root alone
    bool hosted;      // A dedicated server's matches, which their host updates
    uint32_t fails;   // Once in so many updates a shard stops, or all do, and goes on from the journal
    bool together;    // Everyone crosses in one tick
} times;

// The world's journal: each shard's records since the last checkpoint
typedef struct record {
    uint32_t shard, size;
    uint8_t *bytes;
} record;

static record *records;
static uint32_t record_count, record_room, lacks; // ...and the shard whose last record a crash came before, or 0
static uint8_t *checkpoint;
static uint32_t checkpoint_size;

static void forget_records(void)
{
    for (uint32_t i = 0; i < record_count; i++) free(records[i].bytes);
    record_count = 0;
}

static void keep_record(void *user, const uint32_t shard, const uint32_t tick, const uint8_t *bytes, const uint32_t size)
{
    (void)user;
    (void)tick;
    if (record_count == record_room) {
        record_room = record_room ? record_room * 2u : 256u;
        records = realloc(records, record_room * sizeof *records);
        if (!records) abort();
    }
    uint8_t *copy = malloc(size);
    if (!copy) abort();
    memcpy(copy, bytes, size);
    records[record_count++] = (record){shard, size, copy};
}

static void keep_checkpoint(void *user, const uint8_t *data, const uint32_t size)
{
    (void)user;
    free(checkpoint);
    checkpoint = malloc(size);
    if (!checkpoint) abort();
    memcpy(checkpoint, data, size);
    checkpoint_size = size;
    forget_records();
}

static bool give_record(void *user, const uint32_t shard, const uint32_t index, const uint8_t **bytes, uint32_t *size)
{
    (void)user;
    uint32_t count = 0, at = 0;
    for (uint32_t i = 0; i < record_count; i++) count += records[i].shard == shard;
    if (lacks && shard == lacks && count) count--;
    if (index >= count) return false;
    for (uint32_t left = index; records[at].shard != shard || left--; at++) {}
    *bytes = records[at].bytes;
    *size = records[at].size;
    return true;
}

static void run_split(const times t, const uint32_t seed)
{
    double now = 0;
    rolled = seed;
    open_whole(t.together ? (crowd){RUNNERS, -4, -4, false} : (crowd){24, -8, 8, true});
    net = purr_loopback_create(seed);
    purr_shards_desc d = {.game = &purr_game_api, .tick_rate = RATE, .world = {{-16, -16, 0}, {16, 16, 0}}, .split = {2, 1, 1},
                          .most_entities = t.most_entities, .transports = transports};
    if (t.hosted) {
        hosting = purr_hosting_create(&(purr_hosting_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 9u),
                                                           .entropy = entropy}, now);
        PURR_REQUIRE(hosting != NULL);
        d.transports = NULL;
        d.user = hosting;
        d.host_start = purr_shards_hosting_start;
        d.host_stop = purr_shards_hosting_stop;
    }
    if (t.fails) {
        d.journal = keep_record;
        d.checkpoint = keep_checkpoint;
        d.checkpoint_seconds = 1.0;
    }
    purr_shards *shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    fill((purr_world *)(uintptr_t)purr_shards_world(shards, 0));
    purr_client *players[4] = {0};
    for (uint32_t i = 0; i < t.joined; i++) {
        players[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u + i),
                                                            .server = purr_loopback_address(10u), .lead = 2}, now);
        PURR_REQUIRE(players[i] != NULL);
    }
    bool away[RUNNERS] = {0}; // On the way after the last tick
    int side[RUNNERS] = {0}, crossed = 0, late = 0, last = 0, failed = 0;
    bool whole_again = false;
    for (uint32_t i = 0; last < 900 || !whole_again; i++) {
        PURR_REQUIRE(i < 20000u);
        now += t.step;
        if (t.stalls && last < 900 && roll(t.stalls) == 0) now += t.longest * (double)(1u + roll(64u)) / 64.0;
        purr_loopback_set_time(net, now);
        for (uint32_t p = 0; p < t.joined; p++) purr_client_update(players[p], now);
        if (t.hosted) purr_hosting_update(hosting, now);
        purr_shards_update(shards, now);
        if (t.fails && last > 120 && last < 900 && roll(t.fails) == 0) {
            failed++;
            lacks = roll(4u);
            if (lacks == 3u) {
                lacks = 0;
                PURR_REQUIRE(purr_shards_restart(shards, 1u + roll(2u), checkpoint, checkpoint_size, give_record, NULL, now));
            } else { // ...as the whole machine does, in the middle of an update for `lacks`
                purr_shards_destroy(shards);
                purr_loopback_destroy(net);
                net = purr_loopback_create(seed);
                purr_loopback_set_time(net, now);
                shards = purr_shards_recover(&d, checkpoint, checkpoint_size, give_record, NULL, now);
                PURR_REQUIRE(shards != NULL);
                lacks = 0;
                continue; // One that lacks a tick runs it first
            }
        }
        static state all;
        memset(&all, 0, sizeof all);
        int tick = -1;
        for (uint32_t k = 0; k < purr_shards_count(shards); k++) {
            const purr_world *w = purr_shards_world(shards, k);
            if (!w) continue;
            if (tick < 0) tick = w->Time.tick;
            PURR_CHECK(w->Time.tick == tick); // No shard is ahead of another
            if (w->Time.tick) compare(w, &all);
        }
        PURR_CHECK(!all.twice);
        if (tick > last + 1) late++;
        const state *k = whole_at(tick > 0 ? tick : 1);
        whole_again = all.mark_count == k->mark_count;
        for (uint32_t r = 0; r < of.runners; r++) {
            if (tick > last) { // Nobody's on the way for more than the time between two ticks
                if (away[r] && !all.here[r]) differs("the runner", r, tick, 0, 1);
                away[r] = !all.here[r] && tick > 1;
            }
            if (!all.here[r]) {
                whole_again = false;
                continue;
            }
            const int now_on = all.x[r] > 1.0f ? 1 : all.x[r] < -1.0f ? -1 : side[r];
            crossed += side[r] && now_on != side[r];
            side[r] = now_on;
        }
        last = tick;
        if (wrong) break;
    }
    PURR_CHECK(wrong == 0);
    PURR_CHECK(wrong || crossed > 60);
    PURR_CHECK(wrong || !t.fails || failed > 10);
    if (t.step > 1.5 / RATE || t.stalls) PURR_CHECK(wrong || late > 20); // Updates that ran more ticks than one
    forget_records();
    free(records);
    free(checkpoint);
    records = NULL;
    checkpoint = NULL;
    record_room = 0;
    for (uint32_t i = 0; i < t.joined; i++) purr_client_destroy(players[i]);
    purr_shards_destroy(shards);
    if (hosting) purr_hosting_destroy(hosting);
    hosting = NULL;
    purr_loopback_destroy(net);
    close_whole();
}

PURR_TEST(shards_what_crosses_runs_each_tick_once)
{
    run_split((times){.step = 1.0 / 240.0}, 1);
    run_split((times){.step = 1.0 / 60.0}, 2);
}

// An update that runs several ticks carries what they sent between them
PURR_TEST(shards_what_crosses_runs_each_tick_once_at_a_low_frame_rate)
{
    run_split((times){.step = 1.0 / 30.0}, 3);
    run_split((times){.step = 1.0 / 11.0}, 4);
}

// A machine that stops for a moment drops what it's too slow for, in every shard or in none: where a player of another
// machine is on one of them, the others keep what that one keeps
PURR_TEST(shards_what_crosses_runs_each_tick_once_after_a_stall)
{
    for (uint32_t seed = 10; seed < 14u; seed++) {
        run_split((times){.step = 1.0 / 60.0, .stalls = 12, .longest = 0.1}, seed);
        run_split((times){.step = 1.0 / 60.0, .stalls = 12, .longest = 0.3, .joined = 2}, seed);
        run_split((times){.step = 1.0 / 240.0, .stalls = 30, .longest = 1.2, .joined = 1}, seed);
    }
}

// A shard that starts later starts at the others' tick, and its ticks fall due when theirs do
PURR_TEST(shards_what_crosses_runs_each_tick_once_as_regions_split)
{
    run_split((times){.step = 1.0 / 240.0, .most_entities = 30}, 20);
    run_split((times){.step = 1.0 / 50.0, .most_entities = 30, .stalls = 20, .longest = 0.3, .joined = 1}, 21);
}

PURR_TEST(shards_what_crosses_runs_each_tick_once_on_a_dedicated_server)
{
    run_split((times){.step = 1.0 / 1000.0, .hosted = true}, 30);
    run_split((times){.step = 1.0 / 200.0, .stalls = 30, .longest = 0.4, .hosted = true}, 31);
}

// A tick takes everyone who comes together, and nobody waits for the next
PURR_TEST(shards_a_crowd_that_crosses_together_runs_each_tick_once)
{
    run_split((times){.step = 1.0 / 60.0, .together = true}, 40);
    run_split((times){.step = 1.0 / 30.0, .together = true, .joined = 2}, 41);
}

// What was on its way when a shard stopped, or the whole machine did, is there for the tick it was for
PURR_TEST(shards_what_crosses_runs_each_tick_once_after_a_shard_fails)
{
    for (uint32_t seed = 50; seed < 54u; seed++) run_split((times){.step = 1.0 / 60.0, .fails = 20}, seed);
}

// ---------------------------------------------------------------------------
// The shards of several machines: each server by a clock of its own

typedef struct machine {
    purr_server *server;
    purr_shard_agent *agent;
} machine;

static void started(machine *m, const purr_shard_action *a, const double at)
{
    purr_world *world = calloc(1, purr_game_api.world_size);
    PURR_REQUIRE(world != NULL);
    purr_game_api.shards->start(world, 1.0f / (float)RATE, NULL, 0, a->tick, a->config, a->config_size);
    if (a->shard == PURR_SHARD_ROOT) fill(world);
    m->server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = RATE, .world = world,
                                                       .closed = a->shard != PURR_SHARD_ROOT}, at);
    PURR_REQUIRE(m->server != NULL);
    m->agent = purr_shard_agent_create(&purr_game_api, m->server, a->shard, 0, false);
    PURR_REQUIRE(m->agent != NULL);
    purr_world_free(world);
    free(world);
}

// What goes to a shard that's behind waits there until it has come as far, and the region on the right is `behind` ticks
PURR_TEST(shards_what_comes_from_a_shard_ahead_waits_for_its_tick)
{
    for (uint32_t behind = 0; behind < 6u; behind++) {
        open_whole((crowd){24, -7, -1, false});
        purr_shard_coordinator *c = purr_shard_coordinator_create(&(purr_shard_coordinator_desc){
            .players = purr_game_players(&purr_game_api), .range = purr_game_api.shards->range, .dims = purr_game_api.shards->dims,
            .world = {{-16, -16, 0}, {16, 16, 0}}, .split = {2, 1, 1}}, 0.0);
        PURR_REQUIRE(c != NULL);
        machine machines[3] = {0};
        const purr_shard_action *actions;
        const uint32_t count = purr_shard_coordinator_actions(c, &actions);
        PURR_REQUIRE(count == 3u);
        for (uint32_t i = 0; i < count; i++) {
            started(&machines[actions[i].shard], &actions[i], actions[i].shard == 2u ? (double)behind / RATE : 0.0);
        }
        static state all;
        for (uint32_t frame = 1; frame <= 120u * 4u; frame++) {
            const double now = (double)frame / (4.0 * RATE);
            for (uint32_t i = 0; i < 3u; i++) {
                purr_server_update(machines[i].server, now);
                uint32_t size = 0;
                uint8_t *report = purr_shard_agent_report(machines[i].agent, &size);
                PURR_REQUIRE(purr_shard_coordinator_report(c, report, size));
                free(report);
            }
            purr_shard_coordinator_step(c, now);
            memset(&all, 0, sizeof all);
            for (uint32_t i = 0; i < 3u; i++) {
                uint32_t size = 0;
                uint8_t *told = purr_shard_coordinator_instructions(c, i, &size);
                if (told) PURR_REQUIRE(purr_shard_agent_apply(machines[i].agent, told, size));
                free(told);
                const purr_world *w = purr_server_world(machines[i].server);
                if (w->Time.tick) compare(w, &all);
            }
            PURR_CHECK(!all.twice);
            if (wrong) break;
        }
        PURR_CHECK(wrong == 0);
        uint32_t right = 0;
        for (uint32_t i = 0; i < of.runners; i++) right += all.here[i] && all.x[i] > 1.0f;
        PURR_CHECK(wrong || right == of.runners); // They have all gone across, and all came
        for (uint32_t i = 0; i < 3u; i++) {
            purr_shard_agent_destroy(machines[i].agent);
            purr_server_destroy(machines[i].server);
        }
        purr_shard_coordinator_destroy(c);
        close_whole();
    }
}
