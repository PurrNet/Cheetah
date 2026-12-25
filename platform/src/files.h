#pragma once

// Files the platform layer reads and writes for itself, beside a game's own (io.c).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The game's temporary cache folder, once the host named the game
// (purr_platform_io_init), else NULL. Another string, at another address,
// once another game is named.
const char *purr_platform_cache_folder(void);

#ifndef __wasm__
// A whole file, of `limit` bytes at most (purr_alloc's, which the caller
// frees), or NULL where there's none or it's bigger.
uint8_t *purr_file_read_whole(const char *path, size_t limit, size_t *size);
// The game's folder of saved data (purr_io.persistent_data_path) by its app
// ID, or `directory` (--data-dir) made absolute, made where it wasn't:
// purr_alloc's, which the caller frees, or NULL where it can't be made.
char *purr_platform_data_folder(const char *app_id, const char *directory);
// A file written whole, in place of what was there only once all of it is:
// a program stopped halfway, or another writing it too, leaves a whole one.
bool purr_file_write_whole(const char *path, const void *data, size_t size);
#endif
