// copied_causes.purr: a function that takes a block, written into code whose places are fewer than its own, and a
// block written into a loop of a function whose places are fewer than the caller's. Each stopped the program
// before a cause's counts had room for both ("purr: invalid causal spawn site"); what's held here is that it runs,
// what's heard, and the world after every tick.

#include <inttypes.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#define TICKS 8

// What the compiler gives since the counts have room (there's no compiler before it to take them from: it stopped
// in the second tick), and since a copied function's places are numbered on from its caller's at each call
// (copied_sites.purr), which moved seven of the eight and nothing else this test holds. The first two moved again when
// a waiting handler came to keep no count at all, and the tick it started in with its cause (tasks_same_line.purr). The
// last five: the three entities the block spawns are made in rows of Around's loop, which took its rows' causes
// from the number of the caller's first send, and that send's count with it, and takes them from a place of its
// own now. What's heard, in what order, and every other entity are what they were. A change that moves one has changed what a
// sent event or a spawned entity is, or what a waiting handler keeps.
static const uint64_t pinned[TICKS] = {
    UINT64_C(0x2209d4aa9c2fa719), UINT64_C(0x31ad5b2247126d86), UINT64_C(0xd33c3b1b7e83357b), UINT64_C(0xa48d406998d5d08e),
    UINT64_C(0x17f0fee6299c961d), UINT64_C(0x3df4366ec1e5d461), UINT64_C(0xf9c69a2dbb647362), UINT64_C(0x087c927066c18779),
};

PURR_TEST(copied_code_and_its_block_make_what_they_make_wherever_they_are_written)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&world);
        const uint64_t hash = purr_world_hash(&world);
        if (hash != pinned[i]) printf("    tick %d: hash 0x%016" PRIx64 ", pinned 0x%016" PRIx64 "\n", i + 1, hash, pinned[i]);
        PURR_CHECK(hash == pinned[i]);
    }
    // The entities are there from the second tick, so seven ticks of: InLoop's six rows (four sends and a block
    // each), ForEach's one entity (four and one), BlockPlaces' four sends and its block's for each of three rows,
    // BlockShared's one and its block's three. And once each, Went and Later: four sends and a block. The block
    // of BlockPlaces spawns for each of its three rows in the third tick.
    if (!(world.Tally.pokes == 7 * (24 + 4 + 7 + 4) + 8 && world.Tally.blocks == 7 * 7 + 2 && world.Tally.spawned == 3)) {
        printf("    pokes %d blocks %d spawned %d\n", (int)world.Tally.pokes, (int)world.Tally.blocks, (int)world.Tally.spawned);
    }
    PURR_CHECK(world.Tally.pokes == 7 * (24 + 4 + 7 + 4) + 8);
    PURR_CHECK(world.Tally.blocks == 7 * 7 + 2);
    PURR_CHECK(world.Tally.spawned == 3);
    purr_world_free(&world);
}
