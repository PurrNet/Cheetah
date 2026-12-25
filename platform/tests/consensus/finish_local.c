// The supervisor owns the sockets. Each player gets just the closed ticks,
// and the independent replay gets the sealed record without any claims.
#include "finish_local.h"
#include "client.h"
#include "trace.h"
#include "transcript.h"
#include "purr/sha256.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void hex(const uint8_t *bytes, uint32_t size)
{
    for (uint32_t i = 0; i < size; i++) printf("%02x", bytes[i]);
}

// Two players join at the start and stay through the finish. There are no
// commands. Reject an invalid sample rather than treating it as missing.
static bool apply_next(purr_reader *reader, cr_cursor *cursor, purr_world *world,
                       purr_event_log *events, uint64_t *hash)
{
    cr_frame frame;
    if (cursor->next >= CR_TICKS || purr_game_api.ended(world) || !cr_read(reader, cursor, &frame) ||
        frame.active != 3 || frame.event_count != (frame.tick ? 0u : 2u) || frame.command_count) return false;
    for (uint32_t slot = 0; slot < 2; slot++) {
        purr_input input;
        if (frame.inputs[slot].size && !cr_input(&frame.inputs[slot], &input)) return false;
    }
    if (!cr_apply_events(world, &frame, NULL, hash, events) || (uint32_t)world->Race.ticks != cursor->next)
        return false;
    if (!purr_game_api.ended(world)) return !world->Race.winner.id && (!events || !events->count);
    return world->Race.winner.id >= 1 && world->Race.winner.id <= 2 && world->Race.score >= 5;
}

static bool play_finish(purr_world *world, uint32_t slot, purr_event_log *events)
{
    const Stride input = {.step = (int32_t)slot};
    uint8_t bytes[CR_FRAME_BYTES];
    const uint32_t size = purr_game_api.write_input(&input, bytes, CR_BYTES);
    if (!size) return false;
    fputs("{\"input\":\"", stdout);
    hex(bytes, size);
    puts("\"}");
    if (fflush(stdout)) return false;

    purr_sha256 digest;
    purr_sha256_init(&digest);
    cr_cursor cursor = {0};
    while (cursor.next < CR_TICKS) {
        if (fread(bytes, 1, 4, stdin) != 4) return false;
        purr_reader length = {bytes, 4, 0, false};
        const uint32_t n = purr_read_u32(&length);
        if (!n || n > sizeof bytes || fread(bytes, 1, n, stdin) != n) return false;
        purr_reader reader = {bytes, n, 0, false};
        uint64_t hash;
        if (!apply_next(&reader, &cursor, world, events, &hash) || reader.at != n) return false;
        purr_sha256_add(&digest, bytes, n);
        const bool ended = purr_game_api.ended(world);
        if (ended && !cr_show_win(world, events, slot)) return false;
        printf("{\"tick\":%u,\"hash\":\"%016" PRIx64 "\"", cursor.next - 1u, hash);
        if (ended) {
            uint8_t seal[32];
            purr_sha256_end(&digest, seal);
            printf(",\"winner\":%u,\"score\":%d,\"digest\":\"", world->Race.winner.id, world->Race.score);
            hex(seal, sizeof seal);
            putchar('"');
        }
        puts("}");
        if (fflush(stdout)) return false;
        if (ended) return true;
    }
    return false;
}

static bool verify_finish(purr_world *world, uint8_t *bytes, uint32_t limit)
{
    uint8_t header[68], digest[32];
    if (fread(header, 1, sizeof header, stdin) != sizeof header ||
        memcmp(header + 4, purr_game_simulation(&purr_game_api), 32)) return false;
    purr_reader metadata = {header, sizeof header, 0, false};
    const uint32_t seed = purr_read_u32(&metadata);
    const size_t size = fread(bytes, 1, limit + 1u, stdin);
    if (!seed || !size || size > limit || ferror(stdin)) return false;
    purr_sha256_of(bytes, size, digest);
    if (memcmp(header + 36, digest, sizeof digest) || !cr_start(world, seed)) return false;

    purr_reader reader = {bytes, (uint32_t)size, 0, false};
    cr_cursor cursor = {0};
    uint64_t hashes[CR_TICKS];
    while (!purr_game_api.ended(world)) {
        if (cursor.next >= CR_TICKS || !apply_next(&reader, &cursor, world, NULL, &hashes[cursor.next]))
            return false;
    }
    if (reader.at != size || !cursor.next) return false;
    printf("{\"ticks\":%u,\"winner\":%u,\"score\":%d,\"hash\":\"%016" PRIx64 "\",\"hashes\":[",
           cursor.next, world->Race.winner.id, world->Race.score, hashes[cursor.next - 1u]);
    for (uint32_t i = 0; i < cursor.next; i++) printf("%s\"%016" PRIx64 "\"", i ? "," : "", hashes[i]);
    puts("]}");
    return !fflush(stdout);
}

int cr_finish_local(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[3], "--build-id")) {
        hex(purr_game_simulation(&purr_game_api), 32);
        putchar('\n');
        return 0;
    }
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0) return 1;
#endif
    purr_world world = {0};
    bool ok;
    if (argc == 4 && !strcmp(argv[3], "--verify-finish")) {
        const uint32_t limit = CR_TICKS * CR_FRAME_BYTES;
        uint8_t *record = malloc(limit + 1u);
        ok = record && verify_finish(&world, record, limit);
        free(record);
    } else if (argc == 6 && !strcmp(argv[3], "--play-finish")) {
        if ((strcmp(argv[4], "0") && strcmp(argv[4], "1")) || *argv[5] < '1' || *argv[5] > '9') return 2;
        char *end;
        const unsigned long long seed = strtoull(argv[5], &end, 10);
        if (*end || seed > INT32_MAX) return 2;
        purr_event_log events = {.taken = true};
        ok = cr_start(&world, (uint32_t)seed) && play_finish(&world, (uint32_t)(*argv[4] - '0'), &events);
        purr_event_log_free(&events);
    } else return 2;
    purr_world_free(&world);
    return ok ? 0 : 1;
}
