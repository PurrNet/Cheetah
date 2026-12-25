#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(arrays_plain_input_repairs_struct_elements)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f);
    Controls input = {0};
    input.dials.at[0].enabled = true;
    input.dials.at[0].value = -5;
    input.dials.at[1].value = 30;
    for (int i = 0; i < 2; i++) {
        memset(input.dials.at[i].purr_pad0, 0xa5, sizeof input.dials.at[i].purr_pad0);
    }
    purr_world_set_server_input(&world, input);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.total == 10);
    const Controls expected = {.dials = {.at = {{.enabled = true}, {.value = 10}}}};
    PURR_CHECK(memcmp(&world.inputs[PURR_SERVER_INPUT], &expected, sizeof expected) == 0);
    purr_world_free(&world);
}
