#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr_test.h"

typedef struct repair_input {
    uint32_t sequence;
    purr_view_time view;
} repair_input;

typedef struct repair_world {
    uint32_t tick, secret, changes, shown;
    repair_input input[2];
    uint32_t history[17][1024]; // About 70 KB of rotating, public recipient history.
} repair_world;

typedef struct repair_probe {
    purr_view_time presented;
    purr_view_time sampled[1024];
    uint32_t samples, loads, skips, lost_stamps, first_tick, loaded_tick, adopted_stamps;
} repair_probe;

static repair_probe probe;
static bool large_history;

static void repair_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    memset(world, 0, sizeof(repair_world));
    ((repair_world *)world)->secret = 1;
    if (large_history) {
        repair_world *w = world;
        uint32_t word = 0x719AF28Du;
        for (uint32_t row = 0; row < 17; row++) for (uint32_t i = 0; i < 1024; i++) {
            word ^= word << 13; word ^= word >> 17; word ^= word << 5;
            w->history[row][i] = word;
        }
    }
}

static void repair_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    repair_world *w = world;
    w->tick++;
    // The client cannot predict these hidden consequences or availability changes.
    if (w->secret && w->tick >= 60 && w->tick < 420) {
        w->changes++;
        w->shown = (w->tick / 30u) % 2u;
        if (large_history) {
            uint32_t word = w->tick * 0x712795A3u;
            for (uint32_t i = 0; i < 1024; i++) {
                word ^= word << 13; word ^= word >> 17; word ^= word << 5;
                w->history[w->tick % 17u][i] = word;
            }
        }
    }
}

static void repair_copy(void *to, const void *from) { memcpy(to, from, sizeof(repair_world)); }
static uint64_t repair_hash(const void *world) { return purr_hash(world, sizeof(repair_world)); }
static void repair_player(void *world, purr_player_id player) { (void)world; (void)player; }

static uint8_t *repair_state(const void *world, purr_player_id player, uint32_t *size)
{
    (void)player;
    repair_world *out = malloc(sizeof *out);
    if (!out) return NULL;
    *out = *(const repair_world *)world;
    out->secret = 0;
    *size = sizeof *out;
    return (uint8_t *)out;
}

static bool repair_load(void *world, const uint8_t *bytes, uint32_t size)
{
    if (size != sizeof(repair_world)) return false;
    repair_world value;
    memcpy(&value, bytes, size);
    if (value.secret) return false;
    if (!probe.loads) probe.first_tick = value.tick;
    else if (value.tick > probe.loaded_tick + 1u) probe.skips++;
    probe.loaded_tick = value.tick;
    probe.loads++;
    memcpy(world, &value, size);
    return true;
}

static uint32_t repair_reloads;
static bool repair_reload(void *world, const uint8_t *bytes, uint32_t size,
                          const uint8_t *had, uint32_t had_size)
{
    PURR_CHECK(had_size == sizeof(repair_world));
    PURR_CHECK(had_size == sizeof(repair_world) && memcmp(world, had, had_size) == 0);
    repair_reloads++;
    // Exercise the fresh-load fallback as well as reuse, without mutating on refusal.
    if (repair_reloads % 3u == 0) return false;
    return repair_load(world, bytes, size);
}

static uint64_t repair_client_hash(const void *world, purr_player_id player)
{
    (void)player;
    repair_world value = *(const repair_world *)world;
    value.secret = 0;
    return repair_hash(&value);
}

static void repair_set(void *world, purr_player_id player, const void *input)
{
    ((repair_world *)world)->input[purr_player_index(player)] = *(const repair_input *)input;
}

static void repair_set_server(void *world, const void *input) { ((repair_world *)world)->input[1] = *(const repair_input *)input; }
static void repair_get(const void *world, uint32_t slot, void *input) { *(repair_input *)input = ((const repair_world *)world)->input[slot]; }
static purr_view_time repair_view(const void *input) { return ((const repair_input *)input)->view; }

static void repair_set_view(void *input, purr_view_time view)
{
    repair_input *value = input;
    memset(&value->view, 0, sizeof value->view);
    value->view.tick = view.tick;
    value->view.alpha = view.alpha;
    value->view.valid = view.valid;
}

static uint32_t repair_write(const void *input, uint8_t *bytes, uint32_t capacity)
{
    const repair_input *value = input;
    purr_writer w = {bytes, capacity, 0, false, false};
    uint32_t alpha;
    memcpy(&alpha, &value->view.alpha, sizeof alpha);
    purr_write_u32(&w, value->sequence);
    purr_write_u32(&w, (uint32_t)value->view.tick);
    purr_write_u32(&w, alpha);
    purr_write_u8(&w, value->view.valid);
    return w.overflow ? 0 : w.size;
}

static bool repair_read(const uint8_t *bytes, uint32_t size, void *input)
{
    if (size != 13) return false;
    repair_input *value = input;
    memset(value, 0, sizeof *value);
    purr_reader r = {bytes, size, 0, false};
    value->sequence = purr_read_u32(&r);
    value->view.tick = (int32_t)purr_read_u32(&r);
    const uint32_t alpha = purr_read_u32(&r);
    memcpy(&value->view.alpha, &alpha, sizeof alpha);
    const uint8_t valid = purr_read_u8(&r);
    value->view.valid = valid != 0;
    return !r.failed && valid <= 1;
}

static uint32_t repair_sample_write(const void *input, uint8_t *bytes, uint32_t capacity)
{
    const repair_input *value = input;
    if (value->sequence < 1024 && value->sequence > probe.samples) {
        probe.samples = value->sequence;
        probe.sampled[value->sequence] = value->view;
        // An adopted correction has not drawn anything: the next Sample must
        // still name the actual preceding frame, including on a skipped interval.
        if (probe.presented.valid && (!value->view.valid || value->view.tick != probe.presented.tick
            || value->view.alpha != probe.presented.alpha)) probe.lost_stamps++;
        if (value->view.valid && value->view.tick < (int32_t)probe.loaded_tick) probe.adopted_stamps++;
    }
    return repair_write(input, bytes, capacity);
}

static void repair_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    memset(input, 0, sizeof(repair_input));
    ((repair_input *)input)->sequence = tick + 1u;
}

static const purr_game repair_game = {
    .hash = 0x84F941Eu, .world_size = sizeof(repair_world), .max_players = 1,
    .input_size = sizeof(repair_input), .max_input_bytes = 13, .max_rewind = 0.25f,
    .start = repair_start, .tick = repair_tick, .copy_world = repair_copy, .hash_world = repair_hash,
    .player_joined = repair_player, .player_left = repair_player,
    .set_input = repair_set, .set_server_input = repair_set_server, .world_input = repair_get,
    .view_time = repair_view, .set_view_time = repair_set_view,
    .write_input = repair_write, .read_input = repair_read,
    .client_state = repair_state, .load_client_state = repair_load, .client_hash = repair_client_hash,
};

typedef struct starvation_result {
    double display_lag;
    uint32_t verified_lag, prediction_lead, accepted, expired;
} starvation_result;

static uint8_t *starvation_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                bool assets, uint32_t *size)
{
    (void)base; (void)need; (void)need_size; (void)assets;
    *size = sizeof(repair_world);
    uint8_t *bytes = malloc(*size);
    if (bytes) memcpy(bytes, world, *size);
    return bytes;
}

static bool starvation_unpack(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(repair_world)) return false;
    memcpy(world, bytes, size);
    return true;
}

static starvation_result run_view_starvation(bool starve)
{
    enum { UPDATES = 120, TICKS = 60, FIRST_LOST = 240, FIRST_SENT = 280, TAIL = 600, END = 720 };
    memset(&probe, 0, sizeof probe);
    // Both sides can run the whole world. Keep visibility repair out of this test.
    purr_game game = repair_game;
    game.client_state = NULL;
    game.load_client_state = NULL;
    game.client_hash = NULL;
    game.pack_delta = starvation_pack;
    game.unpack_delta = starvation_unpack;
    purr_game client_game = game;
    client_game.write_input = repair_sample_write;
    purr_loopback *net = purr_loopback_create(721);
    const purr_net_conditions clear = {.latency = 0.02};
    purr_loopback_set_conditions(net, clear);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = TICKS,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &client_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = repair_sample, .lead = 2}, 0);
    starvation_result result = {0};
    PURR_CHECK(net && server && client);
    if (!net || !server || !client) goto done;
    uint32_t previous = 0, fractional = 0, last_verified = 0, jumps = 0, expired_during_stall = 0;
    bool recovered = false;
    double last_drawn = 0.0;
    uint64_t hashes[128] = {0};
    for (uint32_t step = 1; step <= END; step++) {
        const double now = step / (double)UPDATES;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        // Only downstream packets go missing. This client keeps updating,
        // sampling and drawing while the server goes on at its normal pace.
        const bool dropping = starve && step >= FIRST_LOST && step < FIRST_SENT;
        if (dropping) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = clear.latency, .loss = 1.0});
        purr_server_update(server, now);
        if (dropping) purr_loopback_set_conditions(net, clear);

        const repair_world *world = purr_server_world(server);
        hashes[world->tick % 128u] = repair_hash(world);
        const purr_client_status status = purr_client_status_of(client);
        if (status.verified_tick != last_verified) {
            last_verified = status.verified_tick;
            const repair_world *confirmed = purr_client_verified_world(client);
            PURR_CHECK(confirmed && confirmed->tick == last_verified);
            PURR_CHECK(confirmed && repair_hash(confirmed) == hashes[last_verified % 128u]);
        }
        if (starve && step == FIRST_SENT - 1) {
            PURR_CHECK(world->tick > status.verified_tick + 15);
            PURR_CHECK(status.predicted_tick > status.verified_tick + 15);
            PURR_CHECK(fabs(last_drawn - status.verified_tick) < 1e-5);
        }

        const repair_input *input = &world->input[0];
        if (input->sequence && input->sequence != previous && step >= UPDATES) {
            previous = input->sequence;
            PURR_CHECK(previous < 1024 && previous <= probe.samples);
            if (previous >= 1024) break;
            const purr_view_time sent = probe.sampled[previous];
            const double at = (double)sent.tick - 1.0 + sent.alpha;
            const double age = ((double)world->tick - 1.0 - at) / TICKS;
            const bool valid = sent.valid && age <= game.max_rewind;
            PURR_CHECK(input->view.valid == valid);
            if (valid) {
                PURR_CHECK(input->view.tick == sent.tick && input->view.alpha == sent.alpha);
                if (step >= TAIL) result.accepted++;
            } else {
                PURR_CHECK(input->view.tick == 0 && input->view.alpha == 0);
                if (step >= TAIL && sent.valid) result.expired++;
                if (sent.valid && step >= FIRST_LOST && step < TAIL) expired_during_stall++;
            }
        }

        // Rendering runs at 24 Hz while networking updates at 120 Hz.
        // Stamp the interpolated endpoints that actually went to the view.
        const purr_view_worlds view = purr_client_view(client);
        const double at = (double)view.verified_tick - 1.0 + view.verified_alpha;
        if (starve && step >= FIRST_SENT && !recovered && status.verified_tick >= status.server_tick
            && world->tick - status.verified_tick <= 4u) {
            PURR_CHECK(at == status.verified_tick);
            recovered = true;
        }
        if (view.verified && step % 5u == 0) {
            const repair_world *shown = view.verified;
            const repair_world *before = view.verified_previous;
            const double advance = (double)(5 * TICKS) / UPDATES;
            PURR_CHECK(shown->tick == view.verified_tick && shown->tick <= status.verified_tick);
            PURR_CHECK(!before || before->tick + 1u == shown->tick);
            PURR_CHECK(at >= last_drawn - 1e-5 && at <= status.verified_tick);
            if ((step > UPDATES && step < FIRST_LOST) || step >= TAIL) {
                if (view.verified_alpha > 1e-5f && view.verified_alpha < 1.0f - 1e-5f) fractional++;
                PURR_CHECK(before && fabs(at - last_drawn - advance) < 1e-5);
            }
            if (step >= FIRST_LOST && at - last_drawn > advance + 1e-5) jumps++;
            last_drawn = at;
            probe.presented = (purr_view_time){(int32_t)view.verified_tick, view.verified_alpha, true};
            purr_client_mark_presented(client);
        }
        if (step >= TAIL) {
            PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0 && status.delay_ticks == 0);
            PURR_CHECK(status.predicted_tick > world->tick && world->tick - status.verified_tick <= 4u);
        }
        if (step == END) {
            result.display_lag = (double)world->tick - last_drawn;
            result.verified_lag = world->tick - status.verified_tick;
            result.prediction_lead = status.predicted_tick - world->tick;
        }
    }
    PURR_CHECK(fractional >= 5 && probe.lost_stamps == 0);
    if (starve) PURR_CHECK(recovered && jumps == 1 && expired_during_stall > 0);
    else PURR_CHECK(jumps == 0);
done:
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

PURR_TEST(session_view_time_after_packet_starvation)
{
    const starvation_result clear = run_view_starvation(false);
    const starvation_result starved = run_view_starvation(true);
    printf("    clear/starved: verification %u/%u ticks behind, prediction %u/%u ticks ahead, "
           "display %.1f/%.1f ticks behind, stamps accepted %u/%u and expired %u/%u\n",
           clear.verified_lag, starved.verified_lag, clear.prediction_lead, starved.prediction_lead,
           clear.display_lag, starved.display_lag, clear.accepted, starved.accepted, clear.expired, starved.expired);
    PURR_CHECK(clear.accepted > 40 && !clear.expired);
    PURR_CHECK(fabs(clear.display_lag - 2.0) < 1e-5); // Its frame's own time counts (settle_verified_view)
    PURR_CHECK(starved.display_lag <= clear.display_lag + 1.0);
    PURR_CHECK(starved.accepted > 40 && !starved.expired);
}

typedef struct pace {
    double lag;      // The mean of the last two seconds: how many ticks behind the server's clock everyone is shown
    double late_lag; // ...and of the second after its packets came late
    double leap;     // The most a frame showed over what passed, as a share of it
} pace;

// A client drawn `fps` times a second, 30 ms from its server, whose packets come 80 ms later for a while at 3 s where
// `late`: how late it shows what it's told, and whether it leaps to make that up.
static pace run_pace(const double fps, const bool late)
{
    enum { TICKS = 60, STEPS = 1200, SECONDS = 14 }; // Time goes by 1/1200 s, which each rate's frames are whole numbers of
    memset(&probe, 0, sizeof probe);
    purr_game game = repair_game;
    game.client_state = NULL;
    game.load_client_state = NULL;
    game.client_hash = NULL;
    game.pack_delta = starvation_pack;
    game.unpack_delta = starvation_unpack;
    purr_loopback *net = purr_loopback_create(733);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = TICKS,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = repair_sample, .lead = 2}, 0);
    pace result = {0};
    PURR_CHECK(net && server && client);
    const uint32_t frame = (uint32_t)(STEPS / fps + 0.5);
    double last = 0.0;
    uint32_t frames = 0, late_frames = 0;
    for (uint32_t step = 1; net && server && client && step <= STEPS * SECONDS; step++) {
        const double now = step / (double)STEPS;
        purr_loopback_set_time(net, now);
        const bool held = late && now >= 3.0 && now < 3.1;
        purr_loopback_set_conditions(net, (purr_net_conditions){.latency = held ? 0.11 : 0.03});
        if (step % (STEPS / 120) == 0) purr_server_update(server, now);
        if (step % frame) continue;
        purr_client_update(client, now);
        const purr_view_worlds view = purr_client_view(client);
        if (!view.verified) continue;
        const double at = (double)view.verified_tick - 1.0 + view.verified_alpha;
        const double lag = now * TICKS - at;
        if (now > 2.0) {
            const double passed = TICKS / fps;
            PURR_CHECK(at >= last - 1e-5);
            if ((at - last) / passed - 1.0 > result.leap) result.leap = (at - last) / passed - 1.0;
        }
        last = at;
        if (now > 3.3 && now <= 4.3) { result.late_lag += lag; late_frames++; }
        if (now > SECONDS - 2) { result.lag += lag; frames++; }
    }
    PURR_CHECK(frames && late_frames);
    if (frames) result.lag /= frames;
    if (late_frames) result.late_lag /= late_frames;
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

// A slow frame's ticks come in with it, so its time counts: 30 ms are 1.8 ticks, which nobody is shown much later than
PURR_TEST(session_view_time_is_no_later_for_slow_frames)
{
    const double rates[] = {120, 60, 30, 25};
    for (uint32_t i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        const pace clear = run_pace(rates[i], false);
        printf("    %.0f fps: shown %.2f ticks behind the server's clock\n", rates[i], clear.lag);
        PURR_CHECK(clear.lag >= 1.8 && clear.lag < 1.8 + 1.5);
    }
}

// Packets that came late once don't leave everyone shown late from then on, and nobody is seen to leap
PURR_TEST(session_view_time_makes_up_late_packets)
{
    const double rates[] = {120, 60, 25};
    for (uint32_t i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        const pace clear = run_pace(rates[i], false), late = run_pace(rates[i], true);
        printf("    %.0f fps: %.2f ticks behind just after packets came 80 ms late, %.2f in the end, a frame's most %.2f over\n",
               rates[i], late.late_lag, late.lag, late.leap);
        PURR_CHECK(late.late_lag > clear.lag + 1.0);
        PURR_CHECK(late.lag <= clear.lag + 1.1);
        PURR_CHECK(late.leap <= 0.1 + 1e-5);
    }
}

// On the server's own machine every tick is confirmed as it runs: everyone is shown at the moment its own player is
PURR_TEST(session_view_time_on_the_servers_machine)
{
    memset(&probe, 0, sizeof probe);
    purr_game game = repair_game;
    game.client_state = NULL;
    game.load_client_state = NULL;
    game.client_hash = NULL;
    game.pack_delta = starvation_pack;
    game.unpack_delta = starvation_unpack;
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &game, .tick_rate = 60, .sample = repair_sample});
    PURR_REQUIRE(session);
    purr_session_start(session, NULL, 0.0);
    uint32_t valid = 0;
    for (uint32_t frame = 1; frame <= 200; frame++) {
        purr_session_update(session, frame / 25.0);
        const purr_view_worlds view = purr_session_view(session);
        if (frame < 5) continue;
        PURR_CHECK(view.verified == view.current && view.verified_previous == view.previous);
        PURR_CHECK(view.verified_alpha == view.alpha && view.verified);
        PURR_CHECK(((const repair_world *)view.verified)->tick == view.verified_tick);
        // ...and what its player saw is still a moment its shots may ask of (Physics.Rewind)
        valid += ((const repair_world *)view.current)->input[0].view.valid;
        purr_session_mark_presented(session);
    }
    PURR_CHECK(valid > 180);
    purr_session_destroy(session);
}

PURR_TEST(session_view_time_survives_consecutive_visibility_repairs)
{
    memset(&probe, 0, sizeof probe);
    purr_game client_game = repair_game;
    client_game.write_input = repair_sample_write;
    client_game.reload_client_state = repair_reload;
    repair_reloads = 0;
    purr_loopback *net = purr_loopback_create(731);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.005, .loss = 0.03});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &repair_game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    // Joining a running match gives pre-admission stamps a nonzero boundary.
    purr_server_update(server, 0.1);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &client_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = repair_sample, .lead = 2}, 0.1);
    PURR_REQUIRE(net && server && client);
    uint32_t previous = 0, accepted = 0, expired = 0, corrected = 0, shown = 0, hidden = 0;
    bool was_shown = false;
    for (uint32_t step = 1; step <= 960; step++) {
        const double now = 0.1 + step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const repair_world *world = purr_server_world(server);
        const repair_input *input = &world->input[0];
        if (input->sequence && input->sequence != previous) {
            previous = input->sequence;
            PURR_REQUIRE(previous < 1024);
            const purr_view_time sent = probe.sampled[previous];
            const double at = (double)sent.tick - 1.0 + sent.alpha;
            const double age = ((double)world->tick - 1.0 - at) / 60.0;
            const bool valid = sent.valid && at >= probe.first_tick && age <= repair_game.max_rewind;
            PURR_CHECK(input->view.valid == valid);
            if (valid) {
                PURR_CHECK(input->view.tick == sent.tick && input->view.alpha == sent.alpha);
                accepted++;
                if (world->tick >= 90 && world->tick < 420) corrected++;
            } else {
                PURR_CHECK(input->view.tick == 0 && input->view.alpha == 0);
                if (sent.valid) expired++;
            }
        }
        // CPU presentation: obtain the same confirmed endpoints as a view,
        // then mark them only after this frame, following the host's ordering.
        const purr_view_worlds view = purr_client_view(client);
        // Updates run at 120 Hz, drawing at 20 Hz, with a 2/3-second render
        // pause while repairs continue. The real held stamp must expire.
        if (view.verified && step % 6u == 0 && !(step >= 400 && step < 480)) {
            const bool is_shown = ((const repair_world *)view.verified)->shown != 0;
            if (is_shown != was_shown) { if (is_shown) shown++; else hidden++; }
            was_shown = is_shown;
            probe.presented = (purr_view_time){(int32_t)view.verified_tick, view.verified_alpha, true};
            purr_client_mark_presented(client);
        }
    }
    const purr_client_status status = purr_client_status_of(client);
    printf("    admitted %u, loads %u, skips %u, accepted %u (%u during repairs), expired %u, lost stamps %u\n",
        probe.first_tick, probe.loads, probe.skips, accepted, corrected, expired, probe.lost_stamps);
    PURR_CHECK(probe.loads > 20 && probe.skips > 20);
    PURR_CHECK(probe.lost_stamps == 0 && probe.adopted_stamps > 50);
    PURR_CHECK(accepted > 300 && corrected > 180);
    PURR_CHECK(expired > 20); // The render pause alone must expire actual held frames.
    PURR_CHECK(shown >= 4 && hidden >= 4);
    PURR_CHECK(status.resyncs == 0 && status.world_resends == 0 && status.predicted_tick > 470 && status.verified_tick > 460);
    PURR_CHECK(repair_reloads > 20);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

typedef struct delayed_welcome {
    purr_transport inner;
    purr_address from;
    uint8_t bytes[PURR_NET_MTU];
    uint32_t size, delayed;
    double until;
} delayed_welcome;

static void delayed_send(void *self, purr_address to, const void *bytes, uint32_t size)
{
    delayed_welcome *t = self;
    t->inner.send(t->inner.self, to, bytes, size);
}

static uint32_t delayed_receive(void *self, purr_address *from, void *bytes, uint32_t capacity)
{
    delayed_welcome *t = self;
    const double now = t->inner.clock(t->inner.self);
    if (t->size && now >= t->until) {
        const uint32_t size = t->size;
        t->size = 0;
        if (capacity < size) return 0;
        *from = t->from;
        memcpy(bytes, t->bytes, size);
        return size;
    }
    uint32_t size;
    while ((size = t->inner.receive(t->inner.self, from, bytes, capacity)) != 0) {
        // A WELCOME: its protocol, then its type. A connected datagram has a bit set for the first and its player's secret
        // for the second, which is any byte (session.c's headers). Self-describing repair chunks (CHUNK with flags & 3)
        // carry their own metadata, so hold chunk 0 across an update while later chunks pass ahead of it.
        const uint8_t *head = bytes;
        bool hold = size >= 4u && !(head[2] & 0x80u) && head[3] == 2u;
        if (!hold && size >= 12u && (head[2] & 0x80u) && (head[2] & 0x7Fu) == 4u && (head[11] & 3u)) {
            purr_reader r = {head, size, 12u, false};
            (void)purr_read_u32(&r);
            (void)purr_read_varint(&r);
            (void)purr_read_varint(&r);
            const uint32_t index = purr_read_u32(&r);
            hold = !r.failed && index == 0u;
        }
        if (!hold) return size;
        // Hold metadata across an update while its authenticated chunks pass.
        if (!t->size) {
            t->size = size;
            t->from = *from;
            memcpy(t->bytes, bytes, size);
            t->until = now + 1.0 / 120.0;
            t->delayed++;
        }
    }
    return 0;
}

PURR_TEST(session_view_time_large_changing_repairs_keep_chunks_before_welcome)
{
    memset(&probe, 0, sizeof probe);
    large_history = true;
    purr_loopback *net = purr_loopback_create(2198);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.005, .loss = 0.03});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &repair_game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    delayed_welcome transport = {.inner = purr_loopback_endpoint(net, 2)};
    purr_game client_game = repair_game;
    client_game.write_input = repair_sample_write;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &client_game,
        .transport = {.self = &transport, .send = delayed_send, .receive = delayed_receive}, .server = purr_loopback_address(1),
        .sample = repair_sample, .lead = 2}, 0);
    PURR_REQUIRE(net && server && client);
    uint32_t ticks[512] = {0}, checked = 0, confirmations = 0, received = 0, accepted = 0, previous = 0, worst = 0;
    uint64_t hashes[512] = {0};
    for (uint32_t step = 1; step <= 960; step++) {
        const double now = step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const repair_world *world = purr_server_world(server);
        ticks[world->tick % 512] = world->tick;
        hashes[world->tick % 512] = repair_client_hash(world, (purr_player_id){1});
        const purr_client_status status = purr_client_status_of(client);
        if (status.verified_tick && checked != status.verified_tick) {
            checked = status.verified_tick;
            PURR_CHECK(ticks[checked % 512] == checked);
            PURR_CHECK(repair_client_hash(purr_client_verified_world(client), (purr_player_id){1}) == hashes[checked % 512]);
            confirmations++;
        }
        if (world->input[0].sequence && world->input[0].sequence != previous) {
            previous = world->input[0].sequence;
            if (world->tick >= 100 && world->tick < 420) {
                received++;
                if (world->input[0].view.valid) accepted++;
            }
        }
        const uint32_t lag = world->tick - status.verified_tick;
        if (world->tick >= 100 && world->tick < 420 && lag > worst) worst = lag;
        const purr_view_worlds view = purr_client_view(client);
        if (view.verified) {
            probe.presented = (purr_view_time){(int32_t)view.verified_tick, view.verified_alpha, true};
            purr_client_mark_presented(client);
        }
    }
    printf("    large repairs: %u confirmations, %u/%u bounded stamps, worst lag %u ticks, %u delayed welcomes\n",
        confirmations, accepted, received, worst, transport.delayed);
    PURR_CHECK(confirmations > 100 && transport.delayed > 100);
    PURR_CHECK(accepted * 100u > received * 85u);
    PURR_CHECK(worst < 24 && probe.lost_stamps == 0);
    PURR_CHECK(purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    large_history = false;
}

typedef struct repair_peer {
    purr_loopback *net;
    purr_server *server;
    purr_transport transport;
    double now;
    uint64_t cookie;
    uint32_t nonce, sequence;
} repair_peer;

static uint64_t repair_session_tag(const uint64_t cookie, const uint32_t nonce)
{
    return cookie ^ purr_hash_end(PURR_HASH_START ^ ((uint64_t)nonce * 0x9E3779B97F4A7C15ull));
}

static purr_writer repair_header(repair_peer *p, uint8_t *bytes, uint8_t type)
{
    purr_writer w = {bytes, PURR_NET_MTU, 0, false, false};
    purr_write_u16(&w, 0x5449);
    if (type == 1) {
        purr_write_u8(&w, 38); // PROTOCOL
        purr_write_u8(&w, type);
    } else {
        purr_write_u8(&w, (uint8_t)(0x80u | type));
        purr_write_u64(&w, repair_session_tag(p->cookie, p->nonce));
    }
    return w;
}

static void repair_hello(repair_peer *p)
{
    uint8_t bytes[PURR_NET_MTU];
    purr_writer w = repair_header(p, bytes, 1);
    const uint8_t zero[32] = {0};
    purr_write_u64(&w, repair_game.hash);
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u32(&w, p->nonce);
    purr_write_u16(&w, (uint16_t)(p->now * 1000));
    purr_write_u64(&w, p->cookie);
    purr_write_u8(&w, 0);
    purr_write_bytes(&w, zero, sizeof zero);
    purr_write_u16(&w, (uint16_t)PURR_NET_MTU); // The longest datagram its network carries
    p->transport.send(p->transport.self, purr_loopback_address(1), bytes, w.size);
    purr_server_update(p->server, p->now);
    p->cookie = purr_server_cookie(p->server, (purr_player_id){1});
    PURR_CHECK(p->cookie && !w.overflow);
}

static void repair_claim(repair_peer *p, purr_view_time view, uint32_t ticks, bool wants_world)
{
    uint8_t bytes[PURR_NET_MTU], packed[13];
    const uint32_t ack = purr_server_tick(p->server);
    const repair_input input = {.sequence = ++p->sequence, .view = view};
    purr_writer w = repair_header(p, bytes, 5);
    purr_write_u16(&w, (uint16_t)(p->now * 1000));
    purr_write_u16(&w, 0);
    const uint8_t cflags = (uint8_t)((wants_world ? 1u : 0u) | (ticks ? (1u << 6) : 0u));
    purr_write_u8(&w, cflags);
    if (wants_world) purr_write_u8(&w, 1); // CLIENT_WANTS_WORLD
    purr_write_varint(&w, ack);
    purr_write_u8(&w, 0); // No SERVERs counted
    if (ticks) {
        purr_write_varint(&w, ticks - 1u); // Input runs at the last tick of this update.
        purr_write_varint(&w, repair_write(&input, packed, sizeof packed));
        purr_write_bytes(&w, packed, sizeof packed);
    }
    PURR_CHECK(!w.overflow);
    p->transport.send(p->transport.self, purr_loopback_address(1), bytes, w.size);
    p->now += ticks / 60.0;
    purr_loopback_set_time(p->net, p->now);
    purr_server_update(p->server, p->now);
}

static void repair_check_claim(repair_peer *p, purr_view_time view, uint32_t ticks, bool valid)
{
    repair_claim(p, view, ticks, false);
    const repair_input *got = &((const repair_world *)purr_server_world(p->server))->input[0];
    // Rejecting the stamp must never drop the ordinary authenticated input.
    PURR_CHECK(got->sequence == p->sequence && got->view.valid == valid);
    if (valid) PURR_CHECK(got->view.tick == view.tick && got->view.alpha == view.alpha);
    else PURR_CHECK(got->view.tick == 0 && got->view.alpha == 0);
}

PURR_TEST(session_view_time_keeps_admission_advertisement_and_age_guards)
{
    for (uint32_t initial = 0; initial <= 120; initial += 120) {
        memset(&probe, 0, sizeof probe);
        repair_peer p = {.nonce = 77};
        p.net = purr_loopback_create(811);
        p.transport = purr_loopback_endpoint(p.net, 2);
        p.server = purr_server_create(&(purr_server_desc){.game = &repair_game, .tick_rate = 60,
            .transports = {purr_loopback_endpoint(p.net, 1)}}, 0);
        PURR_REQUIRE(p.net && p.server);
        for (uint32_t i = 1; i <= initial; i++) {
            p.now = i / 60.0;
            purr_loopback_set_time(p.net, p.now);
            purr_server_update(p.server, p.now);
        }
        const uint32_t admission = purr_server_tick(p.server);
        PURR_CHECK(admission == initial);
        repair_hello(&p);
        repair_claim(&p, (purr_view_time){0}, 0, true); // Cookie proof starts this attempt's admission.
        repair_check_claim(&p, (purr_view_time){(int32_t)admission, 1, true}, 1, true);
        if (initial) repair_check_claim(&p, (purr_view_time){(int32_t)admission - 1, 1, true}, 1, false);
        const int32_t tick = (int32_t)purr_server_tick(p.server);
        repair_check_claim(&p, (purr_view_time){tick + 100, 1, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){tick, -0.5f, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){tick, 1.5f, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){tick, NAN, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){tick, INFINITY, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){-1, 1, true}, 1, false);
        // This stamp is before execution but after the last advertised server
        // tick: six ticks execute together before another SERVER can be sent.
        const int32_t advertised = (int32_t)purr_server_tick(p.server);
        repair_check_claim(&p, (purr_view_time){advertised + 2, 1, true}, 6, false);
        repair_check_claim(&p, (purr_view_time){(int32_t)purr_server_tick(p.server), 1, true}, 1, true);
        // Age, rather than the admission floor, rejects this once-valid stamp.
        const int32_t held = (int32_t)purr_server_tick(p.server);
        for (uint32_t i = 0; i < 3; i++) repair_claim(&p, (purr_view_time){0}, 8, false);
        repair_check_claim(&p, (purr_view_time){held, 1, true}, 1, false);
        // A live cookie reconnect begins a new authenticated attempt. A very
        // recent frame from the previous attempt is now before admission.
        const int32_t reconnect = (int32_t)purr_server_tick(p.server);
        p.nonce++;
        repair_hello(&p);
        repair_claim(&p, (purr_view_time){0}, 0, true);
        repair_check_claim(&p, (purr_view_time){reconnect - 1, 1, true}, 1, false);
        repair_check_claim(&p, (purr_view_time){reconnect, 1, true}, 1, true);
        purr_server_destroy(p.server);
        purr_loopback_destroy(p.net);
    }
}
