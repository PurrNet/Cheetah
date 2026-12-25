// Protocol 1 client shared by the native and WebAssembly trials.
#include "local_peer.h"
#include "client.h"
#include "prediction.h"
#include "trace.h"
#include "transcript.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { INPUT_PACKET = 0x10, COMMAND_PACKET, UPLOAD_PACKET, HASH_PACKET,
       WELCOME = 0x80, HISTORY, LIVE, FINISH, DEPART = 260 };

struct peer {
    uint32_t slot, players, seed;
    cr_arrival *trace;
    uint32_t arrivals, sent;
    bool reconnect, absent, impair, left;
    cr_script script;
    uint32_t end_attempts;
    const cr_arrival *held[CR_RATE];
    uint32_t holding;
    uint32_t delayed, dropped, bytes_sent, bytes_received, unread;
    cr_send *send;
    void *context;
    cr_timing timing;
    uint32_t hello_size;
    bool admitted, returning, received, finished;
    purr_local local;
    purr_views views;
    purr_event_log events;
    cr_presentation *view;
    cr_prediction *session;
    uint32_t peak, replayed, reused, independent, queued, batch;
    double epoch, now;
    uint8_t prefix[32], seal[32];
    // Rebuilt from the beginning on a new connection. Local handlers stay alive.
    purr_world world;
    purr_input neutral;
    cr_cursor cursor;
    purr_sha256 digest;
    uint64_t hash;
    uint32_t history, commands, late;
};

static bool send_packet(peer *p, const void *data, size_t size)
{
    if (!p->send(p->context, data, size)) return false;
    p->bytes_sent += (uint32_t)size;
    return true;
}

static bool send_sample(peer *p, const cr_arrival *a)
{
    uint8_t bytes[5 + CR_BYTES];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, INPUT_PACKET);
    purr_write_u32(&w, a->tick);
    purr_write_bytes(&w, a->payload.data, a->payload.size);
    if (w.overflow || !send_packet(p, bytes, w.size)) return false;
    if (a->tick < p->cursor.next) p->delayed++;
    if (p->session) cr_timing_send(&p->timing, a->tick);
    return true;
}

// The settled peer sends on receipt. The predicting peer sends on its own
// clock, using the session's actual input bytes even during a downlink stall.
static bool send_due(peer *p)
{
    uint32_t due = p->cursor.next + CR_SEND_LEAD;
    if (p->session) {
        const uint32_t sampled = cr_sampled(p->session);
        // The trace can send tick t two ticks early. Wait until it was sampled.
        due = sampled == CR_TICKS ? CR_TICKS : sampled - CR_SAMPLE_MARGIN;
    }
    if (p->holding && p->cursor.next >= CR_RELEASE_AT) {
        for (uint32_t i = 0; i < p->holding; i++)
            if (!send_sample(p, p->held[i])) return false;
        p->holding = 0;
    }
    while (p->sent < p->arrivals) {
        const cr_arrival *a = &p->trace[p->sent];
        if (a->at / CR_STEP > due) break;
        p->sent++;
        if (a->player != p->slot || a->kind == CR_JOIN || a->kind == CR_LEAVE) continue;
        if (a->kind == CR_INPUT) {
            if (p->impair && cr_dropped_input(a->tick)) { p->dropped++; continue; }
            if (a->tick < p->history || (!p->impair && a->tick < p->cursor.next)) continue;
            // Check the trace copy while this input is still in the session
            // ring. A long downlink stall can outlive that slot during a hold.
            if (p->session) {
                cr_payload sample;
                if (!cr_sampled_input(p->session, a->tick, &sample) || sample.size != a->payload.size ||
                    memcmp(sample.data, a->payload.data, sample.size)) return false;
            }
            if (p->impair && p->cursor.next < CR_RELEASE_AT && cr_held_input(a)) {
                if (p->holding == CR_RATE) return false;
                p->held[p->holding++] = a;
            } else if (!send_sample(p, a)) return false;
            continue;
        }
        if (a->sequence <= p->cursor.sequence[p->slot]) continue;
        uint8_t bytes[17 + CR_PART];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        if (a->kind == CR_UPLOAD) {
            const cr_upload *u = &a->upload;
            purr_write_u8(&w, UPLOAD_PACKET);
            purr_write_u32(&w, a->sequence);
            // The trace restarts numbering for slot 3. Continue if we stayed connected.
            purr_write_u32(&w, u->number + (p->reconnect ? 0u : a->connection));
            purr_write_u32(&w, u->size);
            purr_write_u32(&w, u->index);
            purr_write_bytes(&w, u->data, u->length);
        } else {
            purr_write_u8(&w, COMMAND_PACKET);
            purr_write_u32(&w, a->sequence);
            purr_write_bytes(&w, a->payload.data, a->payload.size);
        }
        if (w.overflow || !send_packet(p, bytes, w.size)) return false;
    }
    return true;
}

static bool start_live(peer *p)
{
    if (p->view) {
        p->session = cr_predict_live(p->seed, p->slot, &p->world, &p->neutral, p->view);
        if (!p->session) return false;
        // Protocol 1 gives the initial roster 150 ms to submit. A replacement
        // starts immediately at its last historical endpoint.
        p->epoch = p->now + (p->history ? 0.0 : 0.150);
        cr_timing_attach(&p->timing, p->history);
        cr_timing_sample(&p->timing, p->history, cr_sampled(p->session), p->now);
    }
    return send_due(p);
}

static uint32_t local_tick(const peer *p)
{
    const double elapsed = p->now - p->epoch;
    return p->history + (elapsed > 0 ? (uint32_t)(elapsed * CR_RATE) : 0u);
}

static const purr_world *settled(const peer *p)
{
    return p->session ? cr_verified(p->session) : &p->world;
}

static bool welcome(peer *p, purr_reader *r, bool returning)
{
    if (purr_read_u8(r) != 1 || purr_read_u8(r) != p->players || purr_read_u8(r) != p->slot ||
        purr_read_u32(r) != p->seed || purr_read_u32(r) != CR_TICKS || purr_read_u32(r) != CR_RATE)
        return false;
    p->history = purr_read_u32(r);
    if (r->failed || r->at != r->size || p->history >= CR_TICKS ||
        (returning ? p->history <= DEPART : p->history != 0)) return false;
    p->cursor = (cr_cursor){0};
    p->commands = p->late = 0;
    purr_sha256_init(&p->digest);
    if (!cr_start(&p->world, p->seed)) return false;
    p->neutral = p->world.inputs[PURR_SERVER_INPUT];
    return returning || start_live(p);
}

static bool display(peer *p, bool live)
{
    const Board *board = &p->local.Board;
    const int32_t before = board->received;
    if (!live && p->events.count) return false;
    const purr_devices devices = {0};
    purr_views_begin(&p->views, &devices);
    purr_local_events(&p->local, &p->events);
    purr_frame(&p->world, NULL, 1, &p->world, NULL, 1, &p->local, &p->views);
    const Race *race = &p->world.Race;
    return board->received == before + live && board->applied == board->received &&
           board->displayed == race->ticks && board->shownOrder == race->order &&
           board->finishes == (race->ticks == CR_TICKS) &&
           board->winner.id == race->winner.id && board->score == race->best;
}

static bool report(peer *p, uint32_t tick)
{
    uint8_t bytes[13];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, HASH_PACKET);
    purr_write_u32(&w, tick);
    // Alter only the outgoing claim. The world, applied hash and final
    // result stay intact, even when everyone reports the same wrong bits.
    const bool alter = p->script == CR_FALSE_REPORTS && (tick == 120 || tick == CR_TICKS - 1);
    purr_write_u64(&w, p->hash ^ (uint64_t)alter);
    return !w.overflow && send_packet(p, bytes, w.size);
}

// Settle a burst in one play update. Keep a distinct hash for every endpoint,
// including ticks whose prediction held, and re-run only the remaining tail.
static bool update(peer *p)
{
    const uint32_t before = cr_sampled(p->session);
    if (!cr_predict_update(p->session, local_tick(p), p->timing.lead.value)) return false;
    cr_timing_sample(&p->timing, before, cr_sampled(p->session), p->now);
    if (!p->queued) p->independent += cr_sampled(p->session) - before;
    if (p->queued > p->batch) p->batch = p->queued;
    while (p->queued) {
        const uint32_t tick = p->cursor.next - p->queued--;
        p->hash = cr_settled_hash(p->session, tick);
        if (!report(p, tick)) return false;
    }
    return send_due(p);
}

static bool apply(peer *p, purr_reader *r, bool live)
{
    cr_frame f;
    if (p->cursor.next >= CR_TICKS || live != (p->cursor.next >= p->history) ||
        !cr_read(r, &p->cursor, &f) || r->at != r->size || (f.active >> p->players)) return false;
    const bool present = (f.active & (1u << p->slot)) != 0;
    if (p->impair && ((f.tick >= 90 && f.tick < CR_RELEASE_AT) || cr_dropped_input(f.tick)) &&
        !(f.late & (1u << p->slot))) return false;
    if (live && !present) return false;
    if (!present) p->absent = true;
    purr_sha256_add(&p->digest, r->data + 1, r->size - 1u);
    p->commands += f.command_count;
    for (uint32_t i = 0; i < p->players; i++) p->late += (f.late >> i) & 1u;
    if (!live) {
        // The relay can close more ticks before it observes our disconnect. Those
        // live frames went to the old socket and arrive here only as history.
        if (f.tick >= DEPART && present) p->unread += r->size;
        if (!cr_apply(&p->world, &f, NULL, &p->hash)) return false;
        if (p->cursor.next == DEPART) {
            // The resumed stream must include exactly the prefix we already played.
            purr_sha256 copy = p->digest;
            uint8_t digest[32];
            purr_sha256_end(&copy, digest);
            if (memcmp(p->prefix, digest, sizeof digest)) return false;
        }
        return p->cursor.next != p->history ||
               (p->absent && (p->view || display(p, false)) && start_live(p));
    }
    if (p->session) {
        if (!cr_timing_close(&p->timing, f.tick, (f.late & (1u << p->slot)) != 0, p->now) ||
            !cr_predict_queue(p->session, &f)) return false;
        // A short lead may exhaust the predicted prefix before the batch is full.
        p->queued++;
        if (p->queued == CR_LIVE_BATCH || p->cursor.next == cr_sampled(p->session)) return update(p);
        return true;
    }
    return cr_apply_events(&p->world, &f, NULL, &p->hash, &p->events) &&
           display(p, true) && report(p, f.tick) && send_due(p);
}

static bool finish(peer *p, purr_reader *r)
{
    purr_sha256_end(&p->digest, p->seal);
    const purr_world *world = settled(p);
    const Race *race = &world->Race;
    if (p->cursor.next != CR_TICKS || race->ticks != CR_TICKS || !race->winner.id ||
        race->boosts != (int32_t)(p->players * 10u) || p->cursor.download != cr_large_count(p->players) ||
        p->commands != p->players * 10u + p->cursor.download ||
        r->size != 1u + sizeof p->seal || memcmp(r->data + 1, p->seal, sizeof p->seal)) return false;
    for (uint32_t i = 0; i < p->players; i++) {
        const purr_player_id id = purr_player_from_index((int32_t)i);
        if (purr_game_api.command_sequence(world, id, 0) != p->cursor.sequence[i]) return false;
    }
    return true;
}

uint32_t cr_peer_applied(const peer *p)
{
    return p->cursor.next - p->queued;
}

// A caller that left has evidence for its own prefix and no match result.
int cr_peer_departure(peer *p, char *out, size_t capacity)
{
    if (!p->left || p->finished) return 0;
    char hex[65];
    for (size_t i = 0; i < sizeof p->prefix; i++) snprintf(hex + 2 * i, 3, "%02x", p->prefix[i]);
    const int size = snprintf(out, capacity,
        "{\"slot\":%u,\"left\":%u,\"hash\":\"%016" PRIx64 "\",\"digest\":\"%s\","
        "\"endAttempts\":%u,\"bytesSent\":%u,\"bytesReceived\":%u}",
        p->slot, cr_peer_applied(p), p->hash, hex, p->end_attempts, p->bytes_sent, p->bytes_received);
    return size > 0 && (size_t)size < capacity ? size : 0;
}

int cr_peer_result(peer *p, char *out, size_t capacity)
{
    if (!p->finished) return 0;
    char timing[384];
    const int n = cr_timing_json(&p->timing, timing, sizeof timing);
    if (n <= 0 || (size_t)n >= sizeof timing) return 0;
    const Race *race = &settled(p)->Race;
    char hex[65];
    for (size_t i = 0; i < sizeof p->seal; i++) snprintf(hex + 2 * i, 3, "%02x", p->seal[i]);
    const int size = snprintf(out, capacity,
           "{\"slot\":%u,\"hash\":\"%016" PRIx64 "\",\"winner\":%u,\"score\":%d,\"digest\":\"%s\","
           "\"commands\":%u,\"attachments\":%u,\"history\":%u,\"late\":%u,\"delayed\":%u,\"dropped\":%u,"
           "\"bytesSent\":%u,\"bytesReceived\":%u,\"unread\":%u,"
           "\"peak\":%u,\"replayed\":%u,\"reused\":%u,\"independent\":%u,\"batch\":%u,\"endAttempts\":%u,%s}",
           p->slot, p->hash, race->winner.id, race->best, hex, p->commands, p->cursor.download, p->history, p->late,
           p->delayed, p->dropped, p->bytes_sent, p->bytes_received, p->unread,
           p->peak, p->replayed, p->reused, p->independent, p->batch, p->end_attempts, timing);
    return size > 0 && (size_t)size < capacity ? size : 0;
}

static bool record_progress(peer *p)
{
    if (!p->session) return true;
    const cr_progress progress = cr_progress_of(p->session);
    if (progress.peak > p->peak) p->peak = progress.peak;
    p->replayed += progress.replayed;
    p->reused += progress.reused;
    return progress.settled == p->cursor.next;
}

// All participants are clients, including the creator. End has no effect.
// Leave closes just this socket after the last report, with no auto-resume.
static cr_state session_request(peer *p, purr_local *local, uint32_t kind)
{
    if (kind == PURR_REQUEST_END) return CR_PLAYING;
    if (kind != PURR_REQUEST_LEAVE) return CR_FAILED;
    p->left = true;
    purr_sha256_end(&p->digest, p->prefix);
    purr_local_set_session(local, PURR_SESSION_OFFLINE, (purr_player_id){0}, 0, false, false, "");
    purr_local_disconnected(local, PURR_DISCONNECT_LEFT, "");
    return CR_LEFT;
}

// Drive the generated menu on a real frame and drain its ordinary request
// queue. The script runs only on live ticks, never during silent catch-up.
static cr_state menu_action(peer *p, bool leave)
{
    if (p->queued && !update(p)) return CR_FAILED;
    purr_local *local = p->view ? cr_presentation_local(p->view) : &p->local;
    const purr_world *world = settled(p);
    const purr_devices devices = {0};
    local->Menu.end = !leave;
    local->Menu.leave = leave;
    purr_views_begin(&p->views, &devices);
    purr_frame(world, NULL, 1, world, NULL, 1, local, &p->views);
    purr_session_request request;
    purr_start start;
    if (!purr_local_take_request(local, &request, &start) ||
        request.kind != (leave ? PURR_REQUEST_LEAVE : PURR_REQUEST_END)) return CR_FAILED;
    const uint32_t sent = p->bytes_sent;
    const cr_state state = session_request(p, local, request.kind);
    if (p->bytes_sent != sent || purr_local_take_request(local, &request, &start)) return CR_FAILED;
    if (leave) {
        // The next frame hears Left once. A further frame must not repeat it.
        if (state != CR_LEFT) return CR_FAILED;
        for (int i = 0; i < 2; i++) {
            purr_views_begin(&p->views, &devices);
            purr_frame(NULL, NULL, 1, NULL, NULL, 1, local, &p->views);
            if (local->Session.state != PURR_SESSION_OFFLINE || local->Menu.disconnects != 1 ||
                !local->Menu.left || local->Board.finishes || purr_local_take_request(local, &request, &start))
                return CR_FAILED;
        }
    } else {
        if (state != CR_PLAYING || local->Session.state != PURR_SESSION_CONNECTED ||
            local->Session.player.id != purr_player_from_index((int32_t)p->slot).id ||
            local->Session.server || local->Menu.disconnects) return CR_FAILED;
        p->end_attempts++;
    }
    return state;
}

cr_state cr_peer_receive(peer *p, const uint8_t *bytes, uint32_t size, double now)
{
    if (p->finished || p->left || !size || size > 1 + CR_RECORD_BYTES || !(now >= p->now)) return CR_FAILED;
    p->now = now;
    p->bytes_received += size;
    purr_reader r = {bytes, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    if (!p->admitted) {
        if (kind != WELCOME || !welcome(p, &r, p->returning)) return CR_FAILED;
        p->bytes_sent += p->hello_size;
        p->admitted = true;
        return CR_PLAYING;
    }
    if (kind == HISTORY || kind == LIVE) {
        p->received = true;
        if (!apply(p, &r, kind == LIVE)) return CR_FAILED;
        if (p->script == CR_LIFECYCLE && kind == LIVE) {
            // Reconnection can put tick 420 in the history. Wait for live play.
            if (p->cursor.next == 60 || (p->end_attempts == 1 && p->cursor.next >= 420))
                return menu_action(p, false);
            if (!p->slot && p->cursor.next == CR_EXIT_TICK) return menu_action(p, true);
        }
        if (!p->returning && p->reconnect && p->cursor.next == DEPART) {
            if ((p->queued && !update(p)) || !record_progress(p)) return CR_FAILED;
            purr_sha256_end(&p->digest, p->prefix);
            cr_prediction_destroy(p->session);
            p->session = NULL;
            purr_world_free(&p->world);
            p->world = (purr_world){0};
            p->admitted = p->received = false;
            p->returning = true;
            return CR_DEPARTED;
        }
        return CR_PLAYING;
    }
    if (kind != FINISH || (p->queued && !update(p)) || !finish(p, &r) || !record_progress(p))
        return CR_FAILED;
    p->finished = true;
    return CR_FINISHED;
}

bool cr_peer_poll(peer *p, double now)
{
    if (p->finished || p->left || !(now >= p->now)) return false;
    p->now = now;
    const bool received = p->received;
    p->received = false;
    return !p->session || (received && !p->queued) || update(p);
}

peer *cr_peer_open(uint32_t slot, uint32_t players, uint32_t seed, bool reconnect, bool impair,
                   bool predict, bool adaptive, cr_script script, uint32_t hello_size, cr_send *send, void *context)
{
    if ((players != 2 && players != 4) || slot >= players || !seed || seed > INT32_MAX ||
        (reconnect && slot != 3) || (impair && slot != 1) || (adaptive && !predict) ||
        (unsigned)script > CR_FALSE_REPORTS || !hello_size || hello_size > 2048 || !send) return NULL;
    peer *p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->slot = slot;
    p->players = players;
    p->seed = seed;
    p->reconnect = reconnect;
    p->impair = impair;
    p->script = script;
    p->hello_size = hello_size;
    p->send = send;
    p->context = context;
    p->trace = cr_trace(seed, players, &p->arrivals, true);
    if (!p->trace) { free(p); return NULL; }
    if (predict) {
        p->view = cr_presentation_create(slot);
        if (!p->view) { free(p->trace); free(p); return NULL; }
        cr_timing_init(&p->timing, p->trace, p->arrivals, slot, impair, adaptive);
    } else {
        purr_local_init(&p->local);
        purr_local_set_session(&p->local, PURR_SESSION_CONNECTED, purr_player_from_index((int32_t)slot),
                               0, false, false, "");
    }
    return p;
}

void cr_peer_close(peer *p, bool failed)
{
    if (!p) return;
    if (failed) fprintf(stderr, "Local PurrLay peer %u failed at tick %u (history %u, commands %u, uploads %u).\n",
                        p->slot, cr_peer_applied(p), p->history, p->commands, p->cursor.download);
    cr_prediction_destroy(p->session);
    purr_world_free(&p->world);
    purr_event_log_free(&p->events);
    if (p->view) cr_presentation_destroy(p->view);
    else purr_local_free(&p->local);
    free(p->trace);
    free(p);
}

static bool count_delayed(void *context, const void *bytes, size_t size)
{
    purr_reader r = {bytes, size, 0, false};
    if (purr_read_u8(&r) == INPUT_PACKET) {
        const uint32_t tick = purr_read_u32(&r);
        if (r.failed || cr_dropped_input(tick)) return false;
        if (tick >= 90 && tick < CR_RELEASE_AT) (*(uint32_t *)context)++;
    }
    return true;
}

// Pause the downlink just before the release boundary. Fill the entire
// prediction window, then deliver the tick that releases the stale inputs.
bool cr_peer_cases(void)
{
    uint32_t delayed = 0;
    peer *p = cr_peer_open(1, 2, 1847, false, true, true, true, CR_LIFECYCLE, 1, count_delayed, &delayed);
    if (!p) return false;
    bool ok = false;
    uint8_t bytes[CR_RECORD_BYTES + 1];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, WELCOME);
    purr_write_u8(&w, 1);
    purr_write_u8(&w, 2);
    purr_write_u8(&w, 1);
    purr_write_u32(&w, p->seed);
    purr_write_u32(&w, CR_TICKS);
    purr_write_u32(&w, CR_RATE);
    purr_write_u32(&w, 0);
    if (w.overflow || cr_peer_receive(p, bytes, w.size, 0) != CR_PLAYING) goto done;
    double now = p->epoch;
    for (uint32_t t = 0; t < CR_RELEASE_AT; t++) {
        if (t + 1u == CR_RELEASE_AT) {
            now += 1.0;
            for (int i = 0; i < 4; i++) if (!cr_peer_poll(p, now)) goto done;
            if (cr_sampled(p->session) != t + CR_RATE || !p->holding || delayed) goto done;
        }
        now += 1.0 / CR_RATE;
        cr_frame f = {.tick = t, .active = 2, .late = 2, .event_count = !t, .events = {{CR_JOIN, 1}}};
        w.size = 0;
        purr_write_u8(&w, LIVE);
        if (!cr_append(&w, &f) || cr_peer_receive(p, bytes, w.size, now) != CR_PLAYING ||
            !cr_peer_poll(p, now) || cr_peer_applied(p) != t + 1u) goto done;
    }
    char result[2048];
    ok = delayed && p->delayed >= delayed && p->dropped && !p->holding &&
         p->end_attempts == 1 && menu_action(p, true) == CR_LEFT && !cr_peer_poll(p, now) &&
         cr_peer_receive(p, bytes, w.size, now) == CR_FAILED &&
         !cr_peer_result(p, result, sizeof result) && cr_peer_departure(p, result, sizeof result) > 0;
done:
    cr_peer_close(p, !ok);
    return ok;
}
