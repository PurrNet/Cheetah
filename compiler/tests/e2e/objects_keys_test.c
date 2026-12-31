#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world w;
static purr_local local;
static purr_views views;

// What the machine keeps, packed and read back
static void packed(void)
{
    static purr_local again;
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_local_pack(&local, bytes, size) == size);
    PURR_REQUIRE(purr_local_unpack(&again, bytes, size));
    free(bytes);
    purr_local_free(&local);
    local = again;
    memset(&again, 0, sizeof again);
}

PURR_TEST(objects_keys)
{
    purr_world_init(&w, 1.0f);
    purr_local_init(&local);
    for (int tick = 1; tick <= 4; tick++) {
        purr_world_tick(&w);
        purr_frame(&w, NULL, 1, &w, NULL, 1, &local, &views);
        PURR_CHECK(local.Ui.found == (tick == 1 ? 1111111111 : 0)); // The third tick's have the places of those the second lost
        PURR_CHECK(local.Ui.count == 7);
        packed();
    }
    purr_local_free(&local);
    purr_world_free(&w);
}
