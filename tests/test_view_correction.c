#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr_test.h"

// An input-driven plain-data match makes replay and presentation timestamps
// observable without depending on any generated game's interpolation code.
typedef struct correction_world {
    uint32_t magic;
    uint32_t tick;
    uint32_t players;
    int32_t input[3];
    int32_t position;
} correction_world;

#define CORRECTION_MAGIC 0xC011EC7u
static uint32_t correction_copies, correction_frees;
static const void *correction_bad_hash;
static bool correction_drift;
static uint64_t correction_clock_ns;
static const void *correction_borrowed[2];
static uint32_t correction_borrowed_freed;

static void correction_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    (void)start;
    (void)seed;
    *(correction_world *)world = (correction_world){.magic = CORRECTION_MAGIC};
}

static void correction_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    correction_world *w = world;
    w->position += w->input[0] + w->input[1] * 2;
    if (correction_drift) w->position += 1000; // One machine's ticks run otherwise (difference_run)
    w->tick++;
}

static void correction_copy(void *to, const void *from)
{
    correction_copies++;
    memcpy(to, from, sizeof(correction_world));
}

static void correction_free(void *world)
{
    correction_frees++;
    for (uint32_t i = 0; i < 2u; i++) {
        if (correction_borrowed[i] == world) {
            correction_borrowed[i] = NULL;
            correction_borrowed_freed++;
        }
    }
    ((correction_world *)world)->magic = 0;
}

static uint64_t correction_hash(const void *world)
{
    const uint64_t hash = purr_hash(world, sizeof(correction_world));
    if (world != correction_bad_hash) return hash;
    correction_bad_hash = NULL; // One deliberate divergence asks for a new snapshot.
    return ~hash;
}

static uint8_t *correction_pack(const void *world, const void *base, const uint8_t *need,
                                uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    *size = sizeof(correction_world);
    uint8_t *bytes = malloc(*size);
    if (bytes) memcpy(bytes, world, *size);
    return bytes;
}

static bool correction_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(correction_world)) return false;
    memcpy(world, bytes, size);
    return ((correction_world *)world)->magic == CORRECTION_MAGIC;
}

static void correction_joined(void *world, purr_player_id player)
{
    ((correction_world *)world)->players |= 1u << (player.id - 1u);
}

static void correction_left(void *world, purr_player_id player)
{
    ((correction_world *)world)->players &= ~(1u << (player.id - 1u));
}

static void correction_input(void *world, purr_player_id player, const void *input)
{
    ((correction_world *)world)->input[player.id - 1u] = *(const int32_t *)input;
}

static void correction_server_input(void *world, const void *input)
{
    ((correction_world *)world)->input[2] = *(const int32_t *)input;
}

static uint32_t correction_write_input(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < 4u) return 0;
    purr_writer w = {out, capacity, 0, false, false};
    purr_write_u32(&w, (uint32_t)*(const int32_t *)input);
    return w.size;
}

static bool correction_read_input(const uint8_t *data, uint32_t size, void *input)
{
    if (size != 4u) return false;
    purr_reader r = {data, size, 0, false};
    *(int32_t *)input = (int32_t)purr_read_u32(&r);
    return true;
}

static void correction_world_input(const void *world, uint32_t slot, void *input)
{
    *(int32_t *)input = ((const correction_world *)world)->input[slot];
}

static const purr_game correction_game = {
    .hash = 0xC011EC7,
    .world_size = sizeof(correction_world),
    .input_size = sizeof(int32_t),
    .max_input_bytes = 4,
    .start = correction_start,
    .tick = correction_tick,
    .copy_world = correction_copy,
    .free_world = correction_free,
    .hash_world = correction_hash,
    .pack_delta = correction_pack,
    .unpack_delta = correction_unpack,
    .player_joined = correction_joined,
    .player_left = correction_left,
    .set_input = correction_input,
    .set_server_input = correction_server_input,
    .write_input = correction_write_input,
    .read_input = correction_read_input,
    .world_input = correction_world_input,
    .max_players = 2,
    .host_migration = true,
};

typedef struct correction_observer {
    purr_client *client;
    bool marked;
    bool has_previous;
    correction_world before, previous;
    uint32_t tick;
    float alpha;
    uint32_t corrections, resets, catchups;
} correction_observer;

static void correction_observe(void *user, const purr_view_correction *correction)
{
    correction_observer *o = user;
    if (correction->reset) {
        o->resets++;
        return;
    }
    o->corrections++;
    if (purr_client_status_of(o->client).verified_tick > correction->tick + 1u) o->catchups++;
    PURR_REQUIRE(o->marked);
    PURR_CHECK(correction->tick == o->tick);
    PURR_CHECK(correction->alpha == o->alpha);
    const correction_world *before = correction->before;
    const correction_world *after = correction->after;
    PURR_REQUIRE(before && after);
    PURR_CHECK(before->magic == CORRECTION_MAGIC && after->magic == CORRECTION_MAGIC);
    PURR_CHECK(before->tick == o->tick && after->tick == o->tick);
    PURR_CHECK(memcmp(before, &o->before, sizeof *before) == 0);
    PURR_CHECK(before != after && before != purr_client_world(o->client));
    PURR_CHECK((correction->before_previous != NULL) == o->has_previous);
    PURR_CHECK((correction->after_previous != NULL) == o->has_previous);
    if (o->has_previous) {
        const correction_world *was = correction->before_previous;
        const correction_world *now = correction->after_previous;
        PURR_REQUIRE(was && now);
        PURR_CHECK(was->magic == CORRECTION_MAGIC && now->magic == CORRECTION_MAGIC);
        PURR_CHECK(was->tick + 1u == o->tick && now->tick + 1u == o->tick);
        PURR_CHECK(memcmp(was, &o->previous, sizeof *was) == 0);
    }
    PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
    correction_borrowed[0] = correction->before;
    correction_borrowed[1] = correction->before_previous;
}

static void correction_sample(void *user, uint32_t tick, void *input)
{
    const bool changing = user != NULL;
    *(int32_t *)input = changing ? (int32_t)(tick / 7u % 3u) - 1 : 0;
}

static void correction_sample_zero(void *user, uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(int32_t *)input = 0;
}

typedef struct correction_result {
    uint32_t copies, frees, corrections, resets, borrowed_freed, delay, resyncs, catchups;
} correction_result;

static uint64_t correction_clock(void)
{
    correction_clock_ns += 2000000u;
    return correction_clock_ns;
}

// With `burst`, the client's next updates after frame 199 are 222 and 257 (about 12 ticks, then 19): the first gap stays within its sampled input lead, and the second's allowance (about 25 ticks) reconstructs the pair drawn at 222 and confirms past it. Equal 35-frame gaps would exhaust the first allowance and enter catch-up, which discards the presentation anchor.
#define BURST_FIRST_GAP 23u
#define BURST_SECOND_GAP 35u

static bool correction_updates(const bool burst, const uint32_t frame)
{
    return !burst || frame < 200u || frame >= 199u + BURST_FIRST_GAP + BURST_SECOND_GAP
        || frame == 199u + BURST_FIRST_GAP;
}

static correction_result correction_run(bool callback, bool mark, bool changing, bool budget, bool resync, bool burst)
{
    correction_copies = correction_frees = correction_borrowed_freed = 0;
    correction_clock_ns = 0;
    correction_bad_hash = NULL;
    memset(correction_borrowed, 0, sizeof correction_borrowed);
    correction_observer observer = {0};
    purr_loopback *net = purr_loopback_create(88912);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.035});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &correction_game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 8, .user = &observer,
        .correct_views = callback ? correction_observe : NULL,
        .now_ns = budget ? correction_clock : NULL, .resim_budget = 0.001}, 0);
    // Keep this machine's input constant; its user pointer belongs to the
    // observer. The other player's changing input is what it cannot predict.
    observer.client = client;
    purr_client *other = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = correction_sample, .lead = 8, .user = changing ? net : NULL}, 0);
    uint32_t delay = 0;
    for (uint32_t frame = 1; frame <= 400u; frame++) {
        const double now = (double)frame * 0.009;
        purr_loopback_set_time(net, now);
        const uint32_t callbacks = observer.corrections;
        if (resync && frame == 200u) correction_bad_hash = purr_client_world(client);
        if (correction_updates(burst, frame)) purr_client_update(client, now);
        PURR_CHECK(observer.corrections - callbacks <= 1u);
        PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
        purr_client_update(other, now);
        purr_server_update(server, now);
        const purr_view_worlds view = purr_client_view(client);
        const uint32_t now_delay = purr_client_status_of(client).delay_ticks;
        if (now_delay > delay) delay = now_delay;
        if (mark && frame > 80u && (!resync || frame <= 100u) && correction_updates(burst, frame) && view.current) {
            observer.marked = true;
            observer.before = *(const correction_world *)view.current;
            observer.has_previous = view.previous != NULL;
            if (view.previous) observer.previous = *(const correction_world *)view.previous;
            observer.tick = observer.before.tick;
            observer.alpha = view.alpha;
            purr_client_mark_presented(client);
        }
    }
    PURR_CHECK(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    // A tick whose hash wasn't the server's is a resync, and the world was sent again for nothing else
    const uint32_t resyncs = purr_client_status_of(client).resyncs;
    PURR_CHECK(resyncs == (resync ? 1u : 0u));
    PURR_CHECK(purr_client_status_of(client).world_resends == 0u);
    purr_client_destroy(client);
    purr_client_destroy(other);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return (correction_result){correction_copies, correction_frees,
        observer.corrections, observer.resets, correction_borrowed_freed, delay, resyncs, observer.catchups};
}

PURR_TEST(view_corrections_match_the_last_drawn_timestamp_and_free_borrowed_snapshots)
{
    const correction_result result = correction_run(true, true, true, false, false, false);
    PURR_CHECK(result.corrections > 10u);
    PURR_CHECK(result.resets == 1u);
    PURR_CHECK(result.borrowed_freed == result.corrections * 2u);
}

PURR_TEST(view_corrections_dont_copy_worlds_without_a_presented_anchor)
{
    const correction_result disabled = correction_run(false, false, true, false, false, false);
    const correction_result unpresented = correction_run(true, false, true, false, false, false);
    PURR_CHECK(disabled.copies == unpresented.copies);
    PURR_CHECK(disabled.frees == unpresented.frees);
    PURR_CHECK(unpresented.corrections == 0u && unpresented.borrowed_freed == 0u);
}

PURR_TEST(view_corrections_dont_copy_worlds_for_unchanged_verification)
{
    const correction_result disabled = correction_run(false, false, false, false, false, false);
    const correction_result presented = correction_run(true, true, false, false, false, false);
    PURR_CHECK(disabled.copies == presented.copies);
    PURR_CHECK(disabled.frees == presented.frees);
    PURR_CHECK(presented.corrections == 0u);
}

PURR_TEST(view_corrections_still_use_presented_timestamps_when_the_replay_budget_adds_delay)
{
    const correction_result result = correction_run(true, true, true, true, false, false);
    PURR_CHECK(result.delay > 0u);
    PURR_CHECK(result.corrections > 3u);
    PURR_CHECK(result.borrowed_freed == result.corrections * 2u);
}

PURR_TEST(view_corrections_reset_when_resync_lacks_the_presented_history)
{
    const correction_result result = correction_run(true, true, false, false, true, false);
    PURR_CHECK(result.resyncs == 1u);
    PURR_CHECK(result.resets == 2u);
    PURR_CHECK(result.corrections == 0u && result.borrowed_freed == 0u);
}

PURR_TEST(view_corrections_keep_reconstructed_endpoints_when_a_burst_confirms_past_them)
{
    const correction_result disabled = correction_run(false, false, true, false, false, true);
    const correction_result result = correction_run(true, true, true, false, false, true);
    PURR_CHECK(result.catchups > 0u);
    PURR_CHECK(result.corrections > 10u);
    PURR_CHECK(result.resets == 1u);
    PURR_CHECK(result.borrowed_freed == result.corrections * 2u);
    PURR_CHECK(result.copies == disabled.copies);
}

PURR_TEST(view_corrections_avoid_extra_world_copies_on_replay)
{
    const correction_result disabled = correction_run(false, false, true, false, false, false);
    const correction_result presented = correction_run(true, true, true, false, false, false);
    PURR_CHECK(presented.corrections > 10u);
    PURR_CHECK(presented.borrowed_freed == presented.corrections * 2u);
    PURR_CHECK(presented.copies == disabled.copies);
}

static void correction_observe_reset(void *user, const purr_view_correction *correction)
{
    correction_observer *observer = user;
    if (correction->reset) observer->resets++;
    else observer->corrections++;
}

PURR_TEST(view_corrections_migration_keeps_stale_errors_then_resets_the_new_timeline)
{
    correction_observer observer = {0};
    purr_loopback *net = purr_loopback_create(3327);
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &correction_game});
    purr_session *remote = purr_session_create(&(purr_session_desc){.game = &correction_game,
        .user = &observer, .correct_views = correction_observe_reset});
    purr_session_start(host, NULL, 0);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_set_room(host, "ABCDEF", "key");
    purr_session_join(remote, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0);
    double now = 0;
    for (uint32_t frame = 0; frame < 200u; frame++) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        purr_session_update(host, now);
        purr_session_update(remote, now);
        purr_session_mark_presented(remote);
    }
    PURR_REQUIRE(purr_session_status_of(remote).client.state == PURR_SESSION_CONNECTED);
    const uint32_t resets = observer.resets;
    purr_session_leave(host);
    for (uint32_t frame = 0; frame < 10u; frame++) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        purr_session_update(remote, now);
        purr_session_mark_presented(remote);
    }
    char code[PURR_ROOM_CODE_LENGTH + 1], key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(remote, code, key));
    PURR_CHECK(observer.resets == resets);
    const purr_view_worlds stale = purr_session_view(remote);
    PURR_REQUIRE(stale.current);
    PURR_CHECK(stale.previous == NULL && stale.alpha == 1.0f);
    purr_session_take_over(remote, purr_loopback_endpoint(net, 3), now);
    for (uint32_t frame = 0; frame < 80u; frame++) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        purr_session_update(remote, now);
        purr_session_mark_presented(remote);
    }
    PURR_CHECK(purr_session_status_of(remote).server);
    PURR_CHECK(purr_session_status_of(remote).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(observer.resets == resets + 1u);
    purr_session_destroy(remote);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
}

// A client that keeps differences (purr_client_keep_differences): the ticks it runs in its update
// at frame 150 each add 1000, so a tick's hash isn't the server's. When the server's world comes, both are handed
// over once: its own run on to the server's world's tick, some 1000s off there and the same in every other field.
// Off, nothing.
static uint32_t difference_run(const bool keep, purr_client_difference *found, correction_world *mine, correction_world *theirs)
{
    correction_copies = correction_frees = correction_borrowed_freed = 0;
    correction_clock_ns = 0;
    correction_bad_hash = NULL;
    purr_loopback *net = purr_loopback_create(88913);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.035});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &correction_game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 8}, 0);
    purr_client *other = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 8}, 0); // Predicted right: the ticks it drifted are kept to check
    purr_client_keep_differences(client, keep);
    uint32_t differences = 0;
    for (uint32_t frame = 1; frame <= 400u; frame++) {
        const double now = (double)frame * 0.009;
        purr_loopback_set_time(net, now);
        correction_drift = frame >= 150u && frame < 154u; // Some updates run no tick
        purr_client_update(client, now);
        correction_drift = false;
        purr_client_difference d;
        if (purr_client_difference_of(client, &d)) {
            differences++;
            *found = d;
            if (d.mine) *mine = *(const correction_world *)d.mine;
            if (d.theirs) *theirs = *(const correction_world *)d.theirs;
        }
        purr_client_update(other, now);
        purr_server_update(server, now);
    }
    PURR_CHECK(purr_client_status_of(client).resyncs == 1u);
    purr_client_destroy(client);
    purr_client_destroy(other);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return differences;
}

PURR_TEST(client_keeps_its_world_that_differed_to_compare_with_the_servers)
{
    purr_client_difference found = {0};
    correction_world mine = {0}, theirs = {0};
    PURR_CHECK(difference_run(true, &found, &mine, &theirs) == 1u);
    PURR_REQUIRE(found.mine != NULL && found.theirs != NULL);
    PURR_CHECK(found.tick > 0u && found.compared >= found.tick);
    PURR_CHECK(mine.tick == found.compared && theirs.tick == found.compared); // Both of the server's world's tick
    PURR_CHECK(mine.position - theirs.position >= 1000 && (mine.position - theirs.position) % 1000 == 0);
    mine.position = theirs.position;
    PURR_CHECK(memcmp(&mine, &theirs, sizeof mine) == 0);

    PURR_CHECK(difference_run(false, &found, &mine, &theirs) == 0u);
}

// A build whose world has more in it
#define CORRECTION_WIDER 4096u
static void correction_copy_wider(void *to, const void *from)
{
    correction_copy(to, from);
    memcpy((uint8_t *)to + sizeof(correction_world), (const uint8_t *)from + sizeof(correction_world), CORRECTION_WIDER);
}

static bool correction_widen(void *user, const void *from, void *to)
{
    (void)user;
    correction_copy(to, from);
    return true;
}

// The worlds kept of a difference are the build's: they go as another layout comes in, and the next is kept in its size
PURR_TEST(client_keeps_differences_in_the_layout_of_the_build_that_came_in)
{
    purr_game wider = correction_game;
    wider.hash++;
    wider.world_size += CORRECTION_WIDER;
    wider.copy_world = correction_copy_wider;
    correction_bad_hash = NULL;
    purr_loopback *net = purr_loopback_create(5519);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.035});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &correction_game, .sample = correction_sample_zero});
    purr_session *remote = purr_session_create(&(purr_session_desc){.game = &correction_game, .sample = correction_sample_zero});
    purr_session_keep_differences(remote, true);
    purr_session_start(host, NULL, 0);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_join(remote, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0);
    uint32_t before = 0, after = 0;
    for (uint32_t frame = 1; frame <= 800u; frame++) {
        const double now = (double)frame * 0.009;
        purr_loopback_set_time(net, now);
        if (frame == 400u) {
            PURR_REQUIRE(purr_session_migrate(host, &wider, correction_widen, NULL));
            PURR_REQUIRE(purr_session_migrate(remote, &wider, correction_widen, NULL));
        }
        correction_drift = (frame >= 150u && frame < 154u) || (frame >= 600u && frame < 604u);
        purr_session_update(remote, now);
        correction_drift = false;
        if (purr_session_difference_of(remote, NULL)) *(frame < 400u ? &before : &after) += 1u;
        purr_session_update(host, now);
    }
    PURR_CHECK(before == 1u && after == 1u);
    PURR_CHECK(purr_session_status_of(remote).client.state == PURR_SESSION_CONNECTED);
    purr_session_destroy(remote);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
}

PURR_TEST(view_corrections_session_replacement_resets_and_read_accessors_do_not_mark)
{
    correction_observer observer = {0};
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &correction_game,
        .user = &observer, .correct_views = correction_observe});
    purr_session_start(session, NULL, 0);
    for (uint32_t frame = 1; frame <= 60u; frame++) {
        purr_session_update(session, (double)frame / 60.0);
        (void)purr_session_view(session);
    }
    PURR_CHECK(observer.resets == 1u && observer.corrections == 0u);
    purr_session_mark_presented(session);
    purr_session_start(session, NULL, 1.0);
    PURR_CHECK(observer.resets == 2u);
    for (uint32_t frame = 1; frame <= 20u; frame++) purr_session_update(session, 1.0 + (double)frame / 60.0);
    PURR_CHECK(observer.resets == 3u);
    purr_session_leave(session);
    PURR_CHECK(observer.resets == 4u);
    purr_session_destroy(session);
}

static uint64_t pace_clock_ns;
static uint64_t pace_clock_step_ns;

static uint64_t pace_clock(void)
{
    pace_clock_ns += pace_clock_step_ns;
    return pace_clock_ns;
}

static void pace_sample_changing(void *user, uint32_t tick, void *input)
{
    const uint32_t stop_at = *(const uint32_t *)user;
    *(int32_t *)input = tick < stop_at ? (int32_t)(tick % 7u) - 3 : 0;
}

typedef struct pace_result {
    uint32_t again_ticks;
    uint32_t late_again_ticks;
    uint32_t max_delay;
    uint32_t corrections;
    uint32_t borrowed_freed;
    uint32_t verified_tick;
    int32_t verified_pos;
    int32_t server_pos;
    uint32_t repairs;
} pace_result;

// `drifts`: from its second second on, each tick the client runs comes out otherwise than the server's
static pace_result pace_run(const purr_game *game, uint64_t step_ns, uint32_t stop_changing_tick, bool drifts)
{
    correction_copies = correction_frees = correction_borrowed_freed = 0;
    pace_clock_ns = 0;
    pace_clock_step_ns = step_ns;
    correction_bad_hash = NULL;
    memset(correction_borrowed, 0, sizeof correction_borrowed);
    correction_observer observer = {0};
    purr_loopback *net = purr_loopback_create(99123);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.085});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 2, .user = &observer,
        .correct_views = correction_observe,
        .now_ns = pace_clock, .resim_budget = 0.004}, 0);
    observer.client = client;
    purr_client *other = purr_client_create(&(purr_client_desc){.game = game,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = pace_sample_changing, .lead = 2, .user = &stop_changing_tick}, 0);
    uint32_t max_delay = 0;
    uint32_t again_at_260 = 0;
    for (uint32_t frame = 1; frame <= 320u; frame++) {
        const double now = (double)frame / 60.0;
        purr_loopback_set_time(net, now);
        correction_drift = drifts && frame >= 60u;
        purr_client_update(client, now);
        correction_drift = false;
        PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
        purr_client_update(other, now);
        purr_server_update(server, now);
        const purr_client_status st = purr_client_status_of(client);
        if (st.delay_ticks > max_delay) max_delay = st.delay_ticks;
        if (frame == 260u) again_at_260 = st.again_ticks;
        const purr_view_worlds view = purr_client_view(client);
        if (frame > 40u && view.current) {
            observer.marked = true;
            observer.before = *(const correction_world *)view.current;
            observer.has_previous = view.previous != NULL;
            if (view.previous) observer.previous = *(const correction_world *)view.previous;
            observer.tick = observer.before.tick;
            observer.alpha = view.alpha;
            purr_client_mark_presented(client);
        }
    }
    const purr_client_status st = purr_client_status_of(client);
    PURR_CHECK(st.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(st.resyncs == 0u && st.world_resends == 0u);
    const correction_world *cw = purr_client_world(client);
    const correction_world *sw = purr_server_world(server);
    const pace_result r = {
        .again_ticks = st.again_ticks,
        .late_again_ticks = st.again_ticks - again_at_260,
        .max_delay = max_delay,
        .corrections = observer.corrections,
        .borrowed_freed = correction_borrowed_freed,
        .verified_tick = st.verified_tick,
        .verified_pos = cw ? cw->position : 0,
        .server_pos = sw ? sw->position : 0,
        .repairs = st.repairs,
    };
    purr_client_destroy(client);
    purr_client_destroy(other);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return r;
}

PURR_TEST(adaptive_rollback_pacing_coalesces_heavy_rollbacks_without_adding_input_delay)
{
    // Light ticks (5 us each) stay at 60 Hz rollback pace.
    const pace_result light = pace_run(&correction_game, 5000u, 1000u, false);
    // So do ticks of 100 us, whose rollbacks (~1.3 ms) are under half the 4 ms budget.
    const pace_result fair = pace_run(&correction_game, 100000u, 1000u, false);
    // Rollbacks between half the budget and all of it (200 us ticks, ~2.6 ms) coalesce to 30 Hz.
    const pace_result busy = pace_run(&correction_game, 200000u, 1000u, false);
    // Heavy ticks (400 us, ~5.2 ms rollback) coalesce to 20 Hz
    // while keeping 0 ticks of local input delay and valid view corrections.
    const pace_result heavy = pace_run(&correction_game, 400000u, 1000u, false);
    PURR_CHECK(light.max_delay == 0u);
    PURR_CHECK(fair.max_delay == 0u);
    PURR_CHECK(busy.max_delay == 0u);
    PURR_CHECK(heavy.max_delay == 0u);
    PURR_CHECK(fair.again_ticks == light.again_ticks);
    PURR_CHECK(busy.again_ticks * 4u < light.again_ticks * 3u);
    PURR_CHECK(heavy.again_ticks < busy.again_ticks);
    PURR_CHECK(light.again_ticks > 1500u);
    PURR_CHECK(heavy.again_ticks * 2u < light.again_ticks);
    PURR_CHECK(heavy.corrections > 10u);
    PURR_CHECK(heavy.borrowed_freed == heavy.corrections * 2u);
    // When remote inputs stop changing, pacing flushes promptly and returns to 0 replays.
    const pace_result settled = pace_run(&correction_game, 400000u, 150u, false);
    PURR_CHECK(settled.max_delay == 0u);
    PURR_CHECK(settled.late_again_ticks == 0u);
    PURR_CHECK(settled.verified_pos == settled.server_pos);
}

// How long half an error takes to ease out, on a network this late each way, after 8 seconds
static float ease_at(const double latency, const uint32_t rate, double *ahead)
{
    correction_observer observer = {0};
    purr_loopback *net = purr_loopback_create(88912);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &correction_game, .tick_rate = rate,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 2, .lead_frame = true, .user = &observer}, 0);
    PURR_CHECK(purr_client_ease_seconds(client) == 0.075f); // Before a match
    double ticks = 0.0;
    float least = 1.0f, most = 0.0f;
    for (uint32_t frame = 1; frame <= 960u; frame++) {
        const double now = (double)frame / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        if (frame <= 720u) continue; // It's as far ahead as it stays from some 4 seconds on, and the time eases to that
        const purr_client_status status = purr_client_status_of(client);
        ticks += (double)(status.predicted_tick - status.verified_tick) / 240.0;
        const float ease = purr_client_ease_seconds(client);
        if (ease < least) least = ease;
        if (ease > most) most = ease;
    }
    PURR_CHECK(most - least < 0.004f); // It holds still while the ticks ahead go up and down
    *ahead = ticks / (double)rate;
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return (least + most) * 0.5f;
}

PURR_TEST(view_corrections_ease_out_by_how_far_ahead_the_client_runs)
{
    double ahead = 0.0;
    float before = 0.0f;
    static const double latencies[] = {0.001, 0.005, 0.02, 0.03};
    for (uint32_t i = 0; i < 4u; i++) {
        const float ease = ease_at(latencies[i], 60u, &ahead);
        PURR_CHECK(fabs((double)ease - ahead * 0.6931471805599453) < 0.003);
        PURR_CHECK(ease > 0.0f && ease < 0.075f && ease >= before);
        before = ease;
    }
    PURR_CHECK(ease_at(0.005, 60u, &ahead) < 0.04f);
    PURR_CHECK(ease_at(0.005, 20u, &ahead) < 0.04f);
    PURR_CHECK(ease_at(0.15, 60u, &ahead) == 0.075f); // Never longer, however late the network
}

typedef struct scripted_observer {
    purr_client *client;
    bool marked;
    bool has_previous;
    correction_world before, previous;
    uint32_t tick;
    float alpha;
    uint32_t corrections, resets, inplace_skipped_cur;
    uint64_t digest;
} scripted_observer;

static uint64_t world_digest(const void *w)
{
    return w ? purr_hash(w, sizeof(correction_world)) : 0ull;
}

static void scripted_observe(void *user, const purr_view_correction *c)
{
    scripted_observer *o = user;
    uint32_t alpha_bits = 0;
    memcpy(&alpha_bits, &c->alpha, sizeof alpha_bits);
    const uint64_t rec[7] = {
        c->reset ? 1ull : 0ull,
        c->tick,
        alpha_bits,
        world_digest(c->before),
        world_digest(c->before_previous),
        world_digest(c->after),
        world_digest(c->after_previous),
    };
    o->digest = purr_hash_more(o->digest, rec, sizeof rec);
    if (c->reset) {
        o->resets++;
        return;
    }
    o->corrections++;
    PURR_REQUIRE(o->marked);
    PURR_CHECK(c->tick == o->tick);
    PURR_CHECK(c->alpha == o->alpha);
    const correction_world *before = c->before;
    const correction_world *after = c->after;
    PURR_REQUIRE(before && after);
    PURR_CHECK(before->magic == CORRECTION_MAGIC && after->magic == CORRECTION_MAGIC);
    PURR_CHECK(before->tick == o->tick && after->tick == o->tick);
    PURR_CHECK(memcmp(before, &o->before, sizeof *before) == 0);
    PURR_CHECK((c->before_previous != NULL) == o->has_previous);
    PURR_CHECK((c->after_previous != NULL) == o->has_previous);
    o->before = *after;
    if (o->has_previous) {
        const correction_world *was = c->before_previous;
        const correction_world *now = c->after_previous;
        PURR_REQUIRE(was && now);
        PURR_CHECK(was->magic == CORRECTION_MAGIC && now->magic == CORRECTION_MAGIC);
        PURR_CHECK(was->tick + 1u == o->tick && now->tick + 1u == o->tick);
        PURR_CHECK(memcmp(was, &o->previous, sizeof *was) == 0);
        if (before == after && memcmp(was, now, sizeof *was) != 0) o->inplace_skipped_cur++;
        o->previous = *now;
    }
    PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
    correction_borrowed[0] = c->before;
    correction_borrowed[1] = c->before_previous;
}

static uint32_t repair_bad_tick;
static bool repair_client_side;

static uint8_t *repair_client_state(const void *world, purr_player_id player, uint32_t *size)
{
    (void)player;
    *size = sizeof(correction_world);
    uint8_t *bytes = malloc(*size);
    if (bytes) memcpy(bytes, world, *size);
    return bytes;
}

static bool repair_load_client_state(void *world, const uint8_t *bytes, uint32_t size)
{
    if (size != sizeof(correction_world)) return false;
    memcpy(world, bytes, size);
    return ((correction_world *)world)->magic == CORRECTION_MAGIC;
}

static uint64_t repair_client_hash(const void *world, purr_player_id player)
{
    (void)player;
    const correction_world *w = world;
    uint64_t h = purr_hash(w, sizeof *w);
    if (repair_client_side && w->tick == repair_bad_tick) {
        repair_bad_tick = 0u;
        return ~h;
    }
    return h;
}

static void repair_client_hashes(const void *world, const purr_player_id *players, uint32_t count,
                                 uint64_t *out, const uint64_t *world_hash)
{
    (void)world_hash;
    for (uint32_t i = 0; i < count; i++) out[i] = repair_client_hash(world, players[i]);
}

static bool far_tagged(void *world, purr_player_id player, purr_player_set *near)
{
    (void)world;
    (void)player;
    for (uint32_t i = 0; near && i < 2u; i++) purr_players_add(near, i);
    return true;
}

static bool far_near_same(const void *predicted, const void *confirmed, const purr_player_set *near, purr_player_id player)
{
    (void)player;
    (void)near;
    return memcmp(predicted, confirmed, sizeof(correction_world)) == 0;
}

PURR_TEST(rollbacks_are_as_far_apart_in_games_that_hide_state_or_predict_whats_near)
{
    purr_game hides = correction_game;
    hides.client_state = repair_client_state;
    hides.load_client_state = repair_load_client_state;
    hides.client_hash = repair_client_hash;
    hides.client_hashes = repair_client_hashes;
    purr_game near = correction_game;
    near.predict_far = far_tagged;
    near.near_same = far_near_same;
    const purr_game *games[] = {&hides, &near};
    // Light, fair, busy and heavy ticks, as above: at every tick, every tick, 30 Hz and 20 Hz
    static const uint64_t steps[] = {5000u, 100000u, 200000u, 400000u};
    for (uint32_t s = 0; s < 4u; s++) {
        const pace_result all = pace_run(&correction_game, steps[s], 1000u, false);
        for (uint32_t g = 0; g < 2u; g++) {
            const pace_result one = pace_run(games[g], steps[s], 1000u, false);
            PURR_CHECK(one.max_delay == 0u && one.repairs == 0u);
            PURR_CHECK(one.again_ticks == all.again_ticks);
            PURR_CHECK(one.corrections > 10u && one.borrowed_freed == one.corrections * 2u);
        }
    }
    const pace_result settled = pace_run(&hides, 400000u, 150u, false);
    PURR_CHECK(settled.late_again_ticks == 0u);
    PURR_CHECK(settled.verified_pos == settled.server_pos);
    // What only the server can know still comes as repairs, one a round trip, and nothing has to be sent whole for it
    const pace_result repaired = pace_run(&hides, 400000u, 1000u, true);
    PURR_CHECK(repaired.repairs > 10u && repaired.max_delay == 0u);
    PURR_CHECK(repaired.borrowed_freed == repaired.corrections * 2u);
}

PURR_TEST(view_corrections_match_base_across_inplace_loss_bursts_growth_and_repairs)
{
    // Part 1: scripted session hitting in-place reruns that skip an untaken presented endpoint
    // (multiple updates between presents), packet loss, burst catch-up, and ring growth.
    correction_copies = correction_frees = correction_borrowed_freed = 0;
    correction_bad_hash = NULL;
    memset(correction_borrowed, 0, sizeof correction_borrowed);
    scripted_observer obs = {.digest = PURR_HASH_START};
    purr_loopback *net = purr_loopback_create(44219);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.035});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &correction_game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 4, .user = &obs,
        .correct_views = scripted_observe}, 0);
    obs.client = client;
    uint32_t stop_at = 2000u;
    purr_client *other = purr_client_create(&(purr_client_desc){.game = &correction_game,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = pace_sample_changing, .lead = 4, .user = &stop_at}, 0);

    for (uint32_t frame = 1; frame <= 620u; frame++) {
        const double now = (double)frame / 60.0;
        if (frame == 260u) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04, .loss = 0.08});
        if (frame == 360u) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.035, .loss = 0.0});
        if (frame == 460u) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.18, .loss = 0.0});
        purr_loopback_set_time(net, now);
        const bool burst_gap = (frame > 370u && frame < 392u) || (frame > 392u && frame < 425u);
        if (!burst_gap) purr_client_update(client, now);
        PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
        purr_client_update(other, now);
        purr_server_update(server, now);
        // Present every 12th frame during 61..260 so verified walks right across P - 1 while
        // ahead is well past P + 1, exercising in-place skipping of an untaken P itself.
        const bool present_now = frame > 60u && !burst_gap && (frame >= 260u || frame % 12u == 0u);
        if (present_now) {
            const purr_view_worlds view = purr_client_view(client);
            if (view.current) {
                obs.marked = true;
                obs.before = *(const correction_world *)view.current;
                obs.has_previous = view.previous != NULL;
                if (view.previous) obs.previous = *(const correction_world *)view.previous;
                obs.tick = obs.before.tick;
                obs.alpha = view.alpha;
                purr_client_mark_presented(client);
            }
        }
    }
    const uint64_t scripted_digest = purr_hash_end(obs.digest);
    PURR_CHECK(obs.corrections > 20u);
    PURR_CHECK(obs.inplace_skipped_cur > 0u);
    PURR_CHECK(correction_borrowed_freed == obs.corrections * 2u);
    purr_client_destroy(client);
    purr_client_destroy(other);
    purr_server_destroy(server);
    purr_loopback_destroy(net);

    // Part 2: repair landing on a presented tick while from + 1 is not a presented tick
    purr_game repair_game = correction_game;
    repair_game.client_state = repair_client_state;
    repair_game.load_client_state = repair_load_client_state;
    repair_game.client_hash = repair_client_hash;
    repair_game.client_hashes = repair_client_hashes;
    correction_borrowed_freed = 0;
    memset(correction_borrowed, 0, sizeof correction_borrowed);
    scripted_observer robs = {.digest = PURR_HASH_START};
    purr_loopback *rnet = purr_loopback_create(55107);
    purr_loopback_set_conditions(rnet, (purr_net_conditions){.latency = 0.035});
    purr_server *rserver = purr_server_create(&(purr_server_desc){.game = &repair_game,
        .transports = {purr_loopback_endpoint(rnet, 1)}}, 0);
    purr_client *rclient = purr_client_create(&(purr_client_desc){.game = &repair_game,
        .transport = purr_loopback_endpoint(rnet, 2), .server = purr_loopback_address(1),
        .sample = correction_sample_zero, .lead = 4, .user = &robs,
        .correct_views = scripted_observe}, 0);
    robs.client = rclient;
    purr_client *rother = purr_client_create(&(purr_client_desc){.game = &repair_game,
        .transport = purr_loopback_endpoint(rnet, 3), .server = purr_loopback_address(1),
        .sample = pace_sample_changing, .lead = 4, .user = &stop_at}, 0);
    repair_bad_tick = 0u;
    for (uint32_t frame = 1; frame <= 260u; frame++) {
        const double now = (double)frame / 60.0;
        purr_loopback_set_time(rnet, now);
        if (frame == 120u) repair_bad_tick = purr_client_status_of(rclient).verified_tick + 1u;
        repair_client_side = true;
        purr_client_update(rclient, now);
        repair_client_side = false;
        PURR_CHECK(!correction_borrowed[0] && !correction_borrowed[1]);
        purr_client_update(rother, now);
        purr_server_update(rserver, now);
        if (frame > 60u) {
            const purr_view_worlds view = purr_client_view(rclient);
            if (view.current) {
                robs.marked = true;
                robs.before = *(const correction_world *)view.current;
                robs.has_previous = view.previous != NULL;
                if (view.previous) robs.previous = *(const correction_world *)view.previous;
                robs.tick = robs.before.tick;
                robs.alpha = view.alpha;
                purr_client_mark_presented(rclient);
            }
        }
    }
    const uint64_t repair_digest = purr_hash_end(robs.digest);
    const purr_client_status rst = purr_client_status_of(rclient);
    PURR_CHECK(rst.repairs > 0u);
    PURR_CHECK(robs.corrections > 10u);
    PURR_CHECK(correction_borrowed_freed == robs.corrections * 2u);
    purr_client_destroy(rclient);
    purr_client_destroy(rother);
    purr_server_destroy(rserver);
    purr_loopback_destroy(rnet);

    // Exact correction sequences (before, before_previous, after, after_previous hashes, tick, alpha, reset)
    // match the reference implementation that copies endpoints eagerly.
    PURR_CHECK(scripted_digest == UINT64_C(0x8fee4764415d5607));
    PURR_CHECK(repair_digest == UINT64_C(0x8a26b93fc616937e));
}
