// The C side of resident.purr: a stand-in for a library that keeps its state
// resident (purr/resident.h). Its state is eight counters in a block of the
// arena, with the block's place in the arena's user bytes; its stamp counts
// its steps; its digest is the counters' sum; its canonical bytes are the
// counters themselves.

#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr/resident.h"
#include "purr/rows.h"

enum { CELLS = 8 };

typedef struct user { // The arena's user bytes: where the state is
    uint32_t block; // Offset of the counters from the user bytes themselves, 0 for none yet
} user;

static purr_arena *arena;
static uint64_t kind;
static int relinks;
static int packs, unpacks;

static int64_t *cells(void)
{
    user *u = purr_arena_user(arena);
    if (!u->block) {
        int64_t *block = purr_arena_alloc(arena, CELLS * sizeof(int64_t));
        memset(block, 0, CELLS * sizeof(int64_t));
        u->block = (uint32_t)((uint8_t *)block - (uint8_t *)u);
    }
    return (int64_t *)(void *)((uint8_t *)u + u->block);
}

static uint64_t digest_of(const int64_t *c)
{
    uint64_t sum = 0;
    for (int i = 0; i < CELLS; i++) sum += (uint64_t)c[i] * (uint64_t)(i + 1);
    return sum;
}

// The arena holds the state `r` names: restored when it doesn't.
static void at(const purr_resident *r)
{
    if (purr_arena_stamp(arena) != r->stamp || !r->pages) purr_arena_restore(arena, r);
}

static void pack(void *context, const purr_resident *r, purr_writer *w)
{
    (void)context;
    packs++;
    at(r);
    const int64_t *c = cells();
    purr_write_u64(w, r->stamp);
    for (int i = 0; i < CELLS; i++) purr_write_u64(w, (uint64_t)c[i]);
}

static bool unpack(void *context, purr_resident *r, purr_reader *rd, const uint32_t size)
{
    (void)context;
    unpacks++;
    if (size != 8u * (CELLS + 1)) return false;
    const uint64_t stamp = purr_read_u64(rd);
    purr_resident none = {0};
    purr_arena_restore(arena, &none); // An empty arena: the state is made from the bytes alone
    int64_t *c = cells();
    for (int i = 0; i < CELLS; i++) c[i] = (int64_t)purr_read_u64(rd);
    purr_arena_touch(arena, c, CELLS * sizeof(int64_t));
    purr_arena_commit(arena, r, stamp, digest_of(c));
    return !rd->failed;
}

static void relink(void *context, purr_arena *a)
{
    (void)context;
    (void)a;
    relinks++;
}

static void ready(void)
{
    if (arena) return;
    const purr_resident_kind k = {.name = "tally", .pack = pack, .unpack = unpack, .relink = relink};
    kind = purr_resident_register(&k);
    arena = purr_resident_arena(kind);
}

// The system Step: adds `which` to the counter at which % 8, and commits
void Step(purr_rows *rows, Tally *tally)
{
    (void)rows;
    ready();
    at(&tally->state);
    int64_t *c = cells();
    c[tally->which % CELLS] += tally->which;
    purr_arena_touch(arena, &c[tally->which % CELLS], sizeof c[0]);
    purr_arena_commit(arena, &tally->state, tally->state.stamp + 1u, digest_of(c));
    tally->seen = (int64_t)tally->state.digest;
}

// For the host: what the state `r` names holds, by restoring it
int64_t resident_test_cell(const purr_resident *r, const int i)
{
    ready();
    at(r);
    return cells()[i];
}

purr_arena *resident_test_arena(void)
{
    ready();
    return arena;
}

int resident_test_packs(void)
{
    return packs;
}

int resident_test_unpacks(void)
{
    return unpacks;
}

int resident_test_relinks(void)
{
    return relinks;
}
