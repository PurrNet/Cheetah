#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool reads(const purr_world *w, const purr_text t, const char *expected)
{
    const purr_str s = purr_text_read(&w->heap, t);
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

PURR_TEST(text_order_by_code_point)
{
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Order.capital == -1);
    PURR_CHECK(world.Order.prefix == -1);
    PURR_CHECK(world.Order.longer == 1);
    PURR_CHECK(world.Order.same == 0);
    PURR_CHECK(world.Order.empty == -1);
    PURR_CHECK(world.Order.none == 0);
    PURR_CHECK(world.Order.beyond == -1);
    PURR_CHECK(world.Order.accent == 1);
    PURR_CHECK(world.Order.fromBytes == 0);
    PURR_CHECK(world.Order.kept == 0);
    // "" first, the capitals, the small letters, then U+E000 (EE 80 80) and U+1F600 (F0 9F 98 80); equal ones kept
    PURR_CHECK(reads(&world, world.Order.joined, ",Apple,Zebra,app,apple,apple,pear,\xEE\x80\x80,\xF0\x9F\x98\x80,"));
    PURR_CHECK(reads(&world, world.Order.least, "Apple"));
    // Case ignored in capitals: '_' after every letter, equal ones kept in their order
    PURR_CHECK(reads(&world, world.Order.folded, ",APP,Apple,apple,banana,pear,Zebra,_,\xC3\xA9,"));
    PURR_CHECK(world.Order.cases == (1 | 4 | 8 | 32 | 64 | 128 | 256 | 512 | 1024 | 2048));
    PURR_CHECK(world.Order.written == (1 | 4 | 16 | 64));
    PURR_CHECK(reads(&world, world.Order.lower, "figa"));
    PURR_CHECK(world.Order.calls == 4);
    purr_world_tick(&world);
    PURR_CHECK(world.Order.beyond == -1 && reads(&world, world.Order.least, "Apple"));
}
