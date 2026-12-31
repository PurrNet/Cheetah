#include "game.h"
#include "purr/shard_client.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// e2e/shards_events.purr: what's told to the match reaches every region. A dozen posts, most of them crossing the
// border twice a second, each hear every player who joins or leaves and every ring exactly once, whichever shard
// sent it and wherever the post was, also as regions split and merge, after a crash, and after one shard's.

#define PLAYERS 4u
#define POSTS 12
#define RINGS (40 + 30 + 25 + 20)
#define LETTERS (40 * 6 + 30 * 7 + 25 * 7 + 20 * 4)
#define ROOT_RINGS 20
#define BIT_FROM_1(n) ((INT64_C(1) << ((n) + 1)) - 2)
#define GUSTS (2 * (8 * 40 + 24 * 25 + 192)) // Two storms'

static const char *test; // Which one runs, for what it prints
static purr_loopback *net;
static purr_shards *shards;
static double now;
static uint32_t ticks_each = 1; // An update's: a server that's late runs several in one

// A player's machine, with what its local handlers heard
typedef struct machine {
    uint32_t index;
    purr_shard_client *client;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_event_log heard;
} machine;

static machine machines[PLAYERS];

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    *transport = purr_loopback_endpoint(net, 100u + 50u * ((const machine *)user)->index + shard);
    *server = purr_loopback_address(10u + shard);
    return true;
}

static void join(const uint32_t index)
{
    machine *m = &machines[index];
    m->index = index;
    m->heard = (purr_event_log){.taken = true};
    const purr_shard_client_desc d = {
        .client = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u + 50u * index),
                   .server = purr_loopback_address(10u), .lead = 2, .events = &m->heard},
        .reach = reach,
        .user = m,
    };
    m->client = purr_shard_client_create(&d, now);
    purr_local_init(&m->local);
}

static void part(const uint32_t index)
{
    machine *m = &machines[index];
    if (!m->client) return;
    purr_shard_client_destroy(m->client);
    purr_local_free(&m->local);
    purr_event_log_free(&m->heard);
    *m = (machine){0};
}

static void hear(machine *m)
{
    purr_view_worlds more[PURR_SESSION_VIEWS];
    uint32_t ids[PURR_SESSION_VIEWS];
    const uint32_t n = purr_shard_client_views(m->client, more, ids, PURR_SESSION_VIEWS);
    purr_frame_shards(more, n);
    purr_local_events(&m->local, &m->heard);
    const purr_view_worlds home = purr_client_view(purr_shard_client_home(m->client));
    purr_views_begin(&m->views, &m->devices);
    purr_frame(home.current, home.previous, home.alpha, home.verified, home.verified_previous, home.verified_alpha,
               &m->local, &m->views);
    purr_shard_client_mark_presented(m->client);
}

static void step(void)
{
    now += ticks_each / 60.0;
    purr_loopback_set_time(net, now);
    purr_shards_update(shards, now);
    for (uint32_t i = 0; i < PLAYERS; i++) {
        if (!machines[i].client) continue;
        purr_shard_client_update(machines[i].client, now);
        hear(&machines[i]);
    }
}

static void run(const double seconds)
{
    for (const double until = now + seconds; now < until;) step();
}


// What the shards own together
typedef struct totals {
    int posts;
    Post post[POSTS];
    int paid; // What the banks were paid
    int banks[2]; // Gusts they heard
    int bank_count;
    int bodies;
    uint32_t waiting;
    Tally tally; // Where it is: the root's, or lent, the newest copy
} totals;

static totals count(void)
{
    totals t = {0};
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_shard_status status;
        purr_shards_status(shards, i, &status);
        t.waiting += status.waiting;
        if (w->Tally.rung + w->Tally.joined + w->Tally.left > t.tally.rung + t.tally.joined + t.tally.left) t.tally = w->Tally;
        for (uint32_t index = 0; index < w->entities.next_unused; index++) {
            if (!w->entities.page[index >> PURR_ENTITY_PAGE_SHIFT]) {
                index |= (1u << PURR_ENTITY_PAGE_SHIFT) - 1u;
                continue;
            }
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (purr_entity_is_null(e) || purr_has_purr_ghost(w, e)) continue;
            if (purr_has_Bank(w, e)) {
                const Bank bank = purr_get_Bank(w, e);
                t.paid += bank.paid;
                if (t.bank_count < 2) t.banks[t.bank_count] = bank.gusts;
                t.bank_count++;
            }
            if (purr_has_Body(w, e)) t.bodies++;
            if (!purr_has_Post(w, e)) continue;
            const Post post = purr_get_Post(w, e);
            if (post.number < 0 || post.number >= POSTS) continue;
            t.post[post.number] = post;
            t.posts++;
        }
    }
    return t;
}

// Bytes of what the match was told that the shards still keep, for what may be on its way
static int told_kept(void)
{
    int bytes = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
        bytes += purr_list_count(w->purr_shard_state.told);
    }
    return bytes;
}

// Every post heard every one of them once. What's on its way is on no shard, so it waits for a moment when nothing is.
static void check_heard(const int joins, const int left)
{
    totals t = count();
    for (int i = 0; i < 900 && (t.posts != POSTS || t.bank_count != 2 || t.waiting || t.bodies != 2 * (joins - left)); i++) {
        step();
        t = count();
    }
    PURR_CHECK(t.posts == POSTS);
    for (int i = 0; i < POSTS; i++) {
        PURR_CHECK(t.post[i].joins == joins);
        PURR_CHECK(t.post[i].left == left);
        PURR_CHECK(t.post[i].rings == RINGS);
        PURR_CHECK(t.post[i].notes == LETTERS);
        PURR_CHECK(t.post[i].waited == RINGS);
        PURR_CHECK(t.post[i].gusts == GUSTS);
        if (t.post[i].joins != joins || t.post[i].left != left || t.post[i].rings != RINGS || t.post[i].waited != RINGS
            || t.post[i].gusts != GUSTS)
            printf("%s: post %d: %d joins of %d, %d left of %d, %d rings and %d later of %d, %d gusts of %d\n", test, i, t.post[i].joins, joins,
                   t.post[i].left, left, t.post[i].rings, t.post[i].waited, RINGS, t.post[i].gusts, GUSTS);
    }
    PURR_CHECK(t.bank_count == 2 && t.banks[0] == GUSTS && t.banks[1] == GUSTS); // Lent back and forth all the while
    PURR_CHECK(t.paid == 4 * RINGS); // Four posts pay, each across the border, once for each ring
    PURR_CHECK(t.bodies == 2 * (joins - left)); // Two posts make a body for each player, and each goes with its player
    // The handlers of no entity: once for the world
    PURR_CHECK(t.tally.joined == joins && t.tally.left == left && t.tally.rung == RINGS);
}

static int heard_known, heard_far; // Chimes of a bell that the machine that heard them had in a world of its own, and hadn't

// Of a bell's rings, those a machine missed
static int missed(const Heard *heard, const int rings)
{
    int n = 0;
    for (int64_t left = BIT_FROM_1(rings) & ~(heard->sure & heard->guessed); left; left &= left - 1) n++;
    return n;
}

// A machine that was there for all the rings heard each once, whichever region it was in, and the tally as it is
static void check_ears(const uint32_t index)
{
    const Ears *ears = &machines[index].local.Ears;
    const int rings = missed(&ears->root, ROOT_RINGS) + missed(&ears->bell7, 40) + missed(&ears->bell11, 30) + missed(&ears->bell13, 25);
    const int chimes = missed(&ears->chime7, 40) + missed(&ears->chime11, 30) + missed(&ears->chime13, 25);
    PURR_CHECK(ears->sure == ROOT_RINGS && ears->near == RINGS - ROOT_RINGS && ears->tally == RINGS);
    PURR_CHECK(rings == 0 && chimes == 0 && ears->again == 0 && ears->back == 0 && ears->wrong == 0);
    heard_known += ears->known;
    heard_far += ears->far;
    if (ears->sure != ROOT_RINGS || ears->near != RINGS - ROOT_RINGS || ears->tally != RINGS || rings || chimes || ears->again || ears->back)
        printf("%s: machine %u: %d rings and %d chimes missed, %d again, %d back, %d of the root's, %d of the regions', %d tally, %d changes\n",
               test, index, rings, chimes, ears->again, ears->back, ears->sure, ears->near, ears->tally, ears->changed);
}

// ...and every machine did, and its worlds are its shards'
static void check_machines(void)
{
    for (uint32_t i = 0; i < PLAYERS; i++) {
        const machine *m = &machines[i];
        if (!m->client) continue;
        check_ears(i);
        PURR_CHECK(m->local.Ears.rings == ROOT_RINGS && m->local.Ears.guessed == 0); // Nothing foretold went otherwise
        for (uint32_t k = 0; k < purr_shards_count(shards); k++) {
            const purr_client *c = purr_shard_client_session(m->client, k);
            if (!c) continue;
            const purr_client_status status = purr_client_status_of(c);
            PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        }
    }
}

static purr_shards_desc desc_of(void)
{
    return (purr_shards_desc){.game = &purr_game_api, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                              .split = {2, 1, 1}, .transports = transports};
}

static void begin(const char *name, const purr_shards_desc *d)
{
    test = name;
    now = 0;
    memset(machines, 0, sizeof machines);
    net = purr_loopback_create(3);
    shards = purr_shards_create(d, now);
}

static void finish(void)
{
    for (uint32_t i = 0; i < PLAYERS; i++) part(i);
    purr_shards_destroy(shards);
    purr_loopback_destroy(net);
}

PURR_TEST(shards_every_region_hears_what_the_match_is_told)
{
    const uint64_t dropped = purr_shard_dropped();
    const purr_shards_desc d = desc_of();
    begin("told", &d);
    PURR_REQUIRE(shards != NULL);
    step();
    for (uint32_t i = 0; i < 3u; i++) join(i);
    run(10.0);
    check_heard(3, 0);
    check_machines();
    // One leaves, and somebody else comes: the two still there hear of both
    part(1);
    run(22.0);
    join(3);
    run(2.0);
    check_heard(4, 1);
    PURR_CHECK(heard_known > 0 && heard_far > 0);
    PURR_CHECK(machines[0].local.Ears.joined == machines[2].local.Ears.joined);
    PURR_CHECK(machines[0].local.Ears.left == 1 && machines[2].local.Ears.left == 1);
    PURR_CHECK(purr_shard_dropped() == dropped);
    finish();
}

// The same for players whose packets take a while and get lost: their machines hear each once too
PURR_TEST(shards_machines_hear_once_over_a_slow_link)
{
    const purr_shards_desc d = desc_of();
    begin("slow link", &d);
    PURR_REQUIRE(shards != NULL);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05, .jitter = 0.01, .loss = 0.02});
    step();
    for (uint32_t i = 0; i < 3u; i++) join(i);
    run(14.0);
    check_heard(3, 0);
    check_machines();
    PURR_CHECK(purr_shard_client_moves(machines[0].client) > 2); // They went over the border with their bodies
    finish();
}

// How busy each shard is, as a host would measure it
static float loads[64];

static float busy(void *user, const uint32_t shard)
{
    (void)user;
    return shard < 64u ? loads[shard] : 0.9f;
}

static void load_all(const float load)
{
    for (int i = 0; i < 64; i++) loads[i] = load;
}

// A world of one shard, whose regions split as they ring and players come and go, and come back together into the root
PURR_TEST(shards_regions_that_split_and_merge_miss_nothing)
{
    const uint64_t dropped = purr_shard_dropped();
    purr_shards_desc d = desc_of();
    d.split[0] = 1;
    d.busiest = 0.5f;
    d.busy = busy;
    load_all(0.3f);
    begin("split and merge", &d);
    PURR_REQUIRE(shards != NULL);
    join(0);
    run(2.0);
    load_all(0.9f); // Every shard there is, and any that's made, is struggling
    for (uint32_t i = 1; i < PLAYERS; i++) {
        run(0.7);
        join(i);
    }
    run(1.0);
    part(1); // It has left once the server hasn't heard it for some twenty seconds
    run(4.0);
    PURR_CHECK(purr_shards_count(shards) > 2);
    part(2);
    run(4.0);
    check_heard(4, 0);
    // Quiet: into one again, as they leave and others come
    load_all(0.0f);
    run(11.0);
    for (int i = 0; i < 20; i++) run(0.5);
    join(1);
    run(5.0);
    check_heard(5, 2);
    for (uint32_t i = 1; i < purr_shards_count(shards); i++) PURR_CHECK(purr_shards_server(shards, i) == NULL);
    // Nothing is kept for good
    PURR_CHECK(told_kept() == 0);
    PURR_CHECK(purr_shard_dropped() == dropped);
    check_ears(0);
    finish();
}

static uint32_t rolled;

static uint32_t roll(const uint32_t n)
{
    rolled = rolled * 1664525u + 1013904223u;
    return (rolled >> 8) % n;
}

// A journal in memory: each shard's records since the last checkpoint
typedef struct kept {
    uint8_t *checkpoint;
    uint32_t checkpoint_size;
    struct { uint8_t *data; uint32_t size; } records[64][2048];
    uint32_t counts[64];
} kept;

static kept journal;

static void forget_records(void)
{
    for (uint32_t i = 0; i < 64u; i++) {
        for (uint32_t k = 0; k < journal.counts[i]; k++) free(journal.records[i][k].data);
        journal.counts[i] = 0;
    }
}

static void keep_record(void *user, const uint32_t shard, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    (void)tick;
    if (shard >= 64u || journal.counts[shard] >= 2048u) return;
    uint8_t *copy = malloc(size);
    memcpy(copy, record, size);
    journal.records[shard][journal.counts[shard]].data = copy;
    journal.records[shard][journal.counts[shard]++].size = size;
}

static void keep_checkpoint(void *user, const uint8_t *data, const uint32_t size)
{
    (void)user;
    free(journal.checkpoint);
    journal.checkpoint = malloc(size);
    memcpy(journal.checkpoint, data, size);
    journal.checkpoint_size = size;
    forget_records();
}

static bool give_record(void *user, const uint32_t shard, const uint32_t index, const uint8_t **record, uint32_t *size)
{
    (void)user;
    if (shard >= 64u || index >= journal.counts[shard]) return false;
    *record = journal.records[shard][index].data;
    *size = journal.records[shard][index].size;
    return true;
}

// Regions that split and merge at any moment as they ring, some of whose machines fail when `failing`, each going on from
// its checkpoint and what was kept since
static void come_and_go(const uint32_t seed, const bool failing)
{
    rolled = seed * 7919u + 1u;
    memset(&journal, 0, sizeof journal);
    purr_shards_desc d = desc_of();
    d.split[0] = 1u + seed % 3u;
    d.busiest = 0.5f;
    d.busy = busy;
    if (failing) {
        d.journal = keep_record;
        d.checkpoint = keep_checkpoint;
        d.checkpoint_seconds = 1.7;
    }
    load_all(0.3f);
    begin(failing ? "come, go and fail" : "come and go", &d);
    PURR_REQUIRE(shards != NULL);
    step();
    join(0);
    int joins = 1, failed = 0;
    for (int i = 0; i < 60; i++) {
        for (int at = 0; at < 64; at++) {
            if (roll(6) == 0) loads[at] = roll(3) == 0 ? 0.9f : roll(2) ? 0.0f : 0.3f;
        }
        if (joins < (int)PLAYERS && roll(5) == 0) join((uint32_t)joins++);
        if (journal.checkpoint && roll(5) == 0) {
            const uint32_t which = 1u + roll(purr_shards_count(shards));
            if (which < purr_shards_count(shards) && purr_shards_server(shards, which)) {
                PURR_REQUIRE(purr_shards_restart(shards, which, journal.checkpoint, journal.checkpoint_size, give_record, NULL, now));
                failed++;
            }
        }
        run(0.05 + roll(20) * 0.017);
    }
    load_all(0.3f);
    run(4.0);
    PURR_CHECK(purr_shards_count(shards) > 2 && joins == (int)PLAYERS && (failed > 2) == failing);
    check_heard(joins, 0);
    run(1.0);
    if (!failing) check_ears(0); // A machine whose one region failed as it rang may have missed that
    finish();
    forget_records();
    free(journal.checkpoint);
}

// One that borrowed the tally and one whose posts are leaving among them
PURR_TEST(shards_regions_that_come_and_go_as_they_ring_miss_nothing)
{
    static const uint32_t seeds[] = {11, 35, 3, 7, 13, 1};
    for (uint32_t k = 0; k < 6u; k++) {
        ticks_each = k < 2u ? 1u : 3u;
        come_and_go(seeds[k], false);
    }
    ticks_each = 1;
}

// A region that failed is given again what the others sent it, some of it after an entity that heard that where it was
PURR_TEST(shards_regions_that_come_go_and_fail_miss_nothing)
{
    static const uint32_t seeds[] = {245, 250, 281};
    for (uint32_t k = 0; k < 3u; k++) come_and_go(seeds[k], true);
}

// One region's machine failing again and again as it rings, then all of them in every other run: each goes on from its
// checkpoint and what was kept since. What the others were sending it as it stopped comes again
PURR_TEST(shards_restarted_as_they_ring_miss_nothing)
{
    static const int seeds[] = {2, 26, 8, 42}; // Moments at which something was on its way
    for (int k = 0; k < 4; k++) {
        const int seed = seeds[k];
        memset(&journal, 0, sizeof journal);
        purr_shards_desc d = desc_of();
        d.journal = keep_record;
        d.checkpoint = keep_checkpoint;
        d.checkpoint_seconds = 1.7;
        begin("restart", &d);
        PURR_REQUIRE(shards != NULL);
        step();
        for (uint32_t i = 0; i < 3u; i++) join(i);
        run(2.0 + seed * 0.013);
        PURR_REQUIRE(journal.checkpoint != NULL);
        for (int i = 0; i < 6; i++) {
            PURR_REQUIRE(purr_shards_restart(shards, 1u + (uint32_t)i % 2u, journal.checkpoint, journal.checkpoint_size,
                                             give_record, NULL, now));
            run(0.3 + ((seed * 7 + i * 5) % 11) * 0.017);
        }
        if (k % 2) { // Then the whole world's
            for (uint32_t i = 0; i < PLAYERS; i++) part(i);
            purr_shards_destroy(shards);
            shards = purr_shards_recover(&d, journal.checkpoint, journal.checkpoint_size, give_record, NULL, now);
            PURR_REQUIRE(shards != NULL);
        }
        run(6.0);
        check_heard(3, 0);
        finish();
        forget_records();
        free(journal.checkpoint);
    }
}
