#include "validation.h"
#include "client.h"
#include "prediction.h"
#include "trace.h"
#include "purr/sha256.h"
#include "purr/time.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(PURR_LOCAL_CONSENSUS) && defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif defined(PURR_LOCAL_CONSENSUS)
#include <time.h>
#endif

// Model one trusted service row for this fixed-length game, kept separately from the retained
// bytes. The simulation ID selects the rules and start scene. Initial roster is in frame zero.
typedef struct match {
    uint32_t seed;
    uint8_t build[32], digest[32];
} match;

typedef struct result {
    uint64_t hash;
    uint32_t winner, active;
    int32_t score;
} result;

// Only the local supervisor needs the roster, exact record boundaries and
// the digest a departing peer can compute before the match has finished.
_Static_assert(CR_EXIT_TICK > 0 && CR_EXIT_TICK <= CR_TICKS, "The departure must end a recorded prefix");
typedef struct replay_details {
    uint32_t active[CR_TICKS], sizes[CR_TICKS];
    uint8_t leave_digest[32];
} replay_details;

static bool replay_record(const match *m, const uint8_t *bytes, uint32_t size, result *out, uint64_t *hashes,
                          replay_details *details)
{
    uint8_t digest[32];
    purr_sha256_of(bytes, size, digest);
    if (memcmp(m->digest, digest, sizeof digest) ||
        memcmp(m->build, purr_game_simulation(&purr_game_api), sizeof m->build)) return false;
    purr_reader reader = {bytes, size, 0, false};
    cr_cursor cursor = {0};
    purr_world world = {0};
    uint64_t hash = 0;
    bool ok = false;
    if (!cr_start(&world, m->seed)) goto done;
    for (uint32_t t = 0; t < CR_TICKS; t++) {
        const uint32_t start = reader.at;
        cr_frame f;
        if (!cr_read(&reader, &cursor, &f) || !cr_apply(&world, &f, NULL, &hash)) goto done;
        if (hashes) hashes[t] = hash;
        if (details) {
            details->active[t] = f.active;
            details->sizes[t] = reader.at - start;
            if (t + 1u == CR_EXIT_TICK) purr_sha256_of(bytes, reader.at, details->leave_digest);
        }
    }
    const uint32_t winner = world.Race.winner.id;
    if (reader.at != size || world.Race.ticks != CR_TICKS || !winner || winner > CR_PLAYERS ||
        !(cursor.active & (1u << (winner - 1u)))) goto done;
    *out = (result){hash, winner, cursor.active, world.Race.best};
    ok = true;
done:
    purr_world_free(&world);
    return ok;
}

static bool determine(const match *m, const uint8_t *bytes, uint32_t size, result *out)
{
    return replay_record(m, bytes, size, out, NULL, NULL);
}

#ifdef PURR_LOCAL_CONSENSUS
static double process_ms(void)
{
#ifdef _WIN32
    FILETIME creation, exit_time, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit_time, &kernel, &user)) return -1;
    const uint64_t k = ((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime;
    const uint64_t u = ((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime;
    return (double)(k + u) / 10000;
#else
    const clock_t t = clock();
    return t == (clock_t)-1 ? -1 : (double)t * 1000 / CLOCKS_PER_SEC;
#endif
}

static int by_time_ns(const void *left, const void *right)
{
    const uint64_t a = *(const uint64_t *)left, b = *(const uint64_t *)right;
    return (a > b) - (a < b);
}

// Amortize process clock granularity. Each pass allocates a fresh world and
// checks the digest and all 600 hashes, with no network or disk in the loop.
static bool measure_replay(const match *m, const uint8_t *record, uint32_t size, const uint64_t *expected)
{
    enum { RUNS = 512 };
    uint64_t times[RUNS], hashes[CR_TICKS];
    const double start_cpu = process_ms();
    for (uint32_t i = 0; i < RUNS; i++) {
        result out;
        const uint64_t start = purr_time_now_ns();
        if (!replay_record(m, record, size, &out, hashes, NULL)) return false;
        times[i] = purr_time_now_ns() - start;
        if (memcmp(hashes, expected, sizeof hashes)) return false;
    }
    const double end_cpu = process_ms();
    if (start_cpu < 0 || end_cpu <= start_cpu) return false;
    qsort(times, RUNS, sizeof *times, by_time_ns);
    printf("{\"runs\":%u,\"cpuMsPerMatch\":%.4f,\"p50Ms\":%.4f,\"p95Ms\":%.4f}\n",
           (unsigned)RUNS, (end_cpu - start_cpu) / RUNS, (double)times[(RUNS - 1) / 2] / 1e6,
           (double)times[(95 * RUNS - 1) / 100] / 1e6);
    return true;
}

// Only the supervisor can supply the match row. No client report enters this process.
int cr_validate_local(bool measure, bool departure)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0) return 1;
#endif
    uint8_t header[68];
    if (fread(header, 1, sizeof header, stdin) != sizeof header) return 1;
    purr_reader reader = {header, sizeof header, 0, false};
    match m = {.seed = purr_read_u32(&reader)};
    memcpy(m.build, header + 4, sizeof m.build);
    memcpy(m.digest, header + 36, sizeof m.digest);
    const uint32_t limit = CR_TICKS * CR_RECORD_BYTES;
    uint8_t *record = malloc(limit + 1u);
    if (!record) return 1;
    const size_t size = fread(record, 1, limit + 1u, stdin);
    uint64_t hashes[CR_TICKS];
    replay_details details;
    result out;
    const bool ok = !ferror(stdin) && size <= limit && m.seed &&
                    replay_record(&m, record, (uint32_t)size, &out, hashes, departure ? &details : NULL) &&
                    (!measure || measure_replay(&m, record, (uint32_t)size, hashes));
    free(record);
    if (!ok) {
        fputs("Check the simulation, seed and complete match record before validation.\n", stderr);
        return 1;
    }
    if (measure) return 0;
    printf("{\"winner\":%u,\"score\":%d,\"hash\":\"%016" PRIx64 "\",\"hashes\":[", out.winner, out.score, out.hash);
    for (uint32_t t = 0; t < CR_TICKS; t++) printf("%s\"%016" PRIx64 "\"", t ? "," : "", hashes[t]);
    if (!departure) {
        puts("]}");
        return 0;
    }
    fputs("],\"active\":[", stdout);
    for (uint32_t t = 0; t < CR_TICKS; t++) printf("%s%u", t ? "," : "", details.active[t]);
    fputs("],\"sizes\":[", stdout);
    for (uint32_t t = 0; t < CR_TICKS; t++) printf("%s%u", t ? "," : "", details.sizes[t]);
    fputs("],\"leaveDigest\":\"", stdout);
    for (size_t i = 0; i < sizeof details.leave_digest; i++) printf("%02x", details.leave_digest[i]);
    puts("\"}");
    return 0;
}
#endif

// In-memory only. One result per match. A retry of that result cannot add another point.
typedef struct award {
    uint32_t winner;
    uint32_t points[CR_PLAYERS];
} award;

static bool settle(award *row, const result *verified)
{
    if (!verified->winner || verified->winner > CR_PLAYERS) return false;
    if (row->winner) return row->winner == verified->winner;
    row->winner = verified->winner;
    row->points[row->winner - 1u]++;
    return true;
}

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "result check: %s\n", #expr); return false; } } while (0)

// Damaged envelopes fail without consuming a tick. Bad game payloads must have a deterministic
// effect even when the relay cannot recognize them. Use a valid Boost from the actual fixture.
static bool bad_messages(const cr_payload *boost, const cr_attachment *bad)
{
    uint8_t bytes[CR_RECORD_BYTES];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    cr_frame f = {.active = 1, .event_count = 1, .events = {{CR_JOIN, 0}},
                  .command_count = 1, .commands = {{.sequence = 1, .payload = {1, {0xff}}}}};
    if (bad) f.commands[0] = (cr_command){.sequence = 1, .attachment = *bad};
    const Stride stride = {.pace = 5};
    f.inputs[0].size = purr_game_api.write_input(&stride, f.inputs[0].data, CR_BYTES);
    CHECK(f.inputs[0].size > 0 && cr_append(&w, &f));
    cr_cursor cursor = {0};
    cr_frame received;
    for (uint32_t cut = 0; cut < w.size; cut++) {
        purr_reader truncated = {bytes, cut, 0, false};
        CHECK(!cr_read(&truncated, &cursor, &received) && !cursor.next && !truncated.at);
    }
    purr_reader reader = {bytes, w.size, 0, false};
    CHECK(cr_read(&reader, &cursor, &received) && cursor.download == (bad ? 1u : 0u));
    purr_world world = {0};
    uint64_t hash;
    bool ok = cr_start(&world, 1) && cr_apply(&world, &received, NULL, &hash) && !world.Race.boosts;
    f.event_count = 0;
    f.tick = 1;
    f.inputs[0] = (cr_payload){1, {0xff}}; // Truncated pace, hold the last sample.
    f.commands[0] = (cr_command){.sequence = 2, .payload = *boost};
    w.size = 0;
    ok = ok && cr_append(&w, &f);
    reader = (purr_reader){bytes, w.size, 0, false};
    ok = ok && cr_read(&reader, &cursor, &received) && cr_apply(&world, &received, NULL, &hash)
        && world.Race.boosts == 1 && world.inputs[0].pace == 5 && cursor.sequence[0] == 2;
    purr_world_free(&world);
    CHECK(ok);
    // Transport sequence 1 was consumed, even though the game ignored its payload.
    for (uint32_t i = 0; i < 4; i++) {
        cr_frame invalid = f;
        if (i == 0) invalid.tick = 3; // Gap
        if (i == 1) invalid.tick = 1; // Duplicate tick
        if (i == 2) invalid.tick = 2; // Duplicate command
        if (i == 3) { invalid.tick = 2; invalid.commands[0].sequence = 4; }
        w.size = 0;
        CHECK(cr_append(&w, &invalid));
        reader = (purr_reader){bytes, w.size, 0, false};
        CHECK(!cr_read(&reader, &cursor, &received) && cursor.next == 2 && cursor.sequence[0] == 2);
    }
    return cr_prediction_bad_payloads(boost, bad);
}

bool cr_validation(uint32_t seed, const purr_writer *log, uint32_t winner, int32_t score, uint64_t final)
{
    purr_reader stream = {log->data, log->size, 0, false};
    cr_cursor cursor = {0};
    cr_frame f;
    do { CHECK(cr_read(&stream, &cursor, &f)); } while (!f.command_count);
    CHECK(bad_messages(&f.commands[0].payload, NULL));
    uint8_t body[CR_INLINE_LIMIT + 1];
    memset(body, 0xff, sizeof body);
    cr_attachment bad = {.number = 1, .size = sizeof body, .data = body};
    purr_sha256_of(body, sizeof body, bad.digest);
    CHECK(bad_messages(&f.commands[0].payload, &bad));
    match m = {.seed = seed};
    memcpy(m.build, purr_game_simulation(&purr_game_api), sizeof m.build);
    purr_sha256_of(log->data, log->size, m.digest);
    result out = {0};
    m.build[0] ^= 1;
    CHECK(!determine(&m, log->data, log->size, &out));
    m.build[0] ^= 1;
    log->data[log->size / 2u] ^= 1;
    CHECK(!determine(&m, log->data, log->size, &out));
    log->data[log->size / 2u] ^= 1;
    // Even a recorder which sealed a truncated tail cannot produce a result.
    match incomplete = m;
    purr_sha256_of(log->data, log->size - 1u, incomplete.digest);
    CHECK(!determine(&incomplete, log->data, log->size - 1u, &out) && !out.winner);
    // Re-sealing a damaged archive must not turn a bad transfer into a skipped game command.
    while (!cursor.download && stream.at < log->size) CHECK(cr_read(&stream, &cursor, &f));
    if (cursor.download) {
        const cr_attachment *a = NULL;
        for (uint32_t i = 0; i < f.command_count; i++)
            if (f.commands[i].attachment.size) a = &f.commands[i].attachment;
        CHECK(a && a->number == 1);
        const size_t last = (size_t)(a->data - log->data) + a->size - 1u;
        log->data[last] ^= 1u;
        purr_sha256_of(log->data, log->size, incomplete.digest);
        const bool accepted = determine(&incomplete, log->data, log->size, &out);
        log->data[last] ^= 1u;
        CHECK(!accepted && !out.winner);
    }
    const uint64_t start = purr_time_now_ns();
    CHECK(determine(&m, log->data, log->size, &out));
    const uint64_t elapsed = purr_time_now_ns() - start;
    CHECK(out.winner == winner && out.score == score && out.hash == final);
    // Player claims have no path into determine(). Compare them only after computing the result.
    uint32_t wrong = 0, participants = 0;
    for (uint32_t p = 0; p < CR_PLAYERS; p++) {
        if (!(out.active & (1u << p))) continue;
        participants++;
        if (p + 1u != winner) wrong = p + 1u;
    }
    CHECK(participants >= 2 && wrong && winner && winner <= CR_PLAYERS && (out.active & (1u << (winner - 1u))));
    award row = {0};
    for (uint32_t i = 0; i < 2; i++) {
        unsigned mismatches = 0;
        for (uint32_t p = 0; p < CR_PLAYERS; p++) {
            if (!(out.active & (1u << p))) continue;
            const uint32_t claim = i || p + 1u == wrong ? wrong : winner;
            mismatches += claim != out.winner;
        }
        CHECK(mismatches == (i ? participants : 1u) && settle(&row, &out));
    }
    result conflict = out;
    conflict.winner = wrong;
    CHECK(!settle(&row, &conflict));
    CHECK(row.points[winner - 1u] == 1 && row.points[wrong - 1u] == 0);
    printf("verify_ns=%" PRIu64 "\n", elapsed);
    return true;
}
