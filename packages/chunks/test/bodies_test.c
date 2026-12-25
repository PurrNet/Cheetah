#include "bodies.h"
#include "purr_test.h"

// A viewer on a physics body, whose place is its Body's: bodies3d.purr on Box3D, bodies2d.purr on Box2D

static purr_world w;

PURR_TEST(chunks_follow_a_viewer_on_a_body)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    int chunks = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++)
    {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_entity_is_null(e) || !purr_has_Chunks_Chunk(&w, e)) continue;
        const Chunks_Chunk c = purr_get_Chunks_Chunk(&w, e);
        chunks++;
        PURR_CHECK(c.at.x == 2 && c.at.y == 2 && c.at.z == (CHUNKS_DIMENSIONS == 3 ? -2 : 0));
        PURR_CHECK(c.audience.players == 1);
    }
    PURR_CHECK(chunks == 1);
}
