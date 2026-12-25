#include "game.h"
#include "purr/shard_coordinator.h"
#include "purr/shards.h"
#include "purr_test.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// e2e/shards.purr on the engine's orchestrator: the root and regions split at
// x = 0, a client watching each shard over a loopback network. Nothing is
// ever owned by two shards at once, no coin is made or lost, what waits on a
// border gets done, and every client keeps its shard's world tick for tick.

#define CLIENTS 8u

static purr_loopback *net;
static purr_shards *shards;
static purr_client *clients[CLIENTS];
static double now;
static int most_dying; // The most couriers seen waiting to go at once

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

static purr_shards_desc desc_of(const uint32_t most)
{
    return (purr_shards_desc){
        .game = &purr_game_api,
        .tick_rate = 60,
        .world = {{-40.0, -10.0, 0.0}, {40.0, 10.0, 0.0}},
        .split = {2, 1, 1},
        .most_entities = most,
        .transports = transports,
    };
}

// A client watching each shard, as one player of the world: it joins at the
// root, and each region takes it with the cookie the root gave it
static void watch(const uint32_t shard)
{
    if (shard >= CLIENTS || clients[shard]) return;
    uint64_t cookie = 0;
    if (shard != PURR_SHARD_ROOT) {
        if (!clients[PURR_SHARD_ROOT]) return;
        const purr_client_status root = purr_client_status_of(clients[PURR_SHARD_ROOT]);
        if (root.state != PURR_SESSION_CONNECTED || !root.cookie) return;
        cookie = root.cookie;
    }
    const purr_client_desc d = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 100u + shard),
                                .server = purr_loopback_address(10u + shard), .lead = 2, .cookie = cookie};
    clients[shard] = purr_client_create(&d, now);
}

typedef struct totals {
    int owned[128]; // By mover id (the banks are 100 and 101): how many shards own it
    int distinct;   // Ids some shard owns
    int64_t coins, wallets, left, received; // Of what shards own
    int64_t purses; // Couriers' not paid yet
    int dying;      // Couriers whose destroy waits for their bank
    int tickers, counted; // Movers with a task counting ticks, and what they counted
    int fuses, burned, tipped, spent; // Movers with a task an async function is, its ticks, its tips, those at their end
    int late, slow; // Ticks those tasks' starts waited on a border, and what they did once started
    int duns, asked, begun, levied, levies; // Movers that start a bank's own task, those that have; its starts, ticks, ends
    int dunned; // Ticks those starts waited on a border
    int bag_owned[20]; // By the id of the mover that spawned it: how many shards own its bag
    int bags, carried; // Bags owned, and those owned where their mover is
} totals;

static void gather(const purr_world *w, totals *t)
{
    for (uint32_t p = 0; p < w->entities.pages; p++) {
        if (!w->entities.page[p]) continue;
        for (uint32_t k = 0; k < (1u << PURR_ENTITY_PAGE_SHIFT); k++) {
            const uint32_t index = (p << PURR_ENTITY_PAGE_SHIFT) + k;
            if (index >= w->entities.next_unused) break;
            const purr_entity e = purr_entity_in_slot(&w->entities, index);
            if (!purr_entity_is_null(e) && purr_has_Bag(w, e) && !purr_has_purr_ghost(w, e)) {
                const Bag bag = purr_get_Bag(w, e);
                if (bag.id >= 0 && bag.id < 20) t->bag_owned[bag.id]++;
                t->bags++;
                if (purr_entity_alive(&w->entities, bag.holder) && !purr_has_purr_ghost(w, bag.holder)) t->carried++;
            }
            if (purr_entity_is_null(e) || !purr_has_Mover(w, e) || purr_has_purr_ghost(w, e)) continue;
            const Mover m = purr_get_Mover(w, e);
            if (m.id < 0 || m.id >= 128) continue;
            if (!t->owned[m.id]++) t->distinct++;
            t->wallets += m.wallet;
            if (purr_has_Bank(w, e)) {
                const Bank b = purr_get_Bank(w, e);
                t->coins += b.coins;
                t->received += b.received;
            }
            if (purr_has_Levied(w, e)) {
                const Levied l = purr_get_Levied(w, e);
                t->begun += l.begun;
                t->levied += l.ticks;
                t->levies += l.ended;
            }
            if (purr_has_Transfer(w, e)) t->left += purr_get_Transfer(w, e).left;
            if (purr_has_Courier(w, e)) t->purses += purr_get_Courier(w, e).purse;
            if (purr_has_purr_dying(w, e)) t->dying++;
            if (purr_has_Ticker(w, e)) {
                t->tickers++;
                t->counted += purr_get_Ticker(w, e).counted;
            }
            if (purr_has_Dun(w, e)) {
                const Dun d = purr_get_Dun(w, e);
                t->duns++;
                if (d.asked) {
                    t->asked++;
                    t->dunned += d.asked - 1 - d.at;
                }
            }
            if (purr_has_Fuse(w, e)) {
                const Fuse f = purr_get_Fuse(w, e);
                t->fuses++;
                t->burned += f.burned;
                t->tipped += f.paid;
                if (f.started) t->late += f.started - 1 - f.at;
                if (f.ended) {
                    t->spent++;
                    t->slow += f.ended - (f.started - 1) - 404;
                }
            }
        }
    }
}

// What shards own. Something on its way between shards is owned by none for
// a tick or two, so what they own together never adds up to more than there
// is, and to all of it whenever nothing is on its way.
static totals count(void)
{
    totals t = {0};
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (w) gather(w, &t);
    }
    return t;
}

static void step(void)
{
    now += 1.0 / 120.0;
    purr_loopback_set_time(net, now);
    purr_shards_update(shards, now);
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) watch(i);
    for (uint32_t i = 0; i < CLIENTS; i++) {
        if (clients[i]) purr_client_update(clients[i], now);
    }
}

static void run(const double seconds, const bool check)
{
    const double until = now + seconds;
    while (now < until) {
        step();
        if (!check) continue;
        const totals t = count();
        for (int id = 0; id < 128; id++) PURR_CHECK(t.owned[id] <= 1); // Never two shards' at once
        for (int id = 0; id < 20; id++) PURR_CHECK(t.bag_owned[id] <= 1);
        PURR_CHECK(t.coins + t.wallets + t.purses <= 2372);         // Nothing made from nowhere
        if (t.dying > most_dying) most_dying = t.dying;
    }
}

static void begin_with(const purr_shards_desc *d)
{
    now = 0;
    most_dying = 0;
    memset(clients, 0, sizeof clients);
    net = purr_loopback_create(7);
    shards = purr_shards_create(d, now);
}

static void begin(const uint32_t most)
{
    const purr_shards_desc d = desc_of(most);
    begin_with(&d);
}

static void finish(void)
{
    for (uint32_t i = 0; i < CLIENTS; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_shards_destroy(shards);
    shards = NULL;
    purr_loopback_destroy(net);
}

// Private slots may differ between shards. Every live local key must resolve
// to exactly its own slot, including ghosts, after handoff and reclamation.
static void check_away(const uint32_t of)
{
    const purr_world *w = purr_shards_world(shards, of);
    if (!w) return;
    for (uint32_t slot = 0; slot < w->entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (purr_entity_is_null(e)) continue;
        PURR_CHECK(purr_entity_slot_index(&w->entities, e) == slot);
    }
}

// Once everything that waited got done: at a moment nothing is on its way
// between shards, every mover and both banks are owned once, and every coin is
// where it was paid to
static void check_done(void)
{
    totals t = count();
    for (int tries = 0; (t.distinct != 22 || t.carried != 5) && tries < 600; tries++) {
        step();
        t = count();
    }
    PURR_CHECK(t.distinct == 22);
    PURR_CHECK(t.bags == 5 && t.carried == 5); // Every bag, with no position, where its mover is
    for (int id = 0; id < 20; id++) PURR_CHECK(t.owned[id] == 1);
    for (int id = 50; id < 56; id++) PURR_CHECK(t.owned[id] == 0); // Every courier went...
    PURR_CHECK(t.purses == 0 && t.dying == 0);                     // ...having paid
    PURR_CHECK(t.owned[100] == 1 && t.owned[101] == 1);
    PURR_CHECK(t.wallets == 0);    // Every coin paid...
    PURR_CHECK(t.received == 200); // ...arrived once
    PURR_CHECK(t.coins == 2372);   // ...and the banks' transfers made and lost nothing, the tasks' 52 coins among them
    PURR_CHECK(t.left == 0);       // Both banks' transfers, done
    PURR_CHECK(t.tickers == 4 && t.counted == 4 * 600); // Every tick of every task, wherever its mover was
    // ...and of every task that is an async function's, started once with the World: each came to its end with every
    // tick counted and every tip paid once, the coins it and the task it started paid the banks among the 2372
    PURR_CHECK(t.fuses == 4 && t.spent == 4 && t.burned == 4 * 400 && t.tipped == 4 * 4);
    PURR_CHECK(t.late >= 0 && t.slow >= 0);
    // ...and of every task a mover started for a bank, with the component its Edit held: the bank's own, started once
    // each (a start that waited on a border left nothing), which counted each of its 200 ticks on the bank's component
    // once and came to its end
    PURR_CHECK(t.duns == 4 && t.asked == 4);
    PURR_CHECK(t.begun == 4 && t.levies == 4 && t.levied == 4 * 200);
    PURR_CHECK(t.dunned >= 0);
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) check_away(i);
}

static void check_clients(const uint32_t count_of)
{
    for (uint32_t i = 0; i < count_of && i < CLIENTS; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0); // Every client's world was its shard's, tick for tick
    }
}

PURR_TEST(shards_move_entities_and_wait_on_borders_without_losing_anything)
{
    const uint64_t dropped = purr_shard_dropped();
    begin(0);
    PURR_REQUIRE(shards != NULL);
    PURR_CHECK(purr_shards_count(shards) == 3);
    run(1.0, false); // Main's entities go from the root to the regions
    run(20.0, true);
    check_done();
    // Both regions held ghosts of each other's movers near the border
    purr_shard_status a, b;
    purr_shards_status(shards, 1, &a);
    purr_shards_status(shards, 2, &b);
    PURR_CHECK(a.owned > 0 && b.owned > 0);
    PURR_CHECK(a.ghosts > 0 && b.ghosts > 0);
    PURR_CHECK(a.waiting == 0 && b.waiting == 0);
    PURR_CHECK(most_dying > 0); // A courier's destroy waited for the bank across the border
    // A task's start waited too, with the system's row that makes it (one of its banks was another shard's), and so
    // did what the tasks changed once they had waited
    const totals at_end = count();
    PURR_CHECK(at_end.late > 0);
    PURR_CHECK(at_end.slow > 0);
    PURR_CHECK(at_end.dunned > 0); // ...and the start of a bank's own task, by a mover on the other side
    PURR_CHECK(purr_shard_dropped() == dropped); // Nothing across a border was dropped
    check_clients(3);
    finish();
}

PURR_TEST(shards_restore_a_checkpoint_and_go_on)
{
    begin(0);
    PURR_REQUIRE(shards != NULL);
    run(4.0, true);
    uint32_t size = 0;
    uint8_t *saved = purr_shards_save(shards, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    const totals before = count();
    for (uint32_t i = 0; i < CLIENTS; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_shards_destroy(shards);
    const purr_shards_desc d = desc_of(0);
    shards = purr_shards_load(&d, saved, size, now);
    free(saved);
    PURR_REQUIRE(shards != NULL);
    const totals after = count();
    PURR_CHECK(after.distinct == before.distinct);
    PURR_CHECK(after.coins == before.coins && after.wallets == before.wallets);
    run(20.0, true);
    check_done();
    check_clients(3);
    finish();
}

PURR_TEST(shards_split_a_crowded_region)
{
    begin(8);
    PURR_REQUIRE(shards != NULL);
    run(1.0, false);
    run(20.0, true);
    PURR_CHECK(purr_shards_count(shards) > 3); // A region with more than 8 split
    check_done();
    check_clients(purr_shards_count(shards));
    finish();
}

static void check_one_shard(void);

PURR_TEST(shards_merge_quiet_regions)
{
    const uint64_t dropped = purr_shard_dropped();
    begin(1000); // Splits past 1,000; two regions owning a quarter of that together merge
    PURR_REQUIRE(shards != NULL);
    run(1.0, false);
    run(20.0, true);
    // The two regions are one, and that one the root's: the world is one shard
    // again, the others ended, and nothing was lost on the way
    check_one_shard();
    check_done();
    PURR_CHECK(purr_shard_dropped() == dropped);
    check_clients(1);
    finish();
}

// The world is one shard again: the root's region is all of it, and every
// other shard has ended
static void check_one_shard(void)
{
    purr_shard_box box;
    PURR_CHECK(purr_shards_region(shards, PURR_SHARD_ROOT, &box));
    for (uint32_t k = 0; k < 3u; k++) PURR_CHECK(box.lo[k] == -INFINITY && box.hi[k] == INFINITY);
    for (uint32_t i = 1; i < purr_shards_count(shards); i++) {
        PURR_CHECK(purr_shards_server(shards, i) == NULL);
        PURR_CHECK(!purr_shards_region(shards, i, &box));
    }
}

// How busy each shard is, as a host would measure it
static float busy_of[64];

static float busy(void *user, const uint32_t shard)
{
    (void)user;
    return shard < 64u ? busy_of[shard] : 0.0f;
}

PURR_TEST(shards_split_a_busy_region_and_merge_quiet_ones)
{
    const uint64_t dropped = purr_shard_dropped();
    memset(busy_of, 0, sizeof busy_of);
    purr_shards_desc d = desc_of(0); // No limit by entities: by load alone
    d.busiest = 0.5f;
    d.busy = busy;
    busy_of[1] = busy_of[2] = 0.3f; // Under the most, too busy to merge
    begin_with(&d);
    PURR_REQUIRE(shards != NULL);
    run(1.0, false);
    // The left region's shard is busy for a while: it splits, and only it
    busy_of[1] = 0.9f;
    run(4.0, true);
    const uint32_t split = purr_shards_count(shards);
    PURR_CHECK(split > 3);
    purr_shard_box left, right;
    PURR_CHECK(purr_shards_region(shards, 1, &left) && left.hi[0] < 0.0);
    PURR_CHECK(purr_shards_region(shards, 2, &right) && right.lo[0] == 0.0 && right.hi[0] == INFINITY);
    for (uint32_t i = 3; i < split; i++) {
        purr_shard_box box;
        PURR_CHECK(purr_shards_region(shards, i, &box) && box.hi[0] <= 0.0); // Cut from the left
    }
    // Then everything's quiet: the regions merge back, one at a time, into one
    memset(busy_of, 0, sizeof busy_of);
    run(20.0, true);
    check_one_shard();
    check_done(); // A merge's trees too big for a frame went by download: a game with no commands takes those too
    PURR_CHECK(purr_shard_dropped() == dropped);
    check_clients(1);
    finish();
}

// A world that starts as one shard, the root, owning all of it: it splits as
// its shard gets busy, and comes back together into the root as it quiets
PURR_TEST(shards_a_world_of_one_shard_splits_on_demand_and_comes_back_together)
{
    const uint64_t dropped = purr_shard_dropped();
    memset(busy_of, 0, sizeof busy_of);
    purr_shards_desc d = desc_of(0);
    d.split[0] = 1;
    d.busiest = 0.5f;
    d.busy = busy;
    busy_of[0] = 0.3f;
    begin_with(&d);
    PURR_REQUIRE(shards != NULL);
    PURR_CHECK(purr_shards_count(shards) == 1);
    check_one_shard();
    run(1.0, true);
    for (int i = 0; i < 64; i++) busy_of[i] = 0.9f; // Every shard there is, and any that's made, is struggling
    run(6.0, true);
    PURR_CHECK(purr_shards_count(shards) > 2); // Split, and split again
    uint32_t owning = 0;
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        purr_shard_status st;
        purr_shards_status(shards, i, &st);
        owning += st.owned > 0 ? 1u : 0u;
    }
    PURR_CHECK(owning > 1); // What's in the world is spread over them
    memset(busy_of, 0, sizeof busy_of);
    run(30.0, true);
    check_one_shard();
    check_done();
    PURR_CHECK(purr_shard_dropped() == dropped);
    check_clients(1);
    finish();
}

// A journal in memory: each shard's records since the last checkpoint, which
// a checkpoint clears
typedef struct kept {
    uint8_t *checkpoint;
    uint32_t checkpoint_size;
    uint32_t checkpoints;
    uint8_t **records[16];
    uint32_t *sizes[16];
    uint32_t counts[16], rooms[16];
} kept;

static kept journal;

static void forget_records(void)
{
    for (uint32_t i = 0; i < 16u; i++) {
        for (uint32_t k = 0; k < journal.counts[i]; k++) free(journal.records[i][k]);
        journal.counts[i] = 0;
    }
}

static void keep_record(void *user, const uint32_t shard, const uint32_t tick, const uint8_t *record, const uint32_t size)
{
    (void)user;
    (void)tick;
    if (shard >= 16u) return;
    if (journal.counts[shard] == journal.rooms[shard]) {
        journal.rooms[shard] = journal.rooms[shard] ? journal.rooms[shard] * 2u : 256u;
        journal.records[shard] = realloc(journal.records[shard], journal.rooms[shard] * sizeof *journal.records[shard]);
        journal.sizes[shard] = realloc(journal.sizes[shard], journal.rooms[shard] * sizeof *journal.sizes[shard]);
    }
    uint8_t *copy = malloc(size);
    memcpy(copy, record, size);
    journal.records[shard][journal.counts[shard]] = copy;
    journal.sizes[shard][journal.counts[shard]++] = size;
}

static void keep_checkpoint(void *user, const uint8_t *data, const uint32_t size)
{
    (void)user;
    free(journal.checkpoint);
    journal.checkpoint = malloc(size);
    memcpy(journal.checkpoint, data, size);
    journal.checkpoint_size = size;
    journal.checkpoints++;
    forget_records(); // The ones before it aren't needed
}

static bool give_record(void *user, const uint32_t shard, const uint32_t index, const uint8_t **record, uint32_t *size)
{
    (void)user;
    if (shard >= 16u || index >= journal.counts[shard]) return false;
    *record = journal.records[shard][index];
    *size = journal.sizes[shard][index];
    return true;
}

static bool changed_wallet;

static void tick_with_changed_rules(void *world, const purr_jobs *jobs)
{
    purr_game_api.tick(world, jobs);
    purr_world *w = world;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Mover(w, e)) continue;
        Mover m = purr_get_Mover(w, e);
        m.wallet ^= 1;
        purr_set_Mover(w, e, m);
        changed_wallet = true;
        break;
    }
}

PURR_TEST(shards_reject_divergent_replay_after_decoding_a_checkpoint)
{
    memset(&journal, 0, sizeof journal);
    purr_shards_desc d = desc_of(0);
    d.split[0] = 1;
    d.transports = NULL;
    d.journal = keep_record;
    purr_shards *source = purr_shards_create(&d, 0.0);
    PURR_REQUIRE(source != NULL);
    purr_shards_update(source, 0.1);
    uint32_t size = 0;
    uint8_t *saved = purr_shards_save(source, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    forget_records();
    purr_shards_update(source, 0.2);
    PURR_REQUIRE(journal.counts[PURR_SHARD_ROOT] > 0);
    const uint64_t expected = purr_game_api.hash_world(purr_shards_world(source, PURR_SHARD_ROOT));
    purr_shards_destroy(source);

    // Model a release that changes match rules while keeping the checkpoint reader and world layout, and that
    // the checkpoint's own identity doesn't tell from the build that made it (a handwritten table, or C the
    // identity doesn't cover): the replay is what's left to catch it.
    purr_game changed = purr_game_api;
    changed.tick = tick_with_changed_rules;
    changed_wallet = false;
    d.game = &changed;
    d.journal = NULL;
    purr_shards *recovered = purr_shards_recover(&d, saved, size, give_record, NULL, 0.2);
    PURR_CHECK(changed_wallet); // Recovery decoded the checkpoint and reached the changed tick.
    PURR_CHECK(recovered == NULL);
    if (recovered) purr_shards_destroy(recovered);

    d.game = &purr_game_api;
    recovered = purr_shards_recover(&d, saved, size, give_record, NULL, 0.2);
    PURR_CHECK(recovered != NULL);
    if (recovered) {
        PURR_CHECK(purr_game_api.hash_world(purr_shards_world(recovered, PURR_SHARD_ROOT)) == expected);
        purr_shards_destroy(recovered);
    }
    forget_records();
    free(journal.records[PURR_SHARD_ROOT]);
    free(journal.sizes[PURR_SHARD_ROOT]);
    free(saved);
}

// A checkpoint is its build's alone. With no record since it nothing is run again, so nothing of the replay
// could tell another build's rules from the ones that made the world: until the checkpoint said who made it,
// such a world went on under any build that could read its layout, on rules it was never run with.
PURR_TEST(shards_refuse_a_checkpoint_of_another_build_with_no_records_since)
{
    memset(&journal, 0, sizeof journal);
    purr_shards_desc d = desc_of(0);
    d.transports = NULL;
    purr_shards *source = purr_shards_create(&d, 0.0);
    PURR_REQUIRE(source != NULL);
    purr_shards_update(source, 0.1);
    uint32_t size = 0;
    uint8_t *saved = purr_shards_save(source, &size);
    PURR_REQUIRE(saved != NULL && size > 0);
    const uint64_t expected = purr_game_api.hash_world(purr_shards_world(source, PURR_SHARD_ROOT));

    purr_game changed = purr_game_api;
    uint8_t changed_simulation[32];
    memcpy(changed_simulation, purr_game_api.simulation, 32);
    changed_simulation[5] ^= 0x40u;
    changed.simulation = changed_simulation;
    changed.tick = tick_with_changed_rules;
    changed_wallet = false;
    purr_shards_desc other = d;
    other.game = &changed;
    PURR_CHECK(purr_shard_checkpoint_fits(saved, size, changed.simulation, changed.hash) == PURR_SHARD_CHECKPOINT_OTHER_BUILD);
    PURR_CHECK(purr_shards_load(&other, saved, size, 0.2) == NULL);
    PURR_CHECK(purr_shards_recover(&other, saved, size, give_record, NULL, 0.2) == NULL); // No records: nothing to run
    PURR_CHECK(!changed_wallet); // None of its rules ran on the world

    // Nor is one shard started again from another build's checkpoint beside the rest
    uint32_t other_size = 0;
    uint8_t *others = purr_shard_checkpoint_rewrite(saved, size, NULL, NULL, changed.simulation, changed.hash, &other_size);
    PURR_REQUIRE(others != NULL);
    PURR_CHECK(!purr_shards_restart(source, 1, others, other_size, give_record, NULL, 0.2));
    PURR_CHECK(purr_shards_world(source, 1) != NULL); // ...and the shard it has is left running

    // The build that made it goes on from it, where it was
    PURR_CHECK(purr_shard_checkpoint_fits(saved, size, purr_game_api.simulation, purr_game_api.hash) == PURR_SHARD_CHECKPOINT_FITS);
    purr_shards *recovered = purr_shards_recover(&d, saved, size, give_record, NULL, 0.2);
    PURR_REQUIRE(recovered != NULL);
    PURR_CHECK(purr_game_api.hash_world(purr_shards_world(recovered, PURR_SHARD_ROOT)) == expected);
    purr_shards_destroy(recovered);

    // The one way across builds: the world at rest, sealed by the build that has it, then rewritten for the
    // other, which takes it up with no journal
    uint32_t sealed_size = 0;
    uint8_t *sealed = NULL;
    for (int i = 0; i < 600 && !sealed; i++) {
        purr_shards_update(source, 0.2 + (double)i / 120.0);
        sealed = purr_shards_seal(source, &sealed_size);
    }
    PURR_REQUIRE(sealed != NULL);
    purr_shard_checkpoint_id id;
    PURR_REQUIRE(purr_shard_checkpoint_identity(sealed, sealed_size, &id));
    PURR_CHECK(id.sealed && memcmp(id.simulation, purr_game_api.simulation, 32) == 0 && id.layout == purr_game_api.hash);
    PURR_CHECK(purr_shards_load(&other, sealed, sealed_size, 9.0) == NULL); // Sealed or not, it's its build's until rewritten
    uint32_t taken_size = 0;
    uint8_t *taken = purr_shard_checkpoint_rewrite(sealed, sealed_size, NULL, NULL, changed.simulation, changed.hash, &taken_size);
    PURR_REQUIRE(taken != NULL);
    purr_shards *upgraded = purr_shards_load(&other, taken, taken_size, 9.0);
    PURR_REQUIRE(upgraded != NULL);
    PURR_CHECK(purr_shards_count(upgraded) == purr_shards_count(source));
    purr_shards_update(upgraded, 9.1);
    purr_shards_update(upgraded, 9.2);
    PURR_CHECK(changed_wallet); // On the new build's rules from here
    uint32_t next_size = 0;
    uint8_t *next = purr_shards_save(upgraded, &next_size);
    purr_shard_checkpoint_id next_id;
    PURR_REQUIRE(next && purr_shard_checkpoint_identity(next, next_size, &next_id));
    PURR_CHECK(memcmp(next_id.simulation, changed.simulation, 32) == 0 && !next_id.sealed);
    PURR_CHECK(next_id.world_id[0] == id.world_id[0] && next_id.world_id[1] == id.world_id[1] && next_id.sequence > id.sequence);
    free(next);
    purr_shards_destroy(upgraded);
    purr_shards_destroy(source);
    free(taken);
    free(sealed);
    free(others);
    free(saved);
}

static void crash_and_recover(const uint32_t most)
{
    memset(&journal, 0, sizeof journal);
    now = 0;
    most_dying = 0;
    memset(clients, 0, sizeof clients);
    net = purr_loopback_create(7);
    purr_shards_desc d = desc_of(most);
    d.journal = keep_record;
    d.checkpoint = keep_checkpoint;
    d.checkpoint_seconds = 3.0;
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    run(1.0, false);
    run(7.5, true); // Checkpoints at about 3 and 6 seconds, then records since
    PURR_REQUIRE(journal.checkpoints >= 2);
    // As each shard is when it stops for good, no checkpoint since
    const uint32_t count = purr_shards_count(shards);
    if (most) PURR_CHECK(count > 3u); // It split before it stopped
    uint32_t ticks[8];
    uint64_t hashes[8];
    for (uint32_t i = 0; i < count && i < 8u; i++) {
        if (!purr_shards_world(shards, i)) continue;
        ticks[i] = (uint32_t)((const purr_world *)purr_shards_world(shards, i))->Time.tick;
        hashes[i] = purr_game_api.hash_world(purr_shards_world(shards, i));
    }
    for (uint32_t i = 0; i < CLIENTS; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_shards_destroy(shards);
    // Started again from the last checkpoint and the records since: every shard as it was
    shards = purr_shards_recover(&d, journal.checkpoint, journal.checkpoint_size, give_record, NULL, now);
    PURR_REQUIRE(shards != NULL);
    PURR_CHECK(purr_shards_count(shards) == count);
    for (uint32_t i = 0; i < count && i < 8u; i++) {
        if (!purr_shards_world(shards, i)) continue;
        PURR_CHECK((uint32_t)((const purr_world *)purr_shards_world(shards, i))->Time.tick == ticks[i]);
        PURR_CHECK(purr_game_api.hash_world(purr_shards_world(shards, i)) == hashes[i]);
    }
    // ...and the world goes on, nothing lost or made twice
    run(20.0, true);
    check_done();
    check_clients(most ? 1u : 3u);
    finish();
    forget_records();
    for (uint32_t i = 0; i < 16u; i++) {
        free(journal.records[i]);
        free(journal.sizes[i]);
    }
    free(journal.checkpoint);
}

PURR_TEST(shards_recover_from_a_crash_where_they_were)
{
    crash_and_recover(0);
}

// The same with regions splitting along the way: the world's shape is in the
// checkpoint that follows each change
PURR_TEST(shards_recover_from_a_crash_after_splits)
{
    crash_and_recover(8);
    PURR_CHECK(journal.checkpoints >= 3);
}

// One shard's machine failing: that shard starts again from the last
// checkpoint and its records, the others going on, and nothing is lost
PURR_TEST(shards_restart_one_shard_where_it_was)
{
    memset(&journal, 0, sizeof journal);
    now = 0;
    most_dying = 0;
    memset(clients, 0, sizeof clients);
    net = purr_loopback_create(7);
    purr_shards_desc d = desc_of(0);
    d.journal = keep_record;
    d.checkpoint = keep_checkpoint;
    d.checkpoint_seconds = 3.0;
    shards = purr_shards_create(&d, now);
    PURR_REQUIRE(shards != NULL);
    run(1.0, false);
    run(7.5, true);
    PURR_REQUIRE(journal.checkpoints >= 2);
    const purr_world *before = purr_shards_world(shards, 1);
    const uint32_t tick = (uint32_t)before->Time.tick;
    const uint64_t hash = purr_game_api.hash_world(before);
    PURR_REQUIRE(purr_shards_restart(shards, 1, journal.checkpoint, journal.checkpoint_size, give_record, NULL, now));
    const purr_world *after = purr_shards_world(shards, 1);
    PURR_CHECK((uint32_t)after->Time.tick == tick);              // Where it was...
    PURR_CHECK(purr_game_api.hash_world(after) == hash);           // ...exactly
    run(20.0, true);
    check_done();
    finish();
    forget_records();
    for (uint32_t i = 0; i < 16u; i++) {
        free(journal.records[i]);
        free(journal.sizes[i]);
    }
    free(journal.checkpoint);
}

PURR_TEST(shards_reject_malformed_tagged_dependency_words)
{
    for (uint32_t invalid = 0; invalid < 4u; invalid++) {
        purr_world source = {0}, restored = {0};
        purr_world_start(&source, 1.0f / 60.0f, NULL);
        purr_text_use(&source.heap, NULL);
        purr_shard_word *reference = purr_list_add(&source.purr_shard_state.asked, 24u, PURR_IN_MATCH);
        *reference = (purr_shard_word){INT64_C(0x100000001), INT64_C(0x123456789abcdef0), 0};
        if (invalid == 1) reference->c = 1; // Singleton tag with nonzero Entity words
        if (invalid == 2) *reference = (purr_shard_word){0, 0, INT64_MAX};
        if (invalid != 3) {
            purr_shard_word *tick = purr_list_add(&source.purr_shard_state.asked, 24u, PURR_IN_MATCH);
            *tick = (purr_shard_word){0, invalid == 0 ? 0 : 1, 0};
        }
        const uint32_t size = purr_world_pack(&source, NULL, 0);
        uint8_t *bytes = malloc(size);
        PURR_REQUIRE(bytes);
        PURR_REQUIRE(purr_world_pack(&source, bytes, size) == size);
        const bool ok = purr_world_unpack(&restored, bytes, size);
        PURR_CHECK(ok == (invalid == 0));
        if (ok) {
            purr_text_use(&restored.heap, NULL);
            const purr_shard_word *word = purr_list_at(restored.purr_shard_state.asked, 0, 24u);
            PURR_CHECK(word->a == INT64_C(0x100000001) && word->b == INT64_C(0x123456789abcdef0));
        }
        free(bytes);
        purr_world_free(&restored);
        purr_world_free(&source);
    }
}

PURR_TEST(shards_retry_held_unknown_dependencies_across_tick_wrap_and_drop_unused_requests)
{
    for (int boundary = 0; boundary < 2; boundary++) {
        purr_world world = {0};
        purr_world_start(&world, 1.0f / 60.0f, NULL);
        const purr_entity unknown = {UINT64_C(0x100000001), UINT64_C(0xfedcba9876543210)};
        purr_entity courier = {0};
        for (uint32_t slot = 0; slot < world.entities.next_unused; slot++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, slot);
            if (!purr_entity_is_null(e) && purr_has_Courier(&world, e)) { courier = e; break; }
        }
        PURR_REQUIRE(!purr_entity_is_null(courier));
        Courier value = purr_get_Courier(&world, courier);
        value.bank = unknown;
        value.until = INT32_MIN;
        PURR_REQUIRE(purr_set_Courier(&world, courier, value));
        world.purr_shard_state.shard = 1;
        world.purr_shard_state.role = PURR_SHARD_ROOT_ROLE;
        world.purr_shard_state.singletons = INT64_MAX;
        // Exercise both UINT32_MAX -> zero and INT32_MAX -> INT32_MIN.
        const int32_t first_tick = boundary ? INT32_MAX - 15 : -15;
        world.Time.tick = first_tick;
        world.purr_identity_clock = UINT64_C(1) << 40;
        for (uint32_t i = 0; i < 65; i++) purr_world_tick(&world);
        PURR_CHECK(world.Time.tick == (int32_t)((uint32_t)first_tick + 65u));
        PURR_CHECK(purr_entity_alive(&world.entities, courier));
        PURR_CHECK(purr_has_purr_dying(&world, courier));
        uint32_t size = 0, requests = 0;
        uint8_t *outbox = purr_game_api.shards->outbox(&world, &size);
        purr_reader r = {outbox, size, 0, false};
        purr_shard_outgoing message;
        while (purr_shard_next_outgoing(&r, &message)) {
            if (message.data[0] == PURR_SHARD_BORROW && purr_entity_equal(message.entity, unknown)) requests++;
        }
        PURR_CHECK(requests >= 2 && requests <= 3);
        free(outbox);
        purr_text_use(&world.heap, NULL);
        PURR_CHECK(purr_list_count(world.purr_shard_state.asked) == 2);
        // Cancelling the parked work removes its last held dependency next tick.
        purr_list_clear(&world.purr_shard_state.waits, 1u);
        purr_world_tick(&world);
        purr_text_use(&world.heap, NULL);
        PURR_CHECK(purr_list_count(world.purr_shard_state.asked) == 0);
        purr_world_free(&world);
    }
}
