#include <math.h>
#include <stdbool.h>

#include "game.h"
#include "purr_test.h"

// The package's meshes, made by the game (game.purr), read here: their counts, their bounds, that each triangle's
// front faces out (a closed mesh's signed volume is positive), and the normals and tangents worked out.

static purr_world w;

static void run(int action)
{
    purr_world_init(&w, 1.0f / 60.0f);
    w.Fixture.action = action;
    purr_world_tick(&w);
}

static int count(purr_list l) { return purr_list_count(l); }
static purr_float3 v3(purr_list l, int i) { return *(const purr_float3 *)purr_list_at(l, i, sizeof(purr_float3)); }
static purr_float4 v4(purr_list l, int i) { return *(const purr_float4 *)purr_list_at(l, i, sizeof(purr_float4)); }
static int index_at(int i) { return *(const int32_t *)purr_list_at(w.Fixture.mesh.indices, i, sizeof(int32_t)); }
static purr_float3 sub(purr_float3 a, purr_float3 b) { return (purr_float3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(purr_float3 a, purr_float3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static purr_float3 cross(purr_float3 a, purr_float3 b)
{
    return (purr_float3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static bool near(float a, float b, float within) { return fabsf(a - b) <= within; }
static bool near3(purr_float3 a, float x, float y, float z) { return near(a.x, x, 1e-4f) && near(a.y, y, 1e-4f) && near(a.z, z, 1e-4f); }

static float volume(void)
{
    const Geometry_Mesh *m = &w.Fixture.mesh;
    double sum = 0;
    for (int i = 0; i + 2 < count(m->indices); i += 3)
        sum += dot(v3(m->vertices, index_at(i)), cross(v3(m->vertices, index_at(i + 1)), v3(m->vertices, index_at(i + 2))));
    return (float)(sum / 6);
}

// Every triangle's face points the way its corners' normals do
static bool fronts_follow_normals(void)
{
    const Geometry_Mesh *m = &w.Fixture.mesh;
    for (int i = 0; i + 2 < count(m->indices); i += 3)
    {
        int a = index_at(i), b = index_at(i + 1), c = index_at(i + 2);
        purr_float3 face = cross(sub(v3(m->vertices, b), v3(m->vertices, a)), sub(v3(m->vertices, c), v3(m->vertices, a)));
        if (dot(face, v3(m->normals, a)) <= 0 || dot(face, v3(m->normals, b)) <= 0 || dot(face, v3(m->normals, c)) <= 0)
            return false;
    }
    return true;
}

static bool unit_normals(void)
{
    for (int i = 0; i < count(w.Fixture.mesh.normals); i++)
        if (!near(dot(v3(w.Fixture.mesh.normals, i), v3(w.Fixture.mesh.normals, i)), 1, 1e-4f)) return false;
    return true;
}

PURR_TEST(geometry_box_has_hard_edges_and_faces_out)
{
    run(1);
    const Geometry_Mesh *m = &w.Fixture.mesh;
    PURR_CHECK(w.Fixture.ok && w.Fixture.valid);
    PURR_CHECK(count(m->vertices) == 24 && count(m->normals) == 24 && count(m->uvs) == 24 && count(m->indices) == 36);
    PURR_CHECK(!w.Fixture.bounds.empty && near3(w.Fixture.bounds.min, 0, 0, 0) && near3(w.Fixture.bounds.max, 2, 4, 6));
    PURR_CHECK(near(volume(), 48, 1e-3f));
    PURR_CHECK(unit_normals() && fronts_follow_normals());
}

PURR_TEST(geometry_sphere_and_cylinder_are_closed_and_face_out)
{
    run(2);
    const Geometry_Mesh *m = &w.Fixture.mesh;
    PURR_CHECK(w.Fixture.ok && w.Fixture.valid);
    PURR_CHECK(count(m->vertices) == 17 * 9 && count(m->indices) == (8 * 16 * 2 - 2 * 16) * 3);
    for (int i = 0; i < count(m->vertices); i++)
        PURR_CHECK(near(sqrtf(dot(v3(m->vertices, i), v3(m->vertices, i))), 2, 1e-4f));
    PURR_CHECK(volume() > 30 && volume() < 4.0f / 3.0f * 3.14159265f * 8);
    PURR_CHECK(unit_normals() && fronts_follow_normals());

    run(3);
    PURR_CHECK(w.Fixture.ok && w.Fixture.valid);
    PURR_CHECK(count(m->vertices) == 2 * 13 + 2 * 13 && count(m->indices) == (24 + 24) * 3);
    PURR_CHECK(near3(w.Fixture.bounds.min, -0.5f, 0, -0.5f) && near3(w.Fixture.bounds.max, 0.5f, 2, 0.5f));
    PURR_CHECK(near(volume(), 1.5f, 1e-3f)); // 12 sides: 6 sin(30 deg) r^2 h
    PURR_CHECK(unit_normals() && fronts_follow_normals());
}

PURR_TEST(geometry_a_terrain_chunk_has_normals_up_the_slope_and_tangents)
{
    run(4);
    const Geometry_Mesh *m = &w.Fixture.mesh;
    PURR_CHECK(w.Fixture.ok && w.Fixture.valid);
    PURR_CHECK(count(m->vertices) == 25 && count(m->indices) == 32 * 3 && count(m->tangents) == 25);
    PURR_CHECK(near(w.Fixture.bounds.min.x, -4, 1e-5f) && near(w.Fixture.bounds.max.z, 4, 1e-5f));
    PURR_CHECK(near(w.Fixture.bounds.max.y, sinf(2) * 0.5f + 1, 1e-4f));
    PURR_CHECK(unit_normals() && fronts_follow_normals());
    bool tilted = false;
    for (int i = 0; i < 25; i++)
    {
        purr_float3 n = v3(m->normals, i);
        purr_float4 t = v4(m->tangents, i);
        purr_float3 t3 = {t.x, t.y, t.z};
        PURR_CHECK(n.y > 0);
        PURR_CHECK(near(dot(t3, t3), 1, 1e-4f) && near(dot(t3, n), 0, 1e-4f) && (t.w == 1 || t.w == -1));
        PURR_CHECK(t.x > 0); // u runs along x
        tilted |= fabsf(n.z) > 0.05f;
    }
    PURR_CHECK(tilted);
}

PURR_TEST(geometry_weld_joins_corners_and_drops_what_collapses)
{
    run(5);
    const Geometry_Mesh *m = &w.Fixture.mesh;
    PURR_CHECK(w.Fixture.valid && w.Fixture.removed == 16);
    PURR_CHECK(count(m->vertices) == 8 && count(m->indices) == 36 && count(m->normals) == 8 && count(m->uvs) == 0);
    PURR_CHECK(near(volume(), 8, 1e-4f));
    float s = 1 / sqrtf(3);
    for (int i = 0; i < 8; i++)
    {
        purr_float3 p = v3(m->vertices, i), n = v3(m->normals, i);
        PURR_CHECK(near3(n, p.x * s, p.y * s, p.z * s)); // a corner's normal is the corner's way out
    }

    run(6);
    PURR_CHECK(w.Fixture.valid && w.Fixture.removed == 2);
    PURR_CHECK(count(m->vertices) == 3 && count(m->indices) == 3);
    PURR_CHECK(index_at(0) == 0 && index_at(1) == 1 && index_at(2) == 2);
}

PURR_TEST(geometry_merged_meshes_keep_their_own_triangles)
{
    run(7);
    const Geometry_Mesh *m = &w.Fixture.mesh;
    PURR_CHECK(w.Fixture.valid);
    PURR_CHECK(count(m->vertices) == 9 * 5 + 24 && count(m->indices) == (4 * 8 * 2 - 16) * 3 + 36);
    for (int i = (4 * 8 * 2 - 16) * 3; i < count(m->indices); i++)
        PURR_CHECK(index_at(i) >= 45 && index_at(i) < 69);
    PURR_CHECK(near(w.Fixture.bounds.max.x, 5.5f, 1e-5f) && near(w.Fixture.bounds.min.x, -1, 1e-4f));
    PURR_CHECK(volume() > 1 + 1.5f && unit_normals() && fronts_follow_normals());
}

PURR_TEST(geometry_a_mirror_turns_triangles_over)
{
    run(8);
    PURR_CHECK(w.Fixture.valid);
    PURR_CHECK(near3(w.Fixture.bounds.min, 9, -2, -3) && near3(w.Fixture.bounds.max, 11, 2, 3));
    PURR_CHECK(near(volume(), 48, 1e-2f));
    PURR_CHECK(unit_normals() && fronts_follow_normals());
}

PURR_TEST(geometry_what_isnt_a_shape_adds_nothing)
{
    run(9);
    PURR_CHECK(!w.Fixture.ok && w.Fixture.valid && w.Fixture.bounds.empty);
    PURR_CHECK(count(w.Fixture.mesh.vertices) == 0 && count(w.Fixture.mesh.indices) == 0);
}
