#include "session_fixture.h"

#include "prediction.h"
#include "client.h"
#include "delivery.h"
#include "oracle.h"
#include "presentation.h"
#include "trace.h"
#include "transcript.h"

enum { LOCAL_SLOT = 1, LEAD = 3, MAX_DEPTH = CR_DELIVERY_DELAY + LEAD };
_Static_assert(CR_INLINE_LIMIT == PURR_COMMAND_BYTES && CR_PART == CHUNK, "Match the protocol's command layout");

struct cr_prediction {
    purr_game game;
    purr_client *client;
    cr_delivery *link;
    cr_presentation *presentation;
    uint32_t seed, slot, start, samples, peak;
    bool bad_sample, batched, interpolating;
    cr_cursor cursor;
    cr_payload held[CR_PLAYERS];
    uint32_t accepted[CR_PLAYERS];
    uint64_t hashes[MAX_DEPTH + 1]; // Newly settled endpoints, drained after each play().
};

static void sample_stride(void *user, uint32_t tick, void *input)
{
    cr_prediction *p = user;
    if (tick != p->samples++ || tick >= CR_TICKS) p->bad_sample = true;
    cr_sample(p->seed, p->slot, tick, input);
}

void cr_prediction_destroy(cr_prediction *p)
{
    if (!p) return;
    purr_client_destroy(p->client);
    if (p->link) cr_presentation_destroy(p->presentation); // Live peers keep theirs across sessions.
    cr_delivery_destroy(p->link);
    free(p);
}

// Handlers run before the harness gets a chance to compare a hash, collect a peer
// report or replay a result. Only the local session's accepted prefix matters here.
static bool present(cr_prediction *p, uint32_t before)
{
    purr_client *c = p->client;
    const uint32_t count = c->verified - before;
    if (count > MAX_DEPTH + 1u) return false;
    const purr_world *applied[MAX_DEPTH + 1];
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t tick = before + i + 1u;
        // Extending prediction may recycle endpoints older than the verified
        // display pair, including when the ring grows. Check their event rows.
        applied[i] = world_at(c, tick);
        if ((uint32_t)applied[i]->Time.tick != tick) {
            if (p->link || tick + 1u >= (uint32_t)c->verified_view) return false;
            applied[i] = NULL;
        }
    }
    const purr_view_worlds view = purr_client_view(c);
    if (count > 1) p->batched = true;
    if (view.verified_tick < c->verified) p->interpolating = true;
    if (!cr_present_client(p->presentation, view, applied, count, c->verified)) return false;
    purr_client_mark_presented(c);
    return true;
}

static bool open_session(cr_prediction *p, uint32_t lead, const purr_world *world)
{
    p->samples = p->start = (uint32_t)world->Time.tick;
    if (p->start >= CR_TICKS) return false;
    if (lead > CR_TICKS - p->start) lead = CR_TICKS - p->start;
    cr_session_game(&p->game);
    p->client = purr_client_create(&(purr_client_desc){
        .game = &p->game, .sample = sample_stride, .user = p, .lead = lead,
        .events = cr_presentation_events(p->presentation)}, 0.0);
    return p->client && cr_begin_play(p->client, p->slot, world) &&
           p->client->guess == CR_HOLD_TICKS && present(p, p->start);
}

cr_prediction *cr_prediction_create(uint32_t seed)
{
    cr_prediction *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->seed = seed;
    p->slot = LOCAL_SLOT;
    p->link = cr_delivery_create(seed);
    if (p->link) p->presentation = cr_presentation_create(p->slot);
    purr_world world = {0};
    const bool ready = p->presentation && cr_start(&world, seed) && open_session(p, LEAD, &world);
    purr_world_free(&world);
    if (!ready) {
        cr_prediction_destroy(p);
        return NULL;
    }
    return p;
}

bool cr_prediction_publish(cr_prediction *p, uint32_t tick, const cr_attachment *attachment)
{
    return cr_delivery_publish(p->link, tick, attachment);
}

// Use the session's actual download assembly. Only transport headers are omitted.
static bool receive_part(void *user, const cr_upload *part)
{
    cr_prediction *p = user;
    uint8_t bytes[PURR_NET_MTU];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_varint(&w, part->number);
    purr_write_varint(&w, part->size);
    purr_write_varint(&w, part->index);
    purr_write_u16(&w, (uint16_t)part->length);
    purr_write_bytes(&w, part->data, part->length);
    if (w.overflow) return false;
    purr_reader r = {bytes, w.size, 0, false};
    on_download(p->client, &r);
    return !r.failed && r.at == r.size;
}

// Transcode only on the receiving client. Both transports use the same checked
// frame, command sequence and full-input path into the session's rollback loop.
static cr_receipt queue_closed(cr_prediction *p, cr_frame f)
{
    purr_client *c = p->client;
    if (f.tick >= CR_TICKS || f.tick - c->verified >= c->w.history) return CR_INVALID;
    pending_frame *pending = &c->frames[f.tick % c->w.history];
    if (pending->data) return CR_INVALID;
    // Nothing, including the transport cursor, advances past an incomplete command.
    // Validate the entire attachment before deciding whether its game payload is legal.
    for (uint32_t i = 0; i < f.command_count; i++) {
        cr_attachment *a = &f.commands[i].attachment;
        if (!a->size) continue;
        download *d = download_by_number(c, a->number);
        if (!d || !download_whole(d)) return CR_WAIT;
        a->data = d->data;
        if (d->size != a->size || !cr_intact(a)) {
            free_download(d);
            return p->link && cr_delivery_retry(p->link, a->number) ? CR_WAIT : CR_INVALID;
        }
    }
    for (uint32_t i = 0; i < f.event_count; i++) p->held[f.events[i].player].size = 0;
    uint32_t changed = 0;
    for (uint32_t i = 0; i < CR_PLAYERS; i++) {
        const cr_payload *value = &f.inputs[i];
        if (!value->size) continue;
        purr_input input;
        if (!cr_input(value, &input)) {
            f.late |= 1u << i;
            continue;
        }
        if (p->held[i].size == value->size && !memcmp(p->held[i].data, value->data, value->size)) continue;
        changed |= 1u << i;
        p->held[i] = *value;
    }
    uint32_t commands = 0;
    for (uint32_t i = 0; i < f.command_count; i++) {
        cr_command cmd = f.commands[i];
        if (!cr_command_valid(&cmd)) continue;
        cmd.sequence = ++p->accepted[cmd.player];
        f.commands[commands++] = cmd;
    }
    uint8_t packed[CR_FRAME_BYTES + 16];
    purr_writer w = {packed, sizeof packed, 0, false, false};
    purr_write_u64(&w, 0); // Space reserved in legacy frames. No hash received or synthesized.
    purr_write_u8(&w, (f.event_count ? FRAME_EVENTS : 0) | (changed ? FRAME_INPUTS : 0) |
                      (f.late ? FRAME_LATE : 0) | (commands ? FRAME_COMMANDS : 0));
    if (f.event_count) purr_write_varint(&w, f.event_count);
    for (uint32_t i = 0; i < f.event_count; i++) {
        purr_write_u8(&w, f.events[i].kind == CR_JOIN ? EVENT_JOIN : EVENT_LEAVE);
        purr_write_varint(&w, f.events[i].player);
    }
    if (changed) purr_write_varint(&w, changed);
    if (f.late) purr_write_varint(&w, f.late);
    for (uint32_t i = 0; i < CR_PLAYERS; i++) {
        if (!(changed & (1u << i))) continue;
        purr_write_varint(&w, f.inputs[i].size);
        purr_write_bytes(&w, f.inputs[i].data, f.inputs[i].size);
    }
    if (commands) purr_write_varint(&w, commands);
    for (uint32_t i = 0; i < commands; i++) {
        const cr_command *cmd = &f.commands[i];
        purr_write_varint(&w, cmd->player);
        purr_write_varint(&w, cmd->sequence);
        purr_write_varint(&w, cr_size(cmd));
        if (cmd->attachment.size) purr_write_varint(&w, cmd->attachment.number);
        else purr_write_bytes(&w, cmd->payload.data, cmd->payload.size);
    }
    return cr_queue_pending(c, f.tick, &w, &p->hashes[f.tick % (MAX_DEPTH + 1u)]) ? CR_ACCEPTED : CR_INVALID;
}

static cr_receipt receive_closed(void *user, const uint8_t *bytes, uint32_t size)
{
    cr_prediction *p = user;
    cr_cursor cursor = p->cursor;
    purr_reader r = {bytes, size, 0, false};
    cr_frame f;
    if (!cr_read_live(&r, &cursor, &f) || r.at != size) return CR_INVALID;
    const cr_receipt result = queue_closed(p, f);
    if (result == CR_ACCEPTED) p->cursor = cursor;
    return result;
}

cr_progress cr_progress_of(const cr_prediction *p)
{
    const purr_client_status s = purr_client_status_of(p->client);
    const cr_delivery_stats d = p->link ? cr_delivery_status(p->link) : (cr_delivery_stats){0};
    return (cr_progress){s.verified_tick, s.again_ticks, p->peak, s.late_ticks,
                         s.verified_tick - p->start - (s.run_ticks - s.ahead_ticks),
                         d.published, d.waiting, d.retries, d.part_bytes};
}

uint64_t cr_settled_hash(const cr_prediction *p, uint32_t tick) { return p->hashes[tick % (MAX_DEPTH + 1u)]; }

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "prediction at %u: %s\n", now, #expr); return false; \
} } while (0)

static bool advance(cr_prediction *p, uint32_t now, double time)
{
    purr_client *c = p->client;
    const uint32_t before = c->verified;
    // Same presentation clock as update_client, with no transport or adaptive pacing.
    c->verified_view += (time - c->now) * c->tick_rate;
    if (c->verified_view > c->verified) c->verified_view = c->verified;
    c->now = time;
    play(c);
    CHECK(!c->need_snapshot && !c->resyncs && !c->repair_tick && !c->stale_pending && !p->bad_sample);
    CHECK(c->verified <= c->heard_tick && c->verified <= c->ahead && p->samples == c->ahead);
    CHECK(present(p, before));
    // At attach time the locally rebuilt base has no live report.
    CHECK(c->verified == p->start ||
          purr_world_hash(purr_client_verified_world(c)) == cr_settled_hash(p, c->verified - 1u));
    const uint32_t depth = c->ahead - c->verified;
    Stride samples[CR_RATE];
    CHECK(depth <= CR_RATE);
    if (depth > p->peak) p->peak = depth;
    for (uint32_t i = 0; i < depth; i++) cr_sample(p->seed, p->slot, c->verified + i, &samples[i]);
    CHECK(cr_oracle(purr_client_verified_world(c), purr_client_world(c), p->slot, samples, depth));
    return true;
}

_Static_assert(CR_LIVE_BATCH <= CATCH_UP_TICKS && CR_LIVE_BATCH <= MAX_DEPTH + 1 &&
               CR_LIVE_BATCH <= CR_SEND_LEAD + CR_SAMPLE_MARGIN, "One batch must fit a play update and its reports");

cr_prediction *cr_predict_live(uint32_t seed, uint32_t slot, const purr_world *base,
                               const purr_input *neutral, cr_presentation *view)
{
    if (slot >= CR_PLAYERS || !view || !cr_neutral(base, neutral) || !cr_present_attach(view, base)) return NULL;
    cr_prediction *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->seed = seed;
    p->slot = slot;
    p->presentation = view;
    for (int32_t i = 0; i < CR_PLAYERS; i++)
        p->accepted[i] = purr_game_api.command_sequence(base, purr_player_from_index(i), 0);
    // Five ticks of send lead plus the trace's two ticks of early input and the current sample.
    if (!open_session(p, CR_SEND_LEAD + CR_SAMPLE_MARGIN, base)) {
        cr_prediction_destroy(p);
        return NULL;
    }
    p->peak = p->client->ahead - p->start;
    return p;
}

uint32_t cr_sampled(const cr_prediction *p) { return p->client->sampled; }
const purr_world *cr_verified(const cr_prediction *p) { return purr_client_verified_world(p->client); }

bool cr_sampled_input(const cr_prediction *p, uint32_t tick, cr_payload *input)
{
    const uint8_t *bytes = own_input(p->client, tick, &input->size);
    if (!bytes || input->size > sizeof input->data) return false;
    memcpy(input->data, bytes, input->size);
    return true;
}

bool cr_predict_queue(cr_prediction *p, const cr_frame *closed)
{
    purr_client *c = p->client;
    if (closed->tick != c->heard_tick || closed->tick >= c->ahead ||
        closed->tick - c->verified >= CR_LIVE_BATCH || closed->command_count > CR_COMMANDS) return false;
    // Protocol 1 sends each attachment with the record. Feed the verified
    // bytes through the same download storage as separately delivered parts.
    for (uint32_t i = 0; i < closed->command_count; i++) {
        const cr_attachment *a = &closed->commands[i].attachment;
        if (!a->size) continue;
        if (!a->data || a->size > CR_LARGE_BYTES) return false;
        for (uint32_t at = 0; at < a->size; at += CR_PART) {
            uint32_t n = a->size - at;
            if (!receive_part(p, &(cr_upload){a->number, a->size, at / CR_PART,
                                              n < CR_PART ? n : CR_PART, a->data + at})) return false;
        }
    }
    return queue_closed(p, *closed) == CR_ACCEPTED;
}

bool cr_predict_update(cr_prediction *p, uint32_t now, uint32_t lead)
{
    purr_client *c = p->client;
    CHECK(lead >= CR_MIN_LEAD && lead <= CR_MAX_LEAD);
    // The session clock starts at the initial lead. Move its target forward
    // to sample earlier or let the clock catch up without resampling a tick.
    if (now < c->heard_tick) now = c->heard_tick;
    uint32_t target = now >= CR_TICKS ? CR_TICKS : now + lead + CR_SAMPLE_MARGIN;
    if (target > CR_TICKS) target = CR_TICKS;
    if (target < c->sampled) target = c->sampled;
    double time = (double)(target - (p->start + c->desc.lead)) / CR_RATE;
    // play() limits new samples per call. After a clock jump, the next poll
    // can still make progress at the same time until the window fills.
    if (c->verified == c->heard_tick && time <= c->now &&
        (c->sampled >= target || c->sampled - c->verified >= c->w.prediction)) return true;
    if (time <= c->now) time = c->now + 1e-6;
    CHECK(advance(p, now, time) && c->verified == c->heard_tick);
    if (c->verified == CR_TICKS) {
        c->verified_view = CR_TICKS;
        CHECK(c->ahead == CR_TICKS && present(p, CR_TICKS));
    }
    return true;
}

// An idle poll immediately after catch-up has no prior live hash. Even a
// longer outage may consume only the session's prediction window. Releasing
// a full burst must report all endpoints and leave the old effects silent.
static bool live_gap(cr_prediction *p, purr_world *reference)
{
    const uint32_t first = p->start;
    uint32_t now = first;
    const uint64_t base = purr_world_hash(reference);
    now += 30;
    CHECK(cr_predict_update(p, now, CR_SEND_LEAD) && cr_predict_update(p, now, CR_SEND_LEAD));
    CHECK(cr_sampled(p) == now + CR_SEND_LEAD + CR_SAMPLE_MARGIN);
    for (uint32_t gap = 31; gap <= CR_RATE + 2; gap++) {
        now = first + gap;
        CHECK(cr_predict_update(p, now, CR_SEND_LEAD));
        CHECK(purr_world_hash(cr_verified(p)) == base && cr_progress_of(p).settled == first);
    }
    CHECK(cr_sampled(p) == first + CR_RATE && cr_progress_of(p).peak == CR_RATE);
    cr_frame f = {.tick = first, .active = 1, .late = 1};
    uint64_t hashes[CR_LIVE_BATCH];
    for (uint32_t i = 0; i < CR_LIVE_BATCH; i++, f.tick++) {
        CHECK(cr_predict_queue(p, &f) && !cr_predict_queue(p, &f));
        CHECK(cr_apply(reference, &f, NULL, &hashes[i]));
    }
    CHECK(!cr_predict_queue(p, &f) && purr_world_hash(cr_verified(p)) == base);
    CHECK(cr_predict_update(p, now, CR_SEND_LEAD) && cr_progress_of(p).settled == f.tick);
    CHECK(cr_progress_of(p).replayed && !cr_progress_of(p).reused);
    for (uint32_t i = 0; i < CR_LIVE_BATCH; i++) CHECK(cr_settled_hash(p, first + i) == hashes[i]);
    CHECK(cr_predict_queue(p, &f) && cr_predict_update(p, now, CR_SEND_LEAD));
    return true;
}

// Shrinking the target must neither resample nor consume an unpredicted
// frame. Alternate small and full bursts and compare through the final cap.
static bool live_changes(cr_prediction *p, purr_world *reference)
{
    uint32_t now = 0, batches = 0;
    bool short_batch = false;
    while (now < CR_TICKS) {
        const uint32_t first = now, sampled = cr_sampled(p);
        CHECK(sampled > first && sampled <= CR_TICKS);
        uint64_t hashes[CR_LIVE_BATCH];
        for (; now < sampled && now - first < CR_LIVE_BATCH; now++) {
            cr_frame f = {.tick = now, .active = 1, .event_count = !now, .events = {{CR_JOIN, 0}}};
            CHECK(cr_sampled_input(p, now, &f.inputs[0]));
            if (now % 7 == 1) { f.inputs[0].size = 0; f.late = 1; }
            CHECK(cr_apply(reference, &f, NULL, &hashes[now - first]) && cr_predict_queue(p, &f));
        }
        if (now < CR_TICKS && now - first < CR_LIVE_BATCH) {
            CHECK(now == sampled && !cr_predict_queue(p, &(cr_frame){.tick = now}));
            short_batch = true;
        }
        const uint32_t lead = ++batches % 4 ? CR_MIN_LEAD : CR_MAX_LEAD;
        CHECK(cr_predict_update(p, now, lead) && cr_progress_of(p).settled == now);
        for (uint32_t i = first; i < now; i++) CHECK(cr_settled_hash(p, i) == hashes[i - first]);
        const uint32_t end = cr_sampled(p);
        CHECK(end >= sampled && end <= CR_TICKS);
        CHECK(cr_predict_update(p, now, CR_MIN_LEAD) && cr_sampled(p) == end);
    }
    CHECK(short_batch && cr_sampled(p) == CR_TICKS && cr_progress_of(p).replayed);
    return true;
}

static bool live_cases(bool gap)
{
    purr_world world = {0};
    cr_presentation *view = cr_presentation_create(0);
    cr_prediction *p = NULL;
    bool ok = false;
    if (!view || !cr_start(&world, 1)) goto done;
    const purr_input neutral = world.inputs[PURR_SERVER_INPUT];
    // Tick 43 has a second presentation event which must not fire on attach.
    for (uint32_t t = 0; gap && t < 48; t++) {
        cr_frame f = {.tick = t, .active = 1, .late = 1, .event_count = !t, .events = {{CR_JOIN, 0}}};
        uint64_t hash;
        if (!cr_apply(&world, &f, NULL, &hash)) goto done;
    }
    world.previous_inputs[PURR_SERVER_INPUT].sprint = true;
    p = cr_predict_live(1, 0, &world, &neutral, view);
    if (p) goto done;
    world.previous_inputs[PURR_SERVER_INPUT] = neutral;
    p = cr_predict_live(1, 0, &world, &neutral, view);
    ok = p && (gap ? live_gap(p, &world) : live_changes(p, &world));
done:
    cr_prediction_destroy(p);
    cr_presentation_destroy(view);
    purr_world_free(&world);
    return ok;
}

bool cr_prediction_step(cr_prediction *p, uint32_t now, const uint8_t *bytes, uint32_t size)
{
    purr_client *c = p->client;
    if (now < CR_TICKS) CHECK(cr_delivery_post(p->link, now, bytes, size));
    else CHECK(!bytes && !size);
    CHECK(cr_delivery_parts(p->link, now, receive_part, p));
    CHECK(cr_delivery_drain(p->link, now, receive_closed, p));
    // Drain the last envelopes without sampling past the end of the race.
    const uint32_t last = CR_TICKS - LEAD;
    const double time = (now <= last ? (double)now : last + (double)(now - last) / (CR_DELIVERY_DELAY + LEAD)) / CR_RATE;
    CHECK(advance(p, now, time));
    CHECK(c->verified <= p->cursor.next && c->ahead == (now <= last ? now + LEAD : CR_TICKS));
    const uint32_t depth = c->ahead - c->verified;
    CHECK(depth <= MAX_DEPTH);
    if (now + 1u == CR_TICKS + CR_DELIVERY_DELAY) {
        const cr_delivery_stats d = cr_delivery_status(p->link);
        CHECK(d.delivered == CR_TICKS && c->verified == CR_TICKS && !depth);
        CHECK(d.lost && d.repaired == d.lost && d.duplicates && d.reordered && d.max_lag == CR_DELIVERY_DELAY);
        CHECK(p->peak > CR_HOLD_TICKS && c->again && c->late && cr_progress_of(p).reused);
        CHECK(p->batched && p->interpolating);
        // Let the display catch up to the final score without simulating another tick.
        // The finish effect already fired and must stay silent on this last frame.
        c->verified_view = c->verified;
        CHECK(present(p, CR_TICKS) && purr_client_view(c).verified_tick == CR_TICKS);
    }
    return true;
}

// Two samples with the same stride. The first has a join and needs a simulation tick.
// The second can reuse a predicted snapshot. Both paths must reject a wrong server hash
// when the local reporting destination is absent, even in this test build.
static bool control(cr_prediction *p, uint32_t fail_at, const cr_payload *boost, const cr_attachment *bad_body)
{
    purr_client *c = p->client;
    const uint32_t slot = LOCAL_SLOT;
    uint8_t bytes[CR_FRAME_BYTES];
    for (uint32_t now = 0; now <= fail_at && now < 2; now++) {
        cr_frame f = {.tick = now, .active = 1u << slot, .event_count = !now, .events = {{CR_JOIN, slot}}};
        Stride stride;
        cr_sample(p->seed, slot, now, &stride);
        // The last accepted pace must be distinguishable from the local prediction (4).
        if (boost && !now) stride.pace = 7;
        cr_payload *sample = &f.inputs[slot];
        sample->size = p->game.write_input(&stride, sample->data, CR_BYTES);
        if (boost) {
            const cr_payload bad = {1, {0xff}};
            if (now) *sample = bad; // Must hold the first stride.
            f.command_count = 1;
            f.commands[0] = (cr_command){.player = slot, .sequence = now + 1u, .payload = now ? *boost : bad};
            if (!now && bad_body)
                f.commands[0] = (cr_command){.player = slot, .sequence = 1, .attachment = *bad_body};
        }
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        CHECK(cr_write_live(&w, &f));
        CHECK(receive_closed(p, bytes, w.size - 1u) == CR_INVALID && p->cursor.next == now);
        if (!now && bad_body) {
            const cr_attachment *a = bad_body;
            CHECK(a->size == CR_INLINE_LIMIT + 1);
            CHECK(receive_part(p, &(cr_upload){a->number, a->size, 0, CR_PART, a->data}));
            CHECK(receive_closed(p, bytes, w.size) == CR_WAIT && !p->cursor.next && !p->cursor.download);
            CHECK(receive_part(p, &(cr_upload){a->number, a->size, 1, a->size - CR_PART, a->data + CR_PART}));
        }
        CHECK(receive_closed(p, bytes, w.size) == CR_ACCEPTED);
        CHECK(receive_closed(p, bytes, w.size) == CR_INVALID && p->cursor.next == now + 1u);
        CHECK(c->verified == now && present(p, now)); // Complete and queued, still unapplied.
        pending_frame *pending = &c->frames[now];
        if (now == fail_at) {
            CHECK(as_predicted(c, pending) == (now == 1));
            pending->report = NULL;
        }
        c->now = (double)now / CR_RATE;
        play(c);
        CHECK(present(p, now));
        if (now == fail_at) {
            CHECK(c->need_snapshot == WORLD_DIFFERS && c->verified == now);
            return true;
        }
        CHECK(!c->need_snapshot && c->verified == now + 1u);
        const purr_world *world = purr_client_verified_world(c);
        CHECK(cr_settled_hash(p, now) == purr_world_hash(world));
        CHECK(world->inputs[slot].pace == (boost ? 7 : stride.pace));
        if (boost) {
            CHECK(world->Race.boosts == (int32_t)now && p->cursor.sequence[slot] == now + 1u);
            CHECK(p->game.command_sequence(world, purr_player_from_index(slot), 0) == now);
        }
    }
    return true;
}

static bool run_control(uint32_t fail_at, const cr_payload *boost, const cr_attachment *bad)
{
    cr_prediction *p = cr_prediction_create(1);
    const bool ok = p && control(p, fail_at, boost, bad);
    cr_prediction_destroy(p);
    return ok;
}

// The link corrupts the first attempt. Also damage the single allowed replacement.
static bool damage_retry(void *user, const cr_upload *part)
{
    cr_prediction *p = user;
    if (part->index || !cr_delivery_status(p->link).retries) return receive_part(user, part);
    uint8_t bytes[CR_PART];
    memcpy(bytes, part->data, part->length);
    bytes[0] ^= 1u;
    cr_upload damaged = *part;
    damaged.data = bytes;
    return receive_part(user, &damaged);
}

static bool unavailable(cr_prediction *p, bool damaged)
{
    uint32_t now = 0;
    uint8_t body[CR_INLINE_LIMIT + 1] = {0}, bytes[CR_FRAME_BYTES];
    cr_attachment a = {.number = 1, .size = sizeof body, .data = body};
    purr_sha256_of(body, sizeof body, a.digest);
    if (damaged) CHECK(cr_prediction_publish(p, 0, &a));
    for (; now <= CR_DELIVERY_DELAY; now++) {
        cr_frame f = {.tick = now, .event_count = !now, .events = {{CR_JOIN, 0}}, .active = 1, .late = 1,
                      .command_count = !now, .commands = {{.sequence = 1, .attachment = a}}};
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        CHECK(cr_write_live(&w, &f) && cr_delivery_post(p->link, now, bytes, w.size));
        CHECK(cr_delivery_parts(p->link, now, damage_retry, p));
        const bool ok = cr_delivery_drain(p->link, now, receive_closed, p);
        CHECK(!p->cursor.next && !p->cursor.download && !p->client->frames[0].data);
        CHECK(present(p, 0));
        if (!ok) {
            const cr_delivery_stats s = cr_delivery_status(p->link);
            CHECK(!s.delivered && s.waiting);
            if (damaged) CHECK(s.retries == 1 && now < CR_DELIVERY_DELAY && !cr_delivery_retry(p->link, 1));
            else CHECK(!s.retries && now == CR_DELIVERY_DELAY);
            return true;
        }
    }
    return false;
}

bool cr_prediction_cases(void)
{
    if (!cr_lead_cases() || !live_cases(true) || !live_cases(false)) return false;
    for (uint32_t i = 0; i < 2; i++) {
        cr_prediction *p = cr_prediction_create(1);
        const bool ok = p && unavailable(p, i != 0);
        cr_prediction_destroy(p);
        if (!ok || !run_control(i, NULL, NULL)) return false;
    }
    return true;
}

bool cr_prediction_bad_payloads(const cr_payload *boost, const cr_attachment *bad)
{
    return run_control(UINT32_MAX, boost, bad);
}
