// What a controller that goes on keeps of its blends, as Unreal's state machines do (chains.purr)

#include <math.h>
#include <string.h>

#include "chains.h"
#include "purr_test.h"

static purr_world world;

static void begin(void)
{
    purr_world_init(&world, 1.0f / 60);
    purr_world_tick(&world);
}

static float shows(int state) { return *(const float *)purr_list_at(world.Chains.shows, state, sizeof(float)); }

static uint32_t roll(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed >> 8;
}

// Each of the three machines goes elsewhere in each tick, with blends of 30 ticks. What a machine is in is there once, however
// often its own is in the outer one's blends: as many as their transitions together, and not times each other
PURR_TEST(a_machines_blends_are_kept_once)
{
    int most = 0;
    for (uint32_t round = 1; round <= 8; round++) {
        uint32_t seed = round * 2654435769u;
        begin();
        for (int t = 0; t < 300; t++) {
            world.Chains.a = (int)(roll(&seed) % 3);
            world.Chains.b = (int)(roll(&seed) % 3);
            world.Chains.c = (int)(roll(&seed) % 3);
            purr_world_tick(&world);
            if (world.Chains.under > most) most = world.Chains.under;
            PURR_CHECK(fabsf(world.Chains.all - 1) < 1e-4f);
        }
        purr_world_free(&world);
    }
    PURR_CHECK(most > 20 && most <= 3 * 30);
}

// Code's fade is a transition of the machine as any is: one after it goes over it whole
PURR_TEST(codes_fade_is_one_of_the_machines)
{
    begin();
    world.Chains.fades = true;
    purr_world_tick(&world);
    world.Chains.fades = false;
    world.Chains.a = 2;
    for (int t = 1; t <= 12; t++) {
        purr_world_tick(&world);
        const float last = (float)t / 12, fade = (float)(t + 1) / 30;
        PURR_CHECK(fabsf(shows(2) - last) < 1e-4f);
        PURR_CHECK(fabsf(shows(1) - (1 - last) * fade) < 1e-4f);
        PURR_CHECK(fabsf(shows(0) - (1 - last) * (1 - fade)) < 1e-4f);
    }
    purr_world_free(&world);
}

// Unreal's own blend is a cubic, and its last step may be under what a notify needs to be heard at
PURR_TEST(a_cubic_blend_is_exact)
{
    begin();
    world.Chains.a = 1;
    for (int t = 1; t <= 24; t++) {
        purr_world_tick(&world);
        const float part = (float)t / 60 / 0.4005f;
        PURR_CHECK(fabsf(shows(0) - (1 - part * part * (3 - 2 * part))) < 1e-6f);
    }
    PURR_CHECK(shows(0) > 0 && shows(0) < 0.00001f);
    purr_world_free(&world);
}
