#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "mesh.h"
#include "purr_test.h"

void b3t_check(bool enabled, bool whenever);
void b3t_forget(void);

_Static_assert(sizeof(Box3D_MeshCollider) == 96 && offsetof(Box3D_MeshCollider, vertices) == 0 &&
    offsetof(Box3D_MeshCollider, indices) == 8 && offsetof(Box3D_MeshCollider, baked) == 16 &&
    offsetof(Box3D_MeshCollider, scale) == 24 && offsetof(Box3D_MeshCollider, offset) == 36 &&
    offsetof(Box3D_MeshCollider, rotation) == 48 && offsetof(Box3D_MeshCollider, moveScale) == 64 &&
    offsetof(Box3D_MeshCollider, friction) == 76 && offsetof(Box3D_MeshCollider, bounce) == 80 && sizeof(Box3D_Part) == 72 && offsetof(Box3D_Part, mesh) == 40,
    "mesh bridge must match the generated component layout");

static bool set_mesh(purr_world *w, purr_entity e, Box3D_MeshCollider mesh)
{
    Box3D_MeshCollider old=purr_get_Box3D_MeshCollider(w,e);
    purr_list_own(&mesh.vertices,sizeof(purr_float3),PURR_WHERE_Box3D_MeshCollider);
    purr_list_own(&mesh.indices,sizeof(int32_t),PURR_WHERE_Box3D_MeshCollider);
    purr_list_release(&old.vertices,PURR_WHERE_Box3D_MeshCollider);
    purr_list_release(&old.indices,PURR_WHERE_Box3D_MeshCollider);
    purr_list_release(&old.baked,PURR_WHERE_Box3D_MeshCollider);
    return purr_set_Box3D_MeshCollider(w,e,mesh);
}
static bool near(const float a, const float b) { return fabsf(a - b) < 0.0001f; }
static purr_entity tagged(purr_world *w, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 1; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}
static const Observed_local *probe(purr_world *w, purr_local *local)
{
    const uint64_t before = purr_world_hash(w);
    purr_views views = {0};
    purr_frame(w, NULL, 1, NULL, NULL, 1, local, &views);
    PURR_CHECK(purr_world_hash(w) == before);
    return &local->Observed_local;
}
static void queries(purr_world *w, purr_local *local)
{
    const Observed_local *o = probe(w, local);
    PURR_CHECK(o->current && !o->gap && !o->back && o->prepared && o->historical && !o->historicalGap && !o->historicalBack);
    PURR_CHECK(near(o->historicalFraction, 0.5f));
    PURR_CHECK(o->boxCast && o->sphereCast && o->capsuleCast && o->boxOverlap && o->sphereOverlap && o->capsuleOverlap && o->initial);
}
PURR_TEST(box3d_mesh_queries_and_detached_history)
{
    b3t_check(true, true);
    purr_world w = {0}, saved = {0}, decoded = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    w.Request.time = (ViewTime){.tick = 2, .alpha = 0.5f, .valid = true};
    PURR_CHECK(w.Box3D_Physics.shapes == 4);
    queries(&w, &local);
    const purr_entity floor = tagged(&w, purr_has_Floor), ledge = tagged(&w, purr_has_Ledge);
    PURR_CHECK(purr_entity_equal(probe(&w, &local)->partEntity, ledge));
    Box3D_Body body = purr_get_Box3D_Body(&w, floor);
    body.position.y = 2;
    body.type = Box3D_BodyType_Kinematic;
    purr_set_Box3D_Body(&w, floor, body);
    purr_world_tick(&w);
    PURR_CHECK(purr_get_Box3D_Body(&w, floor).type == Box3D_BodyType_Static);
    queries(&w, &local);
    PURR_CHECK(near(probe(&w, &local)->fraction, 0.3f));
    purr_world_copy(&saved, &w);
    const purr_entity support = tagged(&w, purr_has_Support);
    Box3D_Body rotated = purr_get_Box3D_Body(&w, support);
    rotated.rotation = (purr_quaternion){{0, 0, 0.7071067811865475f, 0.7071067811865475f}};
    purr_set_Box3D_Body(&w, support, rotated);
    purr_world_tick(&w);
    const Observed_local *turned = probe(&w, &local);
    PURR_CHECK(turned->rotated && turned->historicalRotated && !turned->part && !turned->historicalPart);
    purr_world_copy(&w, &saved);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_CHECK(bytes != NULL);
    PURR_CHECK(purr_world_pack(&w, bytes, size) == size);
    printf("  mesh canonical bytes: %u\n", size);
    b3t_forget();
    PURR_CHECK(purr_world_unpack(&decoded, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&w));
    queries(&decoded, &local);
    w.Request.removePart = true;
    purr_world_tick(&w);
    PURR_CHECK(!probe(&w, &local)->part);
    purr_world_tick(&w);
    PURR_CHECK(!probe(&w, &local)->part);
    Box3D_Body released = purr_get_Box3D_Body(&w, support);
    released.type = Box3D_BodyType_Kinematic;
    purr_set_Box3D_Body(&w, support, released);
    purr_world_tick(&w);
    PURR_CHECK(purr_get_Box3D_Body(&w, support).type == Box3D_BodyType_Kinematic);
    purr_world_copy(&w, &saved);
    queries(&w, &local);
    PURR_CHECK(probe(&w, &local)->part);
    w.Request.removeBody = true;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(!purr_has_Box3D_Part(&w, ledge));
    PURR_CHECK(!probe(&w, &local)->part && probe(&w, &local)->savedHit);
    purr_world_free(&decoded); purr_world_free(&saved); purr_world_free(&w); purr_local_free(&local);
}
PURR_TEST(box3d_mesh_contacts_preserve_concavity_and_replay)
{
    b3t_check(true, true);
    purr_world w = {0}, saved = {0}, decoded = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&w);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < 110; i++) {
        purr_world_tick(&w);
        const uint64_t hash = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    for (uint32_t i = 1; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Falling(&w, e)) continue;
        const Box3D_Body b = purr_get_Box3D_Body(&w, e);
        printf("  falling body gap=%d, y=%g\n", purr_get_Falling(&w, e).gap, (double)b.position.y);
        PURR_CHECK(purr_get_Falling(&w, e).gap ? b.position.y < -10 : b.position.y >= 0.24f && b.position.y <= 0.27f);
    }
    printf("  mesh simulation sequence: %016llx\n", (unsigned long long)sequence);
    PURR_CHECK(sequence == UINT64_C(0x50d89c43e1f06168));
    purr_world_copy(&decoded, &saved);
    for (int i = 0; i < 110; i++) purr_world_tick(&decoded);
    PURR_CHECK(purr_world_hash(&decoded) == purr_world_hash(&w));
    purr_world_free(&decoded); purr_world_free(&saved); purr_world_free(&w);
}

PURR_TEST(box3d_mesh_reads_chunked_source_lists)
{
    purr_world w = {0};
    purr_local local = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    const int count = 4500;
    purr_float3 *vertices = malloc((size_t)count * sizeof *vertices);
    int32_t *indices = malloc((size_t)count * sizeof *indices);
    PURR_REQUIRE(vertices && indices);
    for (int i = 0; i < count; i += 3) {
        const float x = i ? (float)i + 20 : -3;
        vertices[i] = (purr_float3){x, 0, -2};
        vertices[i + 1] = (purr_float3){x, 0, 2};
        vertices[i + 2] = (purr_float3){x + 1, 0, 2};
        indices[i] = i; indices[i + 1] = i + 1; indices[i + 2] = i + 2;
    }
    const uint64_t mark = purr_scratch_mark();
    const Box3D_MeshCollider mesh = {.vertices = purr_list_from(vertices, count, sizeof *vertices),
        .indices = purr_list_from(indices, count, sizeof *indices), .scale = {1, 1, 1}, .rotation = {{0, 0, 0, 1}}, .moveScale = {1, 1, 1},
        .friction = 0.6f};
    PURR_CHECK(set_mesh(&w, tagged(&w, purr_has_Floor), mesh));
    purr_scratch_reset(mark);
    free(vertices); free(indices);
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    w.Request.time = (ViewTime){.tick = 2, .alpha = 0.5f, .valid = true};
    PURR_CHECK(w.Box3D_Physics.shapes == 4);
    queries(&w, &local);
    purr_world_free(&w); purr_local_free(&local);
}

PURR_TEST(box3d_mesh_rejects_nonfinite_geometry_and_materials)
{
    for (int kind = 0; kind < 9; kind++) {
        purr_world w = {0};
        purr_world_init(&w, 1.0f / 60.0f);
        purr_float3 vertices[] = {{-3, 0, -2}, {-3, 0, 2}, {-1, 0, 2}};
        if (kind == 0) vertices[0].x = NAN;
        if (kind == 1) vertices[1].y = INFINITY;
        if (kind == 2) vertices[2].z = 1e30f;
        const int32_t indices[] = {0, 1, 2};
        const uint64_t mark = purr_scratch_mark();
        Box3D_MeshCollider mesh = {.vertices = purr_list_from(vertices, 3, sizeof *vertices),
            .indices = purr_list_from(indices, 3, sizeof *indices), .scale = {1, 1, 1}, .rotation = {{0, 0, 0, 1}}, .moveScale = {1, 1, 1},
            .friction = 0.6f};
        if (kind == 3) mesh.scale.x = NAN;
        if (kind == 4) mesh.offset.z = INFINITY;
        if (kind == 5) mesh.friction = -1;
        if (kind == 6) mesh.bounce = NAN;
        if (kind == 7) mesh.moveScale.y = NAN;
        if (kind == 8) mesh.moveScale.x = 1e6f;
        PURR_CHECK(set_mesh(&w, tagged(&w, purr_has_Floor), mesh));
        purr_scratch_reset(mark);
        purr_world_tick(&w);
        purr_world_tick(&w);
        PURR_CHECK(w.Box3D_Physics.shapes == 3);
        purr_world_free(&w);
    }
}

PURR_TEST(box3d_mesh_shape_counter_wraps_like_purr)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    w.Box3D_Physics.shapes = INT32_MAX - 3;
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Box3D_Physics.shapes == INT32_MIN);
    purr_world_tick(&w);
    PURR_CHECK(w.Box3D_Physics.shapes == INT32_MIN);
    purr_world_free(&w);
}
