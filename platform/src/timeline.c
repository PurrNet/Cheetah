// A match's ticks, recorded, kept and shown again (purr/timeline.h).

#include "purr/timeline.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/migrate.h"
#include "purr/page.h"
#include "purr/recording.h"

#define KEEP_DEFAULT 600u
// Bytes of records kept: past them the recording starts again from the first
// world it keeps, so a long run doesn't grow without end (64 MiB is hours of a
// match whose ticks take a few dozen bytes each)
#define RECORDS_MOST ((size_t)64u << 20)

// A recording as bytes: "PURRTIME", the version, the game's layout hash and
// simulation, the tick rate, the player, the first tick, how its worlds are
// packed (1 as a delta from nothing, purr_game.pack_delta, which every
// platform reads; 2 as the raw world, for a game without one), the layout it
// was recorded with (purr_layout_pack: its size, 0 for none, and bytes), its
// first world, the records, each its size and bytes, then the jumps (the
// worlds a debugger made the match go back to), each its tick and its world.
// Numbers are little-endian u32s and u64s. A world is its size and bytes as
// packed, then its size and bytes as its layout has them
// (purr_game.pack_world; size 0 without a layout), which a build of another
// layout carries over by name. Version 1 had no layout and no second form of
// a world, and still loads into a build of its layout. Version 2 is the one
// saved whole (purr_timeline_save): its records counted before them, its
// jumps after. Version 3 is written as the match runs (purr/recording.h,
// which writes the head of both): its records aren't counted, and go to a
// size of 0 (closed) or to the end of the bytes (its host stopped, or is
// still writing: a record cut short there is left out), and it has no jumps.
static const char MAGIC[8] = {'P', 'U', 'R', 'R', 'T', 'I', 'M', 'E'};
#define VERSION PURR_RECORDING_WHOLE
#define STREAMED PURR_RECORDING_STREAMED
#define PACKED_DELTA 1u
#define PACKED_RAW 2u

// Records lie one after another in blocks, of up to this many and this many
// bytes (or one longer record). Most are a few dozen bytes, so an allocation
// each would take more than the records do.
#define BLOCK_RECORDS 256u
#define BLOCK_BYTES (64u << 10)

typedef struct record_block {
    uint8_t *bytes;
    uint32_t size, room;
    uint32_t first, count;        // The tick of its first record, and how many it has
    uint32_t ends[BLOCK_RECORDS]; // Where each ends, and the next begins
} record_block;

typedef struct kept {
    void *world;
    uint32_t tick;
    bool used;
    purr_event_log heard; // A match followed: what the tick that made it sent (purr_timeline_follow)
    void **beside;        // ...and a sharded one's other worlds drawn beside it, with their shards
    uint32_t *beside_shards;
    uint32_t beside_count, beside_room;
} kept;

// The match went on from `world` as tick `tick`'s, whatever replaying makes of it (purr_timeline_cut)
typedef struct jump {
    uint32_t tick;
    void *world;
} jump;

// A world left on the way to one made again, for a tick before that one to be made from. Each is at least halfway from
// the one before it to that tick, so they're few, and going back replays few ticks for each it goes back
typedef struct waypoint {
    uint32_t tick;
    void *world;
} waypoint;

#define WAYPOINTS_MOST 32u // The halvings of a uint32_t of ticks

struct purr_timeline {
    const purr_game *game;
    const purr_layout *layout; // The game's, which its recordings carry (purr_timeline_desc.layout), or NULL
    const purr_jobs *jobs;
    uint32_t keep;
    bool unchecked;  // A recording of another layout, carried over: its ticks' hashes aren't of this build's worlds
    bool started;
    bool following;  // A match another machine runs: no records, the worlds kept alone (purr_timeline_follow)
    uint32_t first;  // The tick it starts at...
    void *start;     // ...and its world
    record_block **blocks; // The records of the ticks from first on (the first block may start before it)...
    uint32_t block_count, block_room;
    uint32_t count;        // ...how many
    size_t record_bytes;   // ...and the blocks' bytes of them
    jump *jumps;     // In the order of their ticks, after first
    uint32_t jump_count;
    kept *kept;      // The worlds of the latest ticks made, by tick % keep: those from made + 1 - keep to made
    uint32_t made;
    uint32_t server_next; // The server's tick whose record comes next (UINT32_MAX: whichever, after a cut)
    void *seek;      // A world made again, from the start or a waypoint, before the ones kept...
    uint32_t seek_tick;
    bool seeking;    // ...while it's at seek_tick
    waypoint waypoints[WAYPOINTS_MOST]; // ...those left on its way, in the order of their ticks
    uint32_t waypoint_count;
    void *seek_before; // ...and the one it was made from, for what its tick sent (purr_timeline_heard)
    bool seek_had;     // ...while that's the world after seek_tick - 1 ticks
    purr_timeline_check check;
    void *shadow;          // A desync check's world, made again tick by tick from the records (purr_timeline_verify)...
    uint32_t shadow_tick;  // ...the world after this many ticks
    bool shadow_differs;   // ...which isn't the match's: the next check takes the match's, once this one is read
};

static void *new_world(const purr_timeline *t)
{
    void *world = calloc(1, t->game->world_size ? t->game->world_size : 1u);
    if (!world) purr_out_of_memory();
    return world;
}

static void drop_world(const purr_timeline *t, void *world)
{
    if (!world) return;
    if (t->game->free_world) t->game->free_world(world);
    free(world);
}

static void drop_beside(const purr_timeline *t, kept *k)
{
    for (uint32_t i = 0; i < k->beside_count; i++) drop_world(t, k->beside[i]);
    k->beside_count = 0;
}

static void drop_last_waypoint(purr_timeline *t)
{
    drop_world(t, t->waypoints[--t->waypoint_count].world);
}

static void stop_seeking(purr_timeline *t)
{
    t->seeking = false;
    while (t->waypoint_count) drop_last_waypoint(t);
}

static void drop_jumps_after(purr_timeline *t, const uint32_t tick)
{
    while (t->jump_count && t->jumps[t->jump_count - 1u].tick > tick) {
        t->jump_count--;
        drop_world(t, t->jumps[t->jump_count].world);
    }
}

static void drop_block(purr_timeline *t, record_block *b)
{
    t->record_bytes -= b->size;
    free(b->bytes);
    free(b);
}

// The record of `tick`, one it has: what went into the tick after `tick` ticks
static const uint8_t *record_at(const purr_timeline *t, const uint32_t tick, uint32_t *size)
{
    uint32_t low = 0, high = t->block_count;
    while (high - low > 1u) { // The last block that starts at or before it
        const uint32_t middle = low + (high - low) / 2u;
        if (t->blocks[middle]->first <= tick) low = middle;
        else high = middle;
    }
    const record_block *b = t->blocks[low];
    const uint32_t k = tick - b->first, from = k ? b->ends[k - 1u] : 0u;
    *size = b->ends[k] - from;
    return b->bytes + from;
}

// The records from `tick`'s on let go
static void drop_records_from(purr_timeline *t, const uint32_t tick)
{
    while (t->block_count && t->blocks[t->block_count - 1u]->first >= tick) drop_block(t, t->blocks[--t->block_count]);
    if (t->block_count) {
        record_block *b = t->blocks[t->block_count - 1u];
        if (tick - b->first < b->count) {
            b->count = tick - b->first;
            t->record_bytes -= b->size - b->ends[b->count - 1u];
            b->size = b->ends[b->count - 1u];
        }
    }
    t->count = tick - t->first;
}

// The records before `tick`'s let go, with every block that has no other
static void drop_records_before(purr_timeline *t, const uint32_t tick)
{
    uint32_t gone = 0;
    while (gone < t->block_count && tick - t->blocks[gone]->first >= t->blocks[gone]->count) drop_block(t, t->blocks[gone++]);
    if (gone) memmove(t->blocks, t->blocks + gone, (size_t)(t->block_count - gone) * sizeof *t->blocks);
    t->block_count -= gone;
    t->count -= tick - t->first;
}

// Everything it has let go, but its kept slots' room
static void clear(purr_timeline *t)
{
    drop_world(t, t->start);
    t->start = NULL;
    drop_world(t, t->seek);
    t->seek = NULL;
    stop_seeking(t);
    drop_world(t, t->seek_before);
    t->seek_before = NULL;
    t->seek_had = false;
    drop_world(t, t->shadow);
    t->shadow = NULL;
    t->shadow_tick = 0;
    t->shadow_differs = false;
    for (uint32_t i = 0; i < t->keep; i++) {
        drop_world(t, t->kept[i].world);
        purr_event_log_free(&t->kept[i].heard);
        drop_beside(t, &t->kept[i]);
        free(t->kept[i].beside);
        free(t->kept[i].beside_shards);
        t->kept[i] = (kept){0};
    }
    t->following = false;
    while (t->block_count) drop_block(t, t->blocks[--t->block_count]);
    t->count = 0;
    drop_jumps_after(t, 0);
    t->started = false;
    t->first = t->made = 0;
    t->check = (purr_timeline_check){0};
}

purr_timeline *purr_timeline_create(const purr_timeline_desc *desc)
{
    if (!desc || !desc->game || !desc->game->copy_world) return NULL;
    purr_timeline *t = calloc(1, sizeof *t);
    if (!t) return NULL;
    t->game = desc->game;
    t->layout = desc->layout;
    t->jobs = desc->jobs;
    t->keep = desc->keep ? desc->keep : KEEP_DEFAULT;
    if (t->keep < 2u) t->keep = 2u; // A tick's world and the one it's made from
    t->kept = calloc(t->keep, sizeof *t->kept);
    if (!t->kept) {
        free(t);
        return NULL;
    }
    return t;
}

void purr_timeline_destroy(purr_timeline *t)
{
    if (!t) return;
    clear(t);
    free(t->blocks);
    free(t->jumps);
    free(t->kept);
    free(t);
}

static void *kept_at(const purr_timeline *t, const uint32_t tick)
{
    const kept *k = &t->kept[tick % t->keep];
    return k->used && k->tick == tick ? k->world : NULL;
}

// The slot for `tick`'s world, emptied of the one it had
static void *slot_for(purr_timeline *t, const uint32_t tick)
{
    kept *k = &t->kept[tick % t->keep];
    if (!k->world) k->world = new_world(t);
    k->used = false;
    k->tick = tick;
    purr_event_log_clear(&k->heard);
    drop_beside(t, k);
    return k->world;
}

static void keep_world(purr_timeline *t, const uint32_t tick, const void *world)
{
    void *to = slot_for(t, tick);
    t->game->copy_world(to, world);
    t->kept[tick % t->keep].used = true;
}

static const jump *jump_at(const purr_timeline *t, const uint32_t tick)
{
    for (uint32_t i = 0; i < t->jump_count; i++) {
        if (t->jumps[i].tick == tick) return &t->jumps[i];
    }
    return NULL;
}

static void add_jump(purr_timeline *t, const uint32_t tick, const void *world)
{
    jump *grown = realloc(t->jumps, ((size_t)t->jump_count + 1u) * sizeof *grown);
    if (!grown) purr_out_of_memory();
    t->jumps = grown;
    void *copy = new_world(t);
    t->game->copy_world(copy, world);
    t->jumps[t->jump_count++] = (jump){tick, copy};
}

uint32_t purr_timeline_kept(const purr_timeline *t)
{
    if (!t || !t->started) return 0;
    const uint32_t from = t->made + 1u >= t->keep ? t->made + 1u - t->keep : 0u;
    return from > t->first ? from : t->first;
}

void purr_timeline_begin(purr_timeline *t, const void *world, const uint32_t tick)
{
    if (!t || !world) return;
    clear(t);
    t->started = true;
    t->first = t->made = tick;
    t->server_next = tick;
    t->start = new_world(t);
    t->game->copy_world(t->start, world);
    keep_world(t, tick, world);
    t->check.checked = tick;
}

static void fit_block(record_block *b, const uint32_t room)
{
    uint8_t *bytes = realloc(b->bytes, room);
    if (!bytes) purr_out_of_memory();
    b->bytes = bytes;
    b->room = room;
}

static void add_record(purr_timeline *t, const uint8_t *record, const uint32_t size)
{
    record_block *b = t->block_count ? t->blocks[t->block_count - 1u] : NULL;
    if (!b || b->count == BLOCK_RECORDS || size > BLOCK_BYTES || b->size > BLOCK_BYTES - size) {
        if (b && b->size && b->size < b->room) fit_block(b, b->size); // Full
        if (t->block_count == t->block_room) {
            const uint32_t room = t->block_room ? 2u * t->block_room : 16u;
            record_block **blocks = realloc(t->blocks, room * sizeof *blocks);
            if (!blocks) purr_out_of_memory();
            t->blocks = blocks;
            t->block_room = room;
        }
        b = calloc(1, sizeof *b);
        if (!b) purr_out_of_memory();
        b->first = t->first + t->count;
        t->blocks[t->block_count++] = b;
    }
    const uint32_t end = b->size + size;
    if (!b->bytes || end > b->room) {
        const uint32_t twice = b->room ? 2u * b->room : 1024u;
        fit_block(b, end > twice ? end : twice);
    }
    if (size) memcpy(b->bytes + b->size, record, size);
    b->size = b->ends[b->count++] = end;
    t->count++;
    t->record_bytes += size;
}

// The recording starts again from the first world it keeps, letting the records (and jumps) before it go
static void trim(purr_timeline *t)
{
    const uint32_t from = purr_timeline_kept(t);
    const void *world = kept_at(t, from);
    if (from <= t->first || !world) return;
    t->game->copy_world(t->start, world);
    drop_records_before(t, from);
    uint32_t kept_jumps = 0;
    for (uint32_t i = 0; i < t->jump_count; i++) {
        if (t->jumps[i].tick > from) t->jumps[kept_jumps++] = t->jumps[i];
        else drop_world(t, t->jumps[i].world); // The start is what it made
    }
    t->jump_count = kept_jumps;
    t->first = from;
    stop_seeking(t);
    if (t->check.checked < from) t->check.checked = from;
}

void purr_timeline_tick(purr_timeline *t, const uint32_t tick, const uint8_t *record, const uint32_t size, const void *world)
{
    if (!t || !t->started || t->following || !record || !world || t->made != t->first + t->count) return;
    if (t->server_next != UINT32_MAX && tick != t->server_next) return;
    t->server_next = tick + 1u;
    add_record(t, record, size);
    keep_world(t, t->made + 1u, world);
    t->made++;
    t->check.checked = t->made; // The server made it: it's its own world
    if (t->record_bytes > RECORDS_MOST) trim(t);
}

void purr_timeline_follow(purr_timeline *t, const uint32_t tick, const void *world, const purr_event_log *heard)
{
    if (!t || !world) return;
    if (!t->started || !t->following || tick != t->made + 1u) { // From here: nothing says what came between
        purr_timeline_begin(t, world, tick);
        t->following = true;
        return;
    }
    keep_world(t, tick, world);
    purr_event_log *log = &t->kept[tick % t->keep].heard;
    uint32_t at = 0;
    for (const purr_heard *one; heard && (one = purr_event_log_next(heard, &at));) purr_event_log_copy(log, heard, one, one->as);
    t->made = tick;
    t->first = purr_timeline_kept(t); // Nothing before the worlds it keeps
    t->check.checked = tick;
}

void purr_timeline_follow_beside(purr_timeline *t, const uint32_t tick, const uint32_t count, const void *const *worlds,
                                 const uint32_t *shards)
{
    if (!t || !t->started || !t->following || tick != t->made) return;
    kept *k = &t->kept[tick % t->keep];
    if (!k->used || k->tick != tick) return;
    drop_beside(t, k);
    if (count > k->beside_room) {
        void **grown = realloc(k->beside, count * sizeof *grown);
        if (!grown) purr_out_of_memory();
        k->beside = grown;
        uint32_t *numbers = realloc(k->beside_shards, count * sizeof *numbers);
        if (!numbers) purr_out_of_memory();
        k->beside_shards = numbers;
        k->beside_room = count;
    }
    for (uint32_t i = 0; i < count; i++) {
        k->beside[i] = new_world(t);
        t->game->copy_world(k->beside[i], worlds[i]);
        k->beside_shards[i] = shards[i];
    }
    k->beside_count = count;
}

uint32_t purr_timeline_beside(const purr_timeline *t, const uint32_t tick, const void **worlds, uint32_t *shards,
                              const uint32_t capacity)
{
    if (!t || !t->started) return 0;
    const kept *k = &t->kept[tick % t->keep];
    if (!k->used || k->tick != tick) return 0;
    const uint32_t count = k->beside_count < capacity ? k->beside_count : capacity;
    for (uint32_t i = 0; i < count; i++) {
        worlds[i] = k->beside[i];
        shards[i] = k->beside_shards[i];
    }
    return count;
}

bool purr_timeline_follows(const purr_timeline *t)
{
    return t && t->started && t->following;
}

static void recorder_begin(void *user, const void *world, const uint32_t tick)
{
    purr_timeline_begin(user, world, tick);
}

static void recorder_tick(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size, const void *world)
{
    purr_timeline_tick(user, tick, record, size, world);
}

static void recorder_verified(void *user, const uint32_t tick, const void *world, const purr_event_log *heard)
{
    purr_timeline_follow(user, tick, world, heard);
}

static void recorder_beside(void *user, const uint32_t tick, const uint32_t count, const void *const *worlds,
                            const uint32_t *shards)
{
    purr_timeline_follow_beside(user, tick, count, worlds, shards);
}

purr_session_recorder purr_timeline_recorder(purr_timeline *t)
{
    return (purr_session_recorder){.user = t, .begin = recorder_begin, .tick = recorder_tick, .verified = recorder_verified,
                                   .beside = recorder_beside};
}

void purr_timeline_set_game(purr_timeline *t, const purr_game *game)
{
    if (!t || !game) return;
    // What a followed match's ticks sent is laid out as the build that heard it has it: not this one's to hear
    for (uint32_t i = 0; t->game != game && i < t->keep; i++) purr_event_log_clear(&t->kept[i].heard);
    if (t->game != game) stop_seeking(t); // What's made again is made by this one
    t->game = game;
}

void purr_timeline_set_layout(purr_timeline *t, const purr_layout *layout)
{
    if (t) t->layout = layout;
}

bool purr_timeline_started(const purr_timeline *t)
{
    return t && t->started;
}

uint32_t purr_timeline_first(const purr_timeline *t)
{
    return t && t->started ? t->first : 0u;
}

uint32_t purr_timeline_last(const purr_timeline *t)
{
    return !t || !t->started ? 0u : t->following ? t->made : t->first + t->count;
}

uint32_t purr_timeline_made(const purr_timeline *t)
{
    return t && t->started ? t->made : 0u;
}

const uint8_t *purr_timeline_record(const purr_timeline *t, const uint32_t tick, uint32_t *size)
{
    if (size) *size = 0;
    if (!t || !t->started || t->following || tick <= t->first || tick - t->first > t->count) return NULL;
    uint32_t bytes;
    const uint8_t *record = record_at(t, tick - 1u, &bytes);
    if (size) *size = bytes;
    return record;
}

// `world`, the world after `tick` ticks, made the world after the next, and that world jumped to where the match
// went on from there: false for a record this build can't replay
static bool replay(purr_timeline *t, void *world, const uint32_t tick)
{
    uint64_t expected = 0, got = 0;
    uint32_t size;
    const uint8_t *record = record_at(t, tick, &size);
    const purr_replay_result result = purr_replay_check(t->game, world, record, size, t->jobs, &expected, &got);
    const uint32_t made = tick + 1u;
    if (result == PURR_REPLAY_UNREADABLE) {
        if (!t->check.unreadable || made < t->check.unreadable) t->check.unreadable = made;
        return false;
    }
    if (!t->unchecked && result == PURR_REPLAY_DIFFERENT && (!t->check.differs || made < t->check.differs)) {
        t->check.differs = made;
        t->check.expected = expected;
        t->check.got = got;
    }
    if (!t->unchecked && made > t->check.checked) t->check.checked = made;
    const jump *j = jump_at(t, made);
    if (j) t->game->copy_world(world, j->world);
    return true;
}

uint32_t purr_timeline_verify(purr_timeline *t, const uint32_t budget, purr_timeline_mismatch *out)
{
    if (out) *out = (purr_timeline_mismatch){0};
    if (!t || !t->started || t->following || t->unchecked || !t->start) return 0;
    // The last check's world wasn't the match's: it goes on from the match's own, so the next difference is the next
    // tick's own; from the start again where that world isn't kept any more
    if (t->shadow && t->shadow_differs) {
        t->shadow_differs = false;
        const void *played = kept_at(t, t->shadow_tick);
        if (played) t->game->copy_world(t->shadow, played);
        else {
            drop_world(t, t->shadow);
            t->shadow = NULL;
        }
    }
    // A cut took the ticks it had made away: from the start again
    if (t->shadow && (t->shadow_tick < t->first || t->shadow_tick > purr_timeline_last(t))) {
        drop_world(t, t->shadow);
        t->shadow = NULL;
    }
    if (!t->shadow) {
        t->shadow = new_world(t);
        t->game->copy_world(t->shadow, t->start);
        t->shadow_tick = t->first;
    }
    uint32_t done = 0;
    while (done < budget && t->shadow_tick < t->made && t->shadow_tick - t->first < t->count) {
        uint32_t size;
        const uint8_t *record = record_at(t, t->shadow_tick, &size);
        uint64_t expected = 0, got = 0;
        const purr_replay_result result = purr_replay_check(t->game, t->shadow, record, size, t->jobs, &expected, &got);
        const uint32_t made = ++t->shadow_tick;
        done++;
        if (result == PURR_REPLAY_UNREADABLE) { // Nothing to check it with: stays there until the timeline changes
            t->shadow_tick--;
            break;
        }
        if (result == PURR_REPLAY_DIFFERENT) {
            if (out) *out = (purr_timeline_mismatch){made, expected, got, t->shadow, kept_at(t, made)};
            t->shadow_differs = true;
            break;
        }
        const jump *j = jump_at(t, made);
        if (j) t->game->copy_world(t->shadow, j->world);
    }
    return done;
}

static uint32_t waypoint_tick(const purr_timeline *t, const uint32_t count)
{
    return count ? t->waypoints[count - 1u].tick : t->first;
}

// The seek back at the last waypoint at or before `tick`, or at the start. One nearer to the waypoint before it than to
// `tick` goes too, so they stay few however a debugger goes back and forth
static void seek_back(purr_timeline *t, const uint32_t tick)
{
    for (; t->waypoint_count; drop_last_waypoint(t)) {
        const uint32_t last = waypoint_tick(t, t->waypoint_count), before = waypoint_tick(t, t->waypoint_count - 1u);
        if (last <= tick && last - before >= tick - last) break;
    }
    if (!t->seek) t->seek = new_world(t);
    t->game->copy_world(t->seek, t->waypoint_count ? t->waypoints[t->waypoint_count - 1u].world : t->start);
    t->seek_tick = waypoint_tick(t, t->waypoint_count);
    t->seeking = true;
    t->seek_had = false;
}

static void leave_waypoint(purr_timeline *t, const uint32_t tick)
{
    const uint32_t come = t->seek_tick - waypoint_tick(t, t->waypoint_count), left = tick - t->seek_tick;
    if (come < left || t->waypoint_count == WAYPOINTS_MOST) return;
    void *copy = new_world(t);
    t->game->copy_world(copy, t->seek);
    t->waypoints[t->waypoint_count++] = (waypoint){t->seek_tick, copy};
}

const void *purr_timeline_world(purr_timeline *t, const uint32_t tick)
{
    if (!t || !t->started || tick < t->first || tick > purr_timeline_last(t)) return NULL;
    const void *world = kept_at(t, tick);
    if (world || t->following) return world;
    if (tick > t->made) { // Onwards from the last one made, each kept
        for (uint32_t at = t->made; at < tick; at++) {
            const void *from = kept_at(t, at);
            if (!from) return NULL;
            void *to = slot_for(t, at + 1u);
            t->game->copy_world(to, from);
            if (!replay(t, to, at)) return NULL;
            t->kept[(at + 1u) % t->keep].used = true;
            t->made = at + 1u;
        }
        return kept_at(t, tick);
    }
    // Before the ones it keeps: made again from the last one made so, if it's before this, or from the last waypoint
    const bool back = !t->seeking || t->seek_tick > tick;
    if (back) seek_back(t, tick);
    while (t->seek_tick < tick) {
        if (back) leave_waypoint(t, tick);
        t->seek_had = t->seek_tick + 1u == tick; // The last one before it, kept: a copy shares its pages
        if (t->seek_had) {
            if (!t->seek_before) t->seek_before = new_world(t);
            t->game->copy_world(t->seek_before, t->seek);
        }
        if (!replay(t, t->seek, t->seek_tick)) {
            stop_seeking(t);
            return NULL;
        }
        t->seek_tick++;
    }
    return t->seek;
}

bool purr_timeline_heard(purr_timeline *t, const uint32_t tick, purr_event_log *heard)
{
    if (!t || !t->started || !heard || tick <= t->first || tick > purr_timeline_last(t)) return false;
    if (t->following) {
        const kept *k = &t->kept[tick % t->keep];
        if (!k->used || k->tick != tick) return false;
        uint32_t at = 0;
        for (const purr_heard *one; (one = purr_event_log_next(&k->heard, &at));) purr_event_log_copy(heard, &k->heard, one, one->as);
        return true;
    }
    const void *before = kept_at(t, tick - 1u);
    if (!before && t->seeking && t->seek_had && t->seek_tick == tick) before = t->seek_before;
    if (!before) before = purr_timeline_world(t, tick - 1u);
    if (!before) return false;
    void *world = new_world(t);
    t->game->copy_world(world, before);
    uint64_t expected = 0, got = 0;
    uint32_t size;
    const uint8_t *record = record_at(t, tick - 1u, &size);
    const purr_replay_result result = purr_replay_heard(t->game, world, record, size, t->jobs, heard, &expected, &got);
    drop_world(t, world);
    return result != PURR_REPLAY_UNREADABLE;
}

bool purr_timeline_cut(purr_timeline *t, const uint32_t tick, const void *world)
{
    if (!t || !t->started || t->following || !world || tick < t->first || tick > purr_timeline_last(t)) return false;
    const void *made = purr_timeline_world(t, tick);
    const bool same = made && t->game->hash_world(made) == t->game->hash_world(world);
    drop_jumps_after(t, same || tick == t->first ? tick : tick - 1u); // Another world at `tick` is a jump of its own
    drop_records_from(t, tick);
    for (uint32_t i = 0; i < t->keep; i++) {
        if (t->kept[i].used && t->kept[i].tick > tick) t->kept[i].used = false;
    }
    keep_world(t, tick, world);
    if (tick == t->first) t->game->copy_world(t->start, world);
    else if (!same) add_jump(t, tick, world);
    t->made = tick;
    t->server_next = UINT32_MAX;
    stop_seeking(t);
    if (t->check.checked > tick) t->check.checked = tick;
    if (t->check.differs > tick) {
        t->check.differs = 0;
        t->check.expected = t->check.got = 0;
    }
    if (t->check.unreadable > tick) t->check.unreadable = 0;
    return true;
}

void purr_timeline_check_of(const purr_timeline *t, purr_timeline_check *out)
{
    *out = t ? t->check : (purr_timeline_check){0};
}

static uint32_t get_u32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

static uint64_t get_u64(const uint8_t *at)
{
    return (uint64_t)get_u32(at) | (uint64_t)get_u32(at + 4) << 32;
}

static bool unpack(const purr_game *g, void *world, const uint32_t packed, const uint8_t *bytes, const uint32_t size)
{
    return packed == PACKED_DELTA ? g->unpack_delta && g->unpack_delta(world, NULL, bytes, size)
         : packed == PACKED_RAW && g->unpack_world && g->unpack_world(world, bytes, size);
}

#define HEAD_SIZE (8u + 4u + 8u + 32u + 4u + 4u + 4u + 4u)

uint8_t *purr_timeline_save(purr_timeline *t, const uint32_t tick_rate, const uint32_t player, uint32_t *size)
{
    if (size) *size = 0;
    // Not one carried over from another layout: its records' hashes are of that layout's worlds, which a recording
    // of this build's layout would be checked against
    if (!t || !t->started || t->following || t->unchecked || !size) return NULL;
    const purr_game *g = t->game;
    if (!g->pack_delta && !g->pack_world) return NULL;
    uint32_t layout_size = 0;
    void *layout = t->layout && g->pack_world ? purr_layout_pack(t->layout, &layout_size) : NULL;
    if (!layout) layout_size = 0;
    // Its head and first world (purr/recording.h), its records, then its jumps, each its tick and its world
    purr_writer w = {.grows = true};
    bool ok = purr_recording_write_head(&w, VERSION, g, t->start, t->first, tick_rate, player, layout, layout_size);
    purr_write_u32(&w, t->count);
    for (uint32_t i = 0; i < t->count; i++) {
        uint32_t bytes;
        const uint8_t *record = record_at(t, t->first + i, &bytes);
        purr_write_u32(&w, bytes);
        purr_write_bytes(&w, record, bytes);
    }
    purr_write_u32(&w, t->jump_count);
    for (uint32_t i = 0; ok && i < t->jump_count; i++) {
        purr_write_u32(&w, t->jumps[i].tick);
        ok = purr_recording_write_world(&w, g, t->jumps[i].world, layout != NULL);
    }
    free(layout);
    if (!ok || w.overflow) { // Without the memory, or past what a size says
        free(w.data);
        return NULL;
    }
    *size = w.size;
    return w.data;
}

// A reader of a recording's bytes, which says it's cut short rather than reading past them
typedef struct reader {
    const uint8_t *at, *end;
    bool short_;
} reader;

static uint32_t read_u32(reader *r)
{
    if ((size_t)(r->end - r->at) < 4u) {
        r->short_ = true;
        r->at = r->end;
        return 0;
    }
    const uint32_t v = get_u32(r->at);
    r->at += 4;
    return v;
}

static const uint8_t *read_bytes(reader *r, const uint32_t n)
{
    if ((size_t)(r->end - r->at) < n) {
        r->short_ = true;
        r->at = r->end;
        return NULL;
    }
    const uint8_t *bytes = r->at;
    r->at += n;
    return bytes;
}

// A recording's world as this build has it: its bytes as they are for a build of its layout; for another, what the
// recording's layout says of `raw` carried over by name (purr/migrate.h), with what didn't carry counted in `about`
static bool take_world(const purr_game *g, void *world, const uint32_t packed, const uint8_t *bytes, const uint32_t size,
                       const purr_layout *old, const purr_layout *now, const uint8_t *raw, const uint32_t raw_size,
                       purr_timeline_about *about, char *why, const size_t room)
{
    if (!old) return unpack(g, world, packed, bytes, size);
    void *carried = NULL;
    uint32_t carried_size = 0;
    purr_migration m = {0};
    bool ok = raw && purr_migrate_world(old, &old->match, raw, raw_size, now, &now->match, &carried, &carried_size, &m);
    if (ok && !g->unpack_world(world, carried, carried_size)) {
        snprintf(m.failed, sizeof m.failed, "this build can't load the converted world");
        ok = false;
    }
    free(carried);
    about->fields_reset += m.fields_reset;
    about->entities_dropped += m.entities_dropped;
    about->tasks_dropped += m.tasks_dropped;
    if (!about->gone_named[0]) memcpy(about->gone_named, m.gone_named, sizeof about->gone_named);
    if (!ok && m.failed[0]) snprintf(why, room, "one of its worlds can't be converted to this build's layout: %s", m.failed);
    return ok;
}

purr_timeline *purr_timeline_load(const purr_timeline_desc *desc, const uint8_t *data, const size_t size,
                                  purr_timeline_about *about, char *why, const size_t why_size)
{
    purr_timeline_about none;
    if (!about) about = &none;
    *about = (purr_timeline_about){0};
    char unused[1];
    const size_t room = why && why_size ? why_size : sizeof unused;
    if (!why || !why_size) why = unused;
    why[0] = '\0';
    if (!desc || !desc->game) return NULL;
    if (!data || size < HEAD_SIZE || memcmp(data, MAGIC, 8) != 0) {
        snprintf(why, room, "it isn't a match recording");
        return NULL;
    }
    const purr_game *g = desc->game;
    const uint8_t *at = data + 8;
    const uint32_t version = get_u32(at);
    if (version < 1u || version > STREAMED) {
        snprintf(why, room, "it's a recording of version %u, but this purr reads versions 1 to %u", (unsigned)version, STREAMED);
        return NULL;
    }
    at += 4;
    bool same_layout = get_u64(at) == g->hash;
    at += 8;
    about->other_build = memcmp(at, purr_game_simulation(g), 32) != 0;
    at += 32;
    reader r = {at, data + size, false};
    about->tick_rate = read_u32(&r);
    about->player = read_u32(&r);
    const uint32_t first = read_u32(&r);
    const uint32_t packed = read_u32(&r);
    // Version 2 on: the layout it was recorded with, and each world as that layout has it, where it had one to say
    const uint32_t layout_size = version >= 2u ? read_u32(&r) : 0u;
    const uint8_t *layout_bytes = read_bytes(&r, layout_size);
    const uint32_t world_size = read_u32(&r);
    const uint8_t *world = read_bytes(&r, world_size);
    const uint32_t raw_size = version >= 2u ? read_u32(&r) : 0u;
    const uint8_t *raw = read_bytes(&r, raw_size);
    if (r.short_ || !world) {
        snprintf(why, room, "it's cut short");
        return NULL;
    }
    // A build of another layout carries its worlds over, by what the recording says its layout was
    void *old_block = NULL;
    const purr_layout *old = NULL;
    if (same_layout && layout_size && raw_size && desc->layout && g->unpack_world) {
        // ...and so does one of this layout that gave a thing another number, which the hash doesn't say
        old_block = malloc(layout_size);
        if (old_block) memcpy(old_block, layout_bytes, layout_size);
        old = old_block ? purr_layout_unpack(old_block, layout_size) : NULL;
        same_layout = !old || purr_layout_numbers_differ(old, desc->layout) != 2u;
        free(old_block);
        old_block = NULL;
        old = NULL;
    }
    if (!same_layout) {
        if (!layout_size || !desc->layout || !g->unpack_world) {
            snprintf(why, room, "it was recorded by a build with a different layout (a component, input, command or setting "
                                "changed)%s; replay it with that build",
                     layout_size ? "" : " and has no layout to convert from");
            return NULL;
        }
        old_block = malloc(layout_size); // 8-aligned, as the layout's own block was
        if (old_block) memcpy(old_block, layout_bytes, layout_size);
        old = old_block ? purr_layout_unpack(old_block, layout_size) : NULL;
        if (!old) {
            free(old_block);
            snprintf(why, room, "its layout can't be read");
            return NULL;
        }
        about->other_layout = true;
        about->fields_reset = purr_layout_fields_reset(old, desc->layout);
    }
    purr_timeline *t = purr_timeline_create(desc);
    if (!t) {
        free(old_block);
        snprintf(why, room, "there wasn't enough memory");
        return NULL;
    }
    void *start = new_world(t);
    const bool unpacked = take_world(g, start, packed, world, world_size, old, desc->layout, raw_size ? raw : NULL, raw_size,
                                     about, why, room);
    if (unpacked) purr_timeline_begin(t, start, first);
    drop_world(t, start);
    if (!unpacked) {
        purr_timeline_destroy(t);
        free(old_block);
        if (!why[0]) snprintf(why, room, "this build can't read its first world");
        return NULL;
    }
    uint32_t count = 0;
    if (version == STREAMED) {
        // Written as the match ran: records to a size of 0, which says it was closed, or to the end of the bytes. One
        // cut short there (its host stopped as it wrote it) is left out, and the ticks before it replay
        bool closed = false;
        while (!closed && (size_t)(r.end - r.at) >= 4u) {
            const uint32_t n = get_u32(r.at);
            if (n && ((size_t)(r.end - r.at) - 4u < n || count == UINT32_MAX - first)) break;
            r.at += 4;
            if (!n) {
                closed = true;
            } else {
                add_record(t, read_bytes(&r, n), n);
                count++;
            }
        }
        about->unfinished = !closed;
        if (!closed) r.at = r.end;
    } else {
        count = read_u32(&r);
        if (count > UINT32_MAX - first) r.short_ = true;
        for (uint32_t i = 0; i < count && !r.short_; i++) {
            const uint32_t n = read_u32(&r);
            const uint8_t *record = read_bytes(&r, n);
            if (record) add_record(t, record, n);
        }
    }
    const uint32_t jumps = version == STREAMED ? 0u : read_u32(&r);
    uint32_t after = first;
    for (uint32_t i = 0; i < jumps && !r.short_; i++) {
        const uint32_t tick = read_u32(&r);
        const uint32_t n = read_u32(&r);
        const uint8_t *bytes = read_bytes(&r, n);
        const uint32_t raw_n = version >= 2u ? read_u32(&r) : 0u;
        const uint8_t *raw_bytes = read_bytes(&r, raw_n);
        if (!bytes || r.short_) break;
        void *to = new_world(t);
        const bool ok = tick > after && tick <= first + count
                     && take_world(g, to, packed, bytes, n, old, desc->layout, raw_n ? raw_bytes : NULL, raw_n, about, why, room);
        if (ok) add_jump(t, tick, to);
        drop_world(t, to);
        if (!ok) {
            purr_timeline_destroy(t);
            free(old_block);
            if (!why[0]) snprintf(why, room, "this build can't read one of its worlds");
            return NULL;
        }
        after = tick;
    }
    free(old_block);
    if (r.short_ || r.at != r.end) {
        purr_timeline_destroy(t);
        snprintf(why, room, r.short_ ? "it's cut short" : "it has extra bytes after its end");
        return NULL;
    }
    t->unchecked = !same_layout; // Its hashes are of worlds laid out otherwise: nothing here to check a tick against
    t->check.checked = first; // Nothing replayed yet
    return t;
}
