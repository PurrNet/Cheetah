// A build of e2e/position_held.purr writes a world three ways: its bytes, a delta from an earlier tick, and a delta
// from nothing. Another build of the same layout takes each or refuses each (position_held.cmake runs them).
//
//   make <mode> <base ticks> <ticks> <prefix>
//       writes <prefix>.full, <prefix>.delta and <prefix>.bare, and prints "hash <16 hex digits>", the world's
//       after <ticks>. <mode> is what the game's Mode() answers: which thing no taker's code does the maker did
//   late <base ticks> <ticks> <prefix>
//       writes <prefix>.full, the world's bytes with the parent of one link written as an entity born after every
//       entity the world has made, and <prefix>.delta, a delta to that world from the base. For a build that
//       holds no link, which is what takes the changed bytes back to pack the delta
//   take <base ticks> <prefix> taken <hash> | refused
//       exits 0 if each of the files that are there was taken with that hash and ticked on, or each refused.
//       Built with PURR_PARENT_STATS it prints "held <by what changed> <whole> <links looked up>" for the delta

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

#ifdef PURR_PARENT_STATS
extern uint64_t purr_parents_stats[4];
#endif

static int32_t mode;

int32_t Mode(void)
{
    return mode;
}

static uint8_t *read_file(const char *prefix, const char *kind, uint32_t *size)
{
    char path[1024];
    snprintf(path, sizeof path, "%s.%s", prefix, kind);
    *size = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *bytes = malloc(n > 0 ? (size_t)n : 1);
    if (bytes && n > 0 && fread(bytes, 1, (size_t)n, f) == (size_t)n) *size = (uint32_t)n;
    fclose(f);
    return bytes;
}

static bool write_file(const char *prefix, const char *kind, const uint8_t *bytes, const uint32_t size)
{
    char path[1024];
    snprintf(path, sizeof path, "%s.%s", prefix, kind);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = fwrite(bytes, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

static purr_world one, base, back;

static void run(const int base_ticks, const int ticks)
{
    purr_world_init(&one, 1.0f);
    for (int i = 0; i < base_ticks; i++) purr_world_tick(&one);
    purr_world_copy(&base, &one);
    for (int i = base_ticks; i < ticks; i++) purr_world_tick(&one);
}

static uint8_t *whole(const purr_world *w, uint32_t *size)
{
    *size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(*size ? *size : 1);
    if (bytes && purr_world_pack(w, bytes, *size) != *size) *size = 0;
    return bytes;
}

static int make(char **argv)
{
    mode = atoi(argv[2]);
    run(atoi(argv[3]), atoi(argv[4]));
    uint32_t size, delta_size = 0, bare_size = 0;
    const uint8_t *bytes = whole(&one, &size);
    if (!bytes || !size || !write_file(argv[5], "full", bytes, size)) return 1;
    const uint8_t *delta = purr_world_pack_delta(&one, &base, NULL, 0, &delta_size);
    if (!delta || !delta_size || !write_file(argv[5], "delta", delta, delta_size)) return 1;
    const uint8_t *bare = purr_world_pack_delta(&one, NULL, NULL, 0, &bare_size);
    if (!bare || !bare_size || !write_file(argv[5], "bare", bare, bare_size)) return 1;
    printf("hash %016" PRIx64 "\n", purr_world_hash(&one));
    return 0;
}

static int late(char **argv)
{
    run(atoi(argv[2]), atoi(argv[3]));
    uint32_t size, delta_size = 0;
    uint8_t *bytes = whole(&one, &size);
    if (!bytes || !size) return 1;
    // The link's entry is its child's key and then its parent's: nothing else in a world has the two side by side
    // in that order (the game's singleton has the parent first)
    purr_entity pair[2] = {one.Fleet.drone, one.Fleet.hull};
    uint32_t found = 0, at = 0;
    for (uint32_t i = 0; i + sizeof pair <= size; i++) {
        if (memcmp(bytes + i, pair, sizeof pair) != 0) continue;
        found++;
        at = i;
    }
    if (found != 1) {
        printf("the link was found %u times in the world's bytes, expected once\n", found);
        return 1;
    }
    pair[1].birth += 1000u; // No entity of this world: born after the last it made
    memcpy(bytes + at, pair, sizeof pair);
    if (!write_file(argv[4], "full", bytes, size)) return 1;
    if (!purr_world_unpack(&back, bytes, size)) {
        printf("this build refused the bytes it changed: it has to hold no link\n");
        return 1;
    }
    const uint8_t *delta = purr_world_pack_delta(&back, &base, NULL, 0, &delta_size);
    if (!delta || !delta_size || !write_file(argv[4], "delta", delta, delta_size)) return 1;
    printf("hash %016" PRIx64 "\n", purr_world_hash(&back));
    return 0;
}

// Whether what happened is what was expected: refused, or taken with the hash and good for two more ticks
static bool as_expected(const char *what, const bool taken, const bool expect_taken, const uint64_t hash)
{
    if (taken != expect_taken) {
        printf("%s: %s, expected %s\n", what, taken ? "taken" : "refused", expect_taken ? "taken" : "refused");
        if (taken) purr_world_free(&back);
        return false;
    }
    if (!taken) return true;
    if (hash && purr_world_hash(&back) != hash) {
        printf("%s: taken with hash %016" PRIx64 ", expected %016" PRIx64 "\n", what, purr_world_hash(&back), hash);
        return false;
    }
    for (int i = 0; i < 2; i++) purr_world_tick(&back);
    purr_world_free(&back);
    return true;
}

static int take(const int argc, char **argv)
{
    const bool expect_taken = strcmp(argv[4], "taken") == 0;
    const uint64_t hash = expect_taken && argc > 5 ? strtoull(argv[5], NULL, 16) : 0;
    uint32_t size, delta_size, bare_size;
    uint8_t *bytes = read_file(argv[3], "full", &size), *delta = read_file(argv[3], "delta", &delta_size);
    uint8_t *bare = read_file(argv[3], "bare", &bare_size);
    if (!size && !delta_size && !bare_size) {
        printf("nothing to take at %s\n", argv[3]);
        return 1;
    }
    const int base_ticks = atoi(argv[2]);
    run(base_ticks, base_ticks + 1);
    bool ok = true;
    if (size) ok = as_expected("the full bytes", purr_world_unpack(&back, bytes, size), expect_taken, hash) && ok;
    if (delta_size) {
        purr_text_use(&one.heap, NULL); // What the thread's heaps were before the full bytes were taken and ticked
#ifdef PURR_PARENT_STATS
        memset(purr_parents_stats, 0, sizeof purr_parents_stats);
#endif
        const bool taken = purr_world_unpack_delta(&back, &base, delta, delta_size);
#ifdef PURR_PARENT_STATS
        printf("held %" PRIu64 " %" PRIu64 " %" PRIu64 "\n", purr_parents_stats[0], purr_parents_stats[1], purr_parents_stats[2]);
#endif
        ok = as_expected("the delta", taken, expect_taken, hash) && ok;
    }
    if (bare_size) {
        purr_text_use(&one.heap, NULL);
        ok = as_expected("the delta from nothing", purr_world_unpack_delta(&back, NULL, bare, bare_size), expect_taken, hash) && ok;
    }
    free(bytes);
    free(delta);
    free(bare);
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc == 6 && strcmp(argv[1], "make") == 0) return make(argv);
    if (argc == 5 && strcmp(argv[1], "late") == 0) return late(argv);
    if (argc >= 5 && strcmp(argv[1], "take") == 0) return take(argc, argv);
    printf("usage: make <mode> <base ticks> <ticks> <prefix> | late <base ticks> <ticks> <prefix> | take <base ticks> <prefix> taken <hash> | refused\n");
    return 2;
}
