#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(data_rows_read_what_is_declared_after_them)
{
    static const char expected[] = "7 3 0 3 5 3 4 5 6 heavy, 3 3 7 1 5 3 9 heavy, ";
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    const purr_str says = purr_text_read(&world.heap, world.Read.says);
    PURR_CHECK(says.bytes == (int32_t)sizeof expected - 1 && memcmp(says.ptr, expected, sizeof expected - 1) == 0);
    printf("    %.*s\n", (int)says.bytes, says.ptr);
    purr_world_free(&world);
}
