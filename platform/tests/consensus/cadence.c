// The v3 client used by Unity, driven by a virtual clock. Order the two
// streams independently. A read can stall later reads, never earlier ones.
#define PURR_CONSENSUS_CADENCE_TEST 1
#include "../../../engine/src/session.c"
#include "game.h"
#include <stdio.h>

enum { ROUNDS = 1800, STEP = 1000, WARM = 9 * STEP, RATE = 60, ROW = 160 };
typedef enum path_kind { CLEAN, SPARSE, CHANGE, RETURN_STALL, SENDER_STALL, OTHER, BURST, OVERLOAD, FAR, LONGER, SHORTER } path_kind;
static const char *const paths[] = {"clean", "sparse", "change", "downstream", "frame-stall", "other", "burst", "overload", "far", "longer", "shorter"};

// A steady link for FAR, LONGER and SHORTER, in thousandths of a tick: what each way takes, how much that varies, and how
// many messages in ten thousand are lost. A lost one is sent again a round trip and 50 ms on, as TCP does behind a
// stream of others, and everything after it waits: both streams are ordered.
static struct { uint32_t way, jitter, loss, seed; } far_link;

static uint32_t dice(uint32_t n)
{
    far_link.seed = far_link.seed * 1664525u + 1013904223u;
    return n ? (far_link.seed >> 8u) % n : 0u;
}

static uint32_t far_way(path_kind path, uint32_t now)
{
    const uint32_t t = now / STEP, far = far_link.way, near = STEP * 6 / 5;
    uint32_t way = path == LONGER && t < 600 ? near : path == SHORTER && t >= 600 ? near : far;
    const uint32_t trip = 2u * way;
    way += dice(far_link.jitter + 1u);
    return dice(10000) < far_link.loss ? way + trip + 3 * STEP : way;
}

typedef struct attempt {
    uint32_t arrival, sampled, length;
    uint8_t bytes[64];
    bool taken;
} attempt;

typedef struct trial {
    path_kind path;
    uint32_t now, next, reports, last_up, last_down, last_sample, sent;
    uint32_t peak, peak_lead, lead_sum, missed, unsent, count, latency[ROUNDS];
    uint32_t again, run, end_lead, backoffs, recovery_sum, recovery_count;
    uint32_t path_of, way, tail; // `tail`: inputs too late of the last ten seconds
    uint32_t ping;
    uint32_t trip; // What the adapter says the hello took, in milliseconds: 0 for one that says nothing
    bool welcomed, sealed, margin, told, warned;
    uint32_t cost; // What each tick run takes of this machine's time, in thousandths of a tick
    uint32_t taps, tap_at; // ...and then it taps a key now and then, which the next input it samples has
    bool tapped;
    uint32_t held[32], holds; // The inputs its link keeps till the frame's end, or till it's told to send them
    attempt inputs[ROUNDS];
    uint64_t reported[ROUNDS], replay[ROUNDS];
    uint8_t data[ROUNDS * ROW], chain[32];
    uint32_t size;
} trial;

#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "cadence:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

// In thousandths of a tick. The impairment follows link time rather than
// a specific input, so an earlier transmission does not move the stall.
static uint32_t uplink(path_kind path, uint32_t now)
{
    const uint32_t t = now / STEP;
    if (path >= FAR) return far_way(path, now);
    if (path == SPARSE && t >= 60 && t < 1200 && t % 30 == 0) return 2300;
    if (path == BURST && t >= 60 && t < 1200 && t % 40 == 0) return 3450;
    if (path == CHANGE && t >= 300 && t < 900) return 4200 + (t * 193u % 800);
    if (path == OVERLOAD && t >= 300 && t < 900) return 30000; // Past what inputs can go ahead for
    return 650;
}

// A machine whose ticks take time, which its clock shows
static trial *busy;

static void costly_tick(void *world, const purr_jobs *jobs)
{
    purr_game_api.tick(world, jobs);
    busy->now += busy->cost;
}

static void costly_events(void *world, const purr_jobs *jobs, purr_event_log *log)
{
    purr_game_api.tick_events(world, jobs, log);
    busy->now += busy->cost;
}

static uint64_t costly_now(void)
{
    return (uint64_t)busy->now * 1000000000u / (RATE * STEP);
}

// The taps the match has, as its record is run again
static uint32_t taps_heard;
static bool tap_down;

static void count_tap(const void *world)
{
    Stride input = {0};
    purr_game_api.world_input(world, 0, &input);
    if (input.sprint && !tap_down) taps_heard++;
    tap_down = input.sprint;
}

static void counted_tick(void *world, const purr_jobs *jobs)
{
    count_tap(world);
    purr_game_api.tick(world, jobs);
}

static void counted_events(void *world, const purr_jobs *jobs, purr_event_log *log)
{
    count_tap(world);
    purr_game_api.tick_events(world, jobs, log);
}

static void capture(void *self, uint32_t tick, void *out)
{
    trial *r = self;
    REQUIRE(tick < ROUNDS && !r->inputs[tick].taken);
    REQUIRE(tick >= r->last_sample);
    r->last_sample = tick + 1u;
    r->inputs[tick].taken = true;
    r->inputs[tick].sampled = r->now;
    *(Stride *)out = (Stride){.pace = (int32_t)(tick / 7 % 10), .sprint = r->cost ? r->tapped : tick % 31 == 0};
    r->tapped = false;
}

static void send_held(void *self)
{
    trial *r = self;
    for (uint32_t i = 0; i < r->holds; i++) {
        const uint32_t arrival = r->now + uplink(r->path, r->now);
        if (arrival > r->last_up) r->last_up = arrival;
        r->inputs[r->held[i]].arrival = r->last_up;
        ++r->sent;
    }
    r->holds = 0;
}

static void transmit(void *self, purr_address to, const void *data, uint32_t size)
{
    trial *r = self;
    REQUIRE(purr_address_equal(to, purr_loopback_address(1)) && size);
    purr_reader rd = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&rd);
    if (kind == 1 || kind == 2) return;
    const uint32_t tick = purr_read_u32(&rd);
    REQUIRE(tick < ROUNDS);
    if (kind == 0x13) {
        REQUIRE(size == 13 && tick == r->reports++);
        r->reported[tick] = purr_read_u64(&rd);
        return;
    }
    REQUIRE(kind == 0x10 && size > 5 && size <= 69);
    attempt *a = &r->inputs[tick];
    REQUIRE(a->taken && !a->length && (a->sampled == r->now || r->cost));
    a->length = size - 5;
    memcpy(a->bytes, rd.data + 5, a->length);
    REQUIRE(r->holds < sizeof r->held / sizeof *r->held);
    r->held[r->holds++] = tick;
}

static uint32_t deliver(void *self, purr_address *from, void *data, uint32_t capacity)
{
    trial *r = self;
    *from = purr_loopback_address(1);
    purr_writer w = {data, capacity, 0, false, false};
    if (r->trip && !r->told) {
        r->told = true;
        purr_write_u8(&w, PURR_CONSENSUS_TRIP);
        purr_write_u32(&w, r->trip);
        return w.size;
    }
    if (!r->welcomed) {
        r->welcomed = true;
        purr_write_u8(&w, 0x80);
        purr_write_u8(&w, 3);
        purr_write_u8(&w, 2);
        purr_write_u8(&w, 0);
        purr_write_u32(&w, 1847);
        purr_write_u32(&w, ROUNDS);
        purr_write_u32(&w, RATE);
        purr_write_u32(&w, 0);
        purr_write_bytes(&w, r->chain, 32);
        purr_write_u32(&w, 0);
        REQUIRE(!w.overflow);
        return w.size;
    }
    if (r->next == ROUNDS) {
        if (r->sealed) return 0;
        r->sealed = true;
        purr_write_u8(&w, 0x83);
        purr_write_bytes(&w, r->chain, 32);
        REQUIRE(!w.overflow);
        return w.size;
    }
    const uint32_t t = r->next;
    const uint32_t due = WARM + (t + 1) * STEP;
    if (r->path >= FAR && r->path_of != t + 1u) {
        r->path_of = t + 1u; // Once a tick
        r->way = far_way(r->path, due);
    }
    const uint32_t back = due + (r->path >= FAR ? r->way : r->path == RETURN_STALL && t % 135 == 80 ? 9700u : 650u);
    if (back > r->last_down) r->last_down = back;
    if (r->now < r->last_down) return 0;
    ++r->next;
    const attempt *a = &r->inputs[t];
    const bool late = !a->length || a->arrival >= due;
    if (late) {
        ++r->missed;
        if (t >= ROUNDS - 600) ++r->tail;
        if (!a->length) ++r->unsent;
    } else {
        r->latency[r->count++] = r->now - a->sampled;
        if (r->path == CHANGE && t >= 900 && t < 1020) {
            r->recovery_sum += r->now - a->sampled;
            ++r->recovery_count;
        }
    }
    purr_write_u8(&w, r->margin ? 0x8a : 0x82);
    if (r->margin) {
        const uint32_t spare = late ? 0 : (due - a->arrival) * 16u / STEP;
        purr_write_u8(&w, late ? UINT8_MAX : spare > 254 ? 254 : (uint8_t)spare);
    }
    const uint32_t prefix = w.size;
    purr_write_varint(&w, t);
    purr_write_u8(&w, t ? 0 : 2);
    if (!t) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
    // A remote miss or a local decoder substitution is not evidence that
    // this client's submission failed to arrive. Inject both separately.
    const bool remote_late = r->path == OTHER && t >= 100 && t < 140;
    const bool malformed = r->path == OTHER && t >= 200 && t < 240;
    purr_write_u8(&w, late | (remote_late << 1));
    if (malformed && !late) {
        purr_write_u8(&w, 1);
        purr_write_u8(&w, UINT8_MAX); // What differs from an input no one keeps that long
    } else if (!late) {
        purr_write_u8(&w, (uint8_t)a->length);
        purr_write_bytes(&w, a->bytes, a->length);
    }
    // Both clients see the same remote changes independent of local lead.
    const Stride remote = {.pace = (int32_t)(t / 8 % 10), .sprint = t % 29 == 0};
    uint8_t bytes[65] = {0}; // Whole: this game's inputs can also be what differs from an earlier one
    REQUIRE(purr_game_api.write_input_delta);
    uint32_t n = purr_game_api.write_input(&remote, bytes + 1, sizeof bytes - 1);
    REQUIRE(n && n <= sizeof bytes - 1);
    if (!remote_late) {
        purr_write_u8(&w, (uint8_t)(n + 1));
        purr_write_bytes(&w, bytes, n + 1);
    }
    purr_write_u8(&w, 0);
    REQUIRE(!w.overflow && w.size <= ROW);
    const uint8_t *row = (uint8_t *)data + prefix;
    memcpy(r->data + r->size, row, w.size - prefix);
    r->size += w.size - prefix;
    purr_sha256 sha;
    purr_sha256_init(&sha);
    purr_sha256_add(&sha, r->chain, 32);
    purr_sha256_add(&sha, row, w.size - prefix);
    purr_sha256_end(&sha, r->chain);
    return w.size;
}

static int compare_latency(const void *x, const void *y)
{
    return (*(const uint32_t *)x > *(const uint32_t *)y) - (*(const uint32_t *)x < *(const uint32_t *)y);
}

static uint32_t link_cost; // trial.cost of the next one

static trial *measure_link(path_kind path, uint32_t lead, uint32_t interval, uint32_t offset, bool margin, uint32_t trip)
{
    trial *r = calloc(1, sizeof *r);
    REQUIRE(r);
    r->trip = trip;
    r->path = path;
    r->margin = margin;
    r->now = offset;
    r->cost = link_cost;
    purr_game costly = purr_game_api, counted = purr_game_api;
    costly.tick = costly_tick;
    counted.tick = counted_tick;
    if (costly.tick_events) costly.tick_events = costly_events, counted.tick_events = counted_events;
    busy = r;
    const purr_game *game = r->cost ? &costly : &purr_game_api;
    purr_session *s = purr_session_create(&(purr_session_desc){.game = game, .sample = capture, .user = r,
                                                               .now_ns = r->cost ? costly_now : NULL});
    REQUIRE(s);
    const purr_transport link = {.self = r, .send = transmit, .receive = deliver, .datagram = PURR_NET_MTU,
                                 .flush = send_held};
    purr_session_join_consensus(s, link, purr_loopback_address(1), NULL, 0);
    REQUIRE(s->client && s->client->consensus);
    s->client->consensus->lead.fixed = lead != 0;
    if (lead) s->client->desc.lead = lead;
    purr_client_status status = {0};
    uint32_t live = 0;
    uint32_t due = r->now;
    for (; r->now < (ROUNDS + 200) * STEP * (r->cost ? 2u : 1u) && r->reports < ROUNDS; r->now = due > r->now ? due : r->now) {
        due = r->now + interval;
        if (r->cost && r->next && r->next < ROUNDS - 60 && r->now >= r->tap_at) {
            r->tapped = true;
            r->taps++;
            r->tap_at = r->now + 24 * STEP;
        }
        if (path == SENDER_STALL && r->now >= 400 * STEP && r->now < 415 * STEP) continue;
        purr_session_update(s, (double)r->now / (RATE * STEP));
        send_held(r);
        status = purr_session_status_of(s).client;
        REQUIRE(status.state == PURR_SESSION_CONNECTED && status.predicted_tick >= status.verified_tick);
        const uint32_t depth = status.predicted_tick - status.verified_tick;
        if (depth > r->peak) r->peak = depth;
        const uint32_t target = 2 * s->client->desc.lead + s->client->consensus->lead.extra;
        REQUIRE(target >= 6 && target <= 52); // 0.4 s of ticks and two more
        r->warned |= status.inputs_late;
        if (s->client->consensus->lead.cooldown && target < r->end_lead) ++r->backoffs;
        r->end_lead = target;
        if (target > r->peak_lead) r->peak_lead = target;
        for (; live < r->next; live++) r->lead_sum += target;
    }
    REQUIRE(r->reports == ROUNDS && r->sealed && status.verified_tick == ROUNDS);
    r->ping = status.ping_ms;
    REQUIRE(r->count + r->missed == ROUNDS && r->sent + r->unsent == ROUNDS);
    uint8_t digest[32];
    purr_sha256_of(r->data, r->size, digest);
    purr_consensus_record archive = {.simulation = game->simulation, .digest = digest, .data = r->data,
        .size = r->size, .players = 2, .seed = 1847, .ticks = ROUNDS};
    void *world = calloc(1, game->world_size);
    uint32_t applied = 0;
    taps_heard = 0;
    tap_down = false;
    REQUIRE(world && purr_consensus_verify(&counted, &archive, world, r->replay, &applied));
    REQUIRE(applied == ROUNDS && !memcmp(r->reported, r->replay, sizeof r->reported));
    free_world(game, world);
    free(world);
    qsort(r->latency, r->count, sizeof *r->latency, compare_latency);
    r->again = status.again_ticks;
    r->run = status.run_ticks;
    const double ms = 1000.0 / (RATE * STEP);
    printf("%uHz%s %s %s missed=%u unsent=%u mean=%.2f max=%.1f end=%.1f p50=%.2f p95=%.2f peak=%u again=%u run=%u ",
        RATE * STEP / interval, offset ? "+1" : "", paths[path], lead == 3 ? "three" : lead == 4 ? "four" : margin ? "margin" : "adaptive",
        r->missed, r->unsent, r->lead_sum * 0.5 / ROUNDS, r->peak_lead * 0.5,
        r->end_lead * 0.5, r->count ? r->latency[(r->count - 1) / 2] * ms : 0.0,
        r->count ? r->latency[(r->count * 95 - 1) / 100] * ms : 0.0,
        r->peak, r->again, r->run);
    if (path == CHANGE) {
        REQUIRE(r->recovery_count);
        printf("recovery=%.2f ", r->recovery_sum * ms / r->recovery_count);
    }
    printf("hashes=");
    purr_sha256_of(r->reported, sizeof r->reported, digest);
    for (size_t i = 0; i < sizeof digest; i++) printf("%02x", (unsigned)digest[i]);
    putchar('\n');
    purr_session_destroy(s);
    return r;
}

static void feedback_cases(void)
{
    // One near deadline or unknown measurement interrupts either streak.
    consensus_lead lead = {.live = 0x8a, .extra = 6, .margin = 254};
    for (uint32_t t = 0; t < 39; t++) REQUIRE(!consensus_adjust(&lead, t));
    lead.margin = UINT8_MAX;
    REQUIRE(!consensus_adjust(&lead, 39));
    lead.margin = 8;
    for (uint32_t t = 40; t < 48; t++) REQUIRE(!consensus_adjust(&lead, t));
    lead.margin = 40;
    for (uint32_t t = 48; t < 59; t++) REQUIRE(!consensus_adjust(&lead, t));
    REQUIRE(consensus_adjust(&lead, 59) == -4);

    lead = (consensus_lead){.live = 0x8a, .extra = 2, .margin = 16};
    for (uint32_t t = 0; t < 47; t++) REQUIRE(!consensus_adjust(&lead, t));
    lead.margin = 0; // A timely input, less than one sixteenth to spare.
    REQUIRE(!consensus_adjust(&lead, 47));
    lead.margin = 19;
    REQUIRE(!consensus_adjust(&lead, 48));
    lead.margin = 254;
    for (uint32_t t = 49; t < 95; t++) REQUIRE(!consensus_adjust(&lead, t));
    REQUIRE(consensus_adjust(&lead, 95) == -1);

    // Reject malformed or changed envelopes before touching live history.
    purr_client *c = calloc(1, sizeof *c);
    REQUIRE(c);
    consensus_client room = {0};
    c->consensus = &room;
    c->welcomed = true;
    const uint8_t tagged[] = {0x8a, 8}, plain[] = {0x82};
    REQUIRE(!consensus_receive(c, tagged, sizeof tagged) && !room.lead.live);
    room.paged = true;
    REQUIRE(!consensus_receive(c, tagged, 1));
    room.lead.live = 0x82;
    REQUIRE(!consensus_receive(c, tagged, sizeof tagged) && room.lead.live == 0x82);
    room.lead.live = 0x8a;
    REQUIRE(!consensus_receive(c, plain, sizeof plain) && room.lead.live == 0x8a);
    free(c);
}

static trial *far_trial(path_kind path, uint32_t ms, uint32_t jitter_ms, uint32_t loss, uint32_t interval, bool told)
{
    far_link.way = ms * RATE * STEP / 2000u;
    far_link.jitter = jitter_ms * RATE * STEP / 1000u;
    far_link.loss = loss;
    far_link.seed = 7u + ms + loss;
    const uint32_t trip = path == LONGER ? 40u : ms;
    trial *r = measure_link(path, 0, interval, 0, true, told ? trip : 0u);
    printf("  link: %u ms, %u ms jitter, %u.%02u%% lost, trip %s: last 10 s missed %u of 600, ping %u%s\n", ms, jitter_ms,
        loss / 100u, loss % 100u, told ? "told" : "found", r->tail, r->ping, r->warned ? ", warned" : "");
    return r;
}

static void far_links(void)
{
    // Every round trip up to 400 ms plays, whether or not the adapter measured it, and what it measured saves the
    // seconds of late inputs that finding it takes.
    for (uint32_t frame = STEP / 2; frame <= STEP; frame *= 2)
        for (uint32_t ms = 20; ms <= 400; ms += ms < 200 ? 20 : 50) {
            trial *told = far_trial(FAR, ms, 0, 0, frame, true), *found = far_trial(FAR, ms, 0, 0, frame, false);
            // Where the round trip is a whole number of frames, half a tick less is a frame less: each time the clock
            // tries it a round trip's inputs are late, and it waits twice as long before the next.
            const uint32_t trip = ms * RATE / 1000;
            REQUIRE(told->missed <= trip + 150 && told->tail <= 2 * trip + 2);
            REQUIRE(found->missed <= 400 && found->tail <= 2 * trip + 2);
            REQUIRE(!told->warned && told->ping + 1u >= ms && told->ping <= ms + 40u);
            free(told);
            free(found);
        }
    // The link changes in the match: a player's ping goes from 40 ms to this, or back. The clock runs on from when it was
    // set, so only the way up moves what it needs: half of the change.
    for (uint32_t ms = 100; ms <= 400; ms += 100) {
        trial *longer = far_trial(LONGER, ms, 0, 0, STEP, true), *shorter = far_trial(SHORTER, ms, 0, 0, STEP, true);
        REQUIRE(longer->missed <= 420 && longer->tail <= 3 * ms * RATE / 1000 && !longer->warned);
        REQUIRE(shorter->missed <= ms * RATE / 1000 + 150 && shorter->end_lead <= ms * RATE / 1000 + 9);
        free(longer);
        free(shorter);
    }
    // Uneven links, and ones that lose messages. A lost one holds the stream for a round trip and 50 ms whatever the
    // lead, so what comes late goes by how many are lost.
    const struct { uint32_t ms, jitter, loss; } rough[] = {
        {40, 10, 0}, {40, 30, 0}, {120, 30, 0}, {200, 30, 0}, {300, 60, 0},
        {40, 5, 50}, {40, 5, 200}, {120, 10, 50}, {120, 10, 200}, {200, 10, 50}, {200, 10, 200}, {300, 20, 100},
    };
    for (uint32_t i = 0; i < sizeof rough / sizeof *rough; i++) {
        trial *t = far_trial(FAR, rough[i].ms, rough[i].jitter, rough[i].loss, STEP, true);
        // The old ceiling lost every input of all but the 40 ms ones
        REQUIRE(t->missed <= ROUNDS / 3 && !t->warned);
        free(t);
    }
}

// A machine whose ticks take so long that it runs several in a frame. Its inputs go before those ticks, or they'd be late
// by what the ticks take, and a tap goes into the first input that can still be in time.
static void slow_machines(void)
{
    const struct { uint32_t cost, ms, missed; } slow[] = {
        {400, 20, 100}, {400, 160, 160}, {500, 60, 200}, {500, 160, 200}, {600, 60, 500},
        {700, 160, 900}, {900, 60, 1300}, {900, 160, 1300}, {1100, 60, 1300},
    };
    for (uint32_t i = 0; i < sizeof slow / sizeof *slow; i++) {
        link_cost = slow[i].cost;
        trial *t = far_trial(FAR, slow[i].ms, 0, 0, STEP, true);
        link_cost = 0;
        printf("  a tick takes %u thousandths of its time: %u of %u taps heard\n", t->cost, taps_heard, t->taps);
        REQUIRE(t->taps > 50 && taps_heard + 2u >= t->taps && t->missed <= slow[i].missed);
        free(t);
    }
}

int main(int argc, char **argv)
{
    if (argc != 3 || strcmp(argv[1], "--frames") || strcmp(argv[2], "1800")) return 2;
    feedback_cases();
    // At 30 Hz both alignments with a 60 Hz relay are common. Only one
    // of them puts every second input past the deadline on the clean link.
    const struct { uint32_t interval, offset; } frames[] = {
        {STEP / 2, 0}, {STEP, 0}, {STEP * 2, 0}, {STEP * 2, STEP},
    };
    far_links();
    slow_machines();
    for (size_t i = 0; i < sizeof frames / sizeof *frames; i++) {
        const uint32_t interval = frames[i].interval, offset = frames[i].offset;
        const bool late_phase = interval == STEP * 2 && !offset;
        for (path_kind p = CLEAN; p <= OVERLOAD; p++) {
            trial *base = measure_link(p, 3, interval, offset, false, 0);
            trial *four = measure_link(p, 4, interval, offset, false, 0);
            trial *adaptive = measure_link(p, 0, interval, offset, false, 0);
            trial *timed = measure_link(p, 0, interval, offset, true, 0);
            REQUIRE(base->peak_lead == 6 && four->peak_lead == 8);
            // The late-bit probe can still be waiting at the end of a
            // burst run. The margin clock must have recovered in all cases.
            const uint32_t rest = late_phase ? 8u : 6u;
            if (p == OVERLOAD) REQUIRE(timed->end_lead <= rest + 1u); // The last half tick is still on its way back
            else REQUIRE(timed->end_lead == rest);
            if (p != BURST && p != OVERLOAD) REQUIRE(adaptive->end_lead == timed->end_lead);
            if (p == BURST && !offset) {
                REQUIRE(adaptive->missed < base->missed);
            } else if (p == OVERLOAD) {
                REQUIRE(adaptive->peak_lead == 52 && adaptive->missed >= 590 && adaptive->warned && timed->warned);
                REQUIRE(adaptive->backoffs && timed->lead_sum < 16 * ROUNDS);
            } else if (p == CHANGE) {
                REQUIRE(!adaptive->backoffs);
                REQUIRE(adaptive->missed * 5 < base->missed && adaptive->missed < four->missed);
                REQUIRE(adaptive->peak_lead >= 12);
            } else if (p == SPARSE && !offset) {
                REQUIRE(adaptive->missed * 2 < base->missed);
                if (!late_phase) REQUIRE(adaptive->again < four->again);
            } else if (late_phase) {
                REQUIRE(base->missed > ROUNDS / 3 && adaptive->missed < ROUNDS / 20);
                REQUIRE(adaptive->peak_lead == 8);
            } else {
                REQUIRE(adaptive->peak_lead == 6 && adaptive->missed == base->missed);
                REQUIRE(adaptive->unsent == base->unsent && adaptive->sent == base->sent);
                REQUIRE(adaptive->run == base->run && adaptive->again == base->again);
                REQUIRE(!memcmp(adaptive->latency, base->latency, sizeof base->latency));
                REQUIRE(!memcmp(adaptive->reported, base->reported, sizeof base->reported));
            }
            // A hint cannot cause extra lead on its own. For a healthy
            // path even the input schedule and the resulting hashes match.
            REQUIRE(timed->missed <= adaptive->missed);
            if (adaptive->peak_lead == 6) {
                REQUIRE(timed->peak_lead == 6 && timed->again == base->again && timed->run == base->run);
                REQUIRE(!memcmp(timed->latency, base->latency, sizeof base->latency));
                REQUIRE(!memcmp(timed->reported, base->reported, sizeof base->reported));
            } else if (p == CHANGE) {
                REQUIRE(timed->missed < adaptive->missed && timed->again < adaptive->again);
                REQUIRE(timed->recovery_count >= adaptive->recovery_count);
                REQUIRE((uint64_t)timed->recovery_sum * adaptive->recovery_count <
                        (uint64_t)adaptive->recovery_sum * timed->recovery_count);
            } else if (p == OVERLOAD) {
                REQUIRE(timed->backoffs && timed->peak_lead == 52);
            } else if (p == SPARSE || p == BURST) {
                REQUIRE(timed->missed < adaptive->missed);
                if (p == BURST) REQUIRE(timed->again < adaptive->again);
            }
            if (p == SENDER_STALL) REQUIRE(adaptive->unsent > 0);
            else REQUIRE(adaptive->unsent == 0);
            free(base);
            free(four);
            free(adaptive);
            free(timed);
        }
    }
    return 0;
}
