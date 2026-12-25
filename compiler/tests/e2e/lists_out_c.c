// The C side of lists_out.purr: functions that make lists, through
// purr/list.h's purr_list_out.

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"

typedef struct cell {
    int32_t id;
    float weight;
    bool alive;
    uint8_t unused[3];
} cell;

static uint8_t byte_at(const int i, const int seed)
{
    return (uint8_t)(i * 31 + (i >> 8) * 7 + seed * 13 + 1);
}

int c_out_bytes(purr_list_out *bytes, const int count, const int seed)
{
    uint8_t *room = purr_list_out_room(bytes, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = byte_at(i, seed);
    purr_list_out_count(bytes, (uint32_t)count);
    return count;
}

int c_out_cells(purr_list_out *cells, const int count, const int seed)
{
    cell *room = purr_list_out_room(cells, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = (cell){.id = i + seed, .weight = (float)i * 0.5f, .alive = i % 3 == 0};
    purr_list_out_count(cells, (uint32_t)count);
    return count;
}

int c_out_poked(purr_list_out *bytes, const int count, const int seed, const int at)
{
    uint8_t *room = purr_list_out_room(bytes, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = byte_at(i, seed);
    if (at >= 0 && at < count) room[at] ^= 0xFF;
    purr_list_out_count(bytes, (uint32_t)count);
    return count;
}

void c_out_twice(purr_list_out *bytes, const int first, const int count, const int seed)
{
    uint8_t *room = purr_list_out_room(bytes, (uint32_t)first);
    for (int i = 0; i < first; i++) room[i] = 0xEE;
    purr_list_out_count(bytes, (uint32_t)first);
    room = purr_list_out_room(bytes, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = byte_at(i, seed);
    purr_list_out_count(bytes, (uint32_t)count);
}

void c_out_said(purr_list_out *bytes, const int room_for, const int said, const int seed)
{
    uint8_t *room = purr_list_out_room(bytes, (uint32_t)room_for);
    for (int i = 0; i < room_for; i++) room[i] = byte_at(i, seed);
    purr_list_out_count(bytes, (uint32_t)said);
}

void c_out_silent(purr_list_out *bytes, const int count, const int seed)
{
    uint8_t *room = purr_list_out_room(bytes, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = byte_at(i, seed);
}

void c_out_nothing(purr_list_out *bytes)
{
    (void)bytes;
}

int c_out_doubled(const float *from, const int count, purr_list_out *twice)
{
    float *room = purr_list_out_room(twice, (uint32_t)count);
    for (int i = 0; i < count; i++) room[i] = from[i] * 2;
    purr_list_out_count(twice, (uint32_t)count);
    return count;
}

int c_right_bytes(const uint8_t *bytes, const int count, const int seed)
{
    int right = 0;
    for (int i = 0; i < count; i++) right += bytes[i] == byte_at(i, seed);
    return right;
}
