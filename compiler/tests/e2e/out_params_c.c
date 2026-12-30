// The C side of out_params.purr: an `out` parameter is a pointer C writes
// through, like a `mut` one's, and an `out` list its writer (purr/list.h).

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"
#include "purr/math.h"

// The game's Pair.
typedef struct pair {
    int32_t a;
    float b;
} pair;

bool c_try_half(const int value, int *half)
{
    if (value % 2 != 0) {
        *half = 0;
        return false;
    }
    *half = value / 2;
    return true;
}

void c_out_pair(const int seed, pair *out)
{
    *out = (pair){.a = seed * 2, .b = (float)seed + 0.5f};
}

void c_out_two(const float seed, float *a, purr_float3 *b)
{
    *a = seed * 2.0f;
    *b = (purr_float3){seed, seed + 1.0f, seed + 2.0f};
}

// The game's int[2]
typedef struct ends {
    int32_t at[2];
} ends;

void c_out_ends(const int length, ends *out)
{
    *out = (ends){{1, 1 + length}};
}

int c_out_squares(const int count, purr_list_out *squares)
{
    int32_t *room = purr_list_out_room(squares, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = i * i;
    purr_list_out_count(squares, (uint32_t)count);
    return count;
}
