#include <math.h>

#include "ground.h"
#include "purr_test.h"

// A chunk of ground made by Geometry in simulated code is Box3D's collider: the ball dropped on it (ground.purr)
// falls, lands and stays on it for two seconds, never under its lowest point.

static purr_world w;

static purr_entity ball(void)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++)
    {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Ball(&w, e)) return e;
    }
    return (purr_entity){0};
}

PURR_TEST(geometry_a_chunk_made_in_code_is_ground_a_ball_lands_on)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const Geometry_Mesh *mesh = &w.Chunk.mesh;
    PURR_CHECK(purr_list_count(mesh->vertices) == 17 * 17 && purr_list_count(mesh->indices) == 16 * 16 * 6);
    float lowest = INFINITY;
    for (int i = 0; i < purr_list_count(mesh->vertices); i++)
        lowest = fminf(lowest, ((const purr_float3 *)purr_list_at(mesh->vertices, i, sizeof(purr_float3)))->y);
    const purr_entity e = ball();
    PURR_CHECK(!purr_entity_is_null(e));
    float y = 0;
    for (int t = 0; t < 120; t++)
    {
        purr_world_tick(&w);
        y = purr_get_Box3D_Body(&w, e).position.y;
        if (!(y > lowest + 0.4f))
        {
            PURR_CHECK(y > lowest + 0.4f); // went through the ground
            return;
        }
    }
    const Box3D_Body body = purr_get_Box3D_Body(&w, e);
    PURR_CHECK(y < 6 - 2); // it fell, then
    PURR_CHECK(fabsf(body.position.x) < 8 && fabsf(body.position.z) < 8); // ...onto the chunk
    PURR_CHECK(fabsf(body.velocity.y) < 2); // and isn't falling
}
