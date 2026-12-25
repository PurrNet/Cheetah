#include "client.h"
#include "delivery.h"
#include "prediction.h"
#include "recovery.h"
#include "reference.h"
#include "relay.h"
#include "trace.h"
#include "validation.h"
#include "local_peer.h"
#include "purr/platform.h"
#include "purr/time.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool same_payload(const cr_payload *a, const cr_payload *b)
{
    return a->size == b->size && a->size <= CR_BYTES && !memcmp(a->data, b->data, a->size);
}

static bool same_decisions(const cr_frame *a, const cr_frame *b)
{
    if (a->tick != b->tick || a->active != b->active || a->late != b->late ||
        a->event_count != b->event_count || a->command_count != b->command_count) return false;
    for (uint32_t i = 0; i < a->event_count; i++)
        if (a->events[i].kind != b->events[i].kind || a->events[i].player != b->events[i].player) return false;
    for (uint32_t p = 0; p < CR_PLAYERS; p++)
        if (!same_payload(&a->inputs[p], &b->inputs[p])) return false;
    for (uint32_t i = 0; i < a->command_count; i++) {
        const cr_command *x = &a->commands[i], *y = &b->commands[i];
        if (x->player != y->player || x->sequence != y->sequence ||
            !same_payload(&x->payload, &y->payload)) return false;
        const cr_attachment *u = &x->attachment, *v = &y->attachment;
        if (u->number != v->number || u->size != v->size || u->size > CR_LARGE_BYTES) return false;
        if (u->size && (!u->data || !v->data || memcmp(u->digest, v->digest, sizeof u->digest) ||
                        memcmp(u->data, v->data, u->size))) return false;
    }
    return true;
}

typedef struct counted_pool {
    const purr_jobs *pool;
    uint32_t runs;
} counted_pool;

static void run(void *self, void (*work)(void *, uint32_t), void *context)
{
    counted_pool *pool = self;
    pool->runs++;
    pool->pool->run(pool->pool->self, work, context);
}

// Keep the reference answers outside the client. A batch may cross several deadlines, or
// nothing may settle for an entire update. Only report the newly settled prefix.
static bool predict_and_report(cr_prediction *client, cr_relay *room, uint32_t now,
                               const uint8_t *bytes, uint32_t size, const uint64_t *hashes)
{
    uint32_t next = cr_progress_of(client).settled;
    if (!cr_prediction_step(client, now, bytes, size)) return false;
    const uint32_t through = cr_progress_of(client).settled;
    if (through < next || through > CR_TICKS || through > now + 1u) return false;
    for (; next < through; next++) {
        const uint64_t hash = cr_settled_hash(client, next);
        if (hash != hashes[next]) {
            fprintf(stderr, "settled tick %u: reference=%016" PRIx64 " prediction=%016" PRIx64 "\n",
                    next, hashes[next], hash);
            return false;
        }
        if (!cr_report(room, 1, next, hash)) return false;
    }
    return true;
}

#define REQUIRE(test) do { if (!(test)) { \
    fprintf(stderr, "consensus players=%u seed=%u large=%d tick=%u: %s\n", players, seed, large, t, #test); \
    goto done; \
} } while (0)

static bool round_trip(uint32_t seed, uint32_t players, bool large, uint64_t journal, uint64_t final, uint64_t transcript)
{
    bool ok = false;
    uint32_t t = 0, count = 0, next = 0, commands = 0, missed = 0;
    uint64_t relay_ns = 0;
    cr_stats stats;
    const uint32_t uploads = large ? cr_large_count(players) : 0;
    uint32_t duplicates = 0, attachments = 0, attached_bytes = 0, live_bytes = 0;
    size_t upload_peak = 0;
    cr_arrival *arrivals = cr_trace(seed, players, &count, large);
    cr_frame *reference = calloc(CR_TICKS, sizeof *reference);
    cr_recovery *recovery = players == 4 ? cr_recovery_create(seed) : NULL;
    cr_prediction *prediction = cr_prediction_create(seed);
    uint32_t own_late = 0;
    uint64_t hashes[CR_TICKS];
    cr_relay *room = cr_create();
    purr_writer log = {.grows = true};
    cr_cursor cursor = {0};
    purr_world one = {0}, many = {0};
    counted_pool counter = {.pool = purr_platform_jobs()};
    const purr_jobs jobs = {.self = &counter, .threads = counter.pool ? counter.pool->threads : 1, .run = run};
    REQUIRE(room && arrivals && reference && prediction && (players != 4 || recovery));
    REQUIRE(cr_reference(seed, arrivals, count, CR_TICKS, reference, hashes, &stats));
    REQUIRE(cr_start(&one, seed) && cr_start(&many, seed));
    REQUIRE(purr_world_hash(&one) == stats.start_hash && purr_world_hash(&many) == stats.start_hash);
    for (; t < CR_TICKS; t++) {
        cr_frame decoded;
        const cr_frame *f = &decoded;
        const uint32_t deadline = (t + 1u) * CR_STEP;
        const uint64_t start = purr_time_now_ns();
        while (next < count && arrivals[next].at < deadline) {
            const cr_arrival *a = &arrivals[next++];
            const bool accepted = cr_submit(room, a);
            if (a->kind == CR_INPUT) REQUIRE(accepted == (a->tick >= t));
            else if (a->kind == CR_UPLOAD) {
                if (!accepted) {
                    REQUIRE(!a->upload.index);
                    duplicates++;
                }
            } else if (a->kind != CR_COMMAND) REQUIRE(accepted);
        }
        cr_frame settled;
        REQUIRE(cr_close(room, deadline, &settled));
        relay_ns += purr_time_now_ns() - start;
        REQUIRE(same_decisions(&settled, &reference[t]));
        const size_t held = cr_upload_bytes(room);
        if (held > upload_peak) upload_peak = held;
        REQUIRE(held <= 2u * CR_PLAYERS * CR_LARGE_BYTES);
        const uint32_t offset = log.size;
        REQUIRE(cr_append(&log, &settled));
        purr_reader delivery = {log.data, log.size, offset, false};
        REQUIRE(cr_read(&delivery, &cursor, &decoded) && delivery.at == log.size);
        REQUIRE(same_decisions(f, &reference[t]));
        if (t == 72) REQUIRE(!f->late);
        if (t == 73) REQUIRE(f->late == f->active);
        if (t >= 152 && t <= 208) REQUIRE(f->late & 1u);
        commands += f->command_count;
        for (uint32_t i = 0; i < f->command_count; i++) {
            const cr_attachment *part = &f->commands[i].attachment;
            if (!part->size) continue;
            REQUIRE(cr_prediction_publish(prediction, t, &settled.commands[i].attachment));
            attachments++;
            attached_bytes += part->size;
        }
        for (uint32_t p = 0; p < players; p++) missed += (f->late >> p) & 1u;
        uint64_t a, b;
        REQUIRE(cr_apply(&one, f, NULL, &a) && cr_apply(&many, f, &jobs, &b));
        if (a != hashes[t] || b != hashes[t]) {
            fprintf(stderr, "reference=%016" PRIx64 " serial=%016" PRIx64 " pool=%016" PRIx64 "\n",
                    hashes[t], a, b);
            goto done;
        }
        own_late += (f->late >> 1u) & 1u;
        if (recovery) REQUIRE(cr_recovery_step(recovery, room, log.data + offset, log.size - offset));
        else if (t < 152 || t > 208) REQUIRE(cr_report(room, 0, t, a));
        uint8_t bytes[CR_FRAME_BYTES];
        purr_writer live = {bytes, sizeof bytes, 0, false, false};
        REQUIRE(cr_write_live(&live, &settled));
        live_bytes += live.size;
        REQUIRE(predict_and_report(prediction, room, t, bytes, live.size, hashes));
    }
    REQUIRE(cr_progress_of(prediction).settled < CR_TICKS); // Last packet lost, still pending.
    for (; t < CR_TICKS + CR_DELIVERY_DELAY; t++)
        REQUIRE(predict_and_report(prediction, room, t, NULL, 0, hashes));
    const cr_progress progress = cr_progress_of(prediction);
    REQUIRE(progress.settled == CR_TICKS && progress.late == own_late);
    REQUIRE(next == count && commands == players * 10u + uploads && missed > 0);
    REQUIRE(duplicates == uploads && attachments == uploads && progress.downloads == uploads);
    REQUIRE(log.size == live_bytes + attached_bytes && !cr_upload_bytes(room));
    if (large) REQUIRE(upload_peak && progress.retries == 1 && progress.waiting && progress.part_bytes > attached_bytes);
    else REQUIRE(!upload_peak && !progress.retries && !progress.waiting && !progress.part_bytes);
    REQUIRE(cr_dispute(room) == UINT32_MAX && (jobs.threads == 1 || counter.runs > 0));
    REQUIRE(one.Race.ticks == CR_TICKS && one.Race.boosts == (int32_t)(commands - uploads) && one.Race.winner.id);
    REQUIRE(one.Race.joins == (int32_t)players + (players == 4) && one.Race.leaves == (players == 4 ? 2 : 0));
    REQUIRE(cr_validation(seed, &log, stats.winner, stats.score, hashes[CR_TICKS - 1]));
    const uint64_t digest = purr_hash(log.data, log.size);
    printf("players=%u seed=%u ticks=%u arrivals=%u missed=%u commands=%u winner_slot=%d score=%d "
           "journal=%016" PRIx64 " final=%016" PRIx64 " journal_bytes=%" PRIu64
           " transcript=%016" PRIx64 " transcript_bytes=%u replayed=%u peak=%u reused=%u"
           " attachments=%u live_bytes=%u part_bytes=%u waiting=%u upload_peak=%zu\n",
           players, seed, CR_TICKS, count, missed, commands, purr_player_index(one.Race.winner), one.Race.best,
           stats.journal_digest, hashes[CR_TICKS - 1], stats.journal_bytes, digest, log.size,
           progress.replayed, progress.peak, progress.reused, attachments, live_bytes,
           progress.part_bytes, progress.waiting, upload_peak);
    printf("threads=%u pool_runs=%u room_bytes=%zu sequence_ns=%" PRIu64 " replay_serial_ns=%" PRIu64
           " replay_pool_ns=%" PRIu64 "\n", jobs.threads, counter.runs, cr_room_bytes(), relay_ns,
           stats.serial_ns, stats.pool_ns);
    if (journal) {
        REQUIRE(stats.journal_digest == journal);
        REQUIRE(hashes[CR_TICKS - 1] == final);
        REQUIRE(digest == transcript);
    }
    ok = true;
done:
    free(log.data);
    purr_world_free(&one);
    purr_world_free(&many);
    cr_destroy(room);
    cr_recovery_destroy(recovery);
    cr_prediction_destroy(prediction);
    if (reference) cr_reference_clear(reference, CR_TICKS);
    free(reference);
    free(arrivals);
    return ok;
}

static uint32_t setting(const char *name, uint32_t fallback)
{
    const char *s = getenv(name);
    if (!s) return fallback;
    if (*s < '1' || *s > '9') return 0;
    char *end;
    const unsigned long long value = strtoull(s, &end, 10);
    return *end || value > INT32_MAX ? 0u : (uint32_t)value;
}

#ifdef PURR_LOCAL_CONSENSUS
static int local_trial(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[3], "--build-id")) {
        const uint8_t *id = purr_game_simulation(&purr_game_api);
        for (size_t i = 0; i < 32; i++) printf("%02x", id[i]);
        putchar('\n');
        return 0;
    }
    if (argc == 4 && !strcmp(argv[3], "--validate")) return cr_validate_local(false, false);
    if (argc == 4 && !strcmp(argv[3], "--validate-exit")) return cr_validate_local(false, true);
    if (argc == 4 && !strcmp(argv[3], "--measure-replay")) return cr_validate_local(true, false);
    cr_script script = CR_NORMAL;
    if (argc == 11 && !strcmp(argv[10], "--lifecycle")) script = CR_LIFECYCLE;
    else if (argc == 11 && !strcmp(argv[10], "--false-reports")) script = CR_FALSE_REPORTS;
    else if (argc != 10) return 2;
    const bool adaptive = !strcmp(argv[3], "--adaptive");
    const bool predict = adaptive || !strcmp(argv[3], "--predict");
    if (!predict && strcmp(argv[3], "--peer")) return 2;
    uint32_t values[6];
    for (int i = 0; i < 6; i++) {
        const char *s = argv[i + 4];
        if (*s < '0' || *s > '9') return 2;
        char *end;
        const unsigned long long value = strtoull(s, &end, 10);
        if (*end || value > INT32_MAX) return 2;
        values[i] = (uint32_t)value;
    }
    if (values[4] > 1 || values[5] > 1 || !values[3]) return 2;
    return cr_local_peer(values[0], values[1], values[2], values[3], values[4] != 0, values[5] != 0,
                         predict, adaptive, script);
}
#endif

int main(int argc, char **argv)
{
    if (argc < 3 || strcmp(argv[1], "--frames") || strcmp(argv[2], "600")) return 2;
#ifdef PURR_LOCAL_CONSENSUS
    if (argc > 3) return local_trial(argc, argv);
#endif
    if (argc != 3) return 2;
    if (!cr_relay_cases() || !cr_reference_cases() || !cr_delivery_cases() || !cr_prediction_cases() || !cr_peer_cases() ||
        !round_trip(1847, 2, false, UINT64_C(0x790d2c30c2e0433b), UINT64_C(0x092c45480066f785), UINT64_C(0xe3671f0fff48f62f)) ||
        !round_trip(2980, 4, false, UINT64_C(0xf5ba43aa88a8fea5), UINT64_C(0xeee39f77b5e1c400), UINT64_C(0x0106c0daae877893)) ||
        !round_trip(1847, 2, true, UINT64_C(0xfc037a030bbde6b4), UINT64_C(0x68e70007cccb7307), UINT64_C(0xf48938ed89607978)) ||
        !round_trip(2980, 4, true, UINT64_C(0xb9adf7c69e2eb0fd), UINT64_C(0xfb716b542e37f3f9), UINT64_C(0xd3c0b3084064fc85))) return 1;
    if (getenv("PURR_SCENARIOS") || getenv("PURR_SCENARIO_SEED")) {
        const uint32_t first = setting("PURR_SCENARIO_SEED", 1), count = setting("PURR_SCENARIOS", 1);
        if (!first || !count || count > 100000 || first > INT32_MAX - (count - 1u)) {
            fputs("Use a positive 31-bit seed range and 1 to 100000 additional scenarios.\n", stderr);
            return 2;
        }
        for (uint32_t i = 0; i < count; i++) {
            for (uint32_t players = 2; players <= 4; players += 2) {
                if (!round_trip(first + i, players, false, 0, 0, 0) ||
                    !round_trip(first + i, players, true, 0, 0, 0)) return 1;
            }
        }
    }
    return 0;
}
