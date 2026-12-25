// What a step's memory costs where a contact or a tick has more in it than usual (box3d/CHANGES.md, Manifold blocks and
// Resident state), on Box3D alone.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "arena_allocator.h"
#include "block_allocator.h"
#include "box3d/types.h"
#include "contact.h"
#include "purr_test.h"

enum { KINDS = 64 };

// A contact of a body and a level's mesh has a manifold for each group of triangles it touches, and each number of
// them an allocator of its own. One such contact took two blocks of 256 of its kind and of every smaller one: a
// gigabyte for a truck on a mesh. A kind costs no more now than the plainest contact's block, or one
// contact of its own where that's larger.
PURR_TEST(box3d_a_contact_of_many_manifolds_takes_no_more_than_its_own)
{
    const int64_t before = b3GetByteCount();
    const int plain = (int)sizeof(b3Manifold) << B3_BLOCK_EXPONENT;
    b3BlockAllocator kinds[KINDS];
    for (int i = 0; i < KINDS; i++) kinds[i] = b3CreateBlockAllocator((i + 1) * (int)sizeof(b3Manifold), plain);
    PURR_CHECK(b3GetByteCount() == before); // Nothing until a contact of the kind is made
    for (int i = 0; i < KINDS; i++) {
        const int64_t was = b3GetByteCount();
        void *first = b3AllocateElement(&kinds[i]);
        PURR_REQUIRE(first != NULL);
        const int64_t own = (int64_t)(i + 1) * (int64_t)sizeof(b3Manifold);
        PURR_CHECK(b3GetByteCount() - was <= (own > plain ? own : plain) + 1024); // The block, and the list of blocks
    }
    for (int i = 0; i < KINDS; i++) {
        // Many of a kind, in several blocks: each its own bytes, and one let go is the next one's
        enum { MANY = 700 };
        static uint8_t *made[MANY];
        const size_t size = (size_t)(i + 1) * sizeof(b3Manifold);
        for (int k = 0; k < MANY; k++) {
            made[k] = b3AllocateElement(&kinds[i]);
            PURR_REQUIRE(made[k] != NULL && ((uintptr_t)made[k] & (B3_BLOCK_ALIGNMENT - 1)) == 0);
            memset(made[k], k & 255, size);
        }
        bool whole = true;
        for (int k = 0; k < MANY; k++) {
            for (size_t b = 0; b < size; b += size - 1u) whole &= made[k][b] == (uint8_t)k;
        }
        PURR_CHECK(whole);
        b3FreeElement(&kinds[i], made[123]);
        PURR_CHECK(b3AllocateElement(&kinds[i]) == made[123]);
        b3DestroyBlockAllocator(&kinds[i]);
    }
    PURR_CHECK(b3GetByteCount() == before);
}

// A tick that makes a hundred vehicles among buildings asks for more than the arena has, block after block. There was
// room to write down 64 of them, and the 65th ended the match.
PURR_TEST(box3d_a_step_may_need_any_number_of_blocks_past_its_arena)
{
    enum { BLOCKS = 500, SIZE = 4000 };
    static uint8_t *block[BLOCKS];
    b3Arena arena = b3CreateArena(1024);
    for (int step = 0; step < 3; step++) {
        for (int i = 0; i < BLOCKS; i++) {
            block[i] = b3ArenaOverflowAlloc(&arena, SIZE);
            PURR_REQUIRE(block[i] != NULL && ((uintptr_t)block[i] & (B3_ARENA_ALIGNMENT - 1)) == 0);
            memset(block[i], i & 255, SIZE);
        }
        bool whole = true;
        for (int i = 0; i < BLOCKS; i++) whole &= block[i][0] == (uint8_t)i && block[i][SIZE - 1] == (uint8_t)i;
        PURR_CHECK(whole);
        b3ArenaSync(&arena); // The step's end: the next has room for as much
        PURR_CHECK(arena.shared->overflows == NULL && arena.capacity >= BLOCKS * SIZE);
    }
    b3ArenaOverflowAlloc(&arena, SIZE); // ...and one destroyed with some lets go of them, which the sanitizers check
    b3DestroyArena(&arena);
}
