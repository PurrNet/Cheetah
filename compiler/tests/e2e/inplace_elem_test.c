#include <string.h>

#include "game.h"
#include "purr_test.h"

// Compute exact reference results directly in C matching inplace_elem.purr
typedef struct { int32_t x, y, hp, wait, kills, flags; } RefItem;

static void seed(RefItem *items)
{
    for (int i = 0; i < 64; i++) {
        items[i] = (RefItem){i * 3 + 1, i * 2 - 5, i % 5 == 0 ? 0 : (i % 4) * 10 + 5, i % 6, i, i % 3};
    }
}

PURR_TEST(inplace_elem_matches_value_semantics)
{
    static purr_world world;
    memset(&world, 0, sizeof world);
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);

    RefItem a[64];
    // 1. RunSimple
    seed(a);
    for (int i = 0; i < 64; i++) {
        if (a[i].hp <= 0) continue;
        a[i].flags++;
        a[i].x += i % 5;
        a[i].y -= i % 5;
    }
    uint32_t s1 = 0;
    for (int i = 0; i < 64; i++) s1 = s1 * 31u + (uint32_t)a[i].x + (uint32_t)a[i].y + (uint32_t)a[i].flags;
    PURR_CHECK(world.Out.sumSimple == (int32_t)s1);

    // 2. RunOverwrite
    seed(a);
    uint32_t alive = 0;
    for (int i = 0; i < 64; i++) {
        if (a[i].hp <= 0) continue;
        a[i].x += 3;
        a[i].hp -= 10;
        if (a[i].hp <= 0) { memset(&a[i], 0, sizeof a[i]); continue; }
        alive += (uint32_t)a[i].x + (uint32_t)a[i].hp;
    }
    uint32_t s2 = alive;
    for (int i = 0; i < 64; i++) s2 = s2 * 31u + (uint32_t)a[i].x + (uint32_t)a[i].hp;
    PURR_CHECK(world.Out.sumOverwrite == (int32_t)s2);

    // 3. RunSwitch
    seed(a);
    int32_t log[64] = {0};
    for (int i = 0; i < 64; i++) {
        int32_t hit = (i % 7) * 8;
        a[i].kills += hit;
        a[i].hp -= hit;
        int d = 0;
        if (a[i].hp <= 0) { a[i].hp = 100; a[i].wait++; d = 1; }
        else if (a[i].wait % 3 == 0) d = 2;
        if (d == 1) { a[i].x = i * 5; a[i].y = i * 7; }
        else if (d == 2) { log[i] = a[i].x + a[i].y; }
    }
    uint32_t s3 = 0;
    for (int i = 0; i < 64; i++) s3 = s3 * 31u + (uint32_t)a[i].x + (uint32_t)a[i].y + (uint32_t)a[i].hp + (uint32_t)a[i].kills + (uint32_t)log[i];
    PURR_CHECK(world.Out.sumSwitch == (int32_t)s3);

    // 4. RunOob
    seed(a);
    uint32_t seen = 0;
    for (int i = -2; i < 66; i++) {
        if (i >= 0 && i < 64) { seen += (uint32_t)a[i].x; a[i].x += 11; }
    }
    uint32_t s4 = seen;
    for (int i = 0; i < 64; i++) s4 = s4 * 31u + (uint32_t)a[i].x;
    PURR_CHECK(world.Out.sumOob == (int32_t)s4);

    // 5. RunDirtyContinue (even indices must NOT be updated!)
    seed(a);
    for (int i = 0; i < 64; i++) {
        RefItem tmp = a[i];
        tmp.x += 100;
        if (i % 2 == 0) continue;
        a[i] = tmp;
    }
    uint32_t s5 = 0;
    for (int i = 0; i < 64; i++) s5 = s5 * 31u + (uint32_t)a[i].x;
    PURR_CHECK(world.Out.sumDirtyCont == (int32_t)s5);

    // 6. RunReadsOther (y must add OLD items[i].x)
    seed(a);
    for (int i = 0; i < 64; i++) {
        RefItem tmp = a[i];
        tmp.x += 5;
        tmp.y += a[i].x;
        a[i] = tmp;
    }
    uint32_t s6 = 0;
    for (int i = 0; i < 64; i++) s6 = s6 * 31u + (uint32_t)a[i].x + (uint32_t)a[i].y;
    PURR_CHECK(world.Out.sumReadsOther == (int32_t)s6);

    // 7. RunMutIdx
    seed(a);
    for (int i = 0; i < 64; i++) {
        int j = i;
        RefItem tmp = a[j];
        tmp.x += 7;
        if (j + 1 < 64) j++;
        a[j] = tmp;
    }
    uint32_t s7 = 0;
    for (int i = 0; i < 64; i++) s7 = s7 * 31u + (uint32_t)a[i].x;
    PURR_CHECK(world.Out.sumMutIdx == (int32_t)s7);

    purr_world_free(&world);
}
