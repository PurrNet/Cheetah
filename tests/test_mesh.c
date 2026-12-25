#include <stddef.h>
#include <string.h>

#include "purr/mesh.h"
#include "purr/text.h"
#include "purr_test.h"

// Purr's `Vertex` and `Vertex3` are these structs (a float2 or
// float3 position, a float2 uv, a Color), and a mesh's lists of them reach a
// game's C as these bytes: no padding, floats throughout.
PURR_TEST(mesh_vertices_are_position_uv_and_color_with_no_padding)
{
    PURR_CHECK(sizeof(purr_vertex) == 32 && _Alignof(purr_vertex) == _Alignof(float));
    PURR_CHECK(offsetof(purr_vertex, position) == 0 && sizeof(((purr_vertex *)0)->position) == 8);
    PURR_CHECK(offsetof(purr_vertex, uv) == 8 && sizeof(((purr_vertex *)0)->uv) == 8);
    PURR_CHECK(offsetof(purr_vertex, color) == 16 && sizeof(((purr_vertex *)0)->color) == 16);

    PURR_CHECK(sizeof(purr_vertex3) == 36 && _Alignof(purr_vertex3) == _Alignof(float));
    PURR_CHECK(offsetof(purr_vertex3, position) == 0 && sizeof(((purr_vertex3 *)0)->position) == 12);
    PURR_CHECK(offsetof(purr_vertex3, uv) == 12 && sizeof(((purr_vertex3 *)0)->uv) == 8);
    PURR_CHECK(offsetof(purr_vertex3, color) == 20 && sizeof(((purr_vertex3 *)0)->color) == 16);

    // Field by field, the bytes are the nine floats in order.
    const purr_vertex3 corner = {.position = {1.0f, 2.0f, 3.0f}, .uv = {4.0f, 5.0f}, .color = {6.0f, 7.0f, 8.0f, 9.0f}};
    const float floats[9] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f};
    PURR_CHECK(memcmp(&corner, floats, sizeof floats) == 0);
    const purr_vertex flat = {.position = {1.0f, 2.0f}, .uv = {3.0f, 4.0f}, .color = {5.0f, 6.0f, 7.0f, 8.0f}};
    PURR_CHECK(memcmp(&flat, floats, sizeof flat) == 0);
}

// A made mesh's key is what its two lists hold and how they're split, with
// its top bit set, and the same on every machine.
PURR_TEST(mesh_key_is_of_what_its_lists_hold)
{
    const uint64_t mark = purr_scratch_mark();
    const purr_vertex3 corners[4] = {{.position = {0, 0, 0}, .color = {1, 1, 1, 1}}, {.position = {1, 0, 0}, .color = {1, 1, 1, 1}},
                                     {.position = {0, 1, 0}, .color = {1, 1, 1, 1}}, {.position = {1, 1, 0}, .color = {1, 1, 1, 1}}};
    const uint32_t triangles[6] = {0, 1, 2, 2, 1, 3};
    const purr_list vertices = purr_list_from(corners, 4, sizeof corners[0]);
    const purr_list indices = purr_list_from(triangles, 6, sizeof triangles[0]);
    const uint64_t key = purr_mesh_key(vertices, sizeof corners[0], indices);
    PURR_CHECK(key >> 63 == 1);
    PURR_CHECK(key == UINT64_C(0xF5F5B3E6A2ED6B75)); // The same on every machine

    // Other lists that hold the same are the same mesh.
    PURR_CHECK(purr_mesh_key(purr_list_from(corners, 4, sizeof corners[0]), sizeof corners[0],
                             purr_list_from(triangles, 6, sizeof triangles[0])) == key);

    // Anything else in either list is another: a vertex's bit, an index, a
    // triangle or a vertex fewer.
    purr_vertex3 moved[4];
    memcpy(moved, corners, sizeof moved);
    moved[3].uv.y = 0.5f;
    PURR_CHECK(purr_mesh_key(purr_list_from(moved, 4, sizeof moved[0]), sizeof moved[0], indices) != key);
    uint32_t turned[6];
    memcpy(turned, triangles, sizeof turned);
    turned[5] = 0;
    PURR_CHECK(purr_mesh_key(vertices, sizeof corners[0], purr_list_from(turned, 6, sizeof turned[0])) != key);
    PURR_CHECK(purr_mesh_key(vertices, sizeof corners[0], purr_list_from(triangles, 3, sizeof triangles[0])) != key);
    PURR_CHECK(purr_mesh_key(purr_list_from(corners, 3, sizeof corners[0]), sizeof corners[0], indices) != key);

    // The same bytes split otherwise are another mesh too: 144 bytes as four
    // vertices of 36 or as three of 48, and with no indices or no vertices.
    PURR_CHECK(purr_mesh_key(purr_list_from(corners, 3, 48), 48, indices) != key);
    const uint64_t no_indices = purr_mesh_key(vertices, sizeof corners[0], (purr_list){0});
    const uint64_t no_vertices = purr_mesh_key((purr_list){0}, sizeof corners[0], indices);
    const uint64_t nothing = purr_mesh_key((purr_list){0}, sizeof corners[0], (purr_list){0});
    PURR_CHECK(no_indices != key && no_vertices != key && no_indices != no_vertices && nothing != no_indices && nothing != no_vertices);
    PURR_CHECK(no_indices >> 63 == 1 && no_vertices >> 63 == 1 && nothing >> 63 == 1);
    purr_scratch_reset(mark);
}
