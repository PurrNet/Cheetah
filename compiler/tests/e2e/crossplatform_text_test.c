#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// The expected hash was produced natively; WebAssembly (and every other
// platform) must match it bit for bit. The world's hash covers all it holds,
// its heap's pages included, so this covers the heap's allocations and the
// text numbers become.

static purr_world world;

PURR_TEST(crossplatform_text_and_lists)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 300; i++) purr_world_tick(&world);

    const uint64_t h = purr_world_hash(&world);
    const uint64_t expected = 0x26217a78758c07c1ull;
    if (h != expected) {
        const purr_str last = purr_text_read(&world.heap, world.Log.last);
        printf("    world: hash is 0x%016" PRIX64 ", expected 0x%016" PRIX64 "\n", h, expected);
        printf("    last text: %.*s\n", (int)last.bytes, last.ptr);
    }
    PURR_CHECK(h == expected);
    purr_world_free(&world);
}
