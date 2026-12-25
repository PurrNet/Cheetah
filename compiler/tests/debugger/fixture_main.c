// The debugger tests' program: a few ticks of the fixture's match, on this thread.
#include "game.h"

static purr_world world;
// Full logical keys, including a nonnull trusted-C namespace key.
purr_entity purr_debug_identity = {0x12345678ABCDEF01ull, 0xFEDCBA9876543210ull};
purr_entity purr_debug_half = {0, 0xFEDCBA9876543210ull};
purr_entity purr_debug_null = {0};

int main(void)
{
    if (purr_entity_is_null(purr_debug_identity) || purr_entity_is_null(purr_debug_half) || !purr_entity_is_null(purr_debug_null)) return 1;
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    purr_world_free(&world);
    return 0;
}
