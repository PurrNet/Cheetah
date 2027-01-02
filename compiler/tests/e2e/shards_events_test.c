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
static const purr_game *game = &purr_game_api; // The match's, and its machines'

static void transports(void *user, const uint32_t shard, purr_transport out[2])
{
    (void)user;
    out[0] = purr_loopback_endpoint(net, 10u + shard);
}

// Region 1's way to machine 0, whose datagrams wait while `stalled`
static void *region_end;
static bool stalled;
static uint32_t (*take)(void *self, purr_address *from, void *data, uint32_t capacity);

// ...and every way to one machine, whose datagrams are lost while it's `cut`, as are its own
static struct { void *self; uint32_t index; } ends[PLAYERS * 50u];
static uint32_t end_count;
static uint32_t cut = UINT32_MAX;
static void (*give)(void *self, purr_address to, const void *data, uint32_t size);

static bool is_cut(const void *self)
{
    for (uint32_t i = 0; i < end_count; i++) {
        if (ends[i].self == self && ends[i].index == cut) return true;
    }
    return false;
}

static uint32_t take_unless_stalled(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    if (stalled && self == region_end) return 0u;
    while (is_cut(self) && take(self, from, data, capacity)) {}
    return take(self, from, data, capacity);
}

static void give_unless_cut(void *self, const purr_address to, const void *data, const uint32_t size)
{
    if (!is_cut(self)) give(self, to, data, size);
}

static purr_transport way_of(const uint32_t index, const uint32_t shard)
{
    purr_transport t = purr_loopback_endpoint(net, 100u + 50u * index + shard);
    uint32_t at = 0;
    while (at < end_count && ends[at].self != t.self) at++;
    PURR_CHECK(at < sizeof ends / sizeof *ends);
    if (at == end_count && at < sizeof ends / sizeof *ends) {
        ends[end_count].self = t.self;
        ends[end_count++].index = index;
    }
    take = t.receive;
    give = t.send;
    t.receive = take_unless_stalled;
    t.send = give_unless_cut;
    return t;
}

static bool reach(void *user, const uint32_t shard, const uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    const uint32_t index = ((const machine *)user)->index;
    *transport = way_of(index, shard);
    if (index == 0 && shard == 1u) region_end = transport->self;
    *server = purr_loopback_address(10u + shard);
    return true;
}

static void join(const uint32_t index)
{
    machine *m = &machines[index];
    m->index = index;
    m->heard = (purr_event_log){.taken = true};
    const purr_shard_client_desc d = {
        .client = {.game = game, .transport = way_of(index, 0u),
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

// Ticks after which the root still had events to tell the others, and those after which a region had some and didn't count
// them with the messages it has to have delivered: it's closed once it has none
static uint32_t root_kept, uncounted;

static void look_at_packs(void)
{
    for (uint32_t i = 0; i < purr_shards_count(shards); i++) {
        const purr_world *w = purr_shards_world(shards, i);
        if (!w) continue;
        purr_text_use((purr_heaps *)(uintptr_t)&w->heap, NULL);
        if (!purr_list_count(w->purr_shard_state.pack)) continue;
        purr_shard_status status;
        purr_shards_status(shards, i, &status);
        uint32_t size = 0, sent = 0;
        uint8_t *outbox = purr_game_api.shards->outbox(w, &size);
        purr_reader r = {outbox, size, 0, false};
        for (purr_shard_outgoing m; purr_shard_next_outgoing(&r, &m);) sent++;
        free(outbox);
        root_kept += i == 0u;
        uncounted += status.outbox != sent + 1u;
    }
}

static void step(void)
{
    now += ticks_each / 60.0;
    purr_loopback_set_time(net, now);
    purr_shards_update(shards, now);
    look_at_packs();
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
    int rung[3]; // Rings each bell sent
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
            if (purr_has_Bell(w, e)) {
                const Bell bell = purr_get_Bell(w, e);
                t.rung[bell.every == 7 ? 0 : bell.every == 11 ? 1 : 2] = bell.rung;
            }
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

static int bits(int64_t of)
{
    int n = 0;
    for (; of; of &= of - 1) n++;
    return n;
}

// Of a bell's rings, those a machine missed, as predicted or as confirmed
static int missed(const Heard *heard, const int rings) { return bits(BIT_FROM_1(rings) & ~(heard->sure & heard->guessed)); }

// ...and of its chimes or its echoes, which it hears as predicted alone
static int chimes_missed(const Heard *heard, const int chimes) { return bits(BIT_FROM_1(chimes) & ~heard->guessed); }

// What a machine heard, it heard once and in the order it happened in
static void check_order(const uint32_t index)
{
    const Ears *ears = &machines[index].local.Ears;
    PURR_CHECK(ears->again == 0 && ears->back == 0 && ears->wrong == 0 && ears->slips == 0);
    if (ears->again || ears->back || ears->slips)
        printf("%s: machine %u: %d again, %d back, %d changes to an older one\n", test, index, ears->again, ears->back, ears->slips);
}

// One that was there for all the rings heard every one, whichever region it was in, and the tally as it is
static void check_ears(const uint32_t index)
{
    const Ears *ears = &machines[index].local.Ears;
    const int rings = missed(&ears->root, ROOT_RINGS) + missed(&ears->bell7, 40) + missed(&ears->bell11, 30) + missed(&ears->bell13, 25);
    const int chimes = chimes_missed(&ears->chime, ROOT_RINGS) + chimes_missed(&ears->chime7, 40) + chimes_missed(&ears->chime11, 30)
                       + chimes_missed(&ears->chime13, 25);
    const int echoes = chimes_missed(&ears->echo7, 40) + chimes_missed(&ears->echo11, 30) + chimes_missed(&ears->echo13, 25);
    PURR_CHECK(ears->sure == ROOT_RINGS && ears->near == RINGS - ROOT_RINGS && ears->tally == RINGS && ears->early == 0);
    PURR_CHECK(rings == 0 && chimes == 0 && echoes == 0 && ears->again == 0 && ears->sureGusts == GUSTS && ears->gusts >= GUSTS);
    heard_known += ears->known;
    heard_far += ears->far;
    if (ears->sure != ROOT_RINGS || ears->near != RINGS - ROOT_RINGS || ears->tally != RINGS || rings || chimes || echoes
        || ears->sureGusts != GUSTS)
        printf("%s: machine %u: %d rings, %d chimes and %d echoes missed, %d and %d gusts of %d, %d of the root's, %d of the regions', %d tally, %d changes\n",
               test, index, rings, chimes, echoes, ears->gusts, ears->sureGusts, GUSTS, ears->sure, ears->near, ears->tally, ears->changed);
}

// ...and every machine did, and its worlds are its shards'
static void check_machines(void)
{
    for (uint32_t i = 0; i < PLAYERS; i++) {
        const machine *m = &machines[i];
        if (!m->client) continue;
        check_ears(i);
        check_order(i);
        PURR_CHECK(m->local.Ears.rings == ROOT_RINGS && m->local.Ears.guessed == 0 && m->local.Ears.gusts == GUSTS); // Nothing foretold went otherwise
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
    return (purr_shards_desc){.game = game, .tick_rate = 60, .world = {{-40, -10, 0}, {40, 10, 0}},
                              .split = {2, 1, 1}, .transports = transports};
}

static void begin(const char *name, const purr_shards_desc *d)
{
    test = name;
    now = 0;
    root_kept = uncounted = 0;
    end_count = 0;
    cut = UINT32_MAX;
    memset(machines, 0, sizeof machines);
    net = purr_loopback_create(3);
    shards = purr_shards_create(d, now);
}

static void finish(void)
{
    PURR_CHECK(root_kept == 0 && uncounted == 0);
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

// Of a bell's rings, a machine that joined after `before` of them heard none of those and, once it was in, each
static void check_from(const char *bell, const int64_t heard, const int before, const int rings)
{
    int first = 1;
    while (first <= rings && !(heard & (INT64_C(1) << first))) first++;
    PURR_CHECK(first > before && first <= before + 3); // It takes a moment to join
    PURR_CHECK(heard == (BIT_FROM_1(rings) & ~BIT_FROM_1(first - 1)));
    if (first <= before || first > before + 3 || heard != (BIT_FROM_1(rings) & ~BIT_FROM_1(first - 1)))
        printf("%s: %s: from %d on, joined after %d, %llx\n", test, bell, first, before, (long long)heard);
}

PURR_TEST(shards_a_machine_that_joins_later_hears_what_comes_from_then_on)
{
    for (int slow = 0; slow < 2; slow++) {
        const purr_shards_desc d = desc_of();
        begin("joins later", &d);
        PURR_REQUIRE(shards != NULL);
        if (slow) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05, .jitter = 0.01, .loss = 0.02});
        step();
        join(0);
        run(4.0);
        const totals t = count();
        join(1);
        run(8.0);
        check_heard(2, 0);
        const Ears *ears = &machines[1].local.Ears;
        check_from("bell 7", ears->bell7.sure, t.rung[0], 40);
        check_from("bell 11", ears->bell11.sure, t.rung[1], 30);
        check_from("bell 13", ears->bell13.sure, t.rung[2], 25);
        check_from("chime 7", ears->chime7.guessed, t.rung[0], 40);
        check_from("chime 11", ears->chime11.guessed, t.rung[1], 30);
        check_from("chime 13", ears->chime13.guessed, t.rung[2], 25);
        check_from("echo 7", ears->echo7.guessed, t.rung[0], 40);
        check_from("echo 11", ears->echo11.guessed, t.rung[1], 30);
        check_from("echo 13", ears->echo13.guessed, t.rung[2], 25);
        check_order(1);
        finish();
    }
}

// Where region 1's bell and storm are
static const purr_shard_box bell_box = {{-16, -2, 0}, {-13, 2, 0}};

// A machine that looks at a region and away again hears each once: that region's ticks run there anew each time
PURR_TEST(shards_a_machine_that_looks_at_a_region_and_away_hears_once)
{
    const purr_shards_desc d = desc_of();
    begin("looks and looks away", &d);
    PURR_REQUIRE(shards != NULL);
    step();
    for (uint32_t i = 0; i < 2u; i++) join(i);
    run(2.0);
    for (int i = 0; i < 80; i++) {
        purr_shard_client_watch(machines[i % 2].client, &bell_box);
        for (int k = 0; k < 3 + i % 4; k++) step();
        purr_shard_client_watch(machines[i % 2].client, NULL);
        step();
    }
    run(4.0);
    check_heard(2, 0);
    check_machines();
    finish();
}

// A region whose ticks reach a machine only seconds later, as its player walks out of it and in again: what its home was
// told of meanwhile isn't heard again
PURR_TEST(shards_a_region_that_stalls_says_nothing_twice)
{
    const purr_shards_desc d = desc_of();
    begin("stalled", &d);
    PURR_REQUIRE(shards != NULL);
    step();
    join(0);
    purr_shard_client_watch(machines[0].client, &bell_box);
    run(2.5);
    for (int i = 0; i < 300 && purr_shard_client_home_shard(machines[0].client) != 1u; i++) step();
    for (int i = 0; i < 300 && purr_shard_client_home_shard(machines[0].client) != 2u; i++) step();
    const uint32_t moves = purr_shard_client_moves(machines[0].client);
    const purr_client *client = purr_shard_client_session(machines[0].client, 1u);
    stalled = true;
    run(2.4);
    stalled = false;
    PURR_CHECK(client && purr_shard_client_session(machines[0].client, 1u) == client);
    PURR_CHECK(purr_shard_client_moves(machines[0].client) > moves);
    run(6.0);
    check_heard(1, 0);
    check_machines();
    finish();
}

// A machine that hears nothing for longer than the shards keep their ticks goes on from the worlds they send it, and
// its handlers that wait for confirmation still hear all it skipped, each once and in order, whichever region it was of
PURR_TEST(shards_a_machine_that_fell_behind_hears_what_was_confirmed_meanwhile)
{
    purr_game patient = purr_game_api;
    patient.timeout = 10u; // (One that's silent for longer than that has left the match)
    game = &patient;
    uint32_t sent_again = 0;
    int back = 0;
    for (uint32_t round = 0; round < 12u; round++) {
        const purr_shards_desc d = desc_of();
        begin("fell behind", &d);
        PURR_REQUIRE(shards != NULL);
        if (round % 3u == 1u) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05, .jitter = 0.01, .loss = 0.02});
        step();
        for (uint32_t i = 0; i < 2u; i++) join(i);
        run(1.5 + round * 0.19);
        cut = 1u;
        run(4.3 + round % 4u * 1.3);
        cut = UINT32_MAX;
        run(8.0);
        check_heard(2, 0);
        const Ears *ears = &machines[1].local.Ears;
        PURR_CHECK(ears->sure == ROOT_RINGS && ears->near == RINGS - ROOT_RINGS && ears->sureGusts == GUSTS);
        PURR_CHECK(ears->root.sure == BIT_FROM_1(ROOT_RINGS) && ears->bell7.sure == BIT_FROM_1(40)
                   && ears->bell11.sure == BIT_FROM_1(30) && ears->bell13.sure == BIT_FROM_1(25));
        if (ears->sure != ROOT_RINGS || ears->near != RINGS - ROOT_RINGS || ears->sureGusts != GUSTS)
            printf("%s, round %u: %d of %d of the root's rings, %d of %d of the regions', %d of %d gusts\n", test, round,
                   ears->sure, ROOT_RINGS, ears->near, RINGS - ROOT_RINGS, ears->sureGusts, GUSTS);
        // (A region it starts to follow while its home still catches up can tell it of a ring before the home tells the last)
        PURR_CHECK(ears->again == 0 && ears->wrong == 0);
        back += ears->back;
        check_ears(0); // (Nobody cut that one off)
        check_order(0);
        for (uint32_t k = 0; k < purr_shards_count(shards); k++) {
            const purr_client *c = purr_shard_client_session(machines[1].client, k);
            if (c) sent_again += purr_client_status_of(c).world_resends;
        }
        finish();
    }
    PURR_CHECK(sent_again >= 6u && back <= 1); // (Of those it still follows at the end)
    game = &purr_game_api;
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
    check_order(0);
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
// its checkpoint and what was kept since, or whose players' packets take a while and get lost
typedef enum link { LINK_CALM, LINK_SLOW, LINK_BAD } link;

static void come_and_go(const uint32_t seed, const bool failing, const link link)
{
    static const purr_net_conditions links[] = {{0}, {.latency = 0.05, .jitter = 0.01, .loss = 0.02},
                                                {.latency = 0.08, .jitter = 0.01, .loss = 0.15}};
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
    begin(failing ? "come, go and fail" : link ? "come and go slowly" : "come and go", &d);
    PURR_REQUIRE(shards != NULL);
    purr_loopback_set_conditions(net, links[link]);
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
    for (uint32_t i = 0; i < PLAYERS && link != LINK_BAD; i++) check_order(i); // The others came later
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
        come_and_go(seeds[k], false, LINK_CALM);
    }
    ticks_each = 1;
}

// A machine that comes to a region as that still has events of its last few ticks to tell, and has left the one it was in
// before that is told of them
PURR_TEST(shards_a_machine_hears_what_a_region_sent_just_before_it_came)
{
    static const uint32_t seeds[] = {30, 44, 128, 206};
    for (uint32_t k = 0; k < 4u; k++) {
        ticks_each = 1;
        come_and_go(seeds[k], false, LINK_CALM);
    }
}

// A region that has given up all it owned closes once its players' machines are in the one they go on in: one that a
// slow link kept from that heard nothing of what the match was told until it was
PURR_TEST(shards_a_region_that_closes_waits_for_its_players_machines)
{
    static const uint32_t seeds[] = {2006, 2024, 2039, 2004};
    for (uint32_t k = 0; k < 4u; k++) {
        ticks_each = 1u + seeds[k] % 2u * 2u;
        come_and_go(seeds[k], false, LINK_SLOW);
    }
    ticks_each = 1;
}

// On a link that loses one packet in seven, a region's ticks may start on a machine while its home is still behind: what
// the home says after of that region's earlier ones is heard too, though later ones were
PURR_TEST(shards_machines_miss_nothing_over_a_bad_link)
{
    static const uint32_t seeds[] = {3022, 3074};
    for (uint32_t k = 0; k < 2u; k++) come_and_go(seeds[k], false, LINK_BAD);
}

// A region that failed is given again what the others sent it, some of it after an entity that heard that where it was
PURR_TEST(shards_regions_that_come_go_and_fail_miss_nothing)
{
    static const uint32_t seeds[] = {245, 250, 281, 256};
    for (uint32_t k = 0; k < 4u; k++) come_and_go(seeds[k], true, LINK_CALM);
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
