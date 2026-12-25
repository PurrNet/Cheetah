// One build writes a world's bytes, and a delta from an earlier tick, to files; another build of the same layout
// takes them or refuses them (position_roots_transfer.cmake runs both).
//
//   make <base ticks> <ticks> <full file> <delta file>
//       prints "hash <16 hex digits>", the world's after <ticks>
//   take <thread> <base ticks> <full file> <delta file> taken <hash> | refused
//       exits 0 if the full bytes, and the delta, were taken with that hash and ticked on, or were both refused
//
// <thread> is what this thread ran before the unpack, which is what its heaps are left as (purr_text_use): a map
// is read through them, and a world's parent links are a map.
//   fresh  nothing: no world was started or ticked on this thread (the delta isn't tried: it needs a base)
//   other  a world of this build ticked to the base tick, before any entity has a parent
//   same   a world of this build ticked as far as the maker's was, with this build's own links

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"

static uint8_t *read_file(const char *path, uint32_t *size)
{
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

static bool write_file(const char *path, const uint8_t *bytes, const uint32_t size)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = fwrite(bytes, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

static purr_world one, base, back;

static int make(char **argv)
{
    const int base_ticks = atoi(argv[2]), ticks = atoi(argv[3]);
    purr_world_init(&one, 1.0f);
    for (int i = 0; i < base_ticks; i++) purr_world_tick(&one);
    purr_world_copy(&base, &one);
    for (int i = base_ticks; i < ticks; i++) purr_world_tick(&one);
    const uint32_t size = purr_world_pack(&one, NULL, 0);
    uint8_t *bytes = malloc(size);
    if (!bytes || purr_world_pack(&one, bytes, size) != size || !write_file(argv[4], bytes, size)) return 1;
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&one, &base, NULL, 0, &delta_size);
    if (!delta || !delta_size || !write_file(argv[5], delta, delta_size)) return 1;
    printf("hash %016" PRIx64 "\n", purr_world_hash(&one));
    return 0;
}

// Whether what happened is what was expected: refused, or taken with the hash and good for two more ticks
static bool as_expected(const char *what, const bool taken, const bool expect_taken, const uint64_t hash)
{
    if (taken != expect_taken) {
        printf("%s: %s, expected %s\n", what, taken ? "taken" : "refused", expect_taken ? "taken" : "refused");
        return false;
    }
    if (!taken) return true;
    if (purr_world_hash(&back) != hash) {
        printf("%s: taken with hash %016" PRIx64 ", expected %016" PRIx64 "\n", what, purr_world_hash(&back), hash);
        return false;
    }
    for (int i = 0; i < 2; i++) purr_world_tick(&back);
    purr_world_free(&back);
    return true;
}

static int take(const int argc, char **argv)
{
    const char *thread = argv[2];
    const int base_ticks = atoi(argv[3]);
    const bool expect_taken = strcmp(argv[6], "taken") == 0;
    const uint64_t hash = expect_taken && argc > 7 ? strtoull(argv[7], NULL, 16) : 0;
    uint32_t size, delta_size;
    uint8_t *bytes = read_file(argv[4], &size), *delta = read_file(argv[5], &delta_size);
    if (!bytes || !size || !delta || !delta_size) {
        printf("could not read %s or %s\n", argv[4], argv[5]);
        return 1;
    }
    const bool fresh = strcmp(thread, "fresh") == 0, same = strcmp(thread, "same") == 0;
    if (!fresh) {
        purr_world_init(&one, 1.0f);
        for (int i = 0; i < base_ticks; i++) purr_world_tick(&one);
        purr_world_copy(&base, &one);
        if (same) purr_world_tick(&one);
    }
    bool ok = as_expected("the full bytes", purr_world_unpack(&back, bytes, size), expect_taken, hash);
    if (!fresh) {
        purr_text_use(&one.heap, NULL); // What the thread's heaps were before the full bytes were taken and ticked
        ok = as_expected("the delta", purr_world_unpack_delta(&back, &base, delta, delta_size), expect_taken, hash) && ok;
    }
    return ok ? 0 : 1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc == 6 && strcmp(argv[1], "make") == 0) return make(argv);
    if (argc >= 7 && strcmp(argv[1], "take") == 0) return take(argc, argv);
    printf("usage: make <base ticks> <ticks> <full> <delta> | take <fresh|other|same> <base ticks> <full> <delta> taken <hash> | refused\n");
    return 2;
}
