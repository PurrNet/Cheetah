#pragma once

// A zip in memory, as tools/release.mjs makes purr's (unpack.c)

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum purr_unpack_end {
    PURR_UNPACK_DONE,
    PURR_UNPACK_BROKEN,  // `why` says how
    PURR_UNPACK_OUTSIDE, // A file would land outside the folder it's unpacked in: `why` has its name, and nothing was given
    PURR_UNPACK_LEFT,    // `each` said so
} purr_unpack_end;

// A file, whole. `mode` is the Unix one the zip has for it, 0 for none.
typedef bool (*purr_unpack_file)(void *user, const char *name, const uint8_t *data, uint64_t size, uint32_t mode);

purr_unpack_end purr_unpack(const uint8_t *zip, uint64_t size, purr_unpack_file each, void *user, char *why, size_t capacity);
