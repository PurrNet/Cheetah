#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(flat_equal_groups_match_reference)
{
    static purr_world world;
    memset(&world, 0, sizeof world);
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);

    int32_t ax[64], az[64], ahp[64], grid[256], next[64], px[64] = {0}, pz[64] = {0};
    for (int c = 0; c < 256; c++) grid[c] = -1;
    for (int i = 0; i < 64; i++) {
        ax[i] = i * 3 + 1;
        az[i] = i * 5 + 2;
        ahp[i] = i % 7 == 0 ? 0 : 100;
        int cell = (ax[i] & 15) + (az[i] & 15) * 16;
        next[i] = grid[cell];
        grid[cell] = i;
    }
    for (int i = 0; i < 64; i++) {
        int32_t bx = 0, bz = 0;
        int cell = (ax[i] & 15) + (az[i] & 15) * 16;
        for (int other = grid[cell]; other >= 0; other = next[other]) {
            if (other != i) {
                bx += ax[other] - ax[i];
                bz += az[other] - az[i];
            }
        }
        px[i] = bx;
        pz[i] = bz;
    }
    uint32_t h1 = 0;
    for (int i = 0; i < 64; i++) h1 = h1 * 31u + (uint32_t)px[i] + (uint32_t)pz[i];
    PURR_CHECK(world.Out.grouped == (int32_t)h1);

    int32_t vic[192];
    for (int s = 0; s < 192; s++) {
        vic[s] = -1;
        int life = s % 3;
        if (life <= 0) continue;
        int sx = (s * 3 + 1) & 31, sz = (s * 5 + 2) & 31;
        int cell = (sx & 15) + (sz & 15) * 16;
        int best = 999999;
        for (int other = grid[cell]; other >= 0; other = next[other]) {
            if (other < best && ahp[other] > 0) best = other;
        }
        if (best != 999999) vic[s] = best;
    }
    uint32_t h2 = 0;
    for (int s = 0; s < 192; s++) h2 = h2 * 31u + (uint32_t)vic[s];
    PURR_CHECK(world.Out.twoGroups == (int32_t)h2);

    int32_t big[64], small[20] = {0};
    uint32_t h3 = 0;
    for (int i = 0; i < 64; i++) {
        big[i] = i + 5;
        if (i < 20) small[i] = big[i] * 2 + 1;
        int32_t bv = i < 20 ? small[i] : 0;
        h3 = h3 * 31u + (uint32_t)big[i] + (uint32_t)bv;
    }
    PURR_CHECK(world.Out.mismatched == (int32_t)h3);

    purr_world_free(&world);
}
