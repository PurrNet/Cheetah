// GetHashCode and math.hash in a game written in C# (compiler/csharp/tests/hashes, whose lowered Purr this is): each is the
// number Unity itself gives. The numbers here are what UnityEngine.CoreModule.dll and UnityEngine.MathematicsModule.dll of
// Unity 6000.6.12f1 gave for the same values.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

typedef struct answers {
    int32_t of[27]; // In the order of Hashed's fields, to `together`
    int64_t kept;
    bool high;
} answers;

static const answers unitys[] = {
    // Plain
    {{1065353216, 1378877440, 814743552, 814743552, 814743552, 227871539, 805306401, -714255551, 1711608825, 817065697, 817065697, 873142344, -1356003841, 1730331445, 1069547520, 7, 705032705, 1, 6357089, 200, 7, -1356003841, 1711608825, 3, 35324, 4, -227540959}, INT64_C(1730331445), true},
    // Zeros
    {{0, 0, 0, 0, 0, 0, 0, -589475007, -682290183, -1350340895, -1350340895, -1445389889, -769849019, 1167706003, 0, 1, 0, 0, 0, 0, 0, -769849019, -682290183, 5, 35324, 0, 0}, INT64_C(1167706003), true},
    // Negative zeros and negative cells
    {{0, 0, 0, 0, 0, 1742802455, 1073741522, -589475007, 1465193465, -1350340895, -1350340895, -448349100, 5280316, 1004701402, 0, 9, 0, 0, 7995514, 1, 7, 5280316, 1465193465, 4, 35324, 7, 1073741522}, INT64_C(1004701402), false},
    // Large
    {{1203829578, 1453390666, -1478427830, -1478427830, -1478427830, -73856093, -797590314, 797310739, -1375426405, 898002999, 898002999, 639866760, -329251307, -52434220, -8388608, 2147483647, -2147471303, 1, -1, 255, 0, -329251307, -1375426405, 5, 21581, 639866760, 2087987916}, INT64_C(4242533076), true},
};

typedef struct values {
    purr_float4 wide;
    purr_int4 four;
    float number;
    int32_t whole;
    int64_t big;
    bool on;
    uint16_t letter;
    uint8_t small;
    int32_t kind;
} values;

static const values given[] = {
    {{1.5f, -2.25f, 3, 0.125f}, {1, 2, 3, 4}, 1.5f, 7, INT64_C(5000000000), true, 'a', 200, 7},
    {{0, 0, 0, 0}, {0, 0, 0, 0}, 0, 1, 0, false, 0, 0, 0},
    {{-0.0f, -0.0f, -0.0f, -0.0f}, {-1, -20, 300, -4000}, -0.0f, 9, -1, false, 'z', 1, 7},
    {{1e30f, -1e-30f, INFINITY, -INFINITY}, {INT32_MAX, INT32_MIN, 123456789, -987654321}, -INFINITY, INT32_MAX, INT64_MIN + 12345, true, 0xFFFF, 255, 0},
};

static purr_world w;

static Hashed hashes_of(const values *v)
{
    purr_world_init(&w, 1.0f / 60.0f);
    Given *g = &w.Given;
    const purr_float4 f = v->wide;
    const purr_int4 i = v->four;
    g->flat = g->flatM = (purr_float2){f.x, f.y};
    g->at = g->atM = (purr_float3){f.x, f.y, f.z};
    g->wide = g->wideM = f;
    g->turn.value = g->turnM.value = f;
    g->tint.r = f.x, g->tint.g = f.y, g->tint.b = f.z, g->tint.a = f.w;
    g->tile = g->tileM = (purr_int2){i.x, i.y};
    g->cell = g->cellM = (purr_int3){i.x, i.y, i.z};
    g->four = i;
    g->number = v->number;
    g->whole = v->whole;
    g->big = v->big;
    g->on = v->on;
    g->letter = v->letter;
    g->small = v->small;
    g->kind = v->kind;
    purr_world_tick(&w);
    const Hashed h = w.Hashed;
    purr_world_free(&w);
    return h;
}

PURR_TEST(hashes_are_unitys)
{
    for (size_t k = 0; k < sizeof given / sizeof *given; k++) {
        const Hashed h = hashes_of(&given[k]);
        const answers *want = &unitys[k];
        const int32_t got[27] = {h.flat, h.at, h.wide, h.turn, h.tint, h.tile, h.cell, h.flatM, h.atM, h.wideM, h.turnM, h.tileM, h.cellM, h.four,
                                 h.number, h.whole, h.big, h.on, h.letter, h.small, h.kind, h.cast, h.ofUnity, h.six, h.half, h.byCount, h.together};
        for (int i = 0; i < 27; i++) {
            if (got[i] != want->of[i]) printf("    values %d, hash %d is %d, and Unity's %d\n", (int)k, i, (int)got[i], (int)want->of[i]);
            PURR_CHECK(got[i] == want->of[i]);
        }
        PURR_CHECK(h.kept == want->kept && h.high == want->high && h.same);
        PURR_CHECK(h.purrTile == purr_hash_i2((purr_int2){given[k].four.x, given[k].four.y}));
        PURR_CHECK(h.purrCell == purr_hash_i3((purr_int3){given[k].four.x, given[k].four.y, given[k].four.z}));
    }
}

// Every NaN is one number, whichever a CPU makes
PURR_TEST(hashes_of_nans_are_one)
{
    values one = given[0], other = given[0];
    const uint32_t bits[2] = {0x7FC00000u, 0xFFC00000u};
    memcpy(&one.number, &bits[0], 4);
    memcpy(&other.number, &bits[1], 4);
    one.wide = (purr_float4){one.number, one.number, one.number, one.number};
    other.wide = (purr_float4){other.number, other.number, other.number, other.number};
    const Hashed a = hashes_of(&one), b = hashes_of(&other);
    PURR_CHECK(a.number == 0x7F800000 && b.number == 0x7F800000);
    PURR_CHECK(memcmp(&a, &b, sizeof a) == 0);
}
