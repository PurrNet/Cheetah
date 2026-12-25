#pragma once

// Work done on every processor while purrc waits: what's made ahead of the pack, as levels of detail
// (mesh_lod.c) and the assets' files read and decoded (asset_files.c), each item on one thread, so what an item
// comes to is the same whichever thread it's on.

#include <stdint.h>

// Calls work(context, i) once for each i below `count`, on as many threads as there are processors (the caller's
// among them; `most` at the most where it isn't 0), and returns when every one has returned. Work must touch
// nothing another item does, and no diagnostics. The arena it may use: each thread started here allocates from
// blocks of its own (arena_thread), which last as the arena's do.
void build_threads_each(uint32_t count, uint32_t most, void (*work)(void *context, uint32_t i), void *context);

// arena_reset, by a thread of its own while the caller goes on: a big game's is two hundred megabytes, which take the
// system a while to have back. One at a time, and the program's end waits for it.
void build_threads_release_arena(void);
