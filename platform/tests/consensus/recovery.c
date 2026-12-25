#include "recovery.h"
#include "client.h"
#include "neutral.h"
#include "presentation.h"
#include "trace.h"
#include "transcript.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The relay retains decisions and reports only. A boundary is the number of frames already applied.
enum { WINDOW = 32, SNAPSHOT_LIMIT = 256 * 1024 };

typedef struct recent {
    cr_cursor end; // Transport sequences at this boundary, kept by the relay, never the donor.
    uint32_t size;
    uint8_t bytes[CR_FRAME_BYTES];
    uint8_t *extended; // Allocated only for a record too large for the normal ring slot.
    cr_reports reports;
} recent;

typedef struct history {
    uint64_t match;
    uint32_t seed, next;
    purr_input neutral;
    recent ring[WINDOW];
} history;

typedef struct snapshot {
    uint64_t match;
    uint8_t build[32];
    uint32_t donor, next, size;
    uint8_t *bytes;
} snapshot;

struct cr_recovery {
    history history;
    snapshot cache;
    purr_world live[CR_PLAYERS], observer;
    cr_presentation *returning_view, *observer_view;
    uint64_t delayed;
    uint32_t sequence, retained, peak;
};

static bool upload(snapshot *s, uint64_t match, uint32_t donor, const purr_world *world)
{
    uint32_t size;
    uint8_t *bytes = purr_game_api.pack_delta(world, NULL, NULL, 0, false, &size);
    if (!bytes || !size || size > SNAPSHOT_LIMIT) {
        free(bytes);
        return false;
    }
    free(s->bytes);
    *s = (snapshot){.match = match, .donor = donor, .next = (uint32_t)world->Time.tick, .size = size, .bytes = bytes};
    memcpy(s->build, purr_game_simulation(&purr_game_api), sizeof s->build);
    return true;
}

static const recent *previous(const history *h, uint32_t next)
{
    if (!next || next > h->next || h->next - next >= WINDOW) return NULL;
    const recent *r = &h->ring[(next - 1u) % WINDOW];
    return r->end.next == next ? r : NULL;
}

static bool read_recent(const recent *r, cr_cursor *cursor, cr_frame *frame)
{
    purr_reader reader = {r->extended ? r->extended : r->bytes, r->size, 0, false};
    return cr_read(&reader, cursor, frame) && reader.at == r->size;
}

static bool download(purr_world *world, const history *h, const snapshot *s, uint32_t received)
{
    if (!s || s->match != h->match || s->donor >= CR_PLAYERS || !s->bytes || !received ||
        received > SNAPSHOT_LIMIT || received != s->size ||
        memcmp(s->build, purr_game_simulation(&purr_game_api), sizeof s->build)) return false;
    const recent *r = previous(h, s->next);
    const uint32_t donor = 1u << s->donor;
    // At least one other client must have independently computed this same hash at the same tick.
    if (!r || r->reports.disputed || !(r->reports.reporters & donor) || !(r->reports.reporters & ~donor)) return false;
    return purr_game_api.unpack_delta(world, NULL, s->bytes, received) &&
           (uint32_t)world->Time.tick == s->next && cr_neutral(world, &h->neutral) &&
           purr_world_hash(world) == r->reports.hash;
}

typedef enum path { NO_BASE, BAD_HISTORY, DISPUTE, LOCAL, PEER, FROM_START } path;

// One attempt. Never expose a partial catch-up, even if only the final frame disagrees.
static path recover(purr_world *client, const history *h, const snapshot *s, uint32_t received)
{
    purr_world work = {0};
    path result = NO_BASE;
    const recent *base = previous(h, (uint32_t)client->Time.tick);
    if (base && !base->reports.disputed && base->reports.reporters && cr_neutral(client, &h->neutral) &&
        purr_world_hash(client) == base->reports.hash) {
        purr_world_copy(&work, client);
        result = LOCAL;
    } else if (download(&work, h, s, received)) {
        result = PEER;
    } else if (h->next <= WINDOW && cr_start(&work, h->seed)) {
        result = FROM_START;
    } else goto done;

    // The game's sequence can lag the transport after an invalid command. Resume the latter
    // from the relay's boundary and decode the same envelopes as a continuously connected peer.
    cr_cursor cursor = {0};
    if (work.Time.tick) {
        const recent *boundary = previous(h, (uint32_t)work.Time.tick);
        if (!boundary) {
            result = BAD_HISTORY;
            goto done;
        }
        cursor = boundary->end;
    }
    // Historical ticks run without a presentation sink, even if the entire replay succeeds.
    for (uint32_t t = (uint32_t)work.Time.tick; t < h->next; t++) {
        const recent *r = &h->ring[t % WINDOW];
        cr_frame frame;
        uint64_t hash;
        if (!read_recent(r, &cursor, &frame) || !cr_apply(&work, &frame, NULL, &hash)) {
            result = BAD_HISTORY;
            goto done;
        }
        if (r->reports.disputed || (r->reports.reporters && hash != r->reports.hash)) {
            result = DISPUTE;
            goto done;
        }
    }
    purr_world_copy(client, &work);
done:
    purr_world_free(&work);
    return result;
}

void cr_recovery_destroy(cr_recovery *test)
{
    if (!test) return;
    cr_presentation_destroy(test->returning_view);
    cr_presentation_destroy(test->observer_view);
    for (uint32_t i = 0; i < CR_PLAYERS; i++) purr_world_free(&test->live[i]);
    for (uint32_t i = 0; i < WINDOW; i++) free(test->history.ring[i].extended);
    purr_world_free(&test->observer);
    free(test->cache.bytes);
    free(test);
}

cr_recovery *cr_recovery_create(uint32_t seed)
{
    cr_recovery *test = calloc(1, sizeof *test);
    if (!test) return NULL;
    test->returning_view = cr_presentation_create(3);
    test->observer_view = cr_presentation_create(UINT32_MAX);
    if (!test->returning_view || !test->observer_view) {
        cr_recovery_destroy(test);
        return NULL;
    }
    test->history.match = (UINT64_C(0xb3125a8c) << 32) | seed;
    test->history.seed = seed;
    for (uint32_t i = 0; i < CR_PLAYERS; i++) {
        if (i == 1 || cr_start(&test->live[i], seed)) continue;
        cr_recovery_destroy(test);
        return NULL;
    }
    test->history.neutral = test->live[0].inputs[PURR_SERVER_INPUT];
    return test;
}

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "recovery tick %u: %s\n", t, #test); return false; } } while (0)

static bool rejoin(cr_recovery *test)
{
    history *h = &test->history;
    const uint32_t t = h->next - 1u;
    recent *r = &h->ring[t % WINDOW];
    const snapshot cache = test->cache;
    purr_world *returning = &test->live[3];
    const purr_player_id slot = purr_player_from_index(3);
    // Slot 3 missed the leave and more than a ring's worth of frames. The room kept moving
    // during transfer. Deliver deliberately bad responses before accepting the cached bytes.
    const uint64_t before = purr_world_hash(returning);
    CHECK(recover(returning, h, NULL, 0) == NO_BASE);
    snapshot bad = cache;
    bad.match++;
    CHECK(recover(returning, h, &bad, bad.size) == NO_BASE);
    bad = cache;
    bad.build[0] ^= 1u;
    CHECK(recover(returning, h, &bad, bad.size) == NO_BASE);
    bad = cache;
    bad.next--;
    CHECK(recover(returning, h, &bad, bad.size) == NO_BASE);
    bad = cache;
    bad.size = SNAPSHOT_LIMIT + 1;
    CHECK(recover(returning, h, &bad, bad.size) == NO_BASE);
    bad = cache;
    bad.size--;
    CHECK(recover(returning, h, &bad, bad.size) == NO_BASE);
    CHECK(cache.size > 1);
    cache.bytes[1] ^= 1u;
    CHECK(recover(returning, h, &cache, cache.size) == NO_BASE);
    cache.bytes[1] ^= 1u;
    recent *base = &h->ring[(cache.next - 1u) % WINDOW];
    const cr_reports reports = base->reports;
    base->reports = (cr_reports){0};
    CHECK(recover(returning, h, &cache, cache.size) == NO_BASE);
    CHECK(cr_add_report(&base->reports, base->end.active, cache.donor, reports.hash));
    CHECK(recover(returning, h, &cache, cache.size) == NO_BASE);
    CHECK(cr_add_report(&base->reports, base->end.active, 1, reports.hash ^ 1u));
    CHECK(base->reports.disputed && recover(returning, h, &cache, cache.size) == NO_BASE);
    base->reports = reports;
    base->reports.hash ^= 1u;
    CHECK(recover(returning, h, &cache, cache.size) == NO_BASE);
    base->reports.hash ^= 1u;
    base->end.sequence[2]++; // Skip a command sent during catch-up.
    CHECK(recover(returning, h, &cache, cache.size) == BAD_HISTORY);
    base->end.sequence[2]--;
    if (r->end.download) {
        // A command issued while the snapshot was in flight must be recoverable from the
        // relay alone. Losing its last byte or changing it must leave the old world intact.
        CHECK(r->end.download > base->end.download);
        recent *large = NULL;
        for (uint32_t i = cache.next; i <= t; i++) {
            if (h->ring[i % WINDOW].extended) large = &h->ring[i % WINDOW];
        }
        CHECK(large && large->size > CR_FRAME_BYTES);
        large->size--;
        CHECK(recover(returning, h, &cache, cache.size) == BAD_HISTORY);
        large->size++;
        large->extended[large->size / 2u] ^= 1u;
        CHECK(recover(returning, h, &cache, cache.size) == BAD_HISTORY);
        large->extended[large->size / 2u] ^= 1u;
    }
    r->size--;
    CHECK(recover(returning, h, &cache, cache.size) == BAD_HISTORY);
    r->size++;
    r->reports.disputed = true;
    CHECK(recover(returning, h, &cache, cache.size) == DISPUTE);
    r->reports.disputed = false;
    CHECK(purr_world_hash(returning) == before);
    // Failed attempts must still show the last good world. A successful one changes
    // the verified view without playing effects for the missed span.
    CHECK(cr_present_settled(test->returning_view, returning, false));
    CHECK(recover(returning, h, &cache, cache.size) == PEER);
    CHECK(cr_present_settled(test->returning_view, returning, false));
    purr_world_free(&test->observer);
    test->observer = (purr_world){0};
    cr_presentation_destroy(test->observer_view);
    test->observer_view = cr_presentation_create(UINT32_MAX);
    CHECK(test->observer_view);
    CHECK(recover(&test->observer, h, &cache, cache.size) == PEER);
    CHECK(cr_present_settled(test->observer_view, &test->observer, false));
    CHECK(purr_world_hash(returning) == r->reports.hash && purr_world_hash(&test->observer) == r->reports.hash);
    CHECK(purr_game_api.command_sequence(returning, slot, 0) == test->sequence);
    return true;
}

static bool live_step(cr_presentation *view, purr_world *world, const cr_frame *frame, uint64_t *hash)
{
    if (!view) return cr_apply(world, frame, NULL, hash);
    return cr_apply_events(world, frame, NULL, hash, cr_presentation_events(view)) &&
           cr_present_settled(view, world, true) && purr_world_hash(world) == *hash;
}

// Even corroborating reports cannot give a donor control of unowned
// objects. Exercise the retained local base and the downloaded snapshot
// separately for each half of a possible button edge.
static bool forged_input(history *h, const purr_world *source, recent *boundary)
{
    const uint64_t original = boundary->reports.hash;
    purr_world bad = {0}, empty = {0};
    snapshot s = {0};
    bool ok = false;
    for (unsigned i = 0; i < 2; i++) {
        purr_world_copy(&bad, source);
        purr_input *slot = i ? bad.previous_inputs : bad.inputs;
        slot[PURR_SERVER_INPUT].sprint = true;
        boundary->reports.hash = purr_world_hash(&bad);
        if (!upload(&s, h->match, 2, &bad) || recover(&bad, h, NULL, 0) != NO_BASE ||
            recover(&empty, h, &s, s.size) != NO_BASE || empty.Time.tick ||
            purr_world_hash(&bad) != boundary->reports.hash) goto done;
    }
    ok = true;
done:
    boundary->reports.hash = original;
    purr_world_free(&bad);
    purr_world_free(&empty);
    free(s.bytes);
    return ok;
}

bool cr_recovery_step(cr_recovery *test, cr_relay *room, const uint8_t *bytes, uint32_t size)
{
    history *h = &test->history;
    const uint32_t t = h->next;
    CHECK(t < CR_TICKS && size && size <= CR_RECORD_BYTES);
    recent *r = &h->ring[t % WINDOW];
    if (r->extended) {
        test->retained -= r->size;
        free(r->extended);
        r->extended = NULL;
    }
    if (size > CR_FRAME_BYTES) {
        r->extended = malloc(size);
        CHECK(r->extended);
        test->retained += size;
        if (test->retained > test->peak) test->peak = test->retained;
    }
    r->end = t ? h->ring[(t - 1u) % WINDOW].end : (cr_cursor){0};
    r->size = size;
    memcpy(r->extended ? r->extended : r->bytes, bytes, size);
    cr_frame decoded;
    const cr_frame *frame = &decoded;
    CHECK(read_recent(r, &r->end, &decoded) && frame->tick == t);
    h->next++;
    const bool silent = t >= 152 && t <= 208;
    for (uint32_t i = 0; i < CR_PLAYERS; i++) {
        if (i == 1 || !(frame->active & (1u << i))) continue;
        uint64_t hash;
        CHECK(live_step(i == 3 ? test->returning_view : NULL, &test->live[i], frame, &hash));
        if (i != 0 || !silent) CHECK(cr_report(room, i, t, hash));
        else if (t == 208) test->delayed = hash;
    }
    CHECK(cr_get_reports(room, t, &r->reports));
    CHECK(!r->reports.disputed && r->reports.reporters == (frame->active & ~(silent ? 3u : 2u)));
    // A report may come after the decision. Recheck incomplete sets until they settle or expire,
    // so a late disagreement reaches recovery even if the snapshot was cached before it arrived.
    if (t == 209) CHECK(cr_report(room, 0, t - 1u, test->delayed));
    for (uint32_t age = 1; age < WINDOW && age <= t; age++) {
        recent *past = &h->ring[(t - age) % WINDOW];
        if (past->reports.reporters != past->end.active)
            CHECK(cr_get_reports(room, t - age, &past->reports));
    }
    if (t == 209) CHECK(h->ring[(t - 1u) % WINDOW].reports.reporters & 1u);

    purr_world *observer = &test->observer;
    snapshot *cache = &test->cache;
    const purr_player_id slot = purr_player_from_index(3);
    if (t == 15) {
        // No snapshot required while the relay still has the entire round.
        CHECK(recover(observer, h, NULL, 0) == FROM_START);
        CHECK(cr_present_settled(test->observer_view, observer, false));
    } else if (t == 30) {
        CHECK(recover(observer, h, NULL, 0) == LOCAL);
        CHECK(cr_present_settled(test->observer_view, observer, false));
        CHECK(purr_world_hash(observer) == r->reports.hash);
    } else if (t == 260) {
        CHECK(!(frame->active & (1u << 3)) && test->live[3].Time.tick == 260);
        test->sequence = purr_game_api.command_sequence(&test->live[3], slot, 0);
        CHECK(test->sequence > 0);
    } else if (t == 305) {
        CHECK(forged_input(h, &test->live[2], r));
        CHECK(upload(cache, h->match, 2, &test->live[2]));
    } else if (t == 318) {
        CHECK(rejoin(test));
    } else if (t == 319) {
        CHECK(frame->active & (1u << 3));
        CHECK(test->live[3].Time.tick == 320);
    } else if (t == 360) {
        CHECK(!test->retained); // The records from catch-up aged out with the ring.
        CHECK(recover(observer, h, cache, cache->size) == NO_BASE);
        CHECK(cr_present_settled(test->observer_view, observer, false));
    } else if (t == 449) {
        CHECK(upload(cache, h->match, 0, &test->live[0]));
    } else if (t == 450) {
        // The first donor leaves mid-upload. Only a fresh, complete upload from another works.
        CHECK(!(frame->active & 1u));
        CHECK(recover(observer, h, cache, cache->size / 2u) == NO_BASE);
        CHECK(cr_present_settled(test->observer_view, observer, false));
        CHECK(upload(cache, h->match, 2, &test->live[2]));
        CHECK(recover(observer, h, cache, cache->size) == PEER);
        CHECK(cr_present_settled(test->observer_view, observer, false));
    } else if (t == 460) {
        // A damaged local world must be discarded even if its tick is still in the ring.
        observer->Time.t += 1.0f;
        CHECK(recover(observer, h, cache, cache->size) == PEER);
        CHECK(cr_present_settled(test->observer_view, observer, false));
        CHECK(purr_world_hash(observer) == r->reports.hash);
    } else if (t == 590) {
        CHECK(upload(cache, h->match, 2, &test->live[2]));
    } else if (t + 1u == CR_TICKS) {
        CHECK(purr_game_api.command_sequence(&test->live[3], slot, 0) > test->sequence);
        // The live player hears the finish. An observer catching up through that
        // same tick sees the final world without replaying the victory effect.
        CHECK(recover(observer, h, cache, cache->size) == PEER);
        CHECK(observer->Race.winner.id && purr_world_hash(observer) == r->reports.hash);
        CHECK(cr_present_settled(test->observer_view, observer, false));
        printf("recovery_ring_bytes=%zu extra_record_peak=%u snapshot_bytes=%u\n",
               sizeof h->ring, test->peak, cache->size);
    }
    // Take one live step after each mid-round observer catch-up. Only the new
    // tick's effects may be heard, even when the frame follows several retries.
    if (t == 16 || t == 31 || t == 319 || t == 451 || t == 461) {
        uint64_t hash;
        CHECK(live_step(test->observer_view, observer, frame, &hash) && hash == r->reports.hash);
    }
    return true;
}
